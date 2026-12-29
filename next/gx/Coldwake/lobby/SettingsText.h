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

// Coldwake: the settings of a match as text, for example
//   US=1;M=07maps/twilight flame;MC=1A2B3C4D;MS=123456;SD=99;C=200;SR=0;SC=10000;O=N;S=HName,7F000001,8088,TT,-1,3,-1,0,1:CH,-1,-1,-1,-1:O:X:X:X:X:X:;
// The lobby sends it, recordings, the skirmish menu's preferences and match.cfg store it: old texts must stay readable, and a
// text written now must be readable by the original game. Derived from EA's GameInfo.cpp, with the fixes of the community.
//
// ZHE_OLD=lobby uses the old code. ZHE_COMPARE=lobby lets both answer and ends the program at the first difference.
#pragma once

#include "Common/AsciiString.h"
#include "Common/GameCommon.h"

class GameInfo;

namespace lobby
{
enum Mode { OURS, OLD, COMPARE };
extern const Mode mode;

enum Source { STORED, NETWORK }; // a text from the network must also make sense and must not be able to do harm

AsciiString write(const GameInfo &settings);                                       // empty: does not fit into a message
Bool read(GameInfo *into, const AsciiString &text, Int stepsPerSecond, Source from); // false: nothing was changed; into may be null

// One number for everything that the start of a match depends on: equal numbers, equal matches.
UnsignedInt sumOf(const GameInfo &settings);

Bool isPlayable(Int army);                      // by chance, only watching, or an army that can start
Bool readNumber(const char *text, Int &value); // the whole text must be one number
Bool isGoodName(const UnicodeString &name);     // for a player
Bool isGoodMapName(const AsciiString &portable); // as sent: "maps/name" or "userdata/maps/name"
}

// EA's versions, for ZHE_OLD and ZHE_COMPARE. In GameInfo.cpp.
AsciiString oldGameInfoToAsciiString(const GameInfo *game);
Bool oldParseAsciiStringToGameInfo(GameInfo *game, AsciiString options, Int simulationRate);
