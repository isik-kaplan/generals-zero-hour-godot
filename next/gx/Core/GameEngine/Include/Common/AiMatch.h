/*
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

#pragma once

// Runs one AI against AI skirmish without graphics and prints a checksum of the game state at a fixed interval.
// Two runs with the same map, seed and player count must print the same checksums.
struct AiMatchSettings
{
	AiMatchSettings() : seed(1), maxFrames(9000), players(2), crcInterval(100), humans(0), localSlot(0) {}

	AsciiString map; ///< Empty means that no AI match was requested.
	Int seed;
	Int maxFrames;
	Int players;
	Int crcInterval;
	Int humans;    ///< People take the first slots, computer players follow. 0 means an observer in slot 0.
	Int localSlot; ///< Which of the people sits at this machine.
};

extern AiMatchSettings TheAiMatchSettings;

/// Sets up and loads the match. Returns 0 when it is ready for its first normal frame.
Int startAiMatch();
Int orderAiMatch(); // only gives the order to start it, for a program whose main loop is running

Int runAiMatch();
extern void (*TheAiMatchStepDone)(); ///< for tests: called after every step of runAiMatch
void aiMatchCrowd(); // for speed tests, between two steps: see ZHE_CROWD in AiMatch.cpp
