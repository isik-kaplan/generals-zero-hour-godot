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

// The files of a map. See MapFiles.h.

#include "PreRTS.h"
#include "lobby/MapFiles.h"
#include "lobby/SettingsText.h"

#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/HostApp.h"
#include "GameClient/GameText.h"
#include "GameClient/LoadScreen.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Shell.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/MapRulesCheck.h"
#include "GameNetwork/networkutil.h"
#include "Lib/PathUtil.h"
#include "WWLib/TARGA.h"

#include <cstring>

// ---- names

static AsciiString besideMap(const AsciiString &map, const char *file)
{
	AsciiString path;
	path.set(map.str(), (Int)(getFileName(map.str()) - map.str()));
	path.concat(file);
	return path;
}

AsciiString GetBasePathFromPath(AsciiString path)
{
	const char *end = getLastPathSeparator(path.str());
	return end ? AsciiString(path.str(), (int)(end - path.str())) : AsciiString::TheEmptyString;
}

AsciiString GetBaseFileFromFile(AsciiString fname)
{
	const char *end = getExtension(fname.str());
	return end ? AsciiString(fname.str(), (int)(end - fname.str())) : AsciiString::TheEmptyString;
}

AsciiString GetPreviewFromMap(AsciiString path)
{
	FileSystem::removeExtension(path);
	path.concat(".tga");
	return path;
}

AsciiString GetINIFromMap(const AsciiString &path) { return besideMap(path, "map.ini"); }
AsciiString GetStrFileFromMap(const AsciiString &path) { return besideMap(path, "map.str"); }
AsciiString GetSoloINIFromMap(const AsciiString &path) { return besideMap(path, "solo.ini"); }

// Rules (map.ini, solo.ini) of a stranger's map have to pass MapRulesFit. Without its rules such a map would play differently, so if they do not,
// whoever lacks it has to get it elsewhere.
enum { RULES = 4 | 16, RULES_STAY = 128 }; // of filesBeside()

Bool CanSendMap(const GameInfo *game) { return !(game->getMapContentsMask() & RULES_STAY); }

AsciiString WhyMapRulesDoNotFit(const AsciiString &map)
{
	for (const AsciiString &path : { GetINIFromMap(map), GetSoloINIFromMap(map) })
	{
		File *file = TheFileSystem->doesFileExist(path.str()) ? TheFileSystem->openFile(path.str(), File::READ | File::BINARY) : nullptr;
		if (!file)
			continue;
		const Int size = file->size();
		char *text = file->readEntireAndClose();
		std::string why;
		const Bool fits = MapRulesFit(text, size, why);
		delete[] text;
		if (!fits)
			return AsciiString((std::string(getFileName(path.str())) + ", " + why).c_str());
	}
	return AsciiString::TheEmptyString;
}

void ShowMapRulesUnusable(const AsciiString &why)
{
	fprintf(stderr, "ZHE the rules of the received map cannot be used: %s\n", why.str());
	if (!interfaceIsOff(TheGlobalData->m_headless))
		MessageBoxOk(TheGameText->FETCH_OR_SUBSTITUTE("GUI:MapRulesUnusableTitle", L"MATCH ENDED"),
			TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:MapRulesUnusable", L"The rules (map.ini) that came with this map cannot be used: %hs.", why.str()), nullptr);
}

UnicodeString MapRulesDifferText(const UnicodeString &player, const UnicodeString &map, const GameInfo *game)
{
	if (game->amIHost()) // only the host has the file and can say what it is
		return TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:HostMapRulesDiffer", L"%ls does not have your version of the map \"%ls\". It has rules of its own that cannot be sent: %hs", player.str(), map.str(), WhyMapRulesDoNotFit(game->getMap()).str());
	if (player.isEmpty())
		return TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:LocalPlayerMapRulesDiffer", L"You need the same version of the map \"%ls\" as the host. It has rules of its own (map.ini) that cannot be sent.", map.str());
	return TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:PlayerMapRulesDiffer", L"%ls does not have the host's version of the map \"%ls\". It has rules of its own (map.ini) that cannot be sent.", player.str(), map.str());
}

// In the order in which they are sent. The map comes last: who has it has everything.
static AsciiString mapFile(const AsciiString &map, Int number)
{
	switch (number)
	{
	case 0: return GetPreviewFromMap(map);
	case 1: return GetINIFromMap(map);
	case 2: return GetStrFileFromMap(map);
	case 3: return GetSoloINIFromMap(map);
	default: return map;
	}
}
static const Int kFiles = 5;

Int lobby::filesBeside(const AsciiString &map)
{
	Int found = 1;
	for (Int i = 0; i < kFiles - 1; ++i)
		if (TheFileSystem->doesFileExist(mapFile(map, i).str()))
			found |= 2 << i;
	if (found & 2)
	{
		const AsciiString picture = GetPreviewFromMap(map);
		File *file = TheFileSystem->openFile(picture.str(), File::READ | File::BINARY);
		const Int size = file ? file->size() : 0;
		char *data = file ? file->readEntireAndClose() : nullptr;
		if (!data || !hasValidTransferFileContent(picture, reinterpret_cast<const UnsignedByte *>(data), size))
			found &= ~2;
		delete[] data;
	}
	if ((found & RULES) && !WhyMapRulesDoNotFit(map).isEmpty())
		found |= RULES_STAY;
	return found;
}

static Bool isPlayersOwn(const AsciiString &portable) { return portable.startsWithNoCase("UserData\\Maps\\"); }

AsciiString lobby::placeForFile(const AsciiString &portable)
{
	if (!TheGameInfo || !isPlayersOwn(portable) || !isGoodMapName(portable))
		return AsciiString::TheEmptyString;
	for (Int i = 0; i < kFiles; ++i)
	{
		const AsciiString path = mapFile(TheGameInfo->getMap(), i);
		if (TheGameState->realMapPathToPortableMapPath(path).compareNoCase(portable) == 0) // which file it is comes from the host, never the place
			return path.startsWithNoCase(getReceivedMapDir().str()) ? path : AsciiString::TheEmptyString;
	}
	return AsciiString::TheEmptyString;
}

// ---- contents

struct FileKind
{
	const char *ending;
	UnsignedInt most; // bytes
};
static const FileKind kinds[] = { { ".map", 5 << 20 }, { ".ini", 2 << 20 }, { ".str", 512 << 10 }, { ".txt", 1 << 20 }, { ".tga", 2 << 20 }, { ".wak", 128 << 10 } };

static const FileKind *kindOf(const AsciiString &path)
{
	const char *ending = strrchr(path.str(), '.');
	for (const FileKind &kind : kinds)
		if (ending && stricmp(ending, kind.ending) == 0)
			return &kind;
	return nullptr;
}

Bool hasValidTransferFileExtension(const AsciiString &filePath)
{
	return kindOf(filePath) != nullptr;
}

Bool hasValidTransferFileContent(const AsciiString &filePath, const UnsignedByte *data, UnsignedInt dataSize)
{
	const FileKind *kind = kindOf(filePath);
	if (!kind || dataSize > kind->most)
		return false;
	if (stricmp(kind->ending, ".ini") == 0)
	{
		std::string why;
		return MapRulesFit(reinterpret_cast<const char *>(data), dataSize, why);
	}
	if (stricmp(kind->ending, ".tga") == 0)
	{
		TGA2Footer end;
		if (dataSize < sizeof(TGAHeader) + sizeof(end))
			return false;
		memcpy(&end, data + dataSize - sizeof(end), sizeof(end));
		// Only the plain form that nearly all maps have: no comment, no palette, not packed, 24 or 32 bits, all points there.
		const UnsignedInt width = data[12] | data[13] << 8, height = data[14] | data[15] << 8, bits = data[16];
		return memcmp(end.Signature, TGA2_SIGNATURE, sizeof(end.Signature)) == 0 && end.RsvdChar == '.' && end.BZST == 0
			&& data[0] == 0 && data[1] == 0 && data[2] == 2 && (bits == 24 || bits == 32) && width && height && width <= 512 && height <= 512
			&& dataSize >= sizeof(TGAHeader) + width * height * (bits / 8) + sizeof(end);
	}
	return true;
}

// ---- before the match: the host hands out one file after the other, everybody watches until all have it

static Bool handOut(const AsciiString &file, MapTransferLoadScreen &screen, Int to)
{
	const UnsignedInt start = timeGetTime(), limit = 2 * 60 * 1000;
	screen.setCurrentFilename(file);
	screen.processTimeout(limit / 1000);
	screen.update(0);
	Bool send = TheGameInfo->amIHost();
	UnsignedShort number = 0;
	if (send)
	{
		Sleep(500); // the others need a moment to get here
		number = TheNetwork->sendFileAnnounce(file, to);
	}
	for (;;)
	{
		if (send && TheNetwork->areAllQueuesEmpty())
		{
			TheNetwork->sendFile(file, to, number);
			send = false;
		}
		Int least = 100;
		for (Int i = 1; i < MAX_SLOTS; ++i)
		{
			if (!(to >> i & 1))
				continue;
			const Int percent = TheNetwork->getFileTransferProgress(i, file);
			least = std::min(least, percent);
			screen.processProgress(i, percent, percent <= 0 ? "MapTransfer:Preparing" : percent < 100 ? "MapTransfer:Recieving" : "MapTransfer:Done");
		}
		screen.processProgress(0, least, least <= 0 ? "MapTransfer:Preparing" : least < 100 ? "MapTransfer:Sending" : "MapTransfer:Done");
		const UnsignedInt passed = timeGetTime() - start;
		if (passed <= limit)
			screen.processTimeout((limit - passed) / 1000);
		screen.update(least);
		if (least >= 100)
			return true;
		if (passed > limit)
			return false;
	}
}

Bool DoAnyMapTransfers(GameInfo *game)
{
	TheGameInfo = game;
	Int to = 0;
	for (Int i = 1; i < MAX_SLOTS; ++i)
		if (game->getConstSlot(i)->isHuman() && !game->getConstSlot(i)->hasMap())
			to |= 1 << i;
	if (!to)
		return true;
	if (!isPlayersOwn(TheGameState->realMapPathToPortableMapPath(game->getMap())))
		return false; // the maps of the game itself are not handed around
	if (!CanSendMap(game))
		return false; // everybody goes back to the lobby

	TheShell->hideShell();
	MapTransferLoadScreen *screen = NEW MapTransferLoadScreen;
	screen->init(game);
	Bool ok = true;
	for (Int i = 0; ok && i < kFiles; ++i)
		if (i == kFiles - 1 || game->getMapContentsMask() >> (i + 1) & 1)
			ok = handOut(mapFile(game->getMap(), i), *screen, to);
	delete screen;
	if (!ok)
		TheShell->showShell();
	return ok;
}
