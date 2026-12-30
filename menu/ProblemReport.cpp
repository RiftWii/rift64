// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ProblemReport.h"
#include "ConfigFiles.h"
#include "../libgui/LoadingBar.h"
#include "../libgui/MessageBox.h"
#include "../main/rift64_profile.h"
#include "../main/rift64_version.h"
#include "../gc_audio/playback_rate.h"
#include "../main/wii64config.h"
#include "../riftwii/report_wii.h"
#include "../riftwii/qrcode.hpp"

#include <ogc/ios.h>
#include <ogc/timesupp.h>
#include <cstdio>
#include <cstring>
#include <new>

extern "C" {
#include "../main/rom.h"
}
extern BOOL hasLoadedROM;
extern char launchedByRiftWii;

namespace report {
namespace {
// Persist fixed numeric events only. A previous run that stopped in play
// can be diagnosed without sharing filenames, network settings or saves.
struct Entry
{
	unsigned seconds, crc1, crc2, event;
	int value;
};
constexpr unsigned maxEntries = 24;
constexpr unsigned format = 0x52363401;
struct Journal
{
	unsigned magic = format;
	unsigned count = 0;
	Entry entries[maxEntries] = {};
};

Journal previous, current;
u64 bootTime = 0;

const char* const events[] = {
	"Started (1 = from RiftWii)", "Loaded game (bytes)", "Could not load game (error)",
	"Starting play (timing)", "Back in menu (tenths of VI/s)", "Could not start play",
	"Game read failed", "Loaded saves (result)", "Automatic save (files)", "Save failed (result)",
	"State write failed", "Changed mapping (player)", "Changed setting (tab)"
};
static_assert(sizeof(events) / sizeof(events[0]) == SettingsChanged + 1);

bool writeFile(const char* name, const void* data, size_t size)
{
	char path[64], temp[72];
	snprintf(path, sizeof(path), "%s/%s", rift64_profile_root(), name);
	snprintf(temp, sizeof(temp), "%s.tmp", path);
	FILE* f = fopen(temp, "wb");
	if (!f) return false;
	const bool complete = fwrite(data, 1, size, f) == size && !ferror(f);
	if (fclose(f) == 0 && complete && fileBrowser_libfat_replaceSave(path, temp))
		return true;
	remove(temp);
	return false;
}

void printLog(FILE* out, const char* name, const Journal& log)
{
	if (!log.count) return;
	fprintf(out, "\n%s\n", name);
	for (unsigned i = 0; i < log.count; ++i)
	{
		const Entry& e = log.entries[i];
		if (e.event <= SettingsChanged)
			fprintf(out, "%us %08X-%08X %s: %d\n", e.seconds, e.crc1, e.crc2, events[e.event], e.value);
	}
}

void describe(FILE* out)
{
	fprintf(out, "Rift64 Problem Report\nVersion " RIFT64_VERSION " (%s, %s)\nSent from Settings\n",
#ifdef RIFT64_PROFILE
	        "profile",
#else
	        "player",
#endif
	        __DATE__);
	fprintf(out, "Console type %08X, IOS %d revision %d, video mode %u, settings on %s\n",
	        unsigned(SYS_GetConsoleType()), IOS_GetVersion(), IOS_GetRevision(), unsigned(SYS_GetVideoMode()),
	        config::onUsb() ? "USB" : "SD");
	if (hasLoadedROM)
	{
		char name[21] = {};
		for (int i = 0; i < 20 && ROM_SETTINGS.goodname[i]; ++i)
		{
			const unsigned char c = ROM_SETTINGS.goodname[i];
			name[i] = c >= 32 && c <= 126 ? c : '?';
		}
		fprintf(out, "Game: %s (%08X-%08X, region %02X, revision %u)\n",
		        name, ROM_HEADER.CRC1, ROM_HEADER.CRC2, ROM_HEADER.Country_code, ROM_HEADER.Version);
		fprintf(out, "Game overrides: timing %u, save type %s. Active save type: %s\n",
		        rom_profile.countPerOp, rift64_save_type_name(rom_profile.saveType),
		        rift64_save_type_name(ROM_SETTINGS.saveType));
	}
	else fputs("No game loaded.\n", out);

	// writeConfig also contains the share password and paths. Select only
	// the gameplay options needed to reproduce the problem here.
	fprintf(out, "\nCPU: %lu, timing: %lu, limit: %d, real-time clock: %d\n",
	        dynacore, count_per_op, Timers.limitVIs, realTimeClock);
	fprintf(out, "Video: screen %d, CPU drawing %d, smoothing %d, screen texture %d, show rate %d\n",
	        screenMode, renderCpuFramebuffer, glN64_use2xSaiTextures, glN64_useFrameBufferTextures, showFPSonScreen);
	fprintf(out, "Audio: enabled %d, match game pitch %d\n", audioEnabled, scalePitch);
#ifndef RIFT64_PROFILE
	if (hasLoadedROM) rift64_audio_report(out);
#endif
	fprintf(out, "Saves: device %d, states %d, load %d, save %d, default type %s\n",
	        nativeSaveDevice, saveStateDevice, autoLoadSave, autoSave, rift64_save_type_name(defaultSaveType));
	fprintf(out, "Controllers: auto assign %d, startup slot %d (4 = default)\n", padAutoAssign, loadButtonSlot);
	for (int i = 0; i < 4; ++i)
	{
		const virtualControllers_t& pad = virtualControllers[i];
		if (!pad.control || !pad.config) continue;
		const controller_config_t& c = *pad.config;
		fprintf(out, "P%d: %c%d, pak %d, stick %s, axes %d, menu %s\n",
		        i + 1, pad.control->identifier, pad.number + 1, pakMode[i], c.analog->name, c.inverted, c.exit->name);
		fprintf(out, "  D (up/left/down/right): %s/%s/%s/%s, C: %s/%s/%s/%s\n",
		        c.DU->name, c.DL->name, c.DD->name, c.DR->name, c.CU->name, c.CL->name, c.CD->name, c.CR->name);
		fprintf(out, "  A/B/Start: %s/%s/%s, L/R/Z: %s/%s/%s\n",
		        c.A->name, c.B->name, c.START->name, c.L->name, c.R->name, c.Z->name);
	}
	printLog(out, "Current session", current);
	printLog(out, "Previous session", previous);
#ifdef RIFT64_PROFILE
	if (hasLoadedROM)
	{
		fputc('\n', out);
		rift64_profile_print(out);
	}
#endif
}

void drawProgress(int stage, const char* host)
{
	char text[80];
	if (host) snprintf(text, sizeof(text), "Sending to %s...", host);
	else strcpy(text, "Connecting to the internet...");
	menu::LoadingBar::getInstance().showBar(0.2f + stage * 0.22f, text);
}
} // namespace

void startSession()
{
	bootTime = gettime();
	char path[64], backup[FILE_BROWSER_MAX_PATH_LEN + 5];
	snprintf(path, sizeof(path), "%s/session.bin", rift64_profile_root());
	if (FILE* file = fopen(fileBrowser_libfat_saveSource(path, backup), "rb"))
	{
		if (fread(&previous, sizeof(previous), 1, file) != 1 ||
		    previous.magic != format || previous.count > maxEntries)
			previous = {};
		fclose(file);
	}
	log(Boot, launchedByRiftWii);
}

void log(Event event, int value)
{
	if (!bootTime) return;
	if (current.count == maxEntries)
	{
		memmove(current.entries, current.entries + 1, (maxEntries - 1) * sizeof(Entry));
		--current.count;
	}
	current.entries[current.count++] = {
		unsigned(ticks_to_millisecs(gettime() - bootTime) / 1000),
		hasLoadedROM ? ROM_HEADER.CRC1 : 0, hasLoadedROM ? ROM_HEADER.CRC2 : 0,
		event, value
	};
	// No card activity inside the emulation loop or for every menu edit.
	if (event != SettingsChanged && event != Remapped)
		writeFile("session.bin", &current, sizeof(current));
}
} // namespace report

void showProblemReport()
{
	menu::MessageBox& box = menu::MessageBox::getInstance();
	if (!box.askMessage(
	    "Send a Rift64 Problem Report?\n\n"
	    "Includes recent session logs, game IDs, settings,\n"
	    "controller layouts, console details and any speed sample.\n"
	    "Game files, saves and network settings stay private.\n\n"
	    "A copy is saved on your device. The report goes to\n"
	    "dpaste.com, then mclo.gs or paste.c-net.org if needed.\n"
	    "Anyone with the link can read it.", "Send")) return;

	menu::LoadingBar::getInstance().showBar(0.1f, "Preparing the report...");
	char* text = new (std::nothrow) char[report::MaxReport + 1];
	FILE* out = text ? fmemopen(text, report::MaxReport + 1, "w") : nullptr;
	if (!out)
	{
		delete[] text;
		box.setMessage("Not enough memory to prepare a report.");
		return;
	}
	report::describe(out);
	const bool written = fflush(out) == 0 && !ferror(out);
	const long length = ftell(out);
	if (fclose(out) || !written || length <= 0 || length > long(report::MaxReport))
	{
		delete[] text;
		box.setMessage("Could not prepare the full report.");
		return;
	}
	const bool saved = report::writeFile("report.txt", text, length);
	report::Upload job = {{text, size_t(length)}, {}};
	report::upload(job, rift64_profile_root(), report::drawProgress);
	delete[] text;
	char message[384];
	if (!*job.result.link)
	{
		snprintf(message, sizeof(message), "Report not sent\n%s\n\n%s", job.result.error,
		         !saved ? "Could not save a local copy." : config::onUsb() ?
		         "Share the file on your USB drive instead:\nrift64/report.txt" :
		         "Share the file on your SD card instead:\nrift64/report.txt");
		box.setMessage(message);
		return;
	}
	riftwii::QrCode qr;
	riftwii::make_qr(job.result.link, qr);
	snprintf(message, sizeof(message), "Report sent. Share this link with whoever is helping you.\n%s%s%s",
	         job.result.link, job.result.partial ? "\nOnly part of the report was sent." : "",
	         saved ? "" : "\nCould not save a local copy.");
	box.setMessage(message, qr.size ? &qr : nullptr);
}
