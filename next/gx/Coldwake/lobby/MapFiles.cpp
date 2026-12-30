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

#include "Common/FileSystem.h"
#include "Common/GameState.h"
#include "GameClient/GameText.h"
#include "GameClient/LoadScreen.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Shell.h"
#include "GameNetwork/GameInfo.h"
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
AsciiString GetAssetUsageFromMap(const AsciiString &path) { return besideMap(path, "assetusage.txt"); }
AsciiString GetReadmeFromMap(const AsciiString &path) { return besideMap(path, "readme.txt"); }

// Rules (map.ini, solo.ini) and pictures of a stranger's map are never fetched, because their readers are not proven against damaged files.
// Without its rules such a map would play differently, so whoever lacks it has to get it elsewhere.
enum { RULES = 4 | 16 }; // of filesBeside()
static Bool isSent(Int number) { return number != 0 && number != 1 && number != 3; }

Bool CanSendMap(const GameInfo *game) { return !(game->getMapContentsMask() & RULES); }

UnicodeString MapRulesDifferText(const UnicodeString &player, const UnicodeString &map)
{
	if (player.isEmpty())
		return TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:LocalPlayerMapRulesDiffer", L"You need the same version of the map \"%ls\" as the host. It has rules of its own (map.ini) and cannot be sent.", map.str());
	return TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:PlayerMapRulesDiffer", L"%ls does not have your version of the map \"%ls\". It has rules of its own (map.ini) and cannot be sent.", player.str(), map.str());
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
	case 4: return GetAssetUsageFromMap(map);
	case 5: return GetReadmeFromMap(map);
	default: return map;
	}
}
static const Int kFiles = 7;

Int lobby::filesBeside(const AsciiString &map)
{
	Int found = 1;
	for (Int i = 0; i < kFiles - 1; ++i)
		if (TheFileSystem->doesFileExist(mapFile(map, i).str()))
			found |= 2 << i;
	return found;
}

static Bool isPlayersOwn(const AsciiString &portable) { return portable.startsWithNoCase("UserData\\Maps\\"); }

AsciiString lobby::placeForFile(const AsciiString &portable)
{
	if (!TheGameInfo || !isPlayersOwn(portable) || !isGoodMapName(portable))
		return AsciiString::TheEmptyString;
	for (Int i = 0; i < kFiles; ++i)
	{
		if (!isSent(i))
			continue;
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
		return !memchr(data, 0, dataSize); // text, not a program
	if (stricmp(kind->ending, ".tga") == 0)
	{
		TGA2Footer end;
		if (dataSize < sizeof(TGAHeader) + sizeof(end))
			return false;
		memcpy(&end, data + dataSize - sizeof(end), sizeof(end));
		return memcmp(end.Signature, TGA2_SIGNATURE, sizeof(end.Signature)) == 0 && end.RsvdChar == '.' && end.BZST == 0;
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
		if (i == kFiles - 1 || (isSent(i) && game->getMapContentsMask() >> (i + 1) & 1))
			ok = handOut(mapFile(game->getMap(), i), *screen, to);
	delete screen;
	if (!ok)
		TheShell->showShell();
	return ok;
}
