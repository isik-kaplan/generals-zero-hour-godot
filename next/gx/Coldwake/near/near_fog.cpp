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
// Coldwake: fog, and what computer players think of each area. Derived from EA's PartitionManager.cpp.
#include "PreRTS.h"
#include "Common/DiscreteCircle.h"
#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

namespace nearby
{
const Map::Disc &Map::disc(Int radius)
{
	if ((size_t)radius >= m_discs.size()) m_discs.resize(radius + 1);
	Disc &d = m_discs[radius];
	if (d.rows.empty())
	{
		const DiscreteCircle circle(0, 0, radius);
		for (const HorzLine &l : circle.getEdges())
		{
			d.rows.push_back({l.yPos, l.xEnd, nullptr});
			for (Int x = l.xStart; x <= l.xEnd; ++x)
			{
				const Real away = WWMath::Sqrt(WWMath::Pow((Real)x, 2) + WWMath::Pow((Real)l.yPos, 2));
				d.shares.push_back(std::min(std::max(1 - away / (Real)(radius + 1), 0.0f), 1.0f));
			}
		}
		const Real *share = d.shares.data();
		for (Row &r : d.rows) { r.share = share; share += 2 * r.half + 1; }
	}
	return d;
}

void Map::forgetStatus(Int player, Int cell)
{
	for (const Touch *t = m_first[cell]; t; t = t->next) t->who->m_near.status[player] = OBJECTSHROUD_INVALID;
}

void Map::change(Change what, Int player, Int cell, Int n)
{
	Short *const level = &m_level[at(player, 0)], *const hide = &m_hide[at(player, 0)];
	for (const Int end = cell + n; cell < end; ++cell)
	{
		const Short before = level[cell];
		Short now = before;
		switch (what)
		{
			case LOOK: now = std::min(-1, before - 1); break;
			case UNLOOK: now = before == -1 ? std::min<Short>(1, hide[cell]) : before + 1; break;
			case HIDE: ++hide[cell]; if (before == 0) now = 1; break;
			case UNHIDE: --hide[cell]; continue;
		}
		level[cell] = now;
		if (before == now || (before != 0 && before != 1 && now != 0 && now != 1)) continue; // still the same for the player
		forgetStatus(player, cell);
		if (decides() && player == rts::getObservedOrLocalPlayer()->getPlayerIndex())
		{
			TheDisplay->setShroudLevel(cell % m_width, cell / m_width, seen(player, cell));
			TheRadar->setShroudLevel(cell % m_width, cell / m_width, seen(player, cell));
		}
	}
}

void Map::changeDisc(Change what, Int x, Int y, Int radius, UnsignedInt players)
{
	const Disc &d = disc(std::min(radius, 2 * (m_width + m_height))); // more would only hold the whole map again: a map can ask for any range
	for (Int player = ThePlayerList->getPlayerCount(); player-- > 0;)
	{
		if (!(players & ThePlayerList->getNthPlayer(player)->getPlayerMask())) continue;
		for (const Row &r : d.rows)
		{
			const Int x1 = std::max(0, x - r.half), x2 = std::min(m_width - 1, x + r.half);
			if (x1 > x2) continue;
			if ((UnsignedInt)(y + r.y) < (UnsignedInt)m_height) change(what, player, (y + r.y) * m_width + x1, x2 - x1 + 1);
			if (r.y != 0 && (UnsignedInt)(y - r.y) < (UnsignedInt)m_height) change(what, player, (y - r.y) * m_width + x1, x2 - x1 + 1);
		}
	}
}

void Map::addDisc(bool danger, Int x, Int y, Int radius, UnsignedInt amount, UnsignedInt players, Int sign)
{
	const Disc &d = disc(std::min(radius, 2 * (m_width + m_height))); // more would only hold the whole map again: a map can ask for any range
	for (Int player = ThePlayerList->getPlayerCount(); player-- > 0;)
	{
		if (!(players & ThePlayerList->getNthPlayer(player)->getPlayerMask())) continue;
		for (const Row &r : d.rows)
			for (const Int row : {y + r.y, y - r.y})
			{
				if ((UnsignedInt)row < (UnsignedInt)m_height)
				{
					Int *const to = &(danger ? m_danger : m_value)[at(player, row * m_width)];
					const Real *const share = r.share + r.half - x;
					for (Int i = std::max(0, x - r.half), end = std::min(m_width - 1, x + r.half); i <= end; ++i) to[i] += sign * (Int)REAL_TO_UNSIGNEDINT(amount * share[i]);
				}
				if (r.y == 0) break;
			}
	}
}

// Asked rarely and kept until a cell under the unit changes. Also decides whether the player's picture of a building in the fog must be made or dropped.
ObjectShroudStatus Map::status(PartitionData *who, Int player, Memory &memory)
{
	Unit &u = who->m_near;
	memory = NOTHING;
	if (u.status[player] != OBJECTSHROUD_INVALID) return (ObjectShroudStatus)u.status[player];
	Int hidden = 0, fogged = 0;
	for (Int i = 0; i < u.touches; ++i) { const CellShroudStatus s = seen(player, u.touch[i].cell); hidden += s == CELLSHROUD_SHROUDED; fogged += s == CELLSHROUD_FOGGED; }
	const Object *const object = who->getObject();
	ObjectShroudStatus now;
	if (hidden == u.touches) { now = OBJECTSHROUD_SHROUDED; u.everSeen[player] = false; } // also outside the map
	else if (hidden + fogged == u.touches)
	{
		now = OBJECTSHROUD_FOGGED;
		if (object && who->getGhostObject())
		{
			// In the fog there are only buildings that the player has seen, and neutral things that do not move.
			const bool neutral = ThePlayerList->getNthPlayer(player)->getRelationship(object->getTeam()) == NEUTRAL, still = object->isKindOf(KINDOF_IMMOBILE);
			if (!still || (!neutral && (!u.everSeen[player] || object->isKindOf(KINDOF_MINE)))) now = OBJECTSHROUD_SHROUDED;
			else if (u.before[player] < OBJECTSHROUD_FOGGED) memory = REMEMBER;
		}
	}
	else { now = hidden + fogged == 0 ? OBJECTSHROUD_CLEAR : OBJECTSHROUD_PARTIAL_CLEAR; u.everSeen[player] = true; }
	if (u.touches > 0)
	{
		const bool inFog = hidden != u.touches && hidden + fogged == u.touches;
		if (!inFog && who->getGhostObject() && u.before[player] == OBJECTSHROUD_FOGGED) memory = FORGET;
		u.before[player] = now;
	}
	u.status[player] = now;
	return now;
}

void Map::getLevels(Int cell, ShroudLevel *levels) const
{
	for (Int p = 0; p < MAX_PLAYER_COUNT; ++p) { levels[p].m_currentShroud = m_level[at(p, cell)]; levels[p].m_activeShroudLevel = m_hide[at(p, cell)]; }
}

void Map::setLevels(Int cell, const ShroudLevel *levels)
{
	for (Int p = 0; p < MAX_PLAYER_COUNT; ++p) { m_level[at(p, cell)] = levels[p].m_currentShroud; m_hide[at(p, cell)] = levels[p].m_activeShroudLevel; }
}

void Map::crc(Xfer *xfer) const
{
	for (Int cell = 0; cell < cells(); ++cell)
	{
		ShroudLevel levels[MAX_PLAYER_COUNT];
		getLevels(cell, levels);
		Short x = cell % m_width, y = cell / m_width;
		xfer->xferUser(levels, sizeof levels);
		xfer->xferUser(&x, sizeof x);
		xfer->xferUser(&y, sizeof y);
	}
}
}
