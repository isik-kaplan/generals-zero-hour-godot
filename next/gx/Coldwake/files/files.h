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

// Coldwake: the files of the game, on disk and inside its archives (.big), and the reader of its INI files. It replaces the inside of EA's
// FileSystem, LocalFileSystem, ArchiveFileSystem, ArchiveFile, BIGFileSystem, RAMFile, LocalFile, StreamingArchiveFile and INI, and gives
// the same answers (derived from their code and from GeneralsX's additions to it).
//
// Which file wins when several have the same name is what mods are built on:
//   1. a file on disk, first from the working folder, then from the folder of the game;
//   2. the archives in the order that Archives::load makes, the first one wins;
//   but SkirmishScripts.scb, MultiplayerScripts.scb and Scripts.ini come from an archive first, because the game itself has them on disk only.
//
// ZHE_OLD=files uses EA's code instead. ZHE_COMPARE=files lets both answer everything and ends the program at the first difference.
// ZHE_COMPARE=files-all also reads every file of every archive with both at the start.
#pragma once

#include "Common/ArchiveFileSystem.h"
#include "Common/FileSystem.h"
#include "Common/LocalFileSystem.h"
#include "Common/file.h"

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

// EA's systems: the ones in use with ZHE_OLD=files, a second pair during a comparison, otherwise none.
extern LocalFileSystem *TheOldLocalFileSystem;
extern ArchiveFileSystem *TheOldArchiveFileSystem;

namespace files
{
enum Mode { OURS, OLD, COMPARE };
extern const Mode mode;
[[noreturn]] void differs(const char *what, ...);
enum Kind { OPENED, EXISTS, INFOS, LISTS, ORDER, LINES, TOKENS, NAMES, NUMBERS, VALUES, KINDS };
extern unsigned compared[KINDS]; // how many answers were compared: a comparison that never ran proves nothing
void report();

void preferLargerTextures(); // see Archives

// A file that is only read. Text is read from where the last read ended.
class Reader : public File
{
	MEMORY_POOL_GLUE_ABC(Reader)
public:
	virtual Int readChar() override;
	virtual Int readWideChar() override;
	virtual Int write(const void *, Int) override { return -1; }
	virtual Int writeFormat(const Char *, ...) override { return -1; }
	virtual Int writeFormat(const WideChar *, ...) override { return -1; }
	virtual Int writeChar(const Char *) override { return EOF; }
	virtual Int writeChar(const WideChar *) override { return WEOF; }
	virtual Bool flush() override { return FALSE; }
	virtual void nextLine(Char *buffer, Int size) override;
	virtual Bool scanInt(Int &value) override;
	virtual Bool scanReal(Real &value) override;
	virtual Bool scanString(AsciiString &value) override;
	virtual char *readEntireAndClose() override;
	virtual File *convertToRAMFile() override;
	virtual Int seek(Int to, seekMode from) override;
protected:
	Int m_size = 0, m_at = 0;
};

class MemoryFile : public Reader // the whole file in memory
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(MemoryFile, "MemoryFile")
public:
	MemoryFile() {}
	void take(const char *name, Int access, char *data, Int size); // data comes from new[]
	virtual void close() override;
	virtual Int read(void *buffer, Int bytes) override;
	virtual char *readEntireAndClose() override;
	virtual File *convertToRAMFile() override { return this; }
private:
	char *m_data = nullptr;
};

// An open file from which any thread can read at any place.
class Source
{
public:
	static std::shared_ptr<Source> open(const char *path);
	~Source();
	size_t read(void *buffer, size_t bytes, uint64_t from) const;
private:
	Source() {}
	intptr_t m_handle = -1;
};

class PartFile : public Reader // a part of an archive, read piece by piece
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(PartFile, "PartFile")
public:
	PartFile() {}
	void take(const char *name, std::shared_ptr<Source> source, uint32_t from, Int size);
	virtual void close() override;
	virtual Int read(void *buffer, Int bytes) override;
private:
	std::shared_ptr<Source> m_source;
	uint32_t m_from = 0;
	std::unique_ptr<char[]> m_piece; // the piece around the last small read
	Int m_pieceAt = 0, m_pieceSize = 0;
};

class DiskFile : public Reader // a file on disk, to read or to write
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(DiskFile, "DiskFile")
public:
	DiskFile() {}
	virtual Bool open(const Char *path, Int access, size_t bufferSize) override;
	virtual void close() override;
	virtual Int read(void *buffer, Int bytes) override;
	virtual Int write(const void *buffer, Int bytes) override;
	virtual Int writeFormat(const Char *format, ...) override;
	virtual Int writeFormat(const WideChar *format, ...) override;
	virtual Int writeChar(const Char *c) override;
	virtual Int writeChar(const WideChar *c) override;
	virtual Bool flush() override;
	virtual Int seek(Int to, seekMode from) override;
private:
	FILE *m_file = nullptr;
};

// The files on disk. The game writes Windows paths; on other systems a name is also found when only the case of its letters differs.
class Disk : public LocalFileSystem
{
public:
	virtual void init() override;
	virtual void reset() override {}
	virtual void update() override {}
	virtual File *openFile(const Char *name, Int access, size_t bufferSize) override;
	virtual Bool doesFileExist(const Char *name) const override;
	virtual void getFileListInDirectory(const AsciiString &current, const AsciiString &original, const AsciiString &search, FilenameList &names, Bool subfolders) const override;
	virtual Bool getFileInfo(const AsciiString &name, FileInfo *info) const override;
	virtual Bool createDirectory(AsciiString folder) override;
	virtual AsciiString normalizePath(const AsciiString &path) const override;
	virtual void setAssetRootPath(const AsciiString &path) override;

	std::string find(const char *name, bool toWrite) const; // the path on disk, empty: there is none

private:
	struct Folder { std::string path; int64_t changed = 0; bool certain = false; std::vector<std::string> names; };
	bool walk(std::string &path, std::string_view rest, bool toWrite) const;
	std::string nameIn(const std::string &folder, const std::string &name) const;

	std::string m_gameFolder; // with a separator at the end; not on Windows, where it is the working folder
	mutable std::mutex m_mutex;
	mutable std::vector<Folder> m_folders;
};

// All archives as one list of names.
class Archives : public ArchiveFileSystem
{
public:
	struct Place { uint32_t next, archive, from, size; bool hidden; }; // hidden: part of a mod that must not change the rules, or of another control bar

	virtual void init() override;
	virtual void reset() override {}
	virtual void update() override {}
	virtual void postProcessLoad() override {}
	virtual void loadMods() override;
	virtual File *openFile(const Char *name, Int access, FileInstance instance) override;
	virtual Bool doesFileExist(const Char *name, FileInstance instance) const override { return place(name, instance) != nullptr; }

	const Place *place(const char *name, Int instance) const; // the first is instance 0; nullptr: there are not so many
	Int count(const char *name) const;
	Bool info(const char *name, FileInfo *info, Int instance) const;
	void list(const AsciiString &folder, const AsciiString &search, FilenameList &names, Bool subfolders) const;
	void preferLargerTextures(std::string_view folder); // the folder with its separator
	bool isOfOwnBar(const char *name) const;
	const char *archiveName(const Place &p) const { return m_archives[p.archive].name.str(); }
	void compareWithOld(bool bytes) const;

	virtual ArchiveFile *openArchiveFile(const Char *) override { return nullptr; } // only EA's own code asks for these
	virtual void closeArchiveFile(const Char *) override {}
	virtual void closeAllArchiveFiles() override {}
	virtual void closeAllFiles() override {}
	virtual Bool loadArchiveFilesFromDirectory(AsciiString folder, AsciiString, Bool first) override { return loadFolder(folder, first, true); }

	Bool loadFolder(const AsciiString &folder, Bool first, Bool primary);

private:
	enum : uint32_t { NONE = ~0u };
	struct Archive { AsciiString name; std::shared_ptr<Source> source; std::unique_ptr<char[]> names; FileInfo info; };
	struct Name { std::string_view key; uint32_t first; }; // small letters, one \ between folders

	Bool load(const AsciiString &path, Bool first);
	const Name *find(const char *name) const;
	std::string contents(const Place &p) const;
	void loadOwnBar(const char *path);
	Bool loadGame(AsciiString &folder);
	void loadGenerals(const AsciiString &gameFolder);

	std::vector<Archive> m_archives;
	std::vector<Name> m_names; // sorted
	std::vector<Place> m_places;
	uint32_t m_ownBar = NONE; // the archive with our control bar
	std::map<uint32_t, std::string> m_ownTexts; // its texts after the changes were applied, by place
};

bool matches(const char *name, const char *search); // * and ?

void checkUse(const Archives &archives); // see files_check.cpp
}
