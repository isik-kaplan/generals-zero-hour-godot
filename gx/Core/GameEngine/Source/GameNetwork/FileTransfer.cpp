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

///////////////////////////////////////////////////////////////////////////////////////
// FILE: FileTransfer.cpp
// Author: Matthew D. Campbell, December 2002
// Description: File Transfer wrapper using TheNetwork
///////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/file.h"
#include "Common/FileSystem.h"
#include "GameClient/GameText.h"
#include "Common/HostApp.h"
#include "GameClient/LoadScreen.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Shell.h"
#include "GameNetwork/FileTransfer.h"
#include "GameNetwork/MapRulesCheck.h"
#include "GameNetwork/networkutil.h"

#include <Utility/algorithm_adapter.h>

//-------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------

static Bool doFileTransfer( AsciiString filename, MapTransferLoadScreen *ls, Int mask )
{
	Bool fileTransferDone = FALSE;
	Int fileTransferPercent = 0;
	Int i;

	if (mask)
	{
		ls->setCurrentFilename(filename);
		UnsignedInt startTime = timeGetTime();
		const Int timeoutPeriod = 2*60*1000;
		ls->processTimeout(timeoutPeriod/1000);

		ls->update(0);
		fileTransferDone = FALSE;
		fileTransferPercent = 0;

		UnsignedShort fileCommandID = 0;
		Bool sentFile = FALSE;
		if (TheGameInfo->amIHost())
		{
			Sleep(500);
			fileCommandID = TheNetwork->sendFileAnnounce(filename, mask);
		}
		else
		{
			sentFile = TRUE;
		}

		DEBUG_LOG(("Starting file transfer loop"));

		while (!fileTransferDone)
		{
			if (!sentFile && TheNetwork->areAllQueuesEmpty())
			{
				TheNetwork->sendFile(filename, mask, fileCommandID);
				sentFile = TRUE;
			}

			// get the progress for each player, and take the min for our overall progress
			fileTransferDone = TRUE;
			fileTransferPercent = 100;
			for (i=1; i<MAX_SLOTS; ++i)
			{
				if (TheGameInfo->getConstSlot(i)->isHuman() && !TheGameInfo->getConstSlot(i)->hasMap())
				{
					Int slotTransferPercent = TheNetwork->getFileTransferProgress(i, filename);
					fileTransferPercent = std::min(slotTransferPercent, fileTransferPercent);

					if (slotTransferPercent == 0)
						ls->processProgress(i, slotTransferPercent, "MapTransfer:Preparing");
					else if (slotTransferPercent < 100)
						ls->processProgress(i, slotTransferPercent, "MapTransfer:Recieving");
					else
						ls->processProgress(i, slotTransferPercent, "MapTransfer:Done");
				}
			}
			if (fileTransferPercent < 100)
			{
				fileTransferDone = FALSE;
				if (fileTransferPercent == 0)
					ls->processProgress(0, fileTransferPercent, "MapTransfer:Preparing");
				else
					ls->processProgress(0, fileTransferPercent, "MapTransfer:Sending");
			}
			else
			{
				DEBUG_LOG(("File transfer is 100%%!"));
				ls->processProgress(0, fileTransferPercent, "MapTransfer:Done");
			}

			Int now = timeGetTime();
			if (now > startTime + timeoutPeriod) // bail if we don't finish in a reasonable amount of time
			{
				DEBUG_LOG(("Timing out file transfer"));
				break;
			}
			else
			{
				ls->processTimeout((startTime + timeoutPeriod - now)/1000);
			}

			ls->update(fileTransferPercent);
		}

		if (!fileTransferDone)
		{
			return FALSE;
		}
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------

AsciiString GetBasePathFromPath( AsciiString path )
{
	const char *s = getLastPathSeparator(path.str());
	if (s)
	{
		return AsciiString(path.str(), s - path.str());
	}
	return AsciiString::TheEmptyString;
}

AsciiString GetBaseFileFromFile( AsciiString fname )
{
	const char *s = getExtension(fname.str());
	if (s)
	{
		return AsciiString(fname.str(), s - fname.str());
	}
	return AsciiString::TheEmptyString;
}

static AsciiString GetFileInMapDirectory( const AsciiString &mapPath, const AsciiString &filename )
{
	const char *file = getFileName(mapPath.str());
	AsciiString path;
	path.set(mapPath.str(), file - mapPath.str());
	path.concat(filename);
	return path;
}

AsciiString GetPreviewFromMap( AsciiString path )
{
	FileSystem::removeExtension(path);
	path.concat(".tga");
	return path;
}

AsciiString GetINIFromMap( const AsciiString &path )
{
	return GetFileInMapDirectory(path, "map.ini");
}

AsciiString GetStrFileFromMap( const AsciiString &path )
{
	return GetFileInMapDirectory(path, "map.str");
}

AsciiString GetSoloINIFromMap( const AsciiString &path )
{
	return GetFileInMapDirectory(path, "solo.ini");
}

AsciiString GetAssetUsageFromMap( const AsciiString &path )
{
	return GetFileInMapDirectory(path, "assetusage.txt");
}

AsciiString GetReadmeFromMap( const AsciiString &path )
{
	return GetFileInMapDirectory(path, "readme.txt");
}

//-------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------

Bool CanSendMap(const GameInfo *game)
{
	return !(game->getMapContentsMask() & 128);
}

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

Bool DoAnyMapTransfers(GameInfo *game)
{
	TheGameInfo = game;
	Int mask = 0;
	Int i=0;
	for (i=1; i<MAX_SLOTS; ++i)
	{
		if (TheGameInfo->getConstSlot(i)->isHuman() && !TheGameInfo->getConstSlot(i)->hasMap())
		{
			DEBUG_LOG(("Adding player %d to transfer mask", i));
			mask |= (1<<i);
		}
	}
	if (!mask)
		return TRUE;

	// Coldwake: rules (map.ini, solo.ini) of a stranger's map have to pass MapRulesFit. Without its rules such a map would play differently,
	// so everybody goes back to the lobby.
	if (!CanSendMap(game))
		return FALSE;

	TheShell->hideShell();
	MapTransferLoadScreen *ls = NEW MapTransferLoadScreen;
	ls->init(TheGameInfo);
	Bool ok = TRUE;
	if (TheGameInfo->getMapContentsMask() & 2)
		ok = doFileTransfer(GetPreviewFromMap(game->getMap()), ls, mask);
	if (ok && TheGameInfo->getMapContentsMask() & 4)
		ok = doFileTransfer(GetINIFromMap(game->getMap()), ls, mask);
	if (ok && TheGameInfo->getMapContentsMask() & 16)
		ok = doFileTransfer(GetSoloINIFromMap(game->getMap()), ls, mask);
	if (ok && TheGameInfo->getMapContentsMask() & 8)
		ok = doFileTransfer(GetStrFileFromMap(game->getMap()), ls, mask);
	if (ok)
		ok = doFileTransfer(game->getMap(), ls, mask);
	delete ls;
	ls = nullptr;
	if (!ok)
		TheShell->showShell();
	return ok;
}
