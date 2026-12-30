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

// Coldwake: the files of a map, and how players get the ones they do not have. Derived from EA's FileTransfer.cpp; how the bytes
// travel is ours (net/match_host).
#pragma once

#include "GameNetwork/FileTransfer.h"

namespace lobby
{
Int filesBeside(const AsciiString &map); // 1 the map, 2 its picture, 4 map.ini, 8 map.str, 16 solo.ini, 32 assetusage.txt, 64 readme.txt

// Where a file that the host announces is written: only the files of the map that is about to be played, never its rules or picture, only in the folder
// of the player's own maps. Everything else gives an empty name.
AsciiString placeForFile(const AsciiString &portable);
}
