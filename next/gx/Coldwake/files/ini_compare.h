/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// Coldwake: during a comparison (ZHE_COMPARE=files) every value of an INI file is read by our function and by EA's.
#pragma once

#include "Common/INI.h"
#include "files/files.h"

#include <type_traits>

namespace files
{
extern bool replaying; // EA's function gets the words that ours has got; they were compared then

void sameWord(const char *ours, const char *old);

template <typename T> bool sameValue(const T &a, const T &b)
{
	if constexpr (std::is_trivially_copyable_v<T>) return memcmp(&a, &b, sizeof(T)) == 0;
	else return a == b;
}

template <typename T> void sameNumber(const char *what, const char *word, const T &ours, const T &old)
{
	++compared[NUMBERS];
	if (!sameValue(ours, old)) differs("%s of '%s'", what, word);
}

// Returns true when everything is done: EA's function was asked, or both. Returns false when our function shall go on.
template <typename T> bool askOld(INIFieldParseProc ours, INIFieldParseProc old, INI *ini, void *instance, void *store, const void *data)
{
	if (mode == OLD) { old(ini, instance, store, data); return true; }
	static thread_local bool inside = false;
	if (inside || replaying) return false;

	const auto run = [&](INIFieldParseProc read, T &value)
	{
		try { read(ini, instance, &value, data); return true; }
		catch (...) { return false; }
	};
	char *&rest = INI::rest();
	char *const start = rest;
	const std::string line = start ? start : ""; // the words are cut in place
	T &target = *static_cast<T *>(store);
	T a = target, b = target;
	inside = true;
	const bool good = run(ours, a);
	inside = false;
	char *const end = rest;
	rest = start;
	if (start) memcpy(start, line.c_str(), line.size() + 1);
	replaying = true;
	const bool oldGood = run(old, b);
	replaying = false;
	++compared[VALUES];
	if (good != oldGood || end != rest || (good && !sameValue(a, b))) differs("value '%s' in line %u of %s", line.c_str(), ini->getLineNum(), ini->getFilename().str());
	target = b;
	if (!good) throw INI_INVALID_DATA;
	return true;
}
}

// At the start of each function that reads a value of type T
#define ZHE_ASK_OLD(name, T) \
	if (files::mode != files::OURS && files::askOld<T>(&INI::parse##name, &INI::oldParse##name, ini, instance, store, data)) return
