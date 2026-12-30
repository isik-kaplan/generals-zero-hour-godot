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

// Coldwake: the archives of the game (.big) and the order in which they win, see files.h. Derived from EA's ArchiveFile, ArchiveFileSystem
// and BIGFileSystem and from GeneralsX's additions to them.

#include "PreRTS.h"
#include "files/files.h"

#include "Common/HostApp.h"
#include "Common/Registry.h"
#include "Utility/endian_compat.h"

#include <algorithm>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#else
#include <unistd.h>
#endif

// The archives that come with the game, in any of its languages. Mods add others, and those can change the rules,
// so machines with different mods could not play together.
Bool isOriginalArchive(const char *path)
{
	std::string name;
	for (const char *c = path; *c; ++c)
		if (isPathSeparator(*c)) name.clear(); else name += (char)tolower((unsigned char)*c);
	const auto cut = [&name](std::string_view end)
	{
		if (name.size() < end.size() || name.compare(name.size() - end.size(), end.size(), end) != 0) return false;
		name.resize(name.size() - end.size());
		return true;
	};
	if (!cut(".big")) return FALSE;
	cut("zh");
	static const char *const parts[] = {"audio", "gensec", "ini", "maps", "music", "patch", "shaders", "speech", "terrain", "textures", "w3d", "window"};
	static const char *const languages[] = {"english", "french", "german", "german2", "spanish", "italian", "korean", "chinese", "polish", "brazilian", "japanese"};
	for (const char *language : languages) if (cut(language)) { if (name.empty()) return TRUE; break; }
	for (const char *part : parts) if (name == part) return TRUE;
	return FALSE;
}

namespace files
{
// Interface, texts and pictures. Nothing here changes how a match runs, so computers with different mods stay equal.
static bool isLook(std::string_view key)
{
	const auto starts = [key](std::string_view s) { return key.substr(0, s.size()) == s; };
	return starts("window\\") || starts("art\\textures\\") || starts("art\\terrain\\") || starts("data\\ini\\mappedimages\\")
		|| key == "data\\ini\\controlbarscheme.ini" || key == "data\\ini\\ingameui.ini" || key == "data\\ini\\windowtransitions.ini"
		|| (starts("data\\") && ((key.size() >= 4 && key.substr(key.size() - 4) == ".csf") || key.find("\\art\\textures\\") != key.npos));
}

bool matches(const char *name, const char *search)
{
	if (!*name || !*search) return *name == *search;
	for (;;)
	{
		if (*search == '*')
		{
			if (!*++search) return true;
			for (; *name; ++name) if (matches(name, search)) return true;
			return false;
		}
		if (*name != *search && *search != '?') return false;
		++name; ++search;
		if (!*name || !*search) return *name == *search; // so "a*" does not match "a", as in EA's code
	}
}

// Small letters, \ between folders, none at the beginning and never two. The result may be in the same place. Returns its length, or size if it does not fit.
static size_t makeKey(char *key, size_t size, const char *name)
{
	size_t n = 0;
	for (; *name; ++name)
	{
		char c = isPathSeparator(*name) ? '\\' : (char)tolower((unsigned char)*name);
		if (c == '\\' && (n == 0 || key[n - 1] == '\\')) continue;
		if (n + 1 >= size) return size;
		key[n++] = c;
	}
	key[n] = 0;
	return n;
}

static std::string_view lastPart(std::string_view key) { return key.substr(key.rfind('\\') + 1); }

// Reads the list of an archive and adds its files to ours, in front of those with the same name (first) or behind them.
Bool Archives::load(const AsciiString &path, Bool first)
{
	struct Header { char mark[4]; uint32_t size, files, start; } header; // the last two are big endian
	Archive archive;
	archive.name = path;
	const std::string onDisk = static_cast<Disk *>(TheLocalFileSystem)->find(path.str(), false);
	archive.source = onDisk.empty() ? nullptr : Source::open(onDisk.c_str());
	if (!archive.source || archive.source->read(&header, sizeof(header), 0) != sizeof(header) || memcmp(header.mark, "BIGF", 4) != 0) return FALSE;
	TheLocalFileSystem->getFileInfo(path, &archive.info);
	const uint32_t files = betoh(header.files);

	// For each file: place and size (big endian), then the name and a zero. How long the list is, is only known at its end.
	struct Entry { std::string_view key; uint32_t from, size; };
	std::vector<Entry> entries;
	for (size_t room = std::clamp<size_t>(betoh(header.start), 4096, 1 << 20);; room *= 4)
	{
		archive.names.reset(new char[room + 1]);
		char *const list = archive.names.get();
		const size_t size = archive.source->read(list, room, sizeof(header));
		list[size] = 0;
		entries.clear();
		size_t at = 0;
		uint32_t n = 0;
		for (; n < files; ++n)
		{
			if (at + 8 >= size) break;
			char *name = list + at + 8;
			const size_t length = strlen(name);
			if (at + 8 + length >= size) break;
			if (length >= _MAX_PATH) return FALSE;
			uint32_t place[2];
			memcpy(place, list + at, sizeof(place));
			at += 8 + length + 1;
			const bool isFolder = length == 0 || isPathSeparator(name[length - 1]);
			const std::string_view key(name, makeKey(name, length + 1, name));
			if (isFolder || lastPart(key).find_first_of("*?") != key.npos) continue; // PatchZH.big holds "Data\*"
			entries.push_back({key, (uint32_t)betoh(place[0]), (uint32_t)betoh(place[1])});
		}
		if (n == files) break;
		if (size < room) return FALSE; // the archive ends inside its list
	}
	std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.key < b.key; });

	const bool original = isOriginalArchive(path.str());
	const bool lookOnly = TheHostApp.originalArchivesOnly && !original;
	// Another control bar, whatever its file is called: its windows, scheme and picture lists would mix with ours. Its texts and pictures stay.
	const bool otherBar = !TheHostApp.ownBar.empty() && path != TheHostApp.ownBar.c_str() && !original && std::any_of(entries.begin(), entries.end(),
		[](const Entry &e) { return e.key == "data\\ini\\controlbarscheme.ini" || e.key == "window\\controlbar.wnd"; });
	if (otherBar) fprintf(stderr, "INFO: the control bar in %s is not used\n", path.str());
	const auto isHidden = [&](std::string_view key)
	{
		return (lookOnly && !isLook(key)) || (otherBar && (key.substr(0, 7) == "window\\" || key.substr(0, 9) == "data\\ini\\"));
	};
	const uint32_t number = (uint32_t)m_archives.size();
	std::vector<Name> names;
	names.reserve(m_names.size() + entries.size());
	m_places.reserve(m_places.size() + entries.size());
	size_t known = 0;
	for (size_t i = 0; i < entries.size(); ++i)
	{
		const Entry &e = entries[i];
		if (i + 1 < entries.size() && entries[i + 1].key == e.key) continue; // twice in one archive: the last one counts
		while (known < m_names.size() && m_names[known].key < e.key) names.push_back(m_names[known++]);
		const uint32_t place = (uint32_t)m_places.size();
		m_places.push_back({NONE, number, e.from, e.size, isHidden(e.key)});
		if (known == m_names.size() || m_names[known].key != e.key) { names.push_back({e.key, place}); continue; }
		names.push_back(m_names[known++]);
		uint32_t *link = &names.back().first;
		if (!first) while (*link != NONE) link = &m_places[*link].next;
		m_places[place].next = *link;
		*link = place;
	}
	names.insert(names.end(), m_names.begin() + known, m_names.end());
	m_names = std::move(names);
	m_archives.push_back(std::move(archive));
	return TRUE;
}

const Archives::Name *Archives::find(const char *name) const
{
	char buffer[_MAX_PATH];
	const size_t length = name ? makeKey(buffer, sizeof(buffer), name) : 0;
	if (length == 0 || length == sizeof(buffer)) return nullptr;
	const std::string_view key(buffer, length);
	const auto i = std::lower_bound(m_names.begin(), m_names.end(), key, [](const Name &n, std::string_view k) { return n.key < k; });
	return i != m_names.end() && i->key == key ? &*i : nullptr;
}

const Archives::Place *Archives::place(const char *name, Int instance) const
{
	const Name *n = find(name);
	for (uint32_t i = n ? n->first : NONE; i != NONE; i = m_places[i].next)
		if (!m_places[i].hidden && instance-- == 0) return &m_places[i];
	return nullptr;
}

Int Archives::count(const char *name) const
{
	Int n = 0;
	const Name *known = find(name);
	for (uint32_t i = known ? known->first : NONE; i != NONE; i = m_places[i].next) n += !m_places[i].hidden;
	return n;
}

File *Archives::openFile(const Char *name, Int access, FileInstance instance)
{
	const Place *p = place(name, instance);
	if (!p) return nullptr;
	char key[_MAX_PATH];
	const std::string_view full(key, makeKey(key, sizeof(key), name));
	const char *shortName = lastPart(full).data();
	const auto text = m_ownTexts.find(uint32_t(p - m_places.data()));
	if (text != m_ownTexts.end())
	{
		char *copy = MSGNEW("MemoryFile") char[text->second.size()];
		memcpy(copy, text->second.data(), text->second.size());
		MemoryFile *file = newInstance(MemoryFile);
		file->take(shortName, File::READ | File::BINARY, copy, (Int)text->second.size());
		file->deleteOnClose();
		return file;
	}
	const std::shared_ptr<Source> &source = m_archives[p->archive].source;
	if (access & File::INDEPENDENT_STREAM)
	{
		PartFile *file = newInstance(PartFile);
		file->take(shortName, source, p->from, (Int)p->size);
		file->deleteOnClose();
		return file;
	}
	char *data = MSGNEW("MemoryFile") char[p->size];
	if (source->read(data, p->size, p->from) != p->size)
	{
		delete[] data;
		return nullptr;
	}
	MemoryFile *file = newInstance(MemoryFile);
	file->take(shortName, File::READ | File::BINARY, data, (Int)p->size);
	file->deleteOnClose();
	return file;
}

Bool Archives::info(const char *name, FileInfo *info, Int instance) const
{
	const Place *p = place(name, instance);
	if (!p) return FALSE;
	*info = m_archives[p->archive].info; // the time is that of the archive
	info->sizeHigh = 0;
	info->sizeLow = (Int)p->size;
	return TRUE;
}

void Archives::list(const AsciiString &folder, const AsciiString &search, FilenameList &names, Bool subfolders) const
{
	std::string key(strlen(folder.str()) + 2, 0);
	key.resize(makeKey(key.data(), key.size(), folder.str()));
	if (!key.empty() && key.back() != '\\') key += '\\';
	std::string start(folder.str());
	if (!start.empty() && !isPathSeparator(start.back())) start += getNativePathSeparator();

	for (auto i = std::lower_bound(m_names.begin(), m_names.end(), key, [](const Name &n, const std::string &k) { return n.key < k; });
		i != m_names.end() && i->key.substr(0, key.size()) == key; ++i)
	{
		std::string_view rest = i->key.substr(key.size());
		const std::string_view name = lastPart(rest);
		if ((!subfolders && name.size() != rest.size()) || !matches(name.data(), search.str())) continue;
		if (!place(i->key.data(), 0)) continue; // only what can be opened
		std::string full = start;
		for (char c : rest) full += c == '\\' ? getNativePathSeparator() : c;
		names.insert(full.c_str());
	}
}

// Some pictures of Zero Hour are smaller than those of Generals under the same name: the larger one comes first.
void Archives::preferLargerTextures(std::string_view key)
{
	for (auto i = std::lower_bound(m_names.begin(), m_names.end(), key, [](const Name &n, std::string_view k) { return n.key < k; });
		i != m_names.end() && i->key.substr(0, key.size()) == key; ++i)
	{
		const std::string_view name = i->key.substr(key.size());
		const std::string_view ending = name.size() < 4 ? name : name.substr(name.size() - 4);
		if (name.find('\\') != name.npos || (ending != ".tga" && ending != ".dds")) continue;
		uint32_t a = i->first;
		while (a != NONE && m_places[a].hidden) a = m_places[a].next;
		if (a == NONE) continue;
		for (uint32_t b = m_places[a].next; b != NONE; b = m_places[b].next)
		{
			Place &one = m_places[a], &other = m_places[b];
			if (other.hidden || one.size >= other.size || !m_archives[one.archive].name.endsWithNoCase("TexturesZH.big")
				|| !m_archives[other.archive].name.endsWithNoCase("Textures.big")) continue;
			std::swap(one.archive, other.archive);
			std::swap(one.from, other.from);
			std::swap(one.size, other.size);
		}
	}
	if (mode == COMPARE) compareWithOld(false);
}

static std::vector<std::string_view> linesOf(std::string_view text)
{
	std::vector<std::string_view> lines;
	for (size_t end; (end = text.find('\n')) != text.npos; text.remove_prefix(end + 1)) lines.push_back(text.substr(0, end));
	lines.push_back(text);
	return lines;
}

// "=<first line> <count>" takes lines of the original, "+" adds one, see bar/make.py. False: the changes were made for another original.
static bool applyChanges(const std::string &original, const std::string &changes, std::string &text)
{
	unsigned size = 0, mark = 0, hash = 2166136261u;
	if (sscanf(changes.c_str(), "COLDWAKE CHANGES %u %u", &size, &mark) != 2 || size != original.size()) return false;
	for (const char c : original) hash = (hash ^ (unsigned char)c) * 16777619u;
	if (hash != mark) return false;

	const std::vector<std::string_view> from = linesOf(original), steps = linesOf(changes);
	text.clear();
	for (size_t i = 1; i + 1 < steps.size(); ++i)
	{
		const std::string step(steps[i]);
		unsigned first = 0, count = 0;
		if (step[0] == '+') { text += step.substr(1) + '\n'; continue; }
		if (sscanf(step.c_str(), "=%u %u", &first, &count) != 2 || first > from.size() || count > from.size() - first) return false;
		for (; count; --count) (text += from[first++]) += '\n';
	}
	if (!text.empty()) text.pop_back();
	return true;
}

std::string Archives::contents(const Place &p) const
{
	std::string text(p.size, 0);
	if (m_archives[p.archive].source->read(text.data(), p.size, p.from) != p.size) text.clear();
	return text;
}

// Our control bar. Its windows and its scheme hold only the changes to the player's own files. All of it or nothing: a bar with only some
// of its windows could not be used.
void Archives::loadOwnBar(const char *path)
{
	const std::vector<Name> names = m_names;
	const std::vector<Place> places = m_places;
	if (!TheLocalFileSystem->doesFileExist(path) || !load(path, TRUE))
	{
		fprintf(stderr, "WARNING: no control bar in %s, the game's own is shown\n", path);
		return;
	}
	for (const Name &name : m_names)
	{
		const Place &p = m_places[name.first];
		const std::string_view ending = name.key.size() < 4 ? name.key : name.key.substr(name.key.size() - 4);
		if (p.archive + 1 != m_archives.size() || (ending != ".wnd" && ending != ".ini")) continue;
		const std::string changes = contents(p);
		if (changes.compare(0, 17, "COLDWAKE CHANGES ") != 0) continue;
		std::string &text = m_ownTexts[name.first];
		bool made = false;
		for (uint32_t i = p.next; i != NONE && !made; i = m_places[i].next) made = !m_places[i].hidden && applyChanges(contents(m_places[i]), changes, text);
		if (made) continue;
		fprintf(stderr, "WARNING: our control bar does not fit this game's %s, the game's own bar is shown\n", name.key.data());
		m_names = names;
		m_places = places;
		m_archives.pop_back();
		m_ownTexts.clear();
		return;
	}
	m_ownBar = (uint32_t)m_archives.size() - 1;
	fprintf(stderr, "INFO: our own control bar is used\n");
}

bool Archives::isOfOwnBar(const char *name) const
{
	const Place *p = place(name, 0);
	return p && p->archive == m_ownBar;
}

// Loads all archives of a folder and its subfolders. The order of their names decides, and three kinds stand out:
//   first = FALSE: a name that comes earlier wins, and all lose against what is loaded already. first = TRUE: they win against it.
//   Patch*.big wins against the others of its folder; in the folder of the game (primary) also against what is loaded already.
//   generalsx*.big wins against everything, in the folder of the game only.
Bool Archives::loadFolder(const AsciiString &folder, Bool first, Bool primary)
{
	FilenameList found;
	TheLocalFileSystem->getFileListInDirectory(folder, "", "*.big", found, TRUE);

	std::vector<AsciiString> normal, patches, last;
	for (const AsciiString &path : found)
	{
		const char *name = getFileName(path.str());
		if (TheHostApp.originalArchivesOnly && !isOriginalArchive(path.str()))
		{
			std::string line = "\n";
			for (const char *c = name; *c; ++c) line += (char)tolower((unsigned char)*c);
			if (TheHostApp.skippedArchives.find(line + "\n") != std::string::npos) { fprintf(stderr, "INFO: left out %s\n", path.str()); continue; }
			fprintf(stderr, "INFO: only the look of %s is used\n", path.str());
		}
		// Some editions have a second INIZH.big there, which would give them other rules.
		if (path.endsWithNoCase("Data\\INI\\INIZH.big") || path.endsWithNoCase("Data/INI/INIZH.big")) continue;
		// The archives of Generals are loaded afterwards, see loadGenerals.
		if (primary && path.getLength() > folder.getLength())
		{
			const char *below = path.str() + folder.getLength();
			while (isPathSeparator(*below)) ++below;
			if (_strnicmp(below, "ZH_Generals/", 12) == 0 || _strnicmp(below, "ZH_Generals\\", 12) == 0 || strstr(below, "/ZH_Generals/") || strstr(below, "\\ZH_Generals\\")) continue;
		}
		(primary && _strnicmp(name, "generalsx", 9) == 0 ? last : _strnicmp(name, "Patch", 5) == 0 ? patches : normal).push_back(path);
	}

	Bool any = FALSE;
	const auto loadAll = [&](std::vector<AsciiString> &paths, Bool inFront)
	{
		if (inFront) std::reverse(paths.begin(), paths.end()); // the one loaded last stands first
		for (const AsciiString &path : paths)
		{
			const bool loaded = std::any_of(m_archives.begin(), m_archives.end(), [&path](const Archive &a) { return a.name == path; });
			if (!loaded && load(path, inFront)) any = TRUE;
		}
	};
	if (!primary && !first)
	{
		loadAll(patches, FALSE);
		loadAll(normal, FALSE);
		return any;
	}
	loadAll(normal, first);
	loadAll(patches, TRUE);
	if (any)
	{
		std::reverse(last.begin(), last.end()); // here the last name wins
		loadAll(last, TRUE);
	}
	return any;
}

// Without blanks around it and without one pair of quotes.
static AsciiString cleaned(const char *text)
{
	std::string s(text ? text : "");
	const auto isBlank = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
	while (!s.empty() && isBlank(s.back())) s.pop_back();
	while (!s.empty() && isBlank(s[0])) s.erase(0, 1);
	if (s.size() >= 2 && s[0] == s.back() && (s[0] == '"' || s[0] == '\'')) s = s.substr(1, s.size() - 2);
	return s.c_str();
}

static AsciiString programFolder()
{
	char path[4096] = {};
#ifdef _WIN32
	const DWORD length = GetModuleFileNameA(nullptr, path, sizeof(path));
	if (length == 0 || length >= sizeof(path)) return "";
#elif defined(__APPLE__)
	uint32_t size = sizeof(path);
	if (_NSGetExecutablePath(path, &size) != 0) return "";
#else
	if (readlink("/proc/self/exe", path, sizeof(path) - 1) <= 0) return "";
#endif
	char *end = getLastPathSeparator(path);
	if (!end) return "";
	*end = 0;
	return path;
}

static AsciiString below(AsciiString folder, const char *name)
{
	folder.concat(name);
	return folder;
}

// A folder that the player has named in Options.ini, section [Paths].
static AsciiString fromOptions(const AsciiString &program, const char *key)
{
	for (const AsciiString &path : {AsciiString("Options.ini"), below(program, "/Options.ini")})
	{
		FILE *f = path == "/Options.ini" ? nullptr : fopen(path.str(), "r");
		if (!f) continue;
		AsciiString value;
		bool inside = false;
		for (char line[2048]; value.isEmpty() && fgets(line, sizeof(line), f);)
		{
			const AsciiString text = cleaned(line);
			const char *t = text.str();
			if (*t == '[')
			{
				const char *end = strchr(t, ']');
				inside = end && cleaned(std::string(t + 1, end).c_str()).compareNoCase("Paths") == 0;
				continue;
			}
			const char *equals = strchr(t, '=');
			if (inside && *t != ';' && *t != '#' && equals && cleaned(std::string(t, equals).c_str()).compareNoCase(key) == 0) value = cleaned(equals + 1);
		}
		fclose(f);
		if (value.isNotEmpty()) return value;
	}
	return "";
}

static bool holds(const AsciiString &folder, const char *archive)
{
	AsciiString path = folder;
	if (path.isEmpty()) return false;
	if (!isPathSeparator(path.back())) path.concat('/');
	path.concat(archive);
	return TheLocalFileSystem->doesFileExist(path.str());
}

// The first of these folders that has archives is the game's.
Bool Archives::loadGame(AsciiString &folder)
{
	const AsciiString program = programFolder();
	const auto take = [&](const AsciiString &path)
	{
		if (path.isEmpty() || !loadFolder(path, FALSE, TRUE)) return false;
		folder = path;
		return true;
	};
	if (TheGlobalData && take(cleaned(TheGlobalData->m_assetPath.str()))) return TRUE;
	if (take(cleaned(getenv("CNC_GENERALS_ZH_PATH"))) || take(cleaned(getenv("GENERALSX_ASSET_PATH"))) || take(getenv("CNC_ZH_INSTALLPATH"))) return TRUE;
	const AsciiString named = cleaned(fromOptions(program, "AssetPath").str());
	if (named.isNotEmpty() && (take(named) || (program.isNotEmpty() && take(below(below(program, "/"), named.str()))))) return TRUE;
	if (holds(program, "INIZH.big") && take(program)) return TRUE;
	AsciiString installed;
	if (GetStringFromRegistry("", "InstallPath", installed) && take(installed)) return TRUE;
	if (program.isNotEmpty() && (take(below(program, "/../Resources")) || take(program))) return TRUE;
	folder.clear();
	return loadFolder("", FALSE, TRUE); // the working folder
}

// Zero Hour needs the archives of Generals too. Everything in them loses against what is loaded already.
void Archives::loadGenerals(const AsciiString &gameFolder)
{
	const AsciiString program = programFolder();
	const auto take = [&](const AsciiString &path) { return path.isNotEmpty() && loadFolder(path, FALSE, FALSE); };
	if (TheGlobalData && take(cleaned(TheGlobalData->m_generalsAssetPath.str()))) return;
	if (take(getenv("CNC_GENERALS_PATH")) || take(getenv("GENERALSX_GENERALS_ASSET_PATH")) || take(getenv("CNC_GENERALS_INSTALLPATH"))) return;
	const AsciiString named = cleaned(fromOptions(program, "GeneralsAssetPath").str());
	if (named.isNotEmpty() && (take(named) || (program.isNotEmpty() && take(below(below(program, "/"), named.str()))))) return;

	const AsciiString game = gameFolder.isNotEmpty() ? gameFolder : AsciiString(".");
	const AsciiString nested[] = {below(game, "/ZH_Generals"), below(game, "/zh_generals")};
	for (const AsciiString &path : nested) if (holds(path, "INI.big") && take(path)) return;
	if (program.isNotEmpty() && program != game)
		for (const char *name : {"/ZH_Generals", "/zh_generals"}) if (holds(below(program, name), "INI.big") && take(below(program, name))) return;
	AsciiString installed;
	GetStringFromGeneralsRegistry("", "InstallPath", installed);
	if (take(installed) || take(below(game, "/../Generals")) || take(nested[0])) return;
	take(nested[1]);
}

void Archives::init()
{
	if (TheGlobalData)
		for (const AsciiString &path : TheGlobalData->m_modPaths) // mods given on the command line win against the game
		{
			if (isPathSeparator(path.back())) loadFolder(path, TRUE, FALSE);
			else if (std::none_of(m_archives.begin(), m_archives.end(), [&path](const Archive &a) { return a.name == path; })) load(path, TRUE);
		}

	AsciiString folder;
	loadGame(folder);
	fprintf(stderr, "INFO: game files from '%s'\n", folder.isEmpty() ? "." : folder.str());
	TheLocalFileSystem->setAssetRootPath(folder); // loose files are looked for there too
	if (TheGlobalData)
		for (const AsciiString &path : TheGlobalData->m_dataDirs) loadFolder(path, FALSE, TRUE);
	loadGenerals(folder);
	if (!TheHostApp.ownBar.empty()) loadOwnBar(TheHostApp.ownBar.c_str());

	if (mode == COMPARE)
	{
		TheOldArchiveFileSystem->init();
		const bool all = strstr(getenv("ZHE_COMPARE"), "files-all") != nullptr;
		compareWithOld(all);
		if (all) checkUse(*this);
	}
}

void Archives::loadMods()
{
	if (TheGlobalData->m_modBIG.isNotEmpty()) load(TheGlobalData->m_modBIG, TRUE);
	if (TheGlobalData->m_modDir.isNotEmpty()) loadFolder(TheGlobalData->m_modDir, TRUE, FALSE);
	if (mode == COMPARE)
	{
		TheOldArchiveFileSystem->loadMods();
		compareWithOld(false);
	}
}
}
