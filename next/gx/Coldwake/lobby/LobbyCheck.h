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

// Small helpers of the lobby, and its check of the settings text.
#pragma once

#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"

namespace lobby
{
UnsignedInt sumOfMapName(const AsciiString &map);
UnicodeString missingMap(const AsciiString &map, const UnicodeString *who); // who: null for this player

// ZHE_LOBBY_CHECK=<number of texts>: makes up settings, writes and reads them, damages the texts and reads those too. Prints
// "LOBBY CHECK ..." and ends the program: 0 all well, 9 a difference. With ZHE_COMPARE=lobby the old code reads the same texts.
// ZHE_LOBBY_TEXTS=<file>: also reads its lines, texts from recordings for example.
void check();
}
