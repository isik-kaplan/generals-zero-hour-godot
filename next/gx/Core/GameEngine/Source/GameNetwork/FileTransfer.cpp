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

#include "Common/FileSystem.h"
#include "GameClient/GameText.h"
#include "GameClient/LoadScreen.h"
#include "GameClient/Shell.h"
#include "GameNetwork/FileTransfer.h"
#include "GameNetwork/networkutil.h"

#include "WWLib/TARGA.h"

#include <Utility/algorithm_adapter.h>

Bool hasValidTransferFileExtension(const AsciiString& filePath)
{
	static const char* const validExtensions[] = {
		"map",
		"ini",
		"str",
		"wak",
		"tga",
		"txt"
	};

	const char* fileExt = strrchr(filePath.str(), '.');

	if (fileExt == nullptr || fileExt[1] == '\0')
	{
		return false;
	}

	fileExt++;

	for (Int i = 0; i < ARRAY_SIZE(validExtensions); ++i)
	{
		if (stricmp(fileExt, validExtensions[i]) == 0)
		{
			return true;
		}
	}

	return false;
}

enum TransferFileType
{
	TransferFileType_Invalid = -1,
	TransferFileType_Map,
	TransferFileType_Ini,
	TransferFileType_Str,
	TransferFileType_Txt,
	TransferFileType_Tga,
	TransferFileType_Wak,
	TransferFileType_Count
};

struct TransferFileRule
{
	const char* ext;
	UnsignedInt maxSize;
};

static const TransferFileRule transferFileRules[] =
{
	{ ".map", 5 * 1024 * 1024 },
	{ ".ini", 2 * 1024 * 1024 },
	{ ".str", 512 * 1024 },
	{ ".txt", 1 * 1024 * 1024 },
	{ ".tga", 2 * 1024 * 1024 },
	{ ".wak", 128 * 1024 },
};
static_assert(ARRAY_SIZE(transferFileRules) == TransferFileType_Count, "Incorrect array size");

static TransferFileType getTransferFileType(const char* extension)
{
	for (Int i = 0; i < TransferFileType_Count; ++i)
	{
		if (stricmp(extension, transferFileRules[i].ext) == 0)
		{
			return static_cast<TransferFileType>(i);
		}
	}
	return TransferFileType_Invalid;
}

Bool hasValidTransferFileContent(const AsciiString& filePath, const UnsignedByte* data, UnsignedInt dataSize)
{
	const char* fileExt = strrchr(filePath.str(), '.');
	if (fileExt == nullptr)
	{
		DEBUG_LOG(("File '%s' has no extension for content validation.", filePath.str()));
		return false;
	}

	const TransferFileType fileType = getTransferFileType(fileExt);
	if (fileType == TransferFileType_Invalid)
	{
		DEBUG_LOG(("File '%s' has unrecognized extension '%s' for content validation.", filePath.str(), fileExt));
		return false;
	}

	// Check size limit
	const TransferFileRule& rule = transferFileRules[fileType];
	if (dataSize > rule.maxSize)
	{
		DEBUG_LOG(("File '%s' exceeds maximum size (%u bytes, limit %u bytes).", filePath.str(), dataSize, rule.maxSize));
		return false;
	}

	// Extension-specific content validation
	switch (fileType)
	{
	case TransferFileType_Map:
		break;

	case TransferFileType_Ini:
	{
		for (UnsignedInt i = 0; i < dataSize; ++i)
		{
			if (data[i] == 0)
			{
				DEBUG_LOG(("INI file '%s' contains null bytes (likely binary).", filePath.str()));
				return false;
			}
		}
		break;
	}

	case TransferFileType_Tga:
	{
		if (dataSize < sizeof(TGAHeader) + sizeof(TGA2Footer))
		{
			DEBUG_LOG(("TGA file '%s' is too small to be valid.", filePath.str()));
			return false;
		}
		TGA2Footer footer;
		memcpy(&footer, data + dataSize - sizeof(footer), sizeof(footer));
		const Bool isTGA2 = memcmp(footer.Signature, TGA2_SIGNATURE, sizeof(footer.Signature)) == 0 &&
			footer.RsvdChar == '.' &&
			footer.BZST == '\0';
		if (!isTGA2)
		{
			DEBUG_LOG(("TGA file '%s' is missing TRUEVISION-XFILE footer signature.", filePath.str()));
			return false;
		}
		break;
	}

	default:
	{
		break;
	}
	}

	return true;
}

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
	return !(game->getMapContentsMask() & (4 | 16));
}

UnicodeString MapRulesDifferText(const UnicodeString &player, const UnicodeString &map)
{
	if (player.isEmpty())
		return TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:LocalPlayerMapRulesDiffer", L"You need the same version of the map \"%ls\" as the host. It has rules of its own (map.ini) and cannot be sent.", map.str());
	return TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:PlayerMapRulesDiffer", L"%ls does not have your version of the map \"%ls\". It has rules of its own (map.ini) and cannot be sent.", player.str(), map.str());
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

	// Coldwake: rules (map.ini, solo.ini) and pictures of a stranger's map are not read, because their readers are not proven against damaged files.
	// Without its rules such a map would play differently, so everybody goes back to the lobby.
	if (!CanSendMap(game))
		return FALSE;

	TheShell->hideShell();
	MapTransferLoadScreen *ls = NEW MapTransferLoadScreen;
	ls->init(TheGameInfo);
	Bool ok = TRUE;
	if (TheGameInfo->getMapContentsMask() & 8)
		ok = doFileTransfer(GetStrFileFromMap(game->getMap()), ls, mask);
	if (ok && TheGameInfo->getMapContentsMask() & 32)
		ok = doFileTransfer(GetAssetUsageFromMap(game->getMap()), ls, mask);
	if (ok && TheGameInfo->getMapContentsMask() & 64)
		ok = doFileTransfer(GetReadmeFromMap(game->getMap()), ls, mask);
	if (ok)
		ok = doFileTransfer(game->getMap(), ls, mask);
	delete ls;
	ls = nullptr;
	if (!ok)
		TheShell->showShell();
	return ok;
}
