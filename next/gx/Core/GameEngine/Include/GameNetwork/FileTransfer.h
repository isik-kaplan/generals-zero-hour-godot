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
// FILE: FileTransfer.h
// Author: Matthew D. Campbell, December 2002
// Description: File Transfer wrapper using TheNetwork
///////////////////////////////////////////////////////////////////////////////////////

#pragma once

class GameInfo;

// Convenience functions
AsciiString GetBasePathFromPath( AsciiString path );
AsciiString GetBaseFileFromFile( AsciiString fname );
AsciiString GetPreviewFromMap( AsciiString path );
AsciiString GetINIFromMap( const AsciiString &path );
AsciiString GetStrFileFromMap( const AsciiString &path );
AsciiString GetSoloINIFromMap( const AsciiString &path );

// What a transferred file may be, for every way that it can arrive
Bool hasValidTransferFileExtension(const AsciiString &filePath);
Bool hasValidTransferFileContent(const AsciiString &filePath, const UnsignedByte *data, UnsignedInt dataSize);

// What stands in the way of sending the rules of a map (map.ini, solo.ini), or of using them if they came from another player. Empty if nothing does.
AsciiString WhyMapRulesDoNotFit(const AsciiString &map);
// Says why a match ended whose received rules cannot be used.
void ShowMapRulesUnusable(const AsciiString &why);
// FALSE for a map whose rules cannot be sent: whoever lacks it, or has it with other rules, has to get it elsewhere.
Bool CanSendMap(const GameInfo *game);
// The line for the lobby in that case. An empty name means the player himself.
UnicodeString MapRulesDifferText(const UnicodeString &player, const UnicodeString &map, const GameInfo *game);

// The meat of file (map) transfers
Bool DoAnyMapTransfers(GameInfo *game);
