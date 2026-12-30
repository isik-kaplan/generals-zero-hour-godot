// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class CommandLine
{
public:
	static void parseCommandLineForStartup();    ///< before anything is loaded: folders, mods, what to run. Only the first call does something
	static void parseCommandLineForEngineInit(); ///< after GameData.ini, whose settings these replace
};
