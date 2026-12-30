// SPDX-License-Identifier: GPL-3.0-or-later
// The files of the game without a game: which archive wins, and what damaged archives, long names and network paths may not do.
// What is expected here was the same in EA's code (compared on 30 December 2026, before that was taken out).
// usage: files_test <empty folder>
#include "PreRTS.h"
#include "Common/HostApp.h"
#include "Common/INI.h"
#include "files/files.h"
#include <cstdarg>
#include <filesystem>
#include <fstream>
#include <stdlib.h>

namespace fs = std::filesystem;
typedef std::vector<std::pair<std::string, std::string>> Contents;

static int s_bad = 0, s_good = 0;
static void check(bool good, const std::string &what) { good ? ++s_good : ++s_bad; if (!good) printf("BAD %s\n", what.c_str()); }

static void write(const fs::path &path, const std::string &text)
{
	fs::create_directories(path.parent_path());
	std::ofstream(path, std::ios::binary).write(text.data(), text.size());
}

static std::string number(uint32_t n) { return {char(n >> 24), char(n >> 16), char(n >> 8), char(n)}; }

static std::string big(const Contents &files, uint32_t more = 0, uint32_t longer = 0) // more files and longer files than there are
{
	uint32_t at = 16;
	for (const auto &f : files) at += 8 + (uint32_t)f.first.size() + 1;
	std::string list, body;
	const uint32_t start = at;
	for (const auto &f : files)
	{
		list += number(at) + number((uint32_t)f.second.size() + longer) + f.first + '\0';
		at += (uint32_t)f.second.size();
		body += f.second;
	}
	return "BIGF" + std::string(4, 0) + number((uint32_t)files.size() + more) + number(start) + list + body;
}

static std::string read(const char *name, Int access = File::READ, Int instance = 0)
{
	File *file = TheFileSystem->openFile(name, access, File::BUFFERSIZE, (FileInstance)instance);
	if (!file) return "(none)";
	std::string text(file->size(), 0);
	text.resize(std::max(file->read(text.data(), (Int)text.size()), 0));
	file->close();
	return text;
}

static void is(const char *name, const char *expected, Int instance = 0)
{
	const bool there = strcmp(expected, "(none)") != 0;
	const std::string whole = read(name, File::READ, instance), parts = read(name, File::READ | File::INDEPENDENT_STREAM, instance);
	check(whole == expected && parts == expected, std::string(name).substr(0, 80) + " number " + std::to_string(instance) + ": " + whole.substr(0, 80) + ", expected " + expected);
	check((TheFileSystem->doesFileExist(name, (FileInstance)instance) != FALSE) == there, std::string(name).substr(0, 80) + " exists?");
}

static Contents from(const std::string &tag) { return {{"Data\\Test\\all.txt", tag}, {"Data\\Test\\" + tag + ".txt", tag}}; }

int main(int argc, char **v)
{
	if (argc < 2) return 2;
	const fs::path top = fs::absolute(v[1]), game = top / "game", generals = top / "generals";
	if (fs::exists(top) && !fs::is_empty(top)) { printf("the folder is not empty\n"); return 2; }

	for (const char *n : {"b", "a", "Patch1", "generalsx1", "generalsx2", "sub/Patch9", "Data/INI/INIZH", "ZH_Generals/z"}) write(game / (std::string(n) + ".big"), big(from(fs::path(n).filename().string())));
	write(generals / "old.big", big(from("old")));
	write(generals / "PatchOld.big", big(from("patchold")));
	write(game / "odd.big", big({{"\\Data\\Test\\lead.txt", "lead"}, {"Data/Test/slash.txt", "slash"}, {"data\\\\test\\\\two.txt", "two"}, {"Data\\Test\\twice.txt", "one"}, {"Data\\Test\\TWICE.txt", "the second"},
		{"Data\\Test\\empty.txt", ""}, {"Data\\Test\\folder\\", ""}, {"Data\\Test\\*", "star"}, {"Data\\Scripts\\Scripts.ini", "from the archive"}, {"Data\\Test\\disk.txt", "from the archive"},
		{"Data\\INI\\unknown.ini", "; " + std::string(5000, 'c') + "\n" + std::string(3000, ' ') + "\nNope\nEnd\n"}, {"Data\\INI\\long.ini", std::string(100000, 'x')}, {"Data\\INI\\comment.ini", "; only"}, {"Data\\INI\\nothing.ini", ""}}));
	write(game / "Data/Test/disk.txt", "from the disk");
	write(game / "Data/Scripts/Scripts.ini", "from the disk");

	// Damaged archives: each would win if it were read. None of their files may be there, and all others must be.
	const std::string whole = big(from("damaged"));
	write(game / "!cut-list.big", whole.substr(0, 40));
	write(game / "!cut-mark.big", whole.substr(0, 3));
	write(game / "!cut-head.big", whole.substr(0, 15));
	write(game / "!empty.big", "");
	write(game / "!mark.big", "BIGX" + whole.substr(4));
	write(game / "!count.big", big(from("damaged"), 1000));
	write(game / "!count2.big", big(from("damaged"), 0xfffffff0u));
	// a name longer than Windows (260) and the others (1024) allow
	write(game / "!name.big", big({{"Data\\Test\\" + std::string(1100, 'n'), "long"}, {"Data\\Test\\damaged.txt", "damaged"}}));
	write(game / "!nothing.big", big({}));
	write(game / "zz-beyond.big", big({{"Data\\Test\\beyond.txt", "beyond"}}, 0, 1000));

	_putenv_s("CNC_GENERALS_ZH_PATH", game.string().c_str());
	_putenv_s("CNC_GENERALS_PATH", generals.string().c_str());
	fs::current_path(game);
	TheLocalFileSystem = new files::Disk;
	TheArchiveFileSystem = new files::Archives;
	TheFileSystem = new FileSystem;
	TheFileSystem->init();

	// The order
	const char *order[] = {"generalsx2", "generalsx1", "Patch1", "Patch9", "a", "b", "patchold", "old", "(none)"};
	std::string found;
	for (int i = 0; i < 12; ++i) { const std::string one = read("Data\\Test\\all.txt", File::READ, i); if (one != "(none)") found += one + " "; }
	printf("order: %s\n", found.c_str());
	std::string expected;
	for (const char *o : order) if (*o != '(') expected += std::string(o) + " ";
	check(found == expected, "order, expected " + expected);
	is("Data\\Test\\z.txt", "(none)"); // the folder of Generals is another one
	is("Data\\Test\\INIZH.txt", "(none)"); // a second INIZH.big

	// Names
	for (const char *n : {"Data\\Test\\lead.txt", "data/TEST//lead.TXT", "\\Data\\Test\\lead.txt"}) is(n, "lead");
	is("Data\\Test\\slash.txt", "slash"); is("Data\\Test\\two.txt", "two"); is("Data\\Test\\twice.txt", "the second"); is("Data\\Test\\empty.txt", "");
	is("Data\\Test\\*", "(none)"); is("Data\\Test\\folder\\", "(none)"); is("", "(none)");
	is("Data\\Test\\disk.txt", "from the disk"); is("Data\\Test\\disk.txt", "from the archive", 1); is("Data\\Test\\disk.txt", "(none)", 2);
	is("Data\\Scripts\\Scripts.ini", "from the archive"); is("Data\\Scripts\\Scripts.ini", "from the disk", 1);
	FilenameList names;
	TheFileSystem->getFileListInDirectory("Data\\Test\\", "*.txt", names, FALSE);
	check(names.size() == 16, "16 names in the folder, not " + std::to_string(names.size()));

	// Damaged
	is("Data\\Test\\damaged.txt", "(none)");
	check(read("Data\\Test\\beyond.txt") == "(none)", "a file that ends behind its archive is not opened");
	File *beyond = TheFileSystem->openFile("Data\\Test\\beyond.txt", File::READ | File::INDEPENDENT_STREAM);
	char some[2000];
	check(!beyond || beyond->read(some, 1006) <= 6, "a stream ends where its archive ends");
	if (beyond) beyond->close();

	// Long names
	for (size_t length : {240, 259, 260, 261, 1023, 1024, 5000, 70000})
	{
		const std::string name = "Data\\Test\\" + std::string(length, 'n');
		is(name.c_str(), "(none)");
		check(!TheFileSystem->createDirectory(name.c_str()) || length < 260, "a folder with " + std::to_string(length) + " letters");
		FilenameList none;
		TheFileSystem->getFileListInDirectory(name.c_str(), "*.txt", none, TRUE);
		check(none.empty(), "a list of a long folder");
	}
	char key[8];
	check(!FileSystem::makePathKey(key, sizeof(key), "Data\\Test") && key[0] == 0, "a key without room");
	check(FileSystem::makePathKey(key, sizeof(key), "DATA//x") && strcmp(key, "data\\x") == 0, "a key");

#ifdef _WIN32
	// Another computer. The same file by a path of the same kind that needs no network: it is there, but nobody may ask for it.
	const std::string there = "\\\\?\\" + (game / "Data\\Test\\disk.txt").make_preferred().string(), dots = "//./" + (game / "Data/Test/disk.txt").string();
	for (std::string n : {there, dots})
	{
		std::error_code error;
		check(fs::exists(n, error), "the file for the network test is there: " + n);
		is(n.c_str(), "(none)");
		FileInfo info;
		check(!TheFileSystem->getFileInfo(n.c_str(), &info), "its size");
		File *file = TheFileSystem->openFile((n + ".new").c_str(), File::WRITE | File::CREATE);
		check(!file && !fs::exists(n + ".new", error), "it is not written");
		if (file) file->close();
		FilenameList none;
		TheFileSystem->getFileListInDirectory(n.substr(0, n.size() - 8).c_str(), "*.txt", none, FALSE);
		check(none.empty(), "its folder is not listed");
	}
#else // only Windows takes two separators for another computer, for the others they are one
	is("\\\\pc\\share\\x.txt", "(none)");
	is(("/" + (game / "Data/Test/disk.txt").string()).c_str(), "from the disk");
#endif

	// Leaving a folder
	const AsciiString base = "C:\\Users\\me\\Maps";
	check(FileSystem::isPathInDirectory("C:\\Users\\me\\Maps\\a\\a.map", base), "a map in its folder");
	for (const char *n : {"C:\\Users\\me\\Maps\\..\\x.exe", "C:\\Users\\me\\Maps/a/../../x.exe", "C:\\Users\\me\\Maps2\\x", "C:\\Windows\\x", "\\\\pc\\share\\x"}) check(!FileSystem::isPathInDirectory(n, base), n);

	// INI files with lines that are too long
	const auto fails = [](const char *name) { try { INI ini; ini.load(name, INI_LOAD_OVERWRITE, nullptr); return false; } catch (...) { return true; } };
	check(fails("Data\\INI\\unknown.ini"), "an unknown block is refused"); check(fails("Data\\INI\\long.ini"), "one long word is refused"); check(fails("Data\\INI\\missing.ini"), "a file that is not there");
	check(!fails("Data\\INI\\comment.ini") && !fails("Data\\INI\\nothing.ini"), "a comment and nothing are read");

	printf("%d good, %d bad\n%s\n", s_good, s_bad, s_bad ? "FAILED" : "PASS");
	fflush(stdout);
	_exit(s_bad ? 1 : 0);
}
