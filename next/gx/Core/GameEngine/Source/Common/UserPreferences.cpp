// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "Common/UserPreferences.h"
#include <filesystem>
#include <fstream>
#include <string>

Bool UserPreferences::load(AsciiString fname)
{
	std::string name = fname.str(), folder = TheGlobalData->getPath_UserData().str();
#ifndef _WIN32
	for (char &c : name) if (c == '\\') c = '/';
#endif
	const auto isSlash = [](char c) { return c == '/' || c == '\\'; };
	if ((folder.empty() || !isSlash(folder.back())) && (name.empty() || !isSlash(name[0]))) folder += '/';
	m_filename = (folder + name).c_str();

	std::ifstream file(m_filename.str());
	if (!file) return FALSE;
	for (std::string line; std::getline(file, line);)
	{
		const size_t is = line.find('=');
		if (is == std::string::npos) continue;
		AsciiString key = line.substr(0, is).c_str(), value = line.c_str() + is + 1;
		key.trim();
		value.trim();
		if (!key.isEmpty() && !value.isEmpty()) (*this)[key] = value;
	}
	return TRUE;
}

Bool UserPreferences::write() // beside it first: a crash or a full disk must not leave half a file, which would forget all settings
{
	if (m_filename.isEmpty()) return FALSE;
	const std::filesystem::path path(m_filename.str()), fresh(std::string(m_filename.str()) + ".tmp");
	std::error_code e;
	if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), e);
	std::ofstream file(fresh);
	if (!file) return FALSE;
	for (const auto &p : *this) file << p.first.str() << " = " << p.second.str() << '\n';
	file.close();
	const bool written = !file.fail();
	if (written) std::filesystem::rename(fresh, path, e);
	if (written && !e) return TRUE;
	std::filesystem::remove(fresh, e);
	return FALSE;
}

Bool UserPreferences::getBool(AsciiString key, Bool otherwise) const
{
	const AsciiString value = getAsciiString(key, "");
	if (value.isEmpty()) return otherwise;
	for (const char *word : {"1", "t", "true", "y", "yes", "ok"}) if (value.compareNoCase(word) == 0) return TRUE;
	return FALSE;
}

Int UserPreferences::getInt(AsciiString key, Int otherwise) const
{
	const AsciiString value = getAsciiString(key, "");
	return value.isEmpty() ? otherwise : atoi(value.str());
}
