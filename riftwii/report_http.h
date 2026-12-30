// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <string_view>

namespace report {

constexpr size_t MaxReport = 16384;
constexpr size_t MaxResponse = 8192;
constexpr size_t MaxBody = MaxReport * 3 + 64;

struct Site
{
	const char* host;
	const char* path;
	const char* prefix;
};

extern const Site sites[3];

struct Result
{
	char link[96] = {};
	char error[128] = {};
	bool partial = false;
};

enum class Parse { More, Done, Invalid };

size_t encode(const Site& site, std::string_view text, char (&body)[MaxBody]);
Parse response(std::string_view bytes, bool closed, int& status, char (&answer)[MaxResponse + 1]);
bool link(const Site& site, int status, std::string_view answer, Result& result);

// The platform callback sends only to one of the three fixed destinations.
using Post = bool (*)(const Site&, const char*, size_t, int&, char (&)[MaxResponse + 1], Result&);
using Progress = void (*)(int, const char*);
void send(std::string_view text, Result& result, Post post, Progress progress);

} // namespace report
