// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later
// Wii transport for the fixed report endpoints. The GUI owns all file
// access. Its upload worker owns the network and one TLS engine at a time.
#include "report_http.h"
#include "report_wii.h"

#include <bearssl.h>
#include <gccore.h>
#include <ogc/timesupp.h>
#include <fcntl.h>
#include <network.h>
#include <unistd.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <new>
#include <atomic>
#include "../main/rift64_version.h"

extern "C" {
#include "../fileBrowser/fileBrowser-SMB.h"
extern const br_x509_trust_anchor kTlsRoots[];
extern const unsigned kTlsRootCount;
}

namespace report {
namespace {
// Timing, input jitter and a private seed kept across sends, as in RiftWii.
// Only the next seed goes to the card. None of this is part of the report.
unsigned char pool[32] = {};
std::atomic<int> stage{-1};

void stir(const void* data, size_t size)
{
	const u64 now = gettime();
	br_sha256_context hash;
	br_sha256_init(&hash);
	br_sha256_update(&hash, pool, sizeof(pool));
	br_sha256_update(&hash, &now, sizeof(now));
	if (size) br_sha256_update(&hash, data, size);
	br_sha256_out(&hash, pool);
}

void preparePool(const char* root)
{
	char path[64];
	snprintf(path, sizeof(path), "%s/seed.bin", root);
	unsigned char saved[32] = {};
	if (FILE* file = fopen(path, "rb"))
	{
		if (fread(saved, 1, sizeof(saved), file) == sizeof(saved)) stir(saved, sizeof(saved));
		fclose(file);
	}
	for (int i = 0; i < 96; ++i)
	{
		usleep(1000);
		stir(nullptr, 0);
	}
	br_hmac_drbg_context generator;
	br_hmac_drbg_init(&generator, &br_sha256_vtable, pool, sizeof(pool));
	br_hmac_drbg_generate(&generator, saved, sizeof(saved));
	br_hmac_drbg_generate(&generator, pool, sizeof(pool));
	if (FILE* file = fopen(path, "wb"))
	{
		const bool ok = fwrite(saved, 1, sizeof(saved), file) == sizeof(saved);
		if (fclose(file) || !ok) remove(path);
	}
}

struct Connection
{
	int socket = -1;
	u64 deadline = 0;
	br_ssl_client_context client;
	br_x509_minimal_context verifier;
	br_sslio_context io;
	unsigned char buffer[BR_SSL_BUFSIZE_MONO];
	char reply[MaxResponse];

	~Connection()
	{
		if (socket >= 0) net_close(socket);
	}

	bool wait(int events)
	{
		while (gettime() < deadline)
		{
			pollsd poll = {};
			poll.socket = socket;
			poll.events = events;
			const int ready = net_poll(&poll, 1, 200);
			if (ready < 0) return false;
			if (ready) return (poll.revents & events) || (events == POLLIN && (poll.revents & POLLHUP));
		}
		return false;
	}

	bool connect(const char* host)
	{
		hostent* resolved = net_gethostbyname(host);
		if (!resolved || resolved->h_length != 4 || !resolved->h_addr_list || !resolved->h_addr_list[0])
			return false;
		sockaddr_in address = {};
		address.sin_family = AF_INET;
		address.sin_len = 8;
		address.sin_port = htons(443);
		memcpy(&address.sin_addr, resolved->h_addr_list[0], 4);
		socket = net_socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
		if (socket < 0) return false;
		// IOS uses bit 4 for non-blocking sockets. The libc O_NONBLOCK
		// value leaves a disconnected host waiting for minutes.
		const int flags = net_fcntl(socket, F_GETFL, 0);
		if (flags < 0 || net_fcntl(socket, F_SETFL, flags | 4) < 0) return false;
		while (gettime() < deadline)
		{
			const int rc = net_connect(socket, reinterpret_cast<sockaddr*>(&address), sizeof(address));
			if (!rc || rc == -EISCONN) return true;
			if (rc != -EINPROGRESS && rc != -EALREADY && rc != -EAGAIN) return false;
			usleep(50000);
		}
		return false;
	}
};

int readSocket(void* context, unsigned char* data, size_t size)
{
	Connection& connection = *static_cast<Connection*>(context);
	while (connection.wait(POLLIN))
	{
		const int n = net_recv(connection.socket, data, size, 0);
		if (n != -EAGAIN) return n > 0 ? n : -1;
	}
	return -1;
}

int writeSocket(void* context, const unsigned char* data, size_t size)
{
	Connection& connection = *static_cast<Connection*>(context);
	while (connection.wait(POLLOUT))
	{
		// A single small send preserves the byte count on a short write.
		const int n = net_send(connection.socket, data, size > 1024 ? 1024 : size, 0);
		if (n != -EAGAIN) return n > 0 ? n : -1;
	}
	return -1;
}

// RiftWii's compact TLS 1.2 suite. BearSSL checks the hostname, the
// certificate chain and the Wii clock before the request can be sent.
void configure(br_ssl_client_context& cc, br_x509_minimal_context& xc)
{
	static const uint16_t kSuites[] = {
		BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
		BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384, BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
	};
	br_ssl_client_zero(&cc);
	br_ssl_engine_set_versions(&cc.eng, BR_TLS12, BR_TLS12);
	br_ssl_engine_set_suites(&cc.eng, kSuites, sizeof(kSuites) / sizeof(kSuites[0]));
	br_x509_minimal_init(&xc, &br_sha256_vtable, kTlsRoots, kTlsRootCount);
	br_ssl_engine_set_hash(&cc.eng, br_sha256_ID, &br_sha256_vtable);
	br_ssl_engine_set_hash(&cc.eng, br_sha384_ID, &br_sha384_vtable);
	br_x509_minimal_set_hash(&xc, br_sha256_ID, &br_sha256_vtable);
	br_x509_minimal_set_hash(&xc, br_sha384_ID, &br_sha384_vtable);
	br_x509_minimal_set_rsa(&xc, br_rsa_i15_pkcs1_vrfy);
	br_x509_minimal_set_ecdsa(&xc, &br_ec_prime_i15, br_ecdsa_i15_vrfy_asn1);
	br_ssl_engine_set_ec(&cc.eng, &br_ec_prime_i15);
	br_ssl_engine_set_rsavrfy(&cc.eng, br_rsa_i15_pkcs1_vrfy);
	br_ssl_engine_set_ecdsa(&cc.eng, br_ecdsa_i15_vrfy_asn1);
	br_ssl_engine_set_prf_sha256(&cc.eng, br_tls12_sha256_prf);
	br_ssl_engine_set_prf_sha384(&cc.eng, br_tls12_sha384_prf);
	br_ssl_engine_set_aes_ctr(&cc.eng, &br_aes_ct_ctr_vtable);
	br_ssl_engine_set_ghash(&cc.eng, br_ghash_ctmul32);
	br_ssl_engine_set_gcm(&cc.eng, &br_sslrec_in_gcm_vtable, &br_sslrec_out_gcm_vtable);
	br_ssl_engine_set_x509(&cc.eng, &xc.vtable);
}

bool exchange(Connection& c, const Site& site, const char* body, size_t length, int& status,
              char (&answer)[MaxResponse + 1], Result& result)
{
	c.deadline = gettime() + secs_to_ticks(10);
	if (!c.connect(site.host))
	{
		snprintf(result.error, sizeof(result.error), "Could not reach %s.", site.host);
		return false;
	}
	configure(c.client, c.verifier);
	br_ssl_engine_set_buffer(&c.client.eng, c.buffer, sizeof(c.buffer), 0);
	stir(nullptr, 0);
	br_ssl_engine_inject_entropy(&c.client.eng, pool, sizeof(pool));
	stir(nullptr, 0);
	if (!br_ssl_client_reset(&c.client, site.host, 0))
	{
		strcpy(result.error, "Could not start a secure connection.");
		return false;
	}
	br_sslio_init(&c.io, &c.client.eng, readSocket, &c, writeSocket, &c);
	if (br_sslio_flush(&c.io))
	{
		const int error = br_ssl_engine_last_error(&c.client.eng);
		if (error == BR_ERR_X509_EXPIRED || error == BR_ERR_X509_TIME_UNKNOWN)
			strcpy(result.error, "Check the date and time in Wii Settings.");
		else
			snprintf(result.error, sizeof(result.error), "Secure connection to %s failed (%d).", site.host, error);
		return false;
	}

	char header[384];
	const int size = snprintf(header, sizeof(header),
		"POST %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: Rift64/" RIFT64_VERSION "\r\n"
		"Content-Type: %s\r\nContent-Length: %u\r\nConnection: close\r\n\r\n",
		site.path, site.host, site.prefix ? "application/x-www-form-urlencoded" : "text/plain; charset=utf-8",
		unsigned(length));
	if (size <= 0 || size >= int(sizeof(header)) ||
	    br_sslio_write_all(&c.io, header, size) || br_sslio_write_all(&c.io, body, length) ||
	    br_sslio_flush(&c.io))
	{
		snprintf(result.error, sizeof(result.error), "Could not send to %s.", site.host);
		return false;
	}

	size_t used = 0;
	while (used < sizeof(c.reply) && gettime() < c.deadline)
	{
		const int n = br_sslio_read(&c.io, c.reply + used, sizeof(c.reply) - used);
		if (n > 0) used += n;
		const bool closed = n <= 0 && br_ssl_engine_last_error(&c.client.eng) == BR_ERR_OK;
		const Parse state = response({c.reply, used}, closed, status, answer);
		if (state == Parse::Done) return true;
		if (state == Parse::Invalid || n <= 0) break;
	}
	snprintf(result.error, sizeof(result.error), "Incomplete reply from %s.", site.host);
	return false;
}

bool post(const Site& site, const char* body, size_t length, int& status,
          char (&answer)[MaxResponse + 1], Result& result)
{
	Connection* connection = new (std::nothrow) Connection;
	if (!connection)
	{
		strcpy(result.error, "Not enough memory to connect.");
		return false;
	}
	const bool ok = exchange(*connection, site, body, length, status, answer, result);
	delete connection;
	return ok;
}

void progress(int index, const char*)
{
	stage.store(index + 1);
}

void* run(void* data)
{
	auto& job = *static_cast<Upload*>(data);
	if (!fileBrowser_network_ready())
		strcpy(job.result.error, "Check the internet connection in Wii Settings.");
	else
		send(job.text, job.result, post, progress);
	stage.store(4);
	return nullptr;
}
} // namespace

void sampleTiming(unsigned buttons)
{
	// Run only on the menu thread, never during emulation or an upload.
	if (stage.load() < 0) stir(&buttons, sizeof(buttons));
}

void upload(Upload& job, const char* root, Progress draw)
{
	preparePool(root);
	stage.store(0);
	lwp_t worker = LWP_THREAD_NULL;
	if (LWP_CreateThread(&worker, run, &job, nullptr, 48 * 1024, LWP_PRIO_NORMAL) != 0)
		strcpy(job.result.error, "Not enough memory to start the upload.");
	else
	{
		for (;;)
		{
			const int current = stage.load();
			if (current == 4) break;
			draw(current, current == 0 ? nullptr : sites[current - 1].host);
			usleep(16000);
		}
		LWP_JoinThread(worker, nullptr);
	}
	stage.store(-1);
}
} // namespace report
