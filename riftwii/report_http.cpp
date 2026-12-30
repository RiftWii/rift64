// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "report_http.h"

#include <cstdio>
#include <cstring>
#include <new>

namespace report {
using View = std::string_view;

const Site sites[] = {
	{"dpaste.com", "/api/v2/", "syntax=text&expiry_days=90&content="},
	{"api.mclo.gs", "/1/log", "content="},
	{"paste.c-net.org", "/", nullptr}
};

namespace {
bool letterOrDigit(unsigned char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

View trim(View text)
{
	const auto first = text.find_first_not_of(" \t\r\n");
	if (first == View::npos) return {};
	return text.substr(first, text.find_last_not_of(" \t\r\n") + 1 - first);
}

bool sameHeader(View value, View lower)
{
	if (value.size() != lower.size()) return false;
	for (size_t i = 0; i < value.size(); ++i)
	{
		char c = value[i];
		if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
		if (c != lower[i]) return false;
	}
	return true;
}

bool number(View value, unsigned base, size_t& n)
{
	n = 0;
	if (value.empty()) return false;
	for (char c : value)
	{
		unsigned digit;
		if (c >= '0' && c <= '9') digit = c - '0';
		else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
		else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
		else return false;
		if (digit >= base || n > (MaxResponse - digit) / base) return false;
		n = n * base + digit;
	}
	return true;
}

Parse chunks(View remaining, char* answer)
{
	size_t used = 0;
	while (true)
	{
		const auto end = remaining.find("\r\n");
		if (end == View::npos) return Parse::More;
		View line = remaining.substr(0, end);
		size_t count;
		if (!number(trim(line.substr(0, line.find(';'))), 16, count) || count > MaxResponse - used)
			return Parse::Invalid;
		remaining.remove_prefix(end + 2);
		if (count == 0)
		{
			if (remaining.substr(0, 2) != "\r\n" && remaining.find("\r\n\r\n") == View::npos)
				return Parse::More;
			answer[used] = 0;
			return Parse::Done;
		}
		if (remaining.size() < count + 2) return Parse::More;
		if (remaining.substr(count, 2) != "\r\n") return Parse::Invalid;
		memcpy(answer + used, remaining.data(), count);
		used += count;
		remaining.remove_prefix(count + 2);
	}
}

// mclo.gs returns a flat object. Only use the plain alphanumeric id.
// Its URL and any message supplied by the server stay off the screen.
View mcId(View data)
{
	if (data.size() < 2 || data.front() != '{' || data.back() != '}') return {};
	data.remove_prefix(1);
	data.remove_suffix(1);
	bool success = false;
	View id;
	while (!data.empty())
	{
		data = trim(data);
		if (data.empty() || data.front() != '"') return {};
		const auto keyEnd = data.find('"', 1);
		if (keyEnd == View::npos) return {};
		const auto key = data.substr(1, keyEnd - 1);
		data = trim(data.substr(keyEnd + 1));
		if (data.empty() || data.front() != ':') return {};
		data = trim(data.substr(1));
		if (data.empty()) return {};
		if (data.front() == '"')
		{
			size_t end = 1;
			for (; end < data.size() && data[end] != '"'; ++end)
				if (data[end] == '\\') ++end;
			if (end >= data.size()) return {};
			if (key == "id")
			{
				if (!id.empty() || end <= 1 || end > 33) return {};
				id = data.substr(1, end - 1);
				for (char c : id) if (!letterOrDigit(c)) return {};
			}
			data = trim(data.substr(end + 1));
		}
		else
		{
			const View value = data.substr(0, data.find(','));
			if (key == "success")
			{
				if (success || trim(value) != "true") return {};
				success = true;
			}
			data.remove_prefix(value.size());
		}
		if (data.empty()) break;
		if (data.front() != ',') return {};
		data.remove_prefix(1);
	}
	return success ? id : View{};
}
} // namespace

size_t encode(const Site& site, View text, char (&body)[MaxBody])
{
	if (text.empty() || text.size() > MaxReport) return 0;
	if (!site.prefix)
	{
		memcpy(body, text.data(), text.size());
		return text.size();
	}
	constexpr char hex[] = "0123456789ABCDEF";
	size_t used = strlen(site.prefix);
	memcpy(body, site.prefix, used);
	for (unsigned char c : text)
	{
		if (letterOrDigit(c) || c == '-' || c == '_' || c == '.' || c == '~')
			body[used++] = c;
		else
		{
			body[used++] = '%';
			body[used++] = hex[c >> 4];
			body[used++] = hex[c & 15];
		}
	}
	return used;
}

Parse response(View bytes, bool closed, int& status, char (&answer)[MaxResponse + 1])
{
	if (bytes.size() > MaxResponse || bytes.find('\0') != View::npos) return Parse::Invalid;
	const auto end = bytes.find("\r\n\r\n");
	const Parse shortRead = closed ? Parse::Invalid : Parse::More;
	if (end == View::npos) return shortRead;
	const auto first = bytes.find("\r\n");
	if (first < 12 || (bytes.substr(0, 9) != "HTTP/1.1 " && bytes.substr(0, 9) != "HTTP/1.0 "))
		return Parse::Invalid;
	size_t code;
	if (!number(bytes.substr(9, 3), 10, code) || (first > 12 && bytes[12] != ' ')) return Parse::Invalid;
	status = int(code);
	bool chunked = false, known = false;
	size_t length = 0;
	for (size_t start = first + 2; start < end; )
	{
		const auto next = bytes.find("\r\n", start);
		View line = bytes.substr(start, next - start);
		const auto colon = line.find(':');
		if (colon == View::npos) return Parse::Invalid;
		const View key = line.substr(0, colon);
		const View value = trim(line.substr(colon + 1));
		if (sameHeader(key, "content-length"))
		{
			if (known || chunked || !number(value, 10, length)) return Parse::Invalid;
			known = true;
		}
		if (sameHeader(key, "transfer-encoding"))
		{
			if (known || chunked || !sameHeader(value, "chunked")) return Parse::Invalid;
			chunked = true;
		}
		start = next + 2;
	}
	View body = bytes.substr(end + 4);
	if (chunked)
	{
		const Parse state = chunks(body, answer);
		return state == Parse::More ? shortRead : state;
	}
	if (!known && !closed) return Parse::More;
	if (known && body.size() < length) return shortRead;
	if (known && body.size() != length) return Parse::Invalid;
	memcpy(answer, body.data(), body.size());
	answer[body.size()] = 0;
	return Parse::Done;
}

bool link(const Site& site, int status, View answer, Result& result)
{
	answer = trim(answer);
	View id;
	const bool mc = !strcmp(site.host, "api.mclo.gs");
	if (mc)
	{
		if (status != 200) return false;
		id = mcId(answer);
		if (id.empty()) return false;
	}
	else
	{
		if (status != 200 && status != 201 && status != 206) return false;
		const View host = site.host;
		if (answer.substr(0, 8) != "https://" || answer.substr(8, host.size()) != host ||
		    answer.size() <= 9 + host.size() || answer[8 + host.size()] != '/') return false;
		id = answer.substr(9 + host.size());
		if (id.size() > 64) return false;
		for (char c : id) if (!letterOrDigit(c) && c != '-' && c != '_') return false;
	}
	snprintf(result.link, sizeof(result.link), "https://%s/%.*s", mc ? "mclo.gs" : site.host,
	         int(id.size()), id.data());
	result.partial = status == 206;
	return true;
}

void send(View text, Result& result, Post post, Progress progress)
{
	struct Buffers
	{
		char body[MaxBody];
		char answer[MaxResponse + 1];
	};
	result = {};
	if (text.empty() || text.size() > MaxReport)
	{
		strcpy(result.error, "Could not prepare the report.");
		return;
	}
	Buffers* data = new (std::nothrow) Buffers;
	if (!data)
	{
		strcpy(result.error, "Not enough memory to upload.");
		return;
	}
	for (int i = 0; i < 3; ++i)
	{
		const Site& site = sites[i];
		if (progress) progress(i, site.host);
		int status = 0;
		const size_t size = encode(site, text, data->body);
		if (!post(site, data->body, size, status, data->answer, result)) continue;
		if (link(site, status, data->answer, result)) break;
		if (i == 2 && status >= 500)
		{
			// RiftWii retries the last host with a shorter report on server errors.
			const size_t end = text.rfind('\n', size / 2);
			if (end != View::npos && end + 1 < size &&
			    post(site, data->body, end + 1, status, data->answer, result) &&
			    link(site, status, data->answer, result))
			{
				result.partial = true;
				break;
			}
		}
		snprintf(result.error, sizeof(result.error), "%s answered %d.", site.host, status);
	}
	if (*result.link) *result.error = 0;
	delete data;
}
} // namespace report
