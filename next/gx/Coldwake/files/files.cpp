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

// Coldwake: which file is opened, on disk or from an archive, see files.h.

#include "PreRTS.h"
#include "files/files.h"

LocalFileSystem *TheLocalFileSystem = nullptr;
ArchiveFileSystem *TheArchiveFileSystem = nullptr;

namespace files
{
static Disk &disk() { return *static_cast<Disk *>(TheLocalFileSystem); }
static Archives &archives() { return *static_cast<Archives *>(TheArchiveFileSystem); }

void preferLargerTextures() { archives().preferLargerTextures("art\\textures\\"); }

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
	if (!File::isValidIndependentStreamAccess(access)) return nullptr;

	const Int number = access & File::WRITE && instance == 0 ? -1 : whichArchive(name, instance);
	File *file = number < 0 ? disk().openFile(name, access, bufferSize) : nullptr;
	if (!file && mayTryArchives(number, instance)) file = archives().openFile(name, access & File::INDEPENDENT_STREAM, (FileInstance)std::max(number, 0));
	return file;
}

Bool FileSystem::doesFileExist(const Char *name, FileInstance instance) const
{
	using namespace files;
	const Int inArchives = archives().count(name);
	const Bool found = instance < inArchives || (instance == inArchives && disk().doesFileExist(name));
	return found;
}

void FileSystem::getFileListInDirectory(const AsciiString &folder, const AsciiString &search, FilenameList &names, Bool subfolders) const
{
	using namespace files;
	disk().getFileListInDirectory(AsciiString::TheEmptyString, folder, search, names, subfolders);
	archives().list(folder, search, names, subfolders);
}

Bool FileSystem::getFileInfo(const AsciiString &name, FileInfo *info, FileInstance instance) const
{
	using namespace files;
	if (!info) return FALSE;

	const Int number = whichArchive(name.str(), instance);
	*info = FileInfo();
	const Bool found = (number < 0 && disk().getFileInfo(name, info)) || (mayTryArchives(number, instance) && archives().info(name.str(), info, std::max(number, 0)));
	return found;
}
