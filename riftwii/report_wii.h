// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "report_http.h"

namespace report {

struct Upload
{
	std::string_view text;
	Result result;
};

void sampleTiming(unsigned buttons);
void upload(Upload& job, const char* root, Progress draw);

} // namespace report
