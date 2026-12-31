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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

//----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//----------------------------------------------------------------------------
//
// Project:   Generals
//
// Module:    Game Engine Common
//
// File name: ArchiveFileSystem.cpp
//
// Created:   11/26/01 TR
//
//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
//         Includes
//----------------------------------------------------------------------------

#include "PreRTS.h"
#include "Common/HostApp.h"
#include "Common/PaintedLetters.h"
#include "Common/ArchiveFile.h"
#include "Common/ArchiveFileSystem.h"
#include "Common/AsciiString.h"
#include "Common/LocalFileSystem.h"
#include "Common/PerfTimer.h"
#include "Common/RAMFile.h"

#include <vector>


//----------------------------------------------------------------------------
//         Externals
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Defines
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Types
//----------------------------------------------------------------------------


//----------------------------------------------------------------------------
//         Private Data
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Public Data
//----------------------------------------------------------------------------

ArchiveFileSystem *TheArchiveFileSystem = nullptr;


//----------------------------------------------------------------------------
//         Private Prototypes
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Functions
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Public Functions
//----------------------------------------------------------------------------

//------------------------------------------------------
// ArchivedFileInfo
//------------------------------------------------------
ArchiveFileSystem::ArchiveFileSystem()
{
}

// Our control bar (HostApp::ownBar). Its windows and its scheme hold only the changes to the player's own files.
static ArchiveFile *s_ownBar = nullptr;
static std::map<std::string, std::string> s_ownTexts;

ArchiveFileSystem::~ArchiveFileSystem()
{
	s_ownBar = nullptr;
	ArchiveFileMap::iterator iter = m_archiveFileMap.begin();
	while (iter != m_archiveFileMap.end()) {
		ArchiveFile *file = iter->second;
		delete file;
		iter++;
	}
}

static std::string plainPath(const char *path)
{
	std::string p;
	while (*path == '/' || *path == '\\') ++path;
	for (const char *c = path; *c; ++c) p += *c == '/' ? '\\' : (char)tolower((unsigned char)*c);
	return p;
}

// Interface, texts and pictures. Nothing here changes how a match runs, so computers with different mods stay equal.
static Bool isLookFile(const char *path)
{
	const std::string p = plainPath(path);
	const auto starts = [&p](const char *s) { return p.compare(0, strlen(s), s) == 0; };
	const auto ends = [&p](const char *s) { const size_t n = strlen(s); return p.size() >= n && p.compare(p.size() - n, n, s) == 0; };
	return starts("window\\") || starts("art\\textures\\") || starts("art\\terrain\\") || starts("data\\ini\\mappedimages\\") ||
		p == "data\\ini\\controlbarscheme.ini" || p == "data\\ini\\ingameui.ini" || p == "data\\ini\\windowtransitions.ini" ||
		(starts("data\\") && (ends(".csf") || p.find("\\art\\textures\\") != std::string::npos));
}
extern Bool isOriginalArchive(const char *path);

static std::string wholeFile(File *file)
{
	std::string s;
	if (!file) return s;
	s.resize(file->size());
	if (file->read(&s[0], (Int)s.size()) != (Int)s.size()) s.clear();
	file->close();
	return s;
}

static std::vector<std::string> linesOf(const std::string &s)
{
	std::vector<std::string> lines(1);
	for (const char c : s) { if (c == '\n') lines.emplace_back(); else lines.back() += c; }
	return lines;
}

// "=<first line> <count>" takes lines of the original, "+" adds one, see bar/make.py. False: they were made for another original.
static Bool applyChanges(const std::string &original, const std::string &changes, std::string &text)
{
	unsigned size = 0, mark = 0, hash = 2166136261u;
	if (sscanf(changes.c_str(), "COLDWAKE CHANGES %u %u", &size, &mark) != 2 || size != original.size()) return FALSE;
	for (const char c : original) hash = (hash ^ (unsigned char)c) * 16777619u;
	if (hash != mark) return FALSE;

	const std::vector<std::string> from = linesOf(original), steps = linesOf(changes);
	text.clear();
	for (size_t i = 1; i + 1 < steps.size(); ++i)
	{
		unsigned first = 0, count = 0;
		if (steps[i][0] == '+') { text += steps[i].substr(1) + '\n'; continue; }
		if (sscanf(steps[i].c_str(), "=%u %u", &first, &count) != 2 || first > from.size() || count > from.size() - first) return FALSE;
		for (; count; --count) text += from[first++] + '\n';
	}
	if (!text.empty()) text.pop_back();
	return TRUE;
}

// Our bar writes the key in force on each button. A pack that has the letters painted in its pictures (PaintedLetters.h) would show a
// second one, so its button pictures and their list are left out; the next pack or the game has them too.
static void leaveOutPaintedLetters(const ArchiveFileMap &archives, ArchivedDirectoryInfo &root, const std::string &gamesLists)
{
	for (const auto &a : archives)
	{
		ArchiveFile *archive = a.second;
		if (archive == s_ownBar || isOriginalArchive(archive->getName().str())) continue;
		FilenameList names;
		archive->getFileListInDirectory("", "", "*", names, TRUE);
		std::vector<std::pair<std::string, std::function<std::string()>>> pictures;
		std::vector<std::string> out;
		std::string lists;
		for (const AsciiString &name : names)
		{
			const std::string p = plainPath(name.str()), file = p.substr(p.rfind('\\') + 1);
			if (p.compare(0, 22, "data\\ini\\mappedimages\\") == 0) lists += wholeFile(archive->openFile(name.str())) + "\n";
			else if (file.find("userinterface512_") == std::string::npos) continue;
			else pictures.emplace_back(file.substr(0, file.rfind('.')), [archive, name] { return wholeFile(archive->openFile(name.str())); });
			out.push_back(p);
		}
		if (pictures.empty()) continue;
		// A changed list of the buttons themselves would name pictures that are gone then.
		if (!TheHostApp.originalArchivesOnly && archive->friend_getArchivedFileInfo("Data\\INI\\CommandButton.ini")) continue;
		PaintedLetters::Icons icons;
		PaintedLetters::list(lists.empty() ? gamesLists : lists, icons);
		if (!PaintedLetters::painted(icons, pictures)) continue;
		for (const std::string &p : out)
		{
			ArchivedDirectoryInfo *dir = &root;
			size_t from = 0;
			for (size_t end; dir && (end = p.find('\\', from)) != std::string::npos; from = end + 1)
			{
				const auto next = dir->m_directories.find(AsciiString(p.substr(from, end - from).c_str()));
				dir = next == dir->m_directories.end() ? nullptr : &next->second;
			}
			if (!dir) continue;
			const auto same = dir->m_files.equal_range(AsciiString(p.substr(from).c_str()));
			for (auto i = same.first; i != same.second;) i = i->second == archive ? dir->m_files.erase(i) : std::next(i);
		}
		fprintf(stderr, "INFO: the button pictures in %s have letters painted on them and are not used\n", archive->getName().str());
	}
}

// All of it or nothing: a bar with only some of its windows could not be used.
void ArchiveFileSystem::loadOwnBar(const Char *path)
{
	ArchiveFile *bar = TheLocalFileSystem->doesFileExist(path) ? openArchiveFile(path) : nullptr;
	if (!bar) { fprintf(stderr, "WARNING: no control bar in %s, the game's own is shown\n", path); return; }

	FilenameList names;
	bar->getFileListInDirectory("", "", "*", names, TRUE);
	std::map<std::string, std::string> texts;
	for (const AsciiString &name : names)
	{
		if (!name.endsWithNoCase(".wnd") && !name.endsWithNoCase(".ini")) continue;
		const std::string changes = wholeFile(bar->openFile(name.str()));
		if (changes.compare(0, 17, "COLDWAKE CHANGES ") != 0) continue;
		std::string &text = texts[plainPath(name.str())];
		Bool made = FALSE;
		for (FileInstance i = 0; !made; ++i)
		{
			ArchiveFile *archive = getArchiveFile(name, i);
			if (!archive) break;
			made = applyChanges(wholeFile(archive->openFile(name.str())), changes, text);
		}
		if (made) continue;
		fprintf(stderr, "WARNING: our control bar does not fit this game's %s, the game's own bar is shown\n", name.str());
		delete bar;
		return;
	}
	s_ownBar = bar;
	s_ownTexts.swap(texts);
	loadIntoDirectoryTree(bar, TRUE);
	m_archiveFileMap[path] = bar;
	std::string lists;
	FilenameList mapped;
	getFileListInDirectory("", "Data\\INI\\MappedImages\\TextureSize_512\\", "*.ini", mapped, TRUE);
	for (const AsciiString &name : mapped)
		for (FileInstance i = 0; ArchiveFile *archive = getArchiveFile(name, i); ++i)
			if (isOriginalArchive(archive->getName().str())) { lists += wholeFile(archive->openFile(name.str())) + "\n"; break; }
	leaveOutPaintedLetters(m_archiveFileMap, m_rootDirectory, lists);
	fprintf(stderr, "INFO: our own control bar is used\n");
}

File *ArchiveFileSystem::openOwnBarFile(const Char *filename, Int access)
{
	if (!s_ownBar || !filename) return nullptr;
	const auto text = s_ownTexts.find(plainPath(filename));
	if (text == s_ownTexts.end()) return s_ownBar->openFile(filename, access);
	RAMFile *file = newInstance(RAMFile);
	file->deleteOnClose();
	if (file->openFromMemory(filename, text->second.data(), (Int)text->second.size())) return file;
	file->close();
	return nullptr;
}

void ArchiveFileSystem::loadIntoDirectoryTree(ArchiveFile* archiveFile, Bool overwrite)
{
	const Bool lookOnly = TheHostApp.originalArchivesOnly && !isOriginalArchive(archiveFile->getName().str());
	// Another control bar, whatever its file is called: its windows, scheme and picture lists would mix with ours. Its texts and pictures stay.
	const Bool otherBar = !TheHostApp.ownBar.empty() && archiveFile != s_ownBar && !isOriginalArchive(archiveFile->getName().str()) &&
		(archiveFile->friend_getArchivedFileInfo("Data\\INI\\ControlBarScheme.ini") || archiveFile->friend_getArchivedFileInfo("Window\\ControlBar.wnd"));
	if (otherBar) fprintf(stderr, "INFO: the control bar in %s is not used\n", archiveFile->getName().str());

	FilenameList filenameList;

	archiveFile->getFileListInDirectory("", "", "*", filenameList, TRUE);

	FilenameListIter it = filenameList.begin();

	while (it != filenameList.end())
	{
		if (lookOnly && !isLookFile(it->str())) { ++it; continue; }
		if (otherBar && (plainPath(it->str()).compare(0, 7, "window\\") == 0 || plainPath(it->str()).compare(0, 9, "data\\ini\\") == 0)) { ++it; continue; }
		ArchivedDirectoryInfo *dirInfo = &m_rootDirectory;

		AsciiString path;
		AsciiString token;
		AsciiString tokenizer = *it;
		tokenizer.toLower();
		tokenizer.nextToken(&token, "\\/");

		while (!tokenizer.isEmpty())
		{
			path.concat(token);
			path.concat('\\');

			ArchivedDirectoryInfoMap::iterator tempiter = dirInfo->m_directories.find(token);
			if (tempiter == dirInfo->m_directories.end())
			{
				dirInfo = &(dirInfo->m_directories[token]);
				dirInfo->m_path = path;
				dirInfo->m_directoryName = token;
			}
			else
			{
				dirInfo = &tempiter->second;
			}

			tokenizer.nextToken(&token, "\\/");
		}

		// GeneralsX @bugfix felipebraz 16/09/2026 Skip dummy/wildcard archive entries (e.g. Data\* in PatchZH.big)
		if (token.isEmpty() || token.find('*') != nullptr || token.find('?') != nullptr)
		{
			it++;
			continue;
		}

		if (overwrite)
		{
			// GeneralsX @bugfix fbraz3 14/10/2026 In modern C++11+, std::multimap preserves insertion order
			// and insert(hint, ...) appends equivalent keys to the end of the range. To place the new overwrite archive
			// at the beginning of the key list (as SAGE intends so that instance 0 returns it), save existing entries,
			// erase them, insert the new archive first, and re-insert the existing entries.
			auto range = dirInfo->m_files.equal_range(token);
			if (range.first != range.second)
			{
				std::vector<ArchiveFile*> existingArchives;
				for (auto itRange = range.first; itRange != range.second; ++itRange)
				{
					existingArchives.push_back(itRange->second);
				}
				dirInfo->m_files.erase(range.first, range.second);
				dirInfo->m_files.insert(std::make_pair(token, archiveFile));
				for (ArchiveFile* existing : existingArchives)
				{
					dirInfo->m_files.insert(std::make_pair(token, existing));
				}
			}
			else
			{
				dirInfo->m_files.insert(std::make_pair(token, archiveFile));
			}
		}
		else
		{
			// Append to the end of the key list.
			dirInfo->m_files.insert(dirInfo->m_files.end(), std::make_pair(token, archiveFile));
		}

#if defined(DEBUG_LOGGING) && ENABLE_FILESYSTEM_LOGGING
		{
			const stl::const_range<ArchivedFileLocationMap> range = stl::get_range(dirInfo->m_files, token, 0);
			if (range.distance() >= 2)
			{
				DEBUG_LOG(("ArchiveFileSystem::loadIntoDirectoryTree - adding file %s, archived in %s, overwritten by same file in %s",
					it->str(),
					archiveFile->getName().str(),
					range.begin->second->getName().str()
				));
			}
			else
			{
				DEBUG_LOG(("ArchiveFileSystem::loadIntoDirectoryTree - adding file %s, archived in %s", it->str(), archiveFile->getName().str()));
			}
		}
#endif

		it++;
	}
}

Bool ArchiveFileSystem::doesFileExist(const Char *filename, FileInstance instance) const
{
	return doesFileExist(filename, instance, ARCHIVE_FILTER_ALL);
}

Bool ArchiveFileSystem::doesFileExist(const Char *filename, FileInstance instance, ArchiveFilter filter) const
{
	if (filename == nullptr || filename[0] == '\0')
	{
		return false;
	}

	return getArchiveFile(AsciiString(filename), instance, filter) != nullptr;
}

ArchivedDirectoryInfo* ArchiveFileSystem::friend_getArchivedDirectoryInfo(const Char* directory)
{
	ArchivedDirectoryInfoResult result = getArchivedDirectoryInfo(directory);

	return result.dirInfo;
}

ArchiveFileSystem::ArchivedDirectoryInfoResult ArchiveFileSystem::getArchivedDirectoryInfo(const Char* directory)
{
	ArchivedDirectoryInfoResult result;
	ArchivedDirectoryInfo* dirInfo = &m_rootDirectory;

	AsciiString token;
	AsciiString tokenizer = directory;
	tokenizer.toLower();
	tokenizer.nextToken(&token, "\\/");

	while (!tokenizer.isEmpty())
	{
		ArchivedDirectoryInfoMap::iterator tempiter = dirInfo->m_directories.find(token);
		if (tempiter != dirInfo->m_directories.end())
		{
			dirInfo = &tempiter->second;
			tokenizer.nextToken(&token, "\\/");
		}
		else
		{
			// the directory doesn't exist
			result.dirInfo = nullptr;
			result.lastToken = AsciiString::TheEmptyString;
			return result;
		}
	}

	result.dirInfo = dirInfo;
	result.lastToken = token;
	return result;
}

File * ArchiveFileSystem::openFile(const Char *filename, Int access, FileInstance instance)
{
	return openFile(filename, access, instance, ARCHIVE_FILTER_ALL);
}

File * ArchiveFileSystem::openFile(const Char *filename, Int access, FileInstance instance, ArchiveFilter filter)
{
	if (filename == nullptr || filename[0] == '\0')
	{
		return nullptr;
	}

	ArchiveFile* archive = getArchiveFile(AsciiString(filename), instance, filter);

	if (archive == nullptr)
		return nullptr;

	return archive == s_ownBar ? openOwnBarFile(filename, access) : archive->openFile(filename, access);
}

Bool ArchiveFileSystem::getFileInfo(const AsciiString& filename, FileInfo *fileInfo, FileInstance instance) const
{
	return getFileInfo(filename, fileInfo, instance, ARCHIVE_FILTER_ALL);
}

Bool ArchiveFileSystem::getFileInfo(const AsciiString& filename, FileInfo *fileInfo, FileInstance instance, ArchiveFilter filter) const
{
	if (fileInfo == nullptr || filename.isEmpty()) {
		return FALSE;
	}

	ArchiveFile* archive = getArchiveFile(filename, instance, filter);

	if (archive == nullptr)
		return FALSE;

	return archive->getFileInfo(filename, fileInfo);
}

ArchiveFile* ArchiveFileSystem::getArchiveFile(const AsciiString& filename, FileInstance instance, ArchiveFilter filter) const
{
	ArchivedDirectoryInfoResult result = const_cast<ArchiveFileSystem*>(this)->getArchivedDirectoryInfo(filename.str());

	if (!result.valid())
		return nullptr;

	std::pair<ArchivedFileLocationMap::const_iterator, ArchivedFileLocationMap::const_iterator> range =
		result.dirInfo->m_files.equal_range(result.lastToken);

	FileInstance currentInstance = 0;
	for (ArchivedFileLocationMap::const_iterator it = range.first; it != range.second; ++it)
	{
		ArchiveFile* archive = it->second;
		if (filter == ARCHIVE_FILTER_MOD_ONLY && !isModArchive(archive, filename.str()))
		{
			continue;
		}
		if (filter == ARCHIVE_FILTER_NON_MOD_ONLY && isModArchive(archive, filename.str()))
		{
			continue;
		}

		if (currentInstance == instance)
		{
			return archive;
		}
		++currentInstance;
	}

	return nullptr;
}

void ArchiveFileSystem::getFileListInDirectory(const AsciiString& currentDirectory, const AsciiString& originalDirectory, const AsciiString& searchName, FilenameList &filenameList, Bool searchSubdirectories) const
{
	ArchiveFileMap::const_iterator it = m_archiveFileMap.begin();
	while (it != m_archiveFileMap.end()) {
		// Only what can be opened: files of mods that are not used are in no list either.
		FilenameList names;
		it->second->getFileListInDirectory(currentDirectory, originalDirectory, searchName, names, searchSubdirectories);
		for (const AsciiString &name : names) if (getArchiveFile(name)) filenameList.insert(name);
		it++;
	}
}

// GeneralsX @bugfix dogefly233/felipebraz 13/11/2026 Stock Zero Hour shipped only three files as loose files:
// Data/Scripts/SkirmishScripts.scb, MultiplayerScripts.scb, and Scripts.ini.
// All other game assets were shipped in .big archives. Loose files placed on disk for any other path
// represent modder/user customizations and must take precedence over archives (#397).
Bool ArchiveFileSystem::isStockLooseFile(const Char *filename)
{
	if (filename == nullptr || filename[0] == '\0')
	{
		return FALSE;
	}

	const char* fnRaw = filename;
	const char* fnLastSlash = strrchr(fnRaw, '/');
	const char* fnLastBackslash = strrchr(fnRaw, '\\');
	const char* fnSplit = fnLastSlash;
	if (fnSplit == nullptr || (fnLastBackslash != nullptr && fnLastBackslash > fnSplit))
	{
		fnSplit = fnLastBackslash;
	}
	const char* fnBase = (fnSplit != nullptr) ? (fnSplit + 1) : fnRaw;

	if (stricmp(fnBase, "SkirmishScripts.scb") == 0 ||
	    stricmp(fnBase, "MultiplayerScripts.scb") == 0 ||
	    stricmp(fnBase, "Scripts.ini") == 0)
	{
		return TRUE;
	}

	return FALSE;
}

// GeneralsX @bugfix felipebraz 02/10/2026 Allow mod archives to take precedence over loose stock files.
// Retail Zero Hour shipped stock loose files (e.g. Data/Scripts/SkirmishScripts.scb) that shadow mod archives
// (such as Shockwave's !Shw_scripts.big) unless the launcher explicitly renamed them on disk.
Bool ArchiveFileSystem::isModArchive(ArchiveFile *archive, const Char *filename) const
{
	if (archive == nullptr)
	{
		return FALSE;
	}

	// 1. Script files: SkirmishScripts.scb, MultiplayerScripts.scb, Scripts.ini.
	// Vanilla Zero Hour never packaged these into any .big archive; they only shipped as loose files.
	// If any archive in the archive file system contains them, it is guaranteed to be a mod.
	if (filename != nullptr && isStockLooseFile(filename))
	{
		return TRUE;
	}

	// 2. Mod archives starting with '!' (or '!!', '@', etc.) - the universal SAGE mod convention.
	AsciiString archiveName = archive->getName();
	const char* raw = archiveName.str();
	const char* lastSlash = strrchr(raw, '/');
	const char* lastBackslash = strrchr(raw, '\\');
	const char* split = lastSlash;
	if (split == nullptr || (lastBackslash != nullptr && lastBackslash > split))
	{
		split = lastBackslash;
	}
	const char* baseName = (split != nullptr) ? (split + 1) : raw;
	if (baseName[0] == '!' || baseName[0] == '@')
	{
		return TRUE;
	}

	// 3. Archives loaded explicitly via -mod command line parameter (directory or direct .big).
	if (TheGlobalData)
	{
		if (TheGlobalData->m_modDir.isNotEmpty())
		{
			const char* match = strstr(archiveName.str(), TheGlobalData->m_modDir.str());
			if (match != nullptr)
			{
				char nextChar = match[TheGlobalData->m_modDir.getLength()];
				if (nextChar == '/' || nextChar == '\\' || nextChar == '\0')
				{
					return TRUE;
				}
			}
		}
		if (TheGlobalData->m_modBIG.isNotEmpty())
		{
			if (archiveName.compareNoCase(TheGlobalData->m_modBIG) == 0)
			{
				return TRUE;
			}
			const char* modBigRaw = TheGlobalData->m_modBIG.str();
			const char* modBigSlash = strrchr(modBigRaw, '/');
			const char* modBigBackslash = strrchr(modBigRaw, '\\');
			const char* modBigSplit = modBigSlash;
			if (modBigSplit == nullptr || (modBigBackslash != nullptr && modBigBackslash > modBigSplit))
			{
				modBigSplit = modBigBackslash;
			}
			const char* modBigBase = (modBigSplit != nullptr) ? (modBigSplit + 1) : modBigRaw;
			if (stricmp(baseName, modBigBase) == 0)
			{
				return TRUE;
			}
		}
	}

	return FALSE;
}

// GeneralsX @bugfix dogefly233/felipebraz 13/11/2026 Only stock loose script files are overridden by
// mod archives by default. User/modder loose files always take precedence over archives (#397).
// If -looseWins or GENERALSX_LOOSE_WINS=1 is enabled, loose files always take precedence even for stock scripts.
Bool ArchiveFileSystem::hasModArchiveOverride(const Char *filename) const
{
	if (TheGlobalData && TheGlobalData->m_looseFilesWin)
	{
		return FALSE;
	}

	const char* envLoose = getenv("GENERALSX_LOOSE_WINS");
	if (envLoose != nullptr && envLoose[0] != '\0' && strcmp(envLoose, "0") != 0)
	{
		return FALSE;
	}

	if (!isStockLooseFile(filename))
	{
		return FALSE;
	}

	return getFileCount(filename, ARCHIVE_FILTER_MOD_ONLY) > 0;
}

FileInstance ArchiveFileSystem::getFileCount(const Char *filename, ArchiveFilter filter) const
{
	if (filename == nullptr || filename[0] == '\0')
	{
		return 0;
	}

	ArchivedDirectoryInfoResult result = const_cast<ArchiveFileSystem*>(this)->getArchivedDirectoryInfo(filename);
	if (!result.valid())
	{
		return 0;
	}

	if (filter == ARCHIVE_FILTER_ALL)
	{
		return static_cast<FileInstance>(result.dirInfo->m_files.count(result.lastToken));
	}

	std::pair<ArchivedFileLocationMap::const_iterator, ArchivedFileLocationMap::const_iterator> range =
		result.dirInfo->m_files.equal_range(result.lastToken);

	FileInstance count = 0;
	for (ArchivedFileLocationMap::const_iterator it = range.first; it != range.second; ++it)
	{
		ArchiveFile* archive = it->second;
		if (filter == ARCHIVE_FILTER_MOD_ONLY && !isModArchive(archive, filename))
		{
			continue;
		}
		if (filter == ARCHIVE_FILTER_NON_MOD_ONLY && isModArchive(archive, filename))
		{
			continue;
		}
		++count;
	}

	return count;
}



