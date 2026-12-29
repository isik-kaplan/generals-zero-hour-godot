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
// Coldwake: finding a free place, heights along a line, and the areas with the most value or danger. Derived from EA's PartitionManager.cpp.
#include "PreRTS.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <bit>

namespace nearby
{
// Does this unit stand in the way of the place?
static bool inTheWay(const Object *them, const FindPositionOptions &o)
{
	if (them == o.ignoreObject || them == o.sourceToPathToDest) return false;
#if !RETAIL_COMPATIBLE_CRC
	if (them->isAnyKindOf(o.ignoreKindOfMask)) return false;
#endif
	if (!o.relationshipObject) return true;
	const bool enemy = o.relationshipObject->getRelationship(them) == ENEMIES;
	if ((o.flags & (enemy ? FPF_IGNORE_ENEMY_UNITS : FPF_IGNORE_ALLY_OR_NEUTRAL_UNITS)) && (them->isKindOf(KINDOF_INFANTRY) || them->isKindOf(KINDOF_VEHICLE))) return false;
	return !((o.flags & (enemy ? FPF_IGNORE_ENEMY_STRUCTURES : FPF_IGNORE_ALLY_OR_NEUTRAL_STRUCTURES)) && them->isKindOf(KINDOF_STRUCTURE));
}

static bool isPlace(const Coord3D &center, Real away, Real angle, const FindPositionOptions &o, Coord3D &result)
{
	Coord3D p;
	p.x = away * Cos(angle) + center.x;
	p.y = away * Sin(angle) + center.y;
	PathfindLayerEnum layer = LAYER_GROUND;
	if (o.flags & FPF_USE_HIGHEST_LAYER)
	{
		p.z = 99999.0f;
		layer = TheTerrainLogic->getHighestLayerForDestination(&p);
		p.z = TheTerrainLogic->getLayerHeight(p.x, p.y, layer);
		if (layer != LAYER_GROUND) p.z += 1.0f; // a little above the bridge
	}
	else p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);

	const bool ground = layer == LAYER_GROUND;
	if (WWMath::Fabs(p.z - center.z) > o.maxZDelta || (ground && TheTerrainLogic->isCliffCell(p.x, p.y))) return false;

	PathfindCell *const cell = TheAI->pathfinder()->getCell(layer, REAL_TO_INT_FLOOR(p.x / PATHFIND_CELL_SIZE), REAL_TO_INT_FLOOR(p.y / PATHFIND_CELL_SIZE));
	if (!cell || cell->getType() == PathfindCell::CELL_IMPASSABLE) return false;
	if ((o.flags & FPF_CLEAR_CELLS_ONLY) && cell->getType() != PathfindCell::CELL_CLEAR) return false;

	if (!(o.flags & FPF_IGNORE_WATER))
	{
		// EA's code refuses ground under water even if only water is wanted, so that nothing is ever found then. Kept.
		const bool wet = TheTerrainLogic->isUnderwater(p.x, p.y);
		if (((o.flags & FPF_WATER_ONLY) && (!wet || !ground)) || (wet && ground)) return false;
	}

	if (!(o.flags & FPF_IGNORE_ALL_OBJECTS))
	{
		const GeometryInfo point(GEOMETRY_SPHERE, TRUE, 5.0f, 5.0f, 5.0f);
		ObjectIterator *const there = ThePartitionManager->iteratePotentialCollisions(&p, point, angle, true);
		MemoryPoolObjectHolder hold(there);
		for (Object *them = there->first(); them; them = there->next())
			if (inTheWay(them, o)) return false;
	}

	if (const Object *const from = o.sourceToPathToDest) // last, because it costs the most
	{
		const AIUpdateInterface *const ai = from->getAIUpdateInterface();
		if (ai && !TheAI->pathfinder()->clientSafeQuickDoesPathExist(ai->getLocomotorSet(), from->getPosition(), &p)) return false;
	}
	result = p;
	return true;
}

// Rings around the centre, 5 apart; on each ring from the first angle to both sides in turn.
bool findPlace(const Coord3D &center, Real first, const FindPositionOptions &o, Coord3D &result)
{
	const Real apart = 5.0f;
	for (Real away = o.minRadius; away <= o.maxRadius; away += apart)
	{
		const Real step = away == o.minRadius ? TWO_PI : (apart / (away + 1.0f)) * (TWO_PI / 6.0f);
		const Int count = REAL_TO_INT_CEIL((TWO_PI / step) / 2.0f);
		for (Int i = 0; i < count; ++i)
			if (isPlace(center, away, first + step * i, o, result) || (i && isPlace(center, away, first - step * i, o, result))) return true;
	}
	return false;
}

// The lowest and highest ground in the cells on a line (Bresenham's), and where. False: the line is outside the map.
bool Map::heightsAlong(const Coord3D &from, const Coord3D &to, Real *low, Real *high, Coord2D *lowAt, Coord2D *highAt) const
{
	Int x = down((from.x - m_left) * m_inverse), y = down((from.y - m_top) * m_inverse);
	const Int endX = down((to.x - m_left) * m_inverse), endY = down((to.y - m_top) * m_inverse);
	const Int wide = abs(endX - x), tall = abs(endY - y), sideX = endX >= x ? 1 : -1, sideY = endY >= y ? 1 : -1;
	const bool flat = wide >= tall;
	const Int length = flat ? wide : tall, other = flat ? tall : wide;
	bool any = false;
	Int lowest = -1, highest = -1;
	for (Int i = 0, rest = length / 2; i <= length; ++i)
	{
		if ((UnsignedInt)x < (UnsignedInt)m_width && (UnsignedInt)y < (UnsignedInt)m_height)
		{
			const Int cell = y * m_width + x;
			any = true;
			if (low && heights[cell].low < *low) { *low = heights[cell].low; lowest = cell; }
			if (high && heights[cell].high > *high) { *high = heights[cell].high; highest = cell; }
		}
		rest += other;
		const bool aside = rest >= length;
		if (aside) rest -= length;
		if (flat || aside) x += sideX;
		if (!flat || aside) y += sideY;
	}
	const auto center = [this](Int cell, Coord2D *at)
	{
		if (!at || cell < 0) return;
		const Real half = m_cellSize * 0.5f;
		at->x = m_left + (cell % m_width * m_cellSize) + half;
		at->y = m_top + (cell / m_width * m_cellSize) + half;
	};
	center(lowest, lowAt);
	center(highest, highAt);
	return any;
}

UnsignedInt Map::worthOf(bool danger, UnsignedInt players, Int cell) const
{
	UnsignedInt sum = 0;
	for (; players; players &= players - 1) sum += (UnsignedInt)worth(danger, std::countr_zero(players), cell);
	return sum;
}

Int Map::mostWorth(bool danger, UnsignedInt players) const
{
	Int best = -1, most = -1;
	for (Int cell = 0; cell < cells(); ++cell)
		if (const Int sum = (Int)worthOf(danger, players, cell); sum > most) { most = sum; best = cell; }
	return best;
}

// Goes outwards from a place, left, up, right, down of every cell, to the first one with more (or less) than an amount; -1: there is none.
// EA's code did not stop at the lower edge of the map and read whatever came after it in memory. "edge" says that it would have.
Int Map::nearestWorth(bool danger, UnsignedInt players, const Coord3D &from, UnsignedInt amount, bool more, bool &edge) const
{
	edge = false;
	const Int start = cellOf(from.x, from.y);
	if (start < 0) { edge = true; return -1; }
	std::vector<bool> known(m_first.size());
	std::vector<Int> queue{start};
	known[start] = true;
	for (size_t next = 0; next < queue.size(); ++next)
	{
		const Int cell = queue[next], x = cell % m_width, sum = worthOf(danger, players, cell);
		if (more ? (UnsignedInt)sum > amount : (UnsignedInt)sum < amount) return cell;
		const auto add = [&](Int other) { if (!known[other]) { known[other] = true; queue.push_back(other); } };
		if (x > 0) add(cell - 1);
		if (cell >= m_width) add(cell - m_width);
		if (x + 1 < m_width) add(cell + 1);
		if (cell + m_width < cells()) add(cell + m_width);
		else edge = true;
	}
	return -1;
}
}
