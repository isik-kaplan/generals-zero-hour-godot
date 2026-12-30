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

// Coldwake: which file is opened, on disk or from an archive, and the comparison with EA's code, see files.h.

#include "PreRTS.h"
#include "files/ini_compare.h"

#include "Common/ArchiveFile.h"

#include <cstdarg>
#include <set>

LocalFileSystem *TheOldLocalFileSystem = nullptr;
ArchiveFileSystem *TheOldArchiveFileSystem = nullptr;

namespace files
{
static bool isNamed(const char *variable)
{
	const char *value = getenv(variable);
	return value && strstr(value, "files");
}

const Mode mode = isNamed("ZHE_COMPARE") ? COMPARE : isNamed("ZHE_OLD") ? OLD : OURS;
unsigned compared[KINDS];
bool replaying = false;

void differs(const char *what, ...)
{
	va_list args;
	va_start(args, what);
	printf("FILES DIFFERENT: ");
	vprintf(what, args);
	printf("\n");
	va_end(args);
	fflush(stdout);
	_Exit(9);
}

void report()
{
	printf("FILES compared, all the same: %u files opened, %u asked for, %u sizes and times, %u lists, %u names with their order in the archives; "
		"%u INI lines, %u words, %u block and field names, %u numbers, %u values\n", compared[OPENED], compared[EXISTS], compared[INFOS], compared[LISTS], compared[ORDER],
		compared[LINES], compared[TOKENS], compared[NAMES], compared[NUMBERS], compared[VALUES]);
	fflush(stdout);
}

void sameWord(const char *ours, const char *old)
{
	++compared[TOKENS];
	if ((ours == nullptr) != (old == nullptr) || (ours && strcmp(ours, old) != 0)) differs("word: old '%s', new '%s'", old ? old : "none", ours ? ours : "none");
}

static Disk &disk() { return *static_cast<Disk *>(TheLocalFileSystem); }
static Archives &archives() { return *static_cast<Archives *>(TheArchiveFileSystem); }

void preferLargerTextures() { if (mode != OLD) archives().preferLargerTextures("art\\textures\\"); }

static std::vector<char> contents(File *file)
{
	std::vector<char> data(file->size());
	file->seek(0, File::START);
	data.resize(std::max(file->read(data.data(), (Int)data.size()), 0));
	file->seek(0, File::START);
	return data;
}

// All names in all archives, and for each name the archives that have it, in their order, with place and size.
void Archives::compareWithOld(bool bytes) const
{
	const auto all = [](const auto &system)
	{
		FilenameList names;
		if constexpr (std::is_same_v<std::decay_t<decltype(system)>, Archives>) system.list("", "*", names, TRUE);
		else system.getFileListInDirectory("", "", "*", names, TRUE);
		return names;
	};
	const FilenameList names = all(*this), oldNames = all(*TheOldArchiveFileSystem);
	if (names.size() != oldNames.size() || !std::equal(names.begin(), names.end(), oldNames.begin())) differs("the list of all archived files: old %zu, new %zu", oldNames.size(), names.size());
	std::set<std::string> folders;
	for (const AsciiString &name : names)
	{
		++compared[ORDER];
		const char *path = name.str(), *file = getFileName(path);
		const ArchivedDirectoryInfo *folder = TheOldArchiveFileSystem->friend_getArchivedDirectoryInfo(path);
		Int n = 0;
		if (folder)
		{
			const auto range = folder->m_files.equal_range(file);
			for (auto i = range.first; i != range.second; ++i, ++n)
			{
				const ArchivedFileInfo *old = i->second->friend_getArchivedFileInfo(name);
				const Place *now = place(path, n);
				if (!now || i->second->getName() != archiveName(*now) || old->m_offset != now->from || old->m_size != now->size)
					differs("%s number %d: old %s at %u, %u bytes; new %s", path, n, i->second->getName().str(), old->m_offset, old->m_size, now ? archiveName(*now) : "none");
			}
		}
		if (n != count(path)) differs("%s: old in %d archives, new in %d", path, n, count(path));
		if (!bytes) continue;
		// Every copy, and more than there are; each function compares by itself. The name is also asked in capital letters and with the other separator.
		std::string odd = path;
		for (char &c : odd) c = c == '\\' ? '/' : c == '/' ? '\\' : (char)toupper((unsigned char)c);
		for (Int i = 0; i < n + 3; ++i)
		{
			if (File *f = TheFileSystem->openFile(path, File::READ | File::BINARY, File::BUFFERSIZE, (FileInstance)i)) f->close();
			FileInfo info;
			TheFileSystem->getFileInfo(name, &info, (FileInstance)i);
			TheFileSystem->doesFileExist(path, (FileInstance)i);
			TheFileSystem->doesFileExist(odd.c_str(), (FileInstance)i);
		}
		folders.insert(std::string(path, file));
	}
	for (const std::string &folder : folders)
		for (const char *search : {"*", "*.*", "*.ini", "*.tga", "a*"})
			for (const Bool below : {FALSE, TRUE})
			{
				FilenameList found;
				TheFileSystem->getFileListInDirectory(folder.c_str(), search, found, below);
			}
	report();
}

// These three are on disk in the original game, all else is in archives. So a mod that has them in an archive could not replace them;
// here it can, unless the player wants loose files to win always.
static bool archiveFirst(const char *path)
{
	if (archives().isOfOwnBar(path)) return true; // not even a file on disk replaces a part of our control bar
	const char *name = getFileName(path);
	if (stricmp(name, "SkirmishScripts.scb") != 0 && stricmp(name, "MultiplayerScripts.scb") != 0 && stricmp(name, "Scripts.ini") != 0) return false;
	const char *looseWins = getenv("GENERALSX_LOOSE_WINS");
	return !(TheGlobalData && TheGlobalData->m_looseFilesWin) && !(looseWins && *looseWins && strcmp(looseWins, "0") != 0);
}

// Counts through all files of one name in the order in which they win and says where number instance is: in the archives (its number there) or on disk (-1).
static Int whichArchive(const char *path, Int instance)
{
	if (archiveFirst(path))
	{
		const Int n = archives().count(path);
		return instance < n ? instance : instance == n ? -1 : instance - 1;
	}
	if (instance == 0) return -1;
	return disk().doesFileExist(path) ? instance - 1 : instance;
}

// A file on disk that cannot be opened is replaced by the first one in the archives, if it stands before them.
static bool mayTryArchives(Int number, Int instance) { return number >= 0 || instance == 0; }
}

File *FileSystem::openFile(const Char *name, Int access, size_t bufferSize, FileInstance instance)
{
	using namespace files;
	if (mode == OLD) return oldOpenFile(name, access, bufferSize, instance);
	if (!File::isValidIndependentStreamAccess(access)) return nullptr;

	const Int number = access & File::WRITE && instance == 0 ? -1 : whichArchive(name, instance);
	File *file = number < 0 ? disk().openFile(name, access, bufferSize) : nullptr;
	if (!file && mayTryArchives(number, instance)) file = archives().openFile(name, access & File::INDEPENDENT_STREAM, (FileInstance)std::max(number, 0));

	if (mode == COMPARE && !(access & File::WRITE))
	{
		++compared[OPENED];
		File *old = oldOpenFile(name, access, bufferSize, instance);
		if ((file == nullptr) != (old == nullptr)) differs("open %s number %u: old %d, new %d", name, instance, old != nullptr, file != nullptr);
		if (file)
		{
			if (strcmp(file->getName(), old->getName()) != 0 || file->size() != old->size() || contents(file) != contents(old))
				differs("%s number %u: old '%s' %d bytes, new '%s' %d bytes", name, instance, old->getName(), old->size(), file->getName(), file->size());
			old->close();
		}
		if (compared[OPENED] % (compared[OPENED] < 1000 ? 50 : 1000) == 0) report();
	}
	return file;
}

Bool FileSystem::doesFileExist(const Char *name, FileInstance instance) const
{
	using namespace files;
	if (mode == OLD) return oldDoesFileExist(name, instance);

	const Int inArchives = archives().count(name);
	const Bool found = instance < inArchives || (instance == inArchives && disk().doesFileExist(name));
	if (mode == COMPARE)
	{
		++compared[EXISTS];
		const_cast<FileSystem *>(this)->oldForget(); // EA's answer may be out of date
		if (found != oldDoesFileExist(name, instance)) differs("%s number %u exists: new %d", name, instance, found);
	}
	return found;
}

void FileSystem::getFileListInDirectory(const AsciiString &folder, const AsciiString &search, FilenameList &names, Bool subfolders) const
{
	using namespace files;
	if (mode == OLD) { oldGetFileListInDirectory(folder, search, names, subfolders); return; }

	FilenameList old;
	if (mode == COMPARE) old = names;
	disk().getFileListInDirectory(AsciiString::TheEmptyString, folder, search, names, subfolders);
	archives().list(folder, search, names, subfolders);
	if (mode == COMPARE)
	{
		++compared[LISTS];
		oldGetFileListInDirectory(folder, search, old, subfolders);
		if (names.size() != old.size() || !std::equal(names.begin(), names.end(), old.begin())) differs("list of %s in %s: old %zu, new %zu", search.str(), folder.str(), old.size(), names.size());
	}
}

Bool FileSystem::getFileInfo(const AsciiString &name, FileInfo *info, FileInstance instance) const
{
	using namespace files;
	if (mode == OLD) return oldGetFileInfo(name, info, instance);
	if (!info) return FALSE;

	const Int number = whichArchive(name.str(), instance);
	*info = FileInfo();
	const Bool found = (number < 0 && disk().getFileInfo(name, info)) || (mayTryArchives(number, instance) && archives().info(name.str(), info, std::max(number, 0)));
	if (mode == COMPARE)
	{
		++compared[INFOS];
		FileInfo old;
		const Bool oldFound = oldGetFileInfo(name, &old, instance);
		if (found != oldFound || (found && (info->size() != old.size() || info->timestamp() != old.timestamp()))) differs("size and time of %s: old %d %lld, new %d %lld", name.str(), oldFound, (long long)old.size(), found, (long long)info->size());
	}
	return found;
}
