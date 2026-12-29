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

// Coldwake: the eight steps to neighbouring cells and what turning costs. Derived from EA's AIPathfind.
#pragma once

#include "Lib/BaseType.h"
#include <cstdint>
#include <cstdlib>

namespace Routes
{
	inline const ICoord2D s_delta[8] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };

	// Directions as numbers, from a cell back to its parent: 4 is "the same place, other layer", 9 is "no parent".
	constexpr uint32_t turnOf(Int dx, Int dy) { return static_cast<uint32_t>((dx + 1) * 3 + dy + 1); }

	// What a change of direction costs.
	struct TurnCosts
	{
		uint8_t cost[10][9];
		constexpr TurnCosts() : cost()
		{
			for (Int a = 0; a < 9; ++a)
				for (Int b = 0; b < 9; ++b)
				{
					const Int dot = (a / 3 - 1) * (b / 3 - 1) + (a % 3 - 1) * (b % 3 - 1);
					cost[a][b] = a == b ? 0 : dot > 0 ? 4 : dot == 0 ? 8 : 16;
				}
		}
	};
	inline constexpr TurnCosts s_turns;

	/// Goes over the cells of a line in the order of Pathfinder::iterateCellsAlongLine: with a cell at the corner of each sideways
	/// step, and one step past the end when a sideways step is due there.
	struct LineWalk
	{
		Int visits, num, den, add, addNow;	///< visits: after the first cell
		Bool alongX;
		Int signX, signY;

		LineWalk(const ICoord2D &from, const ICoord2D &to)
		{
			const Int deltaX = abs(to.x - from.x), deltaY = abs(to.y - from.y);
			signX = to.x >= from.x ? 1 : -1;
			signY = to.y >= from.y ? 1 : -1;
			alongX = deltaX >= deltaY;
			den = alongX ? deltaX : deltaY;
			addNow = add = alongX ? deltaY : deltaX;
			num = den / 2;
			visits = den + add + (num + add >= den ? 1 : 0);
		}
		/// Whether the next step changes x. The other steps change y.
		Bool nextIsX()
		{
			num += addNow;
			const Bool sideways = num >= den;
			num -= sideways ? den : 0;
			addNow = sideways ? 0 : add;
			return sideways != alongX;
		}
	};
}

using namespace Routes;
