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

// Coldwake: with ZHE_COMPARE=files-all the same random reading, seeking and writing is done with EA's files and with ours.

#include "PreRTS.h"
#include "files/files.h"

#include <filesystem>
#include <random>

namespace files
{
// Everything that the calls answer, as text. The same seed gives the same calls.
static std::string use(File *file, unsigned seed, bool writes, unsigned never)
{
	std::string log;
	if (!file) return "none";
	std::mt19937 rng(seed);
	const auto note = [&log](const char *what, long long n) { log += what; log += std::to_string(n); log += ' '; };
	for (int i = 0; i < 60; ++i)
	{
		char text[600];
		memset(text, '#', sizeof(text));
		Int whole = 7;
		Real real = 7.0f;
		AsciiString word;
		const unsigned call = rng() % (writes ? 14 : 9);
		if (never >> call & 1) continue;
		switch (call)
		{
			case 0: { const Int n = file->read(text, rng() % sizeof(text)); note("read", n); log.append(text, sizeof(text)); break; }
			case 1: note("char", file->readChar()); break;
			case 2: note("wide", file->readWideChar()); break;
			case 3: // EA's code writes one character too many when a line is too long
			{
				const Int room = 1 + rng() % 200;
				memset(text, 0, sizeof(text)); // and on disk leaves one as it was at the end of the file
				file->nextLine(text, room);
				text[room - 1] = 0;
				log += "line";
				log += text;
				break;
			}
			case 4: { const Int found = file->scanInt(whole); note("int", found); note("", whole); break; }
			case 5: { const Int found = file->scanReal(real); note("real", found); log.append((const char *)&real, sizeof(real)); break; }
			case 6: { const Int found = file->scanString(word); note("word", found); log += word.str(); break; }
			case 7: note("start", file->seek(rng() % (file->size() + 2), File::START)); break;
			case 8: { const Int by = (Int)(rng() % 300) - 150; note("by", rng() % 2 ? file->seek(by, File::CURRENT) : file->seek(-(Int)(rng() % 50), File::END)); break; }
			case 9: note("write", file->write("Some 12 words\r\n and 3.5\n", rng() % 25)); break;
			case 10: note("format", file->writeFormat("%d %s\n", (int)(rng() % 1000), "abc")); break;
			case 11: note("put", file->writeChar("x")); break;
			case 12: note("put", file->writeChar(L"y")); break;
			case 13: note("flush", file->flush()); break;
		}
		if (!writes) note("at", file->position());
		else file->seek(0, File::CURRENT); // needed between reading and writing
	}
	note("size", file->size());
	file->close();
	return log;
}

// Where two of these texts part, with what led there.
static std::string parting(const std::string &old, const std::string &ours)
{
	size_t i = 0;
	while (i < old.size() && i < ours.size() && old[i] == ours[i]) ++i;
	const auto part = [i](const std::string &s)
	{
		std::string shown;
		for (size_t k = i < 40 ? 0 : i - 40; k < s.size() && k < i + 60; ++k) shown += s[k] >= 32 && s[k] < 127 ? s[k] : '~';
		return shown;
	};
	return "old '" + part(old) + "', new '" + part(ours) + "'";
}

static std::string bytes(const std::string &path)
{
	std::string all;
	if (FILE *f = fopen(path.c_str(), "rb")) { for (int c; (c = fgetc(f)) != EOF;) all += (char)c; fclose(f); }
	return all;
}

void checkUse(const Archives &archives)
{
	unsigned done = 0;
	FilenameList names;
	archives.list("", "*", names, TRUE);
	for (const AsciiString &name : names)
	{
		if (++done % 23 != 0) continue;
		for (const Int access : {(Int)File::NONE, (Int)(File::READ | File::BINARY | File::INDEPENDENT_STREAM)})
		{
			// EA's files in memory cannot read single characters (only recordings are read that way, from disk), its streams no lines and words either.
			const unsigned never = access & File::INDEPENDENT_STREAM ? 0x7e : 0x06;
			const std::string a = use(const_cast<Archives &>(archives).openFile(name.str(), access & File::INDEPENDENT_STREAM, 0), done, false, never);
			const std::string b = use(TheOldArchiveFileSystem->openFile(name.str(), access & File::INDEPENDENT_STREAM, 0), done, false, never);
			if (a != b) differs("using %s, access %x: %s", name.str(), access, parting(b, a).c_str());
		}
	}

	const std::string folder = std::filesystem::temp_directory_path().string() + "/coldwake-files-" + std::to_string((unsigned long long)std::random_device{}());
	std::filesystem::create_directory(folder);
	const std::string ours = folder + "/ours.txt", old = folder + "/old.txt";
	const Int ways[] = {File::READ, File::READ | File::BINARY, File::WRITE, File::WRITE | File::BINARY, File::WRITE | File::CREATE | File::TRUNCATE | File::TEXT, File::WRITE | File::APPEND,
		File::READ | File::WRITE, File::READ | File::WRITE | File::BINARY, File::READ | File::WRITE | File::CREATE, File::READ | File::WRITE | File::APPEND, File::WRITE | File::LINEBUF, File::READ | File::STREAMING, File::WRITE | File::ONLYNEW};
	for (unsigned round = 0; round < 400; ++round)
		for (const Int way : ways)
		{
			if (round % 20 == 0) { std::filesystem::remove(ours); std::filesystem::remove(old); } // so that some do not exist yet
			const size_t buffer = round % 3 == 0 ? 0 : File::BUFFERSIZE;
			const std::string a = use(TheLocalFileSystem->openFile(ours.c_str(), way, buffer), round, (way & File::WRITE) != 0, 0), b = use(TheOldLocalFileSystem->openFile(old.c_str(), way, buffer), round, (way & File::WRITE) != 0, 0);
			if (a != b || bytes(ours) != bytes(old)) differs("using a file on disk, access %x, round %u: %s", way, round, parting(b, a).c_str());
			++done;
		}
	std::filesystem::remove_all(folder);
	printf("FILES compared, all the same: %u files with random use\n", done);
}
}
