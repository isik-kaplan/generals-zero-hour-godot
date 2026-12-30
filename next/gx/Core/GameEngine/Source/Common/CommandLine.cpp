// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: the options of the command line. -option and --option are the same, in any case of letters.
#include "PreRTS.h"
#include "Common/AiMatch.h"
#include "Common/CommandLine.h"
#include "Common/CRCDebug.h"
#include "Common/FileSystem.h"
#include "Common/version.h"
#include "Common/WorkingDirectory.h"
#include "GameClient/ClientInstance.h"
#include "GeneralsX/Diagnostics/PerfStats.h"
#include <cstdlib>
#include <filesystem>
#include <string>

Bool TheDebugIgnoreReplaySyncErrors = FALSE;
extern bool DX8Wrapper_IsWindowed;
#ifndef _WIN32
extern int __argc;
extern char **__argv;
#endif

namespace
{
GlobalData &data() { return *TheWritableGlobalData; }
void noIntro() { data().m_playIntro = data().m_playSizzle = FALSE; }
void headless() { data().m_headless = TRUE; noIntro(); DX8Wrapper_IsWindowed = false; }
void besideOthers() { data().m_shellMapOn = FALSE; rts::ClientInstance::setMultiInstance(TRUE); rts::ClientInstance::skipPrimaryInstance(); } ///< while another game runs

AsciiString asFolder(const char *path) { AsciiString s = path; FileSystem::ensureTrailingPathSeparatorInPath(s); return s; }

/// Maps\name.map stands for Maps\name\name.map
AsciiString longMapPath(std::string path)
{
	for (char &c : path) if (c == '/') c = '\\';
	const size_t name = path.rfind('\\');
	if (name == std::string::npos || !AsciiString(path.c_str()).endsWithNoCase(".map")) return path.c_str();
	const std::string bare = path.substr(name + 1, path.size() - name - 5);
	return (path.substr(0, name + 1) + bare + "\\" + bare + ".map").c_str();
}

void mod(const char *name)
{
	AsciiString path = name;
	if (!strchr(name, ':') && name[0] != '/' && name[0] != '\\') path.format("%s%s", TheGlobalData->getPath_UserData().str(), name);
	std::error_code e;
	const auto status = std::filesystem::status(path.str(), e);
	if (!std::filesystem::exists(status)) return;
	if (std::filesystem::is_directory(status)) { path = asFolder(path.str()); data().m_modDirs.push_back(path); }
	data().m_modPaths.push_back(path);
}

enum Value { NONE, NEEDED, POSSIBLE }; ///< possible: what follows is the value unless it is an option itself
struct Option { const char *name; Value value; void (*run)(const char *value); };

const Option startup[] =
{
	{"-looseWins", NONE, [](const char *) { data().m_looseFilesWin = TRUE; }}, // loose files before those of mods
	{"-win", NONE, [](const char *) { data().m_windowed = true; }},
	{"-fullscreen", NONE, [](const char *) { data().m_windowed = false; }},
	{"-headless", NONE, [](const char *) { headless(); }}, // no window, sound or input
	{"-perfStats", POSSIBLE, [](const char *file) { if (file) GeneralsX::Diagnostics::PerfStats::enable(file); else GeneralsX::Diagnostics::PerfStats::enable(); }},
	{"-replay", NEEDED, [](const char *file) { data().m_simulateReplays.push_back(file); noIntro(); besideOthers(); }}, // no menu; who started the engine plays it
	{"-aiMatch", NEEDED, [](const char *map) { TheAiMatchSettings.map = longMapPath(map); headless(); besideOthers(); }}, // see AiMatch.h
	{"-aiMatchSeed", NEEDED, [](const char *n) { TheAiMatchSettings.seed = atoi(n); }},
	{"-aiMatchFrames", NEEDED, [](const char *n) { TheAiMatchSettings.maxFrames = atoi(n); }},
	{"-aiMatchPlayers", NEEDED, [](const char *n) { TheAiMatchSettings.players = atoi(n); }},
	{"-aiMatchCrcInterval", NEEDED, [](const char *n) { TheAiMatchSettings.crcInterval = atoi(n); }},
	{"-setCwd", NEEDED, [](const char *folder) { rts::WorkingDirectory::setCustomWorkingDirectory(folder); }},
	{"-useCwd", NONE, [](const char *) { rts::WorkingDirectory::setStartupWorkingDirectory(); }},
	{"-assetPath", NEEDED, [](const char *folder) { data().m_assetPath = folder; }},
	{"-generalsAssetPath", NEEDED, [](const char *folder) { data().m_generalsAssetPath = folder; }},
	{"-dataDir", NEEDED, [](const char *folder) { if (*folder) data().m_dataDirs.push_back(asFolder(folder)); }}, // archives beside those of the game; the first one counts. Empty would be the game's folder again
	{"-mod", NEEDED, mod}, // an archive or a folder, before those of the game; the first one counts
};

const Option engine[] =
{
	{"-nologo", NONE, [](const char *) { noIntro(); }},
	{"-noshellmap", NONE, [](const char *) { data().m_shellMapOn = FALSE; }},
	{"-noShellAnim", NONE, [](const char *) { data().m_animateWindows = FALSE; }},
	{"-quickstart", NONE, [](const char *) { noIntro(); data().m_shellMapOn = data().m_animateWindows = FALSE; }},
	{"-xres", NEEDED, [](const char *n) { data().m_xResolution = atoi(n); }},
	{"-yres", NEEDED, [](const char *n) { data().m_yResolution = atoi(n); }},
	{"-fullVersion", POSSIBLE, [](const char *yes) { if (yes && TheVersion) TheVersion->setShowFullVersion(atoi(yes) != 0); }},
	{"-particleEdit", NONE, [](const char *) { data().m_particleEdit = data().m_winCursors = data().m_windowed = TRUE; }},
	{"-scriptDebug", NONE, [](const char *) { data().m_scriptDebug = data().m_winCursors = TRUE; }},
	{"-playStats", NEEDED, [](const char *seconds) { data().m_playStats = atoi(seconds); }},
	{"-noshaders", NONE, [](const char *) { data().m_chipSetType = 1; }}, // as on a Voodoo card
	{"-loadsave", NEEDED, [](const char *file) { data().m_loadSaveGame = file; data().m_shellMapOn = FALSE; noIntro(); }},
	{"-loadreplay", NEEDED, [](const char *file) { data().m_loadReplayGame = file; data().m_shellMapOn = FALSE; noIntro(); }},
	{"-ignoreReplaySyncErrors", NONE, [](const char *) { TheDebugIgnoreReplaySyncErrors = TRUE; }},
	{"-forcefullviewport", NONE, [](const char *) { data().m_viewportHeightScale = 1.0f; }}, // for Control Bar Pro
};

template<size_t n> void parse(const Option (&options)[n])
{
	for (int i = 1; i < __argc; ++i)
	{
		const char *name = __argv[i], *next = i + 1 < __argc ? __argv[i + 1] : nullptr;
		if (name[0] == '-' && name[1] == '-') ++name;
		for (const Option &o : options)
		{
			if (stricmp(name, o.name) != 0) continue;
			if (o.value == NONE || (o.value == POSSIBLE && (!next || !*next || *next == '-'))) o.run(nullptr);
			else if (next) { o.run(next); ++i; }
			break;
		}
	}
}
}

void CommandLine::parseCommandLineForStartup()
{
	if (TheGlobalData) return;
	TheWritableGlobalData = NEW GlobalData;
	GeneralsX::Diagnostics::PerfStats::initializeFromEnv();
	parse(startup);
#ifdef _WIN32 // The program can live outside the game's folder, but loose files such as Data\Scripts\SkirmishScripts.scb are looked for from there. Elsewhere the folder it was started in is right
	if (rts::WorkingDirectory::hasSetWorkingDirectory()) return;
	const char *game = getenv("CNC_GENERALS_ZH_PATH");
	if (!game || !rts::WorkingDirectory::setCustomWorkingDirectory(game)) rts::WorkingDirectory::setExecutableWorkingDirectory();
#endif
}

void CommandLine::parseCommandLineForEngineInit() { parse(engine); }
