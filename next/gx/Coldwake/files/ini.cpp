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

// Coldwake: reads INI files line by line and word by word and finds the function for each block and field. The values themselves are in
// ini_values.cpp. Derived from EA's INI.cpp.
//
// The words are cut directly in the text of the file: a word ends where a zero is written over the character behind it.

#include "PreRTS.h"
#include "files/ini_compare.h"

#include "Common/INIException.h"
#include "Common/Xfer.h"
#include "GameLogic/FPUControl.h"
#include "GameLogic/ScriptEngine.h"

extern void parseReallyLowMHz(INI *ini);

namespace
{
struct Block { const char *name; INIBlockParse read; };
const Block blocks[] =
{
	{"AIData", INI::parseAIDataDefinition},
	{"Animation", INI::parseAnim2DDefinition},
	{"Armor", INI::parseArmorDefinition},
	{"AudioEvent", INI::parseAudioEventDefinition},
	{"AudioSettings", INI::parseAudioSettingsDefinition},
	{"BenchProfile", INI::parseBenchProfile},
	{"Bridge", INI::parseTerrainBridgeDefinition},
	{"Campaign", INI::parseCampaignDefinition},
	{"ChallengeGenerals", INI::parseChallengeModeDefinition},
	{"CommandButton", INI::parseCommandButtonDefinition},
	{"CommandMap", INI::parseMetaMapDefinition},
	{"CommandSet", INI::parseCommandSetDefinition},
	{"ControlBarResizer", INI::parseControlBarResizerDefinition},
	{"ControlBarScheme", INI::parseControlBarSchemeDefinition},
	{"CrateData", INI::parseCrateTemplateDefinition},
	{"Credits", INI::parseCredits},
	{"DamageFX", INI::parseDamageFXDefinition},
	{"DialogEvent", INI::parseDialogDefinition},
	{"DrawGroupInfo", INI::parseDrawGroupNumberDefinition},
	{"DynamicGameLOD", INI::parseDynamicGameLODDefinition},
	{"EvaEvent", INI::parseEvaEvent},
	{"FXList", INI::parseFXListDefinition},
	{"GameData", INI::parseGameDataDefinition},
	{"HeaderTemplate", INI::parseHeaderTemplateDefinition},
	{"InGameUI", INI::parseInGameUIDefinition},
	{"LODPreset", INI::parseLODPreset},
	{"Language", INI::parseLanguageDefinition},
	{"Locomotor", INI::parseLocomotorTemplateDefinition},
	{"MapCache", INI::parseMapCacheDefinition},
	{"MapData", INI::parseMapDataDefinition},
	{"MappedImage", INI::parseMappedImageDefinition},
	{"MiscAudio", INI::parseMiscAudio},
	{"Mouse", INI::parseMouseDefinition},
	{"MouseCursor", INI::parseMouseCursorDefinition},
	{"MultiplayerColor", INI::parseMultiplayerColorDefinition},
	{"MultiplayerSettings", INI::parseMultiplayerSettingsDefinition},
	{"MultiplayerStartingMoneyChoice", INI::parseMultiplayerStartingMoneyChoiceDefinition},
	{"MusicTrack", INI::parseMusicTrackDefinition},
	{"Object", INI::parseObjectDefinition},
	{"ObjectCreationList", INI::parseObjectCreationListDefinition},
	{"ObjectReskin", INI::parseObjectReskinDefinition},
	{"OnlineChatColors", INI::parseOnlineChatColorDefinition},
	{"ParticleSystem", INI::parseParticleSystemDefinition},
	{"PlayerTemplate", INI::parsePlayerTemplateDefinition},
	{"Rank", INI::parseRankDefinition},
	{"ReallyLowMHz", parseReallyLowMHz},
	{"Road", INI::parseTerrainRoadDefinition},
	{"Science", INI::parseScienceDefinition},
	{"ScriptAction", ScriptEngine::parseScriptAction},
	{"ScriptCondition", ScriptEngine::parseScriptCondition},
	{"ShellMenuScheme", INI::parseShellMenuSchemeDefinition},
	{"SpecialPower", INI::parseSpecialPowerDefinition},
	{"StaticGameLOD", INI::parseStaticGameLODDefinition},
	{"Terrain", INI::parseTerrainDefinition},
	{"Upgrade", INI::parseUpgradeDefinition},
	{"Video", INI::parseVideoDefinition},
	{"WaterSet", INI::parseWaterSettingDefinition},
	{"WaterTransparency", INI::parseWaterTransparencyDefinition},
	{"Weapon", INI::parseWeaponTemplateDefinition},
	{"Weather", INI::parseWeatherDefinition},
	{"WindowTransition", INI::parseWindowTransitions},
};

bool same(const char *a, const char *b) { return *a == *b && strcmp(a, b) == 0; }

INIBlockParse findBlock(const char *name)
{
	for (const Block &b : blocks) if (same(b.name, name)) return b.read;
	return nullptr;
}

// The last line of a table has no name. If it has a function, that one takes all fields that are not in the table, and gets their name.
INIFieldParseProc findField(const FieldParse *field, const char *name, int &offset, const void *&data)
{
	while (field->token && !same(field->token, name)) ++field;
	offset = field->offset;
	data = field->token ? field->userData : name;
	return field->parse;
}

thread_local char *s_rest = nullptr; // behind the word that was read last; nullptr: the line is at its end
thread_local Xfer *s_xfer = nullptr; // for the checksum of all rules
char s_noText[1] = {};

char *nextWord(char *&rest, const char *seps)
{
	const auto splits = [seps](char c)
	{
		if ((unsigned char)c > '=') return false; // no separator lies behind it
		for (const char *s = seps; *s; ++s) if (*s == c) return true;
		return false;
	};
	if (!rest) return nullptr;
	while (*rest && splits(*rest)) ++rest;
	if (!*rest) { rest = nullptr; return nullptr; }
	char *const word = rest;
	while (*rest && !splits(*rest)) ++rest;
	if (*rest) *rest++ = 0; else rest = nullptr;
	return word;
}
}

char *&INI::rest() { return s_rest; }

INI::INI() : m_filename("None"), m_line(s_noText) {}

// Name.ini and all INI files in the folder Name
UnsignedInt INI::loadFileDirectory(AsciiString name, INILoadType loadType, Xfer *xfer, LoadFlags flags)
{
	if (files::mode == files::OLD) return oldLoadFileDirectory(name, loadType, xfer, flags);
	AsciiString folder = name, file = name;
	if (name.endsWithNoCase(".ini")) folder.truncateBy(4);
	else file.concat(".ini");

	UnsignedInt n = 0;
	if (TheFileSystem->doesFileExist(file.str())) n += load(file, loadType, xfer);
	n += loadDirectory(folder, loadType, xfer, flags & ~LoadFlags_ExpectFileFound);
	if ((flags & LoadFlags_ExpectFileFound) && n == 0)
	{
		fprintf(stderr, "[INI] ERROR: no files for '%s'\n", name.str());
		throw INI_CANT_OPEN_FILE;
	}
	return n;
}

// First the files of the folder itself, then those of its subfolders, each sorted by name: the same order on all computers.
UnsignedInt INI::loadDirectory(AsciiString folder, INILoadType loadType, Xfer *xfer, LoadFlags flags)
{
	if (files::mode == files::OLD) return oldLoadDirectory(folder, loadType, xfer, flags);
	if (folder.isEmpty()) throw INI_INVALID_DIRECTORY;
	folder.concat('\\');
	FilenameList names;
	TheFileSystem->getFileListInDirectory(folder, "*.ini", names, (flags & LoadFlags_SearchSubDirs) != 0);
	UnsignedInt n = 0;
	for (const bool inSubfolder : {false, true})
		for (const AsciiString &name : names)
			if ((getFirstPathSeparator(name.str() + folder.getLength()) != nullptr) == inSubfolder) n += load(name, loadType, xfer);
	if ((flags & LoadFlags_ExpectFileFound) && n == 0) throw INI_CANT_OPEN_FILE;
	return n;
}

UnsignedInt INI::load(AsciiString name, INILoadType loadType, Xfer *xfer)
{
	if (files::mode == files::OLD) return oldLoad(name, loadType, xfer);

	setFPMode(); // so that numbers are read in the same way everywhere
	s_xfer = xfer;
	if (m_text) throw INI_FILE_ALREADY_OPEN;
	File *file = TheFileSystem->openFile(name.str(), File::READ);
	if (!file) throw INI_CANT_OPEN_FILE;
	m_at = 0;
	m_size = file->size();
	m_text = file->readEntireAndClose();
	m_filename = name;
	m_loadType = loadType;
	if (files::mode == files::COMPARE)
	{
		m_readBuffer = new char[m_size + 1];
		memcpy(m_readBuffer, m_text, m_size);
		m_readBufferNext = 0;
		m_readBufferUsed = m_size;
		m_oldEndOfFile = FALSE;
	}

	const auto close = [this]
	{
		delete[] m_text;
		delete[] m_readBuffer;
		m_text = m_readBuffer = nullptr;
		m_line = s_noText;
		m_filename = "None";
		m_loadType = INI_LOAD_INVALID;
		m_lineNum = 0;
		m_endOfFile = FALSE;
		s_xfer = nullptr;
	};
	try
	{
		while (!m_endOfFile)
		{
			readLine();
			const char *word = firstWord();
			if (!word) continue;
			const INIBlockParse read = findBlock(word);
			if (files::mode == files::COMPARE) { ++files::compared[files::NAMES]; if (read != oldFindBlock(word)) files::differs("block %s", word); }
			if (!read)
			{
				fprintf(stderr, "[INI] ERROR: unknown block '%s' in line %u of '%s'\n", word, m_lineNum, name.str());
				throw INI_UNKNOWN_TOKEN;
			}
			const std::string block = word;
			const UnsignedInt line = m_lineNum;
			try { read(this); }
			catch (const INIException &) { throw; } // it names the field
			catch (...)
			{
				char text[1024];
				snprintf(text, sizeof(text), "Error parsing INI file '%s' (block '%s' in line %u)\n", name.str(), block.c_str(), line);
				throw INIException(text);
			}
		}
	}
	catch (...)
	{
		fprintf(stderr, "[INI] ERROR in '%s', line %u\n", name.str(), m_lineNum);
		if (files::mode == files::COMPARE) files::report();
		close();
		throw;
	}
	close();
	return 1;
}

// A line ends at its line end, at a comment or after 1028 characters; what is behind them is then the next line.
void INI::readLine()
{
	if (files::mode == files::OLD) { oldReadLine(); return; }

	m_line = s_noText;
	m_lineLength = 0;
	if (!m_endOfFile)
	{
		char *const line = m_text + m_at;
		const unsigned most = std::min<unsigned>(m_size - m_at, INI_MAX_CHARS_PER_LINE);
		unsigned n = 0, length = ~0u;
		for (; n < most && line[n] != '\n'; ++n)
		{
			char &c = line[n];
			if ((unsigned char)c >= 32 && c != ';') continue;
			if (c != ';' && c != 0) { c = ' '; continue; }
			length = n;
			const void *end = memchr(line + n, '\n', most - n);
			n = end ? (unsigned)((const char *)end - line) : most;
			break;
		}
		const bool ended = n < most;
		m_lineLength = std::min(length, n);
		m_at += ended ? n + 1 : n;
		if (ended || length != ~0u) m_line = line;
		else // there is no room for the zero
		{
			memcpy(m_longLine, line, m_lineLength);
			m_line = m_longLine;
		}
		m_line[m_lineLength] = 0;
		m_endOfFile = !ended && n < INI_MAX_CHARS_PER_LINE;
		++m_lineNum;
	}
	if (s_xfer) s_xfer->xferUser(m_line, m_lineLength);
	if (files::mode == files::COMPARE)
	{
		++files::compared[files::LINES];
		const Bool end = m_endOfFile;
		const UnsignedInt number = m_lineNum;
		m_endOfFile = m_oldEndOfFile;
		if (!end || !m_oldEndOfFile) --m_lineNum;
		oldReadLine();
		m_oldEndOfFile = m_endOfFile;
		if (strcmp(m_buffer, m_line) != 0 || strlen(m_line) != m_lineLength || end != m_oldEndOfFile || number != m_lineNum || m_at != m_readBufferNext)
			files::differs("line %u of %s: old '%s', new '%s'", number, m_filename.str(), m_buffer, m_line);
	}
}

const char *INI::firstWord()
{
	const char *word = nextWord(s_rest = m_line, getSeps());
	if (files::mode == files::COMPARE) files::sameWord(word, strtok(m_buffer, getSeps()));
	return word;
}

const char *INI::getNextTokenOrNull(const char *seps)
{
	if (files::mode == files::OLD) return strtok(nullptr, seps);
	const char *word = nextWord(s_rest, seps);
	if (files::mode == files::COMPARE && !files::replaying) files::sameWord(word, strtok(nullptr, seps));
	return word;
}

const char *INI::getNextToken(const char *seps)
{
	const char *word = getNextTokenOrNull(seps);
	if (!word) throw INI_INVALID_DATA;
	return word;
}

const char *INI::getNextSubToken(const char *expected)
{
	if (stricmp(getNextToken(getSepsColon()), expected) != 0) throw INI_INVALID_DATA;
	return getNextToken(getSepsColon());
}

void MultiIniFieldParse::add(const FieldParse *f, UnsignedInt offset)
{
	if (m_count == MAX_MULTI_FIELDS) throw ERROR_BUG;
	m_fieldParse[m_count] = f;
	m_extraOffset[m_count++] = offset;
}

void INI::initFromINI(void *what, const FieldParse *table)
{
	MultiIniFieldParse tables;
	tables.add(table);
	initFromINIMulti(what, tables);
}

void INI::initFromINIMultiProc(void *what, BuildMultiIniFieldProc addTables)
{
	MultiIniFieldParse tables;
	addTables(tables);
	initFromINIMulti(what, tables);
}

// Reads the fields of a block up to its End. A field that is in no table is left out.
void INI::initFromINIMulti(void *what, const MultiIniFieldParse &tables)
{
	if (files::mode == files::OLD) { oldInitFromINIMulti(what, tables); return; }
	if (!what) throw INI_INVALID_PARAMS;
	for (;;)
	{
		readLine();
		if (const char *name = firstWord())
		{
			if (stricmp(name, getEndToken()) == 0) return;
			for (Int i = 0; i < tables.getCount(); ++i)
			{
				int offset = 0;
				const void *data = nullptr;
				const INIFieldParseProc read = findField(tables.getNthFieldParse(i), name, offset, data);
				if (files::mode == files::COMPARE)
				{
					++files::compared[files::NAMES];
					int oldOffset = 0;
					const void *oldData = nullptr;
					const INIFieldParseProc old = oldFindField(tables.getNthFieldParse(i), name, oldOffset, oldData);
					if (read != old || (read && (offset != oldOffset || data != oldData))) files::differs("field %s", name);
				}
				if (!read) continue;
				try { read(this, what, (char *)what + offset + tables.getNthExtraOffset(i), data); }
				catch (const INIException &) { throw; } // the innermost one says the most
				catch (...)
				{
					char text[1024];
					snprintf(text, sizeof(text), "[LINE: %u - FILE: '%s'] Error reading field '%s'\n", getLineNum(), getFilename().str(), name);
					throw INIException(text);
				}
				break;
			}
		}
		if (m_endOfFile) throw INI_MISSING_END_TOKEN;
	}
}

// Whether a line is "type name"
Bool INI::isDeclarationOfType(AsciiString type, AsciiString name, char *line)
{
	if (!line || type.isEmpty() || name.isEmpty()) return FALSE;
	const auto skip = [&line] { while (isspace((unsigned char)*line)) ++line; };
	skip();
	if (strnicmp(line, type.str(), type.getLength()) != 0) return FALSE;
	line += type.getLength();
	if (!isspace((unsigned char)*line)) return FALSE;
	skip();
	if (strnicmp(line, name.str(), name.getLength()) != 0) return FALSE;
	line += name.getLength();
	skip();
	return *line == 0;
}

// Whether a line is "End". One without anything behind it, not even a line end, does not count, as in EA's code.
Bool INI::isEndOfBlock(char *line)
{
	if (!line) return FALSE;
	while (isspace((unsigned char)*line)) ++line;
	if (strnicmp(line, "End", 3) != 0 || line[3] == 0) return FALSE;
	for (line += 3; *line; ++line) if (!isspace((unsigned char)*line)) return FALSE;
	return TRUE;
}
