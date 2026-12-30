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

// Coldwake: files on disk, see files.h. Derived from GeneralsX's StdLocalFileSystem.

#include "PreRTS.h"
#include "files/files.h"

#include "Common/GlobalData.h"

#include <chrono>
#include <filesystem>

#ifndef _WIN32
#include <strings.h>
#include <sys/stat.h>
#endif

namespace fs = std::filesystem;

namespace files
{
static std::string slashes(const char *path) // as this system writes them
{
	std::string s(path);
#ifndef _WIN32
	std::replace(s.begin(), s.end(), '\\', '/');
#endif
	return s;
}

static bool sameName(const std::string &a, const std::string &b)
{
#ifdef _WIN32
	return _stricmp(a.c_str(), b.c_str()) == 0;
#else
	return strcasecmp(a.c_str(), b.c_str()) == 0;
#endif
}

void Disk::init()
{
#ifndef _WIN32
	const char *folder = getenv("CNC_GENERALS_ZH_PATH");
	if (!folder || !*folder) folder = getenv("CNC_GENERALS_PATH");
	if (folder && *folder && m_gameFolder.empty()) setAssetRootPath(folder);
#endif
	if (mode == COMPARE) TheOldLocalFileSystem->init();
}

void Disk::setAssetRootPath(const AsciiString &path)
{
	m_gameFolder = slashes(path.str());
	if (!m_gameFolder.empty() && m_gameFolder.back() != '/') m_gameFolder += '/';
	if (mode == COMPARE) TheOldLocalFileSystem->setAssetRootPath(path);
}

#ifdef _WIN32
// A map of another player could name a file on their computer, and Windows would send this user's login there.
static bool isElsewhere(const char *path)
{
	static const bool runsFromShare = fs::current_path().native().compare(0, 2, L"\\\\") == 0;
	return isPathSeparator(path[0]) && isPathSeparator(path[1]) && !runsFromShare && !(TheGlobalData && TheGlobalData->getPath_UserData().startsWith("\\\\"));
}

std::string Disk::find(const char *name, bool) const { return isElsewhere(name) ? std::string() : name; }
#else
static bool exists(const std::string &path)
{
	struct stat s;
	return stat(path.c_str(), &s) == 0;
}

// The name in the folder that is equal except for the case of its letters. A folder is read once and again when something in it has changed.
std::string Disk::nameIn(const std::string &path, const std::string &name) const
{
	struct stat s;
	const char *folder = path.empty() ? "." : path.c_str();
	if (stat(folder, &s) != 0) return std::string();
#ifdef __APPLE__
	const timespec &t = s.st_mtimespec;
#else
	const timespec &t = s.st_mtim;
#endif
	const int64_t changed = (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;

	std::lock_guard<std::mutex> lock(m_mutex);
	Folder *known = nullptr;
	for (Folder &f : m_folders) if (f.path == path) { known = &f; break; }
	if (!known) { m_folders.emplace_back(); known = &m_folders.back(); known->path = path; }
	if (!known->certain || known->changed != changed)
	{
		// Some file systems store times in steps of 2 seconds: another change right after this one would not show.
		const int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
		known->certain = now - changed > 5000000000;
		known->changed = changed;
		known->names.clear();
		std::error_code error;
		for (fs::directory_iterator i(folder, error), end; !error && i != end; i.increment(error)) known->names.push_back(i->path().filename().string());
	}
	for (const std::string &n : known->names) if (sameName(n, name)) return n;
	return std::string();
}

// Adds the parts of rest to the path, each as it is written on disk.
bool Disk::walk(std::string &path, std::string_view rest, bool toWrite) const
{
	while (!rest.empty())
	{
		const size_t end = std::min(rest.find('/'), rest.size());
		std::string part(rest.substr(0, end));
		rest.remove_prefix(std::min(end + 1, rest.size()));
		if (part.empty()) continue;
		if (!exists(path + part))
		{
			const std::string found = nameIn(path, part);
			if (!found.empty()) part = found;
			else if (!toWrite) return false;
		}
		path += part;
		path += '/';
	}
	if (path.size() > 1) path.pop_back();
	return true;
}

std::string Disk::find(const char *name, bool toWrite) const
{
	const std::string path = slashes(name);
	if (path.empty()) return path;
	// A new file needs only its folder.
	const auto good = [toWrite](const std::string &p) { return exists(p) || (toWrite && exists(fs::path(p).parent_path().string())); };
	if (good(path)) return path;
	const bool relative = path[0] != '/';
	if (relative && !m_gameFolder.empty())
	{
		std::string inGame = m_gameFolder + path;
		if (good(inGame)) return inGame;
		inGame = m_gameFolder;
		if (walk(inGame, path, false)) return inGame;
	}
	std::string here = relative ? "" : "/";
	return walk(here, path, toWrite) ? here : std::string();
}
#endif

File *Disk::openFile(const Char *name, Int access, size_t bufferSize)
{
	const std::string path = find(name, (access & File::WRITE) != 0);
	if (path.empty()) return nullptr;
	if (access & File::WRITE)
	{
		const fs::path folder = fs::path(path).parent_path();
		std::error_code error;
		if (!fs::exists(folder, error) && (!fs::create_directories(folder, error) || error)) return nullptr;
	}
	DiskFile *file = newInstance(DiskFile);
	if (!file->open(path.c_str(), access, bufferSize))
	{
		deleteInstance(file);
		return nullptr;
	}
	file->deleteOnClose();
	return file;
}

Bool Disk::doesFileExist(const Char *name) const
{
	const std::string path = find(name, false);
	std::error_code error;
#ifdef _WIN32
	const Bool found = !path.empty() && fs::exists(path, error);
#else
	const Bool found = !path.empty();
#endif
	if (mode == COMPARE)
	{
		++compared[EXISTS];
		if (found != TheOldLocalFileSystem->doesFileExist(name)) differs("%s on disk: new %d", name, found);
	}
	return found;
}

void Disk::getFileListInDirectory(const AsciiString &current, const AsciiString &original, const AsciiString &search, FilenameList &names, Bool subfolders) const
{
	std::string folder = original.str();
	if (!folder.empty() && !current.isEmpty() && !isPathSeparator(folder.back())) folder += '/';
	folder += current.str();
	folder = folder.empty() ? "." : slashes(folder.c_str());
#ifdef _WIN32
	if (isElsewhere(folder.c_str())) return;
#endif

	const std::string ending = fs::path(search.str()).extension().string(); // of the search only the ending counts
	std::vector<std::string> inside;
	std::error_code error;
	for (fs::directory_iterator i(folder, error), end; !error && i != end; i.increment(error))
	{
		std::error_code unknown;
		if (i->is_directory(unknown)) inside.push_back(i->path().filename().string());
		else if (sameName(i->path().extension().string(), ending)) names.insert(i->path().string().c_str());
	}
	if (!subfolders) return;
	for (const std::string &name : inside)
	{
		std::string below = current.str();
		if (!below.empty() && !isPathSeparator(below.back())) below += '/';
		below += name + '/';
		getFileListInDirectory(below.c_str(), original, search, names, TRUE);
	}
}

Bool Disk::getFileInfo(const AsciiString &name, FileInfo *info) const
{
	const std::string path = find(name.str(), false);
	if (path.empty()) return FALSE;
	std::error_code error;
	const uint64_t size = fs::file_size(path, error);
	if (error) return FALSE;
	const int64_t time = fs::last_write_time(path, error).time_since_epoch().count();
	if (error) return FALSE;
	info->sizeHigh = (Int)(size >> 32);
	info->sizeLow = (Int)(size & UINT32_MAX);
	info->timestampHigh = (Int)(time >> 32);
	info->timestampLow = (Int)(time & UINT32_MAX);
	return TRUE;
}

Bool Disk::createDirectory(AsciiString folder)
{
	const std::string path = slashes(folder.str());
	std::error_code error;
	return !path.empty() && path.size() < _MAX_DIR && fs::create_directory(path, error) && !error;
}

AsciiString Disk::normalizePath(const AsciiString &path) const
{
	return fs::path(slashes(path.str())).lexically_normal().string().c_str();
}
}
