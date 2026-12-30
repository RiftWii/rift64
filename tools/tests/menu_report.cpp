// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later
// g++ -std=c++17 tools/tests/menu_report.cpp riftwii/{report_http,qrcode}.cpp -o menu-report
#include "../../menu/MappingGrid.h"
#include "../../gc_audio/playback_rate.h"
#include "../../riftwii/report_http.h"
#include "../../riftwii/qrcode.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

using namespace report;

static void pitch()
{
	for (float target : {50.0f, 60.0f})
	{
		for (float rate : {0.0f, target * 0.9f, target * 1.2f, target, target * 0.6f})
			assert(rift64_pitch_scale(0, rate, target) == 1.0f);
		assert(rift64_pitch_scale(1, target * 0.75f, target) == 0.75f);
		assert(rift64_pitch_scale(1, target * 1.25f, target) == 1.25f);
		assert(rift64_pitch_scale(1, 0, target) == 1.0f);
		assert(rift64_pitch_scale(1, target - 0.1f, target) == 1.0f);
		assert(rift64_pitch_scale(1, target + 0.1f, target) == 1.0f);
	}
	assert(rift64_pitch_scale(1, 59.94f, 60.0f) == 1.0f);
	assert(rift64_pitch_scale(1, 60.0f, 0) == 1.0f);
	assert(rift64_pitch_target(1.0f, 0.96f, 1) == 0.96f);
	assert(rift64_pitch_target(1.0f, 1.04f, 1) == 1.0f);
	assert(rift64_pitch_target(1.0f, 0.88f, 0) == 1.0f);
	assert(rift64_pitch_target(0.88f, 1.0f, 0) == 1.0f);
	assert(rift64_pitch_target(0.95f, 0.97f, 0) == 0.97f);
	assert(rift64_pitch_target(1.03f, 0.97f, 0) == 1.0f);
	assert(rift64_pitch_target(1.0f, 0.75f, 0) == 0.75f);
	assert(rift64_pitch_target(1.0f, 1.25f, 0) == 1.25f);
}

static void navigation()
{
	using namespace mapping;
	static_assert(neighbors(DDown).down == DRight);
	static_assert(neighbors(DRight).up == DDown);
	static_assert(neighbors(DDown).right == CDown);
	static_assert(neighbors(CDown).left == DDown);
	static_assert(neighbors(Z).up == L);
	bool reached[Count] = {true};
	for (int pass = 0; pass < Count; ++pass)
	{
		for (int i = 0; i < Count; ++i)
		{
			if (!reached[i]) continue;
			const auto n = neighbors(i);
			for (int next : {n.left, n.right, n.up, n.down})
			{
				assert(next >= -1 && next < Count && next != i);
				if (next != -1) reached[next] = true;
			}
			if (i >= DUp && i < Stick) assert(neighbors(n.down).up == i);
			if (n.right >= 0) assert(neighbors(n.right).left == i);
		}
	}
	for (bool visible : reached) assert(visible);
}

static void responses()
{
	char answer[MaxResponse + 1] = {};
	int status = 0;
	const std::string body = "https://dpaste.com/Ab09_Z-\n";
	const std::string responseText = "HTTP/1.1 201 Created\r\nContent-length: " +
	                                std::to_string(body.size()) + "\r\n\r\n" + body;
	for (size_t n = 0; n < responseText.size(); ++n)
	{
		assert(response(responseText.substr(0, n), false, status, answer) == Parse::More);
		assert(response(responseText.substr(0, n), true, status, answer) == Parse::Invalid);
	}
	assert(response(responseText, false, status, answer) == Parse::Done);
	assert(status == 201 && answer == body);
	const std::string chunks = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
	                           "5\r\nhttps\r\nA;x=y\r\n://dpaste.\r\n5\r\ncom/X\r\n0\r\n\r\n";
	for (size_t n = 0; n < chunks.size(); ++n)
		assert(response(chunks.substr(0, n), false, status, answer) == Parse::More);
	assert(response(chunks, false, status, answer) == Parse::Done);
	assert(status == 200 && !strcmp(answer, "https://dpaste.com/X"));
	assert(response("HTTP/1.0 200 OK\r\n\r\nhello", true, status, answer) == Parse::Done);
	assert(!strcmp(answer, "hello"));
	for (const char* bad : {"", "HTTP/2 200 OK\r\n\r\n", "HTTP/1.0 -42\r\n\r\n",
	     "HTTP/1.1 200 OK\r\nContent-Length: 99999999999999\r\n\r\n",
	     "HTTP/1.1 200 OK\r\nContent-Length: 0\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n",
	     "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nFFFF0000\r\n",
	     "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n1\r\nab\r\n0\r\n\r\n"})
		assert(response(bad, true, status, answer) == Parse::Invalid);
	assert(response(std::string(MaxResponse + 1, 'x'), true, status, answer) == Parse::Invalid);
	Result result;
	assert(link(sites[0], 201, body, result));
	assert(!result.partial);
	assert(link(sites[2], 206, "https://paste.c-net.org/abc", result) && result.partial);
	assert(!link(sites[2], 200, body, result));
	assert(!link(sites[0], 429, body, result));
	for (const char* bad : {"http://dpaste.com/id", "https://dpaste.com.evil/id",
	     "https://dpaste.com/id?url", "https://dpaste.com/", "https://dpaste.com/a/b",
	     "https://dpaste.com/@evil", "https://dpaste.com/id\njunk", "https://dpaste.com/.."})
		assert(!link(sites[0], 200, bad, result));
	assert(link(sites[1], 200, R"({"success":true, "id": "Bg55HEY", "url":"https://other.invalid/"})", result));
	assert(!strcmp(result.link, "https://mclo.gs/Bg55HEY"));
	for (const char* bad : {R"({"success":false,"id":"x"})", R"({"success":true,"id":"a/b"})",
	     R"({"success":true,"id":"a\u0030"})", R"({"success":true,"id":""})", R"({"id":"x"})"})
		assert(!link(sites[1], 200, bad, result));
	riftwii::QrCode qr;
	assert(riftwii::make_qr("https://mclo.gs/Bg55HEY", qr));
	assert(qr.size == 25 && qr.at(0, 0));
}

static int attempt, success;
static bool fake(const Site& site, const char* body, size_t size, int& status,
                 char (&answer)[MaxResponse + 1], Result&)
{
	const int i = attempt++;
	assert(&site == &sites[i < 3 ? i : 2]);
	const std::string text(body, size);
	if (i == 0) assert(text == "syntax=text&expiry_days=90&content=a%26%0Ab%2B%20c");
	if (i == 1) assert(text == "content=a%26%0Ab%2B%20c");
	if (i == 2) assert(text == "a&\nb+ c");
	if (i == 3) assert(text == "a&\n");
	status = i == success ? 200 : 503;
	strcpy(answer, i == 0 ? "https://dpaste.com/test" :
	       i == 1 ? R"({"success":true,"id":"test"})" : "https://paste.c-net.org/test");
	return true;
}

int main()
{
	pitch();
	navigation();
	responses();
	Result result;
	for (success = 0; success <= 4; ++success)
	{
		attempt = 0;
		send("a&\nb+ c", result, fake, nullptr);
		assert(attempt == (success < 4 ? success + 1 : 4));
		assert(bool(*result.link) == (success < 4));
		assert(bool(*result.error) == (success == 4));
		assert(result.partial == (success == 3));
	}
	char data[MaxBody];
	assert(encode(sites[0], std::string(MaxReport, ' '), data) == MaxReport * 3 + strlen(sites[0].prefix));
	assert(!encode(sites[0], std::string(MaxReport + 1, ' '), data));
	puts("Pitch, mapping grid, HTTP responses, upload fallbacks and QR generation passed.");
}
