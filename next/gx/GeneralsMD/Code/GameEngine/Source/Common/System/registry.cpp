// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: the settings of the installer. Windows has them in its registry. Elsewhere they are variables, such as CNC_ZH_LANGUAGE,
// or stand in registry.ini of GeneralsX. Without either, the folders and archives that are there tell it.
#include "PreRTS.h"
#include "Common/Registry.h"
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace
{
bool exists(const std::string &path) { std::error_code e; return std::filesystem::exists(path, e); }
bool isFolder(const std::string &path) { std::error_code e; return std::filesystem::is_directory(path, e); }
std::string lower(std::string s) { for (char &c : s) c = (char)tolower((unsigned char)c); return s; }

#ifdef _WIN32
bool stored(const std::string &path, const std::string &key, AsciiString &value)
{
	for (HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE})
		for (DWORD view : {(DWORD)0, (DWORD)RRF_SUBKEY_WOW6432KEY}) // the installer was a 32 bit program
		{
			char text[256];
			DWORD size = sizeof text;
			if (RegGetValueA(root, path.c_str(), key.c_str(), RRF_RT_REG_SZ | view, nullptr, text, &size) == ERROR_SUCCESS) { value = text; return true; }
		}
	return false;
}
#else
std::string trimmed(const std::string &s)
{
	const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
	return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

std::string registryFile()
{
	const auto folder = [](const char *variable) { const char *v = getenv(variable); return std::string(v ? v : ""); };
	const std::string home = folder("HOME");
#ifdef __APPLE__
	if (!home.empty()) return home + "/Library/Application Support/GeneralsX/registry.ini";
#else
	if (!folder("XDG_CONFIG_HOME").empty()) return folder("XDG_CONFIG_HOME") + "/GeneralsX/registry.ini";
	if (!home.empty()) return home + "/.config/GeneralsX/registry.ini";
#endif
	return "GeneralsX/registry.ini";
}

bool stored(const std::string &path, const std::string &key, AsciiString &value)
{
	const std::string name = key.empty() ? "@" : lower(key);
	for (const char *root : {"hkey_current_user\\", "hkey_local_machine\\"})
	{
		std::ifstream file(registryFile());
		bool here = false, found = false;
		for (std::string line; std::getline(file, line);)
		{
			line = trimmed(line);
			if (line.empty() || line[0] == ';' || line[0] == '#') continue;
			if (line[0] == '[' && line.back() == ']')
			{
				std::string section = lower(line.substr(1, line.size() - 2));
				const size_t view = section.find("wow6432node\\");
				if (view != std::string::npos) section.erase(view, 12);
				here = section == root + lower(path);
				continue;
			}
			const size_t is = line.find('=');
			if (here && is != std::string::npos && lower(trimmed(line.substr(0, is))) == name) { value = trimmed(line.substr(is + 1)).c_str(); found = true; } // the last one counts
		}
		if (found) return true;
	}
	return false;
}
#endif

bool languageOfArchives(AsciiString &value)
{
	static const struct { const char *archive, *language; } known[] = {
		{"BrazilianZH.big", "brazilian"}, {"EnglishZH.big", "english"}, {"GermanZH.big", "german"}, {"German2ZH.big", "German2"}, {"FrenchZH.big", "french"},
		{"SpanishZH.big", "spanish"}, {"ChineseZH.big", "chinese"}, {"KoreanZH.big", "korean"}, {"PolishZH.big", "polish"}, {"German2.big", "German2"}};
	for (const auto &k : known)
		for (const char *variable : {"CNC_GENERALS_ZH_PATH", "CNC_GENERALS_PATH", "CNC_ZH_INSTALLPATH", ""})
		{
			const char *v = *variable ? getenv(variable) : nullptr;
			std::string folder = v ? v : "";
			if (!folder.empty() && folder.back() != '/' && folder.back() != '\\') folder += '/';
			if (exists(folder + k.archive) || exists(folder + lower(k.archive))) { value = k.language; return true; }
		}
	return false;
}

bool find(const char *game, const char *variable, const AsciiString &path, const AsciiString &key, AsciiString &value)
{
#ifndef _WIN32
	std::string name = variable;
	for (const char *c = key.str(); *c; ++c) name += (char)toupper((unsigned char)*c);
	if (const char *v = getenv(name.c_str())) if (*v) { value = v; return true; }
#endif
	if (stored(std::string("SOFTWARE\\Electronic Arts\\EA Games\\") + game + path.str(), key.str(), value)) return true;
	return key == "Language" && languageOfArchives(value);
}
}

Bool GetStringFromRegistry(AsciiString path, AsciiString key, AsciiString &value)
{
	return find("Command and Conquer Generals Zero Hour", "CNC_ZH_", path, key, value);
}

Bool GetStringFromGeneralsRegistry(AsciiString path, AsciiString key, AsciiString &value)
{
	if (find("Generals", "CNC_GENERALS_", path, key, value)) return TRUE;
	if (key == "InstallPath")
		for (const char *folder : {"ZH_Generals/", "../Generals/"}) // of Steam, and side by side
			if (isFolder(folder)) { value = folder; return TRUE; }
	return FALSE;
}

AsciiString GetRegistryLanguage()
{
	static const AsciiString language = [] { AsciiString l = "english"; GetStringFromRegistry("", "Language", l); return l; }();
	return language;
}
