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

// What all route searches share. See RouteSearch.h.

#include "PreRTS.h"
#include "routes/RouteSearch.h"
#include "routes/RouteSteps.h"

#include "WWMath/wwmath.h"
#include "Common/Player.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

#include <cstring>

enum { LINE_BITS = 40 };	// of the fraction in walkTowardsGoal
constexpr uint32_t LINE_STEP = COST_ORTHOGONAL / 2;	// what a cell on the line to the goal costs

void RouteSearch::setMap()
{
	m_look = TheRouteTerrain.look();
	m_shift = TheRouteTerrain.shift();
	m_groundEnd = static_cast<RouteId>(TheRouteTerrain.size());
	RouteId end = m_groundEnd;
	for (Int i = 0; i <= LAYER_LAST; ++i)
	{
		const PathfindLayer &layer = m_map.m_layers[i];
		m_spans[i] = Span{ end, layer.m_xOrigin, layer.m_yOrigin, layer.m_width, layer.m_height };
		end += layer.m_width * layer.m_height;
	}
	if (m_cellMemory.size() == end && m_lineCosts[0].size() == m_groundEnd)
		return;
	m_cellMemory.assign(end, RouteCell());
	m_linkMemory.assign(end, RouteLink());
	m_lineCosts[0].assign(m_groundEnd, ~0u);
	m_turnedShift = std::bit_width((m_groundEnd >> m_shift) - 1);
	m_lineCosts[1].assign(size_t(1) << (m_shift + m_turnedShift), ~0u);
	m_cells = m_cellMemory.data();
	m_links = m_linkMemory.data();
	std::fill(m_knownUnits, m_knownUnits + KNOWN_UNITS, KnownUnit());
	m_search = 0;
}

void RouteSearch::clear()
{
	m_cellMemory.clear();
	m_linkMemory.clear();
	m_lineCosts[0].clear();
	m_lineCosts[1].clear();
	m_look = nullptr;
	m_groundEnd = 0;
	std::fill(m_spans, m_spans + LAYER_LAST + 1, Span());
}

RouteId RouteSearch::idOf(PathfindLayerEnum layer, Int x, Int y) const
{
	const IRegion2D &e = m_map.m_extent;
	if (x < e.lo.x || x > e.hi.x || y < e.lo.y || y > e.hi.y)
		return NO_ROUTE_ID;
	if (layer > LAYER_GROUND && layer <= LAYER_LAST)
	{
		const Span &s = m_spans[layer];
		const Int column = x - s.x, row = y - s.y;
		if (column >= 0 && column < s.width && row >= 0 && row < s.height
			&& m_map.m_layers[layer].m_layerCells[column][row].getType() != PathfindCell::CELL_IMPASSABLE)
			return s.first + column * s.height + row;
	}
	return groundId(x, y);
}

PathfindLayerEnum RouteSearch::layerOf(RouteId id) const
{
	if (id < m_groundEnd)
		return LAYER_GROUND;
	Int i = LAYER_LAST;
	while (id < m_spans[i].first || m_spans[i].width * m_spans[i].height == 0) --i;
	return static_cast<PathfindLayerEnum>(i);
}

ICoord2D RouteSearch::placeOf(RouteId id) const
{
	ICoord2D place;
	if (id < m_groundEnd)
	{
		place.x = static_cast<Int>(id >> m_shift) - 1;
		place.y = static_cast<Int>(id & ((1u << m_shift) - 1)) - 1;
	}
	else
	{
		const Span &s = m_spans[layerOf(id)];
		place.x = s.x + static_cast<Int>(id - s.first) / s.height;
		place.y = s.y + static_cast<Int>(id - s.first) % s.height;
	}
	return place;
}

PathfindCell *RouteSearch::cellOf(RouteId id) const
{
	if (id < m_groundEnd)
		return &m_map.m_map[(id >> m_shift) - 1][(id & ((1u << m_shift) - 1)) - 1];
	const PathfindLayerEnum layer = layerOf(id);
	return &m_map.m_layers[layer].m_blockOfMapCells[id - m_spans[layer].first];
}

void RouteSearch::begin()
{
	if (++m_search == LAST_SEARCH)
	{
		for (std::vector<uint32_t> &costs : m_lineCosts)
			std::fill(costs.begin(), costs.end(), ~0u);
		std::fill(m_cellMemory.begin(), m_cellMemory.end(), RouteCell());
		std::fill(m_knownUnits, m_knownUnits + KNOWN_UNITS, KnownUnit());
		m_search = 1;
	}
	m_queue.clear();
	m_listed = 0;
	m_goal = m_uncounted = m_start = NO_ROUTE_ID;
	m_attackDistance = 0;
}

void RouteSearch::setUnit(const Object *obj, const LocomotorSet &locomotorSet, Int radius, Bool centerInCell)
{
	m_obj = obj;
	m_surfaces = locomotorSet.getValidSurfaces();
	m_downhillOnly = locomotorSet.isDownhillOnly();
	m_radius = radius;
	m_centerInCell = centerInCell;
	const Player *player = obj ? obj->getControllingPlayer() : nullptr;
	m_human = !(player && player->getPlayerType() == PLAYER_COMPUTER); // the computer may leave the visible map
	m_crusher = obj ? obj->getCrusherLevel() > 0 : false;
	m_dozer = obj && obj->isKindOf(KINDOF_DOZER);
	const AIUpdateInterface *ai = obj ? obj->getAIUpdateInterface() : nullptr;
	m_throughUnits = ai ? const_cast<AIUpdateInterface *>(ai)->canPathThroughUnits() : false;
	for (Int type = 0; type < 8; ++type)
	{
		const Bool open = type != RouteTerrain::OFF_MAP
			&& (Pathfinder::validLocomotorSurfacesForCellType(static_cast<PathfindCell::CellType>(type)) & m_surfaces) != 0;
		m_mayMoveTo[type] = open;
		m_mayMoveTo[type | RouteTerrain::FENCE] = open || m_crusher;
	}
}

// Obstacles, units and goals have a record that outlives the search. The original's searches leave their values in it, and later
// searches can read them: whether an ally was in the way of the cell a unit starts from, and the cost at the end of a bridge.
void RouteSearch::keep(RouteId id, Bool withBlocked)
{
	if (!(lookOf(id) & RouteTerrain::KEPT))
		return;
	const RouteCell &from = m_cells[id];
	PathfindCell *cell = cellOf(id);
	const Bool blocked = (from.state & RouteCell::BLOCKED_BY_ALLY) != 0;
	if (m_comparing)
	{
		m_keptValues.push_back(KeptValue{ cell, from.cost, blocked, withBlocked });
		return;
	}
	cell->m_keptCost = from.cost;
	if (withBlocked)
		cell->m_blockedByAlly = blocked;
}

UnsignedShort RouteSearch::keptCost(RouteId id) const
{
	const PathfindCell *cell = cellOf(id);
	if (TheRouteMode == ROUTES_COMPARED)
		stopIfRoutesDiffer("kept cost", cell->m_info ? cell->m_info->m_costSoFar : 0, cell->m_keptCost);
	return cell->m_keptCost;
}

void RouteSearch::setGoal(RouteId id)
{
	m_goal = m_uncounted = id;
	m_goalPlace = placeOf(id);
	const PathfindCell *cell = cellOf(id);
	touch(id).cost = keptCost(id);
	if (cell->m_blockedByAlly)
		m_cells[id].state |= RouteCell::BLOCKED_BY_ALLY;
}

void RouteSearch::list(RouteId id, RouteId parent, uint32_t turn, uint16_t cost, uint16_t total)
{
	RouteCell &cell = m_cells[id];
	if (cell.state & RouteCell::OPEN)
		m_queue.remove(m_links, id, cell.total);
	if (!(cell.state & RouteCell::LISTED))
		++m_listed;
	cell.state |= RouteCell::LISTED | RouteCell::OPEN;
	cell.cost = cost;
	cell.total = total;
	if (cell.state & RouteCell::LINE_OPEN)
		setLineCost(id, cost);
	m_links[id].parent = parent;
	m_links[id].turn = turn;
	m_queue.push(m_links, id, total);
}

void RouteSearch::start(RouteId id, const ICoord2D &place)
{
	m_start = id;
	m_startPlace = place;
	RouteCell &cell = touch(id);
	const PathfindCell *old = cellOf(id);
	if (old->m_blockedByAlly)
		cell.state |= RouteCell::BLOCKED_BY_ALLY;
	list(id, NO_ROUTE_ID, NO_TURN, 0, m_goal ? static_cast<uint16_t>(estimate(place.x, place.y)) : 0);
	keep(id, false);
}

RouteId RouteSearch::takeFirst(ICoord2D &place)
{
	const RouteId id = m_queue.first();
	RouteCell &cell = m_cells[id];
	m_queue.remove(m_links, id, cell.total);
	cell.state &= ~(RouteCell::LISTED | RouteCell::OPEN);
	--m_listed;
	place = id == m_start ? m_startPlace : placeOf(id);
	return id;
}

// Cost to the goal in a straight line, without obstacles.
Int RouteSearch::estimate(Int x, Int y) const
{
	const Int dx = abs(x - m_goalPlace.x), dy = abs(y - m_goalPlace.y);
	return dx > dy ? COST_ORTHOGONAL * dx + (COST_ORTHOGONAL * dy) / 2 : COST_ORTHOGONAL * dy + (COST_ORTHOGONAL * dx) / 2;
}

// Pathfinder::validMovementPosition
Bool RouteSearch::mayMoveTo(RouteId id, uint8_t look) const
{
	if ((look & RouteTerrain::TYPE) == PathfindCell::CELL_OBSTACLE && m_map.m_ignoreObstacleID != INVALID_ID
		&& cellOf(id)->isObstaclePresent(m_map.m_ignoreObstacleID))
		return true;
	return m_mayMoveTo[look & (RouteTerrain::TYPE | RouteTerrain::FENCE)];
}

uint8_t RouteSearch::checkUnits(PathfindLayerEnum layer, Int x, Int y)
{
	const Int lowX = x - m_radius, lowY = y - m_radius, count = 2 * m_radius + (m_centerInCell ? 1 : 0);
	const IRegion2D &e = m_map.m_extent;
	if (!m_obj)
		return RouteCell::UNITS_KNOWN | RouteCell::MAY_PASS;
	if (layer == LAYER_GROUND && count > 0 && lowX >= e.lo.x && lowX + count - 1 <= e.hi.x && lowY >= e.lo.y && lowY + count - 1 <= e.hi.y)
	{
		uint64_t units = 0;
		for (Int i = lowX; i < lowX + count; ++i)
			units |= ThePathfindUnitBits.get(i, lowY, count);
		if (units == 0)
			return RouteCell::UNITS_KNOWN | RouteCell::MAY_PASS;
	}
	return RouteCell::UNITS_KNOWN | unitsInWay(m_obj, layer, x, y, m_radius, m_centerInCell, ALL_UNITS, true);
}

// The cell above or below, where a bridge or wall begins. It costs nothing.
void RouteSearch::changeLayer(RouteId id, const ICoord2D &place)
{
	const RouteId other = idOf(cellOf(id)->getConnectLayer(), place.x, place.y);
	if (!other || isListed(other))
		return;
	const RouteCell parent = m_cells[id];
	RouteCell &cell = touch(other);
	const PathfindCell *old = cellOf(other);
	if (old->m_blockedByAlly)
		cell.state |= RouteCell::BLOCKED_BY_ALLY;
	list(other, id, turnOf(0, 0), parent.cost, parent.total);
	keep(other, false);
}

// Whether the direct line to the goal may pass this cell. Depends only on the cell and the search, not on where the line comes from.
Bool RouteSearch::lineMayPass(RouteId id, uint8_t look, Int x, Int y, uint8_t units) const
{
	return (units & (RouteCell::MAY_PASS | RouteCell::ENEMY_FIXED | RouteCell::ALLY_FIXED)) == RouteCell::MAY_PASS
		&& !(look & RouteTerrain::PINCHED) && (look & RouteTerrain::TYPE) != PathfindCell::CELL_CLIFF
		&& mayMoveTo(id, look) && !isOutsideHumanMap(x, y)
		&& (id >= m_groundEnd || m_map.m_zoneManager.isPassable(x, y));
}

// Offers a cell of the line the way through the cell before it.
void RouteSearch::relax(RouteId from, UnsignedInt fromCost, RouteId to, uint32_t turn)
{
	RouteCell &cell = m_cells[to];
	const UnsignedInt cost = fromCost + COST_ORTHOGONAL / 2;
	if ((cell.state & RouteCell::LISTED) && cell.cost <= cost)
		return;
	const ICoord2D place = placeOf(to);
	const uint16_t shortCost = static_cast<uint16_t>(cost);
	list(to, from, turn, shortCost, static_cast<uint16_t>(shortCost + estimate(place.x, place.y)));
	keep(to, true);
}

// Goes over the steps of a line that change nothing: every cell is listed, may be passed, and costs no more than over the cell before it.
// A step sideways has a corner cell. Without one, the cell of the last step stands for it, which changes nothing.
// A function of its own, and only these few instructions for each step, because long searches spend much of their time here.
static Int skipSettled(const uint32_t *costs, ptrdiff_t forward, int64_t sideways, int64_t addSideways, Int shift, Int step, Int last)
{
	const Int toStride = LINE_BITS - shift;
	const int64_t strides = -(int64_t(1) << shift);
	sideways += addSideways * step;
	costs += forward * step;
	uint32_t cost = costs[(sideways >> toStride) & strides];
	while (step < last)
	{
		sideways += addSideways;
		const uint32_t *corner = costs + ((sideways >> toStride) & strides);
		if (corner[0] > cost + LINE_STEP || corner[forward] > corner[0] + LINE_STEP)
			break;
		cost = corner[forward];
		costs += forward;
		++step;
	}
	return step;
}

// Offers the next cell of the line to the goal the way through the cell before it. false: the line ends here.
Bool RouteSearch::visitOnLine(RouteId from, RouteId to, uint32_t turn)
{
	const uint32_t fromCost = m_cells[from].cost;
	if (m_lineCosts[0][to] <= (lineTag() | fromCost) + LINE_STEP)
		return true;
	const uint8_t look = m_look[to];
	if ((look & RouteTerrain::TYPE) == RouteTerrain::OFF_MAP)
		return false;
	RouteCell &cell = touch(to);
	if (cell.state & RouteCell::LINE_SHUT)
		return false;
	if (!(cell.state & RouteCell::LINE_OPEN))
	{
		const ICoord2D place = placeOf(to);
		if (!lineMayPass(to, look, place.x, place.y, unitsAt(cell, place.x, place.y)))
		{
			cell.state |= RouteCell::LINE_SHUT;
			return false;
		}
		cell.state |= RouteCell::LINE_OPEN;
		if (cell.state & RouteCell::BLOCKED_BY_ALLY)
		{
			cell.state &= ~RouteCell::BLOCKED_BY_ALLY;
			keep(to, true);
		}
	}
	relax(from, fromCost, to, turn);
	setLineCost(to, cell.cost);
	return true;
}

// Every cell that is taken from the queue offers all cells on the direct line to the goal a cheap way, until something is in the way.
// The line goes a step forward each time. How often it has gone sideways after so many steps is a multiplication with a fraction,
// which is exact for maps of up to 8192 cells.
void RouteSearch::walkTowardsGoal(RouteId id, const ICoord2D &from)
{
	const ICoord2D &end = m_goalPlace;
	const Int deltaX = abs(end.x - from.x), deltaY = abs(end.y - from.y);
	const Int signX = end.x >= from.x ? 1 : -1, signY = end.y >= from.y ? 1 : -1;
	const Bool alongX = deltaX >= deltaY;
	const Int den = alongX ? deltaX : deltaY, add = alongX ? deltaY : deltaX;
	const Int signForward = alongX ? signX : signY, signSideways = alongX ? signY : signX;
	const RouteId stepX = static_cast<RouteId>(signX) << m_shift, stepY = static_cast<RouteId>(signY);
	const RouteId forward = alongX ? stepX : stepY, sideways = alongX ? stepY : stepX;
	const uint32_t forwardTurn = alongX ? turnOf(-signX, 0) : turnOf(0, -signY), sidewaysTurn = alongX ? turnOf(0, -signY) : turnOf(-signX, 0);

	// In units of 1 / 2^LINE_BITS; when it goes down, the whole part is minus what it would be going up.
	const int64_t one = int64_t(1) << LINE_BITS, part = one / std::max(den, 1) + 1;
	const int64_t start = signSideways > 0 ? den / 2 * part : one - 1 - den / 2 * part, each = signSideways * (add * part);
	const uint32_t *costs = m_lineCosts[alongX].data() + (alongX ? turned(id) : id);
	const Int shift = alongX ? m_turnedShift : m_shift;
	const auto sidewaysAt = [&](Int step) { return static_cast<Int>((start + each * step) >> LINE_BITS); };

	Int step = 0, side = 0;
	RouteId at = id;
	while (step < den)
	{
		++step;
		const Int before = side;
		side = sidewaysAt(step);
		if (side != before)
		{
			if (!visitOnLine(at, at + sideways, sidewaysTurn))
				return;
			at += sideways;
		}
		if (!visitOnLine(at, at + forward, forwardTurn))
			return;
		step = skipSettled(costs, signForward, start, each, shift, step, den);
		side = sidewaysAt(step);
		at = id + forward * static_cast<RouteId>(step) + (alongX ? static_cast<RouteId>(side) : static_cast<RouteId>(side) << m_shift);
	}
	// The original visits the corner cell of a sideways step as well, and goes one step beyond the goal when one is due there.
	if (den / 2 + add >= den)
		visitOnLine(at, at + sideways, sidewaysTurn);
}

// The same on a bridge or wall. The line can leave it and goes on over the ground then.
void RouteSearch::walkOnLayer(RouteId id, PathfindLayerEnum layer, const ICoord2D &start)
{
	const ICoord2D &end = m_goalPlace;
	const Int deltaX = abs(end.x - start.x), deltaY = abs(end.y - start.y);
	const Int signX = end.x >= start.x ? 1 : -1, signY = end.y >= start.y ? 1 : -1;
	const Bool alongX = deltaX >= deltaY;
	const Int den = alongX ? deltaX : deltaY, add = alongX ? deltaY : deltaX;
	Int num = den / 2, x = start.x, y = start.y;
	RouteId from = id;

	const auto visit = [&](Int dx, Int dy) -> Bool
	{
		x += dx;
		y += dy;
		const RouteId to = idOf(layer, x, y);
		if (!to)
			return false;
		RouteCell &cell = touch(to);
		const PathfindLayerEnum fromLayer = layerOf(from);
		if (!lineMayPass(to, lookOf(to), x, y, checkUnits(fromLayer, x, y)))
			return false;
		if (cell.state & RouteCell::BLOCKED_BY_ALLY)
		{
			cell.state &= ~RouteCell::BLOCKED_BY_ALLY;
			keep(to, true);
		}
		relax(from, m_cells[from].cost, to, turnOf(-dx, -dy));
		from = to;
		return true;
	};
	for (Int i = 0; ; ++i)
	{
		num += add;
		if (num >= den)
		{
			num -= den;
			if (!visit(alongX ? 0 : signX, alongX ? signY : 0))
				return;
		}
		if (i == den || !visit(alongX ? signX : 0, alongX ? 0 : signY))
			return;
	}
}

Int RouteSearch::expand(RouteId id, const ICoord2D &place)
{
	if (lookOf(id) & RouteTerrain::CONNECTS)
		changeLayer(id, place);

	const PathfindLayerEnum layer = layerOf(id);
	const Bool ground = layer == LAYER_GROUND;
	if (m_attackDistance == 0 && !m_map.m_isTunneling && !m_downhillOnly && m_goal)
	{
		if (ground)
			walkTowardsGoal(id, place);
		else
			walkOnLayer(id, layer, place);
	}

	// A cell that got a cheaper way after its turn is tried again. Every neighbour that could be reached is listed by then, so only the
	// line above can change something. (While tunneling, more can be reached.)
	if (m_cells[id].state & RouteCell::EXPANDED)
		return 0;
	if (!m_map.m_isTunneling)
		m_cells[id].state |= RouteCell::EXPANDED;

	const UnsignedInt parentCost = m_cells[id].cost;
	const uint8_t *turnCosts = s_turns.cost[m_links[id].turn];
	Int reached = 0;
	Bool open[8] = { false };
	Coord3D from;
	from.x = place.x * PATHFIND_CELL_SIZE_F;
	from.y = place.y * PATHFIND_CELL_SIZE_F;
	Bool heightKnown = false;
	const auto heightOf = [&](Int x, Int y)
	{
		if (!heightKnown)
		{
			from.z = TheTerrainLogic->getGroundHeight(from.x, from.y);
			heightKnown = true;
		}
		return TheTerrainLogic->getGroundHeight(x * PATHFIND_CELL_SIZE_F, y * PATHFIND_CELL_SIZE_F);
	};

	for (Int i = 0; i < 8; ++i)
	{
		if (i >= 4 && !open[i - 4] && !open[(i - 3) & 3])
			continue; // one of the sides next to a diagonal step has to be open

		const ICoord2D &delta = s_delta[i];
		const Int x = place.x + delta.x, y = place.y + delta.y;
		const RouteId next = ground ? groundId(x, y) : idOf(layer, x, y);
		if (!next || isListed(next))
			continue;
		const uint8_t look = lookOf(next);
		const uint8_t type = look & RouteTerrain::TYPE;
		if (type == RouteTerrain::OFF_MAP || isOutsideHumanMap(x, y))
			continue;
		if (m_downhillOnly)
		{
			const Real height = heightOf(x, y);
			if (from.z < height)
				continue;
		}

		Bool valid = mayMoveTo(next, look);
		Bool throughBuilding = false;
		if (!valid && m_dozer && type == PathfindCell::CELL_OBSTACLE)
		{
			Object *obstacle = TheGameLogic->findObjectByID(cellOf(next)->getObstacleID());
			if (obstacle && !(m_obj->getRelationship(obstacle) == ENEMIES))
				valid = throughBuilding = true;
		}
		if (!valid && !m_map.m_isTunneling)
			continue;
		if (!throughBuilding)
			open[i] = true;

		RouteCell &cell = touch(next);
		const uint8_t units = ground ? unitsAt(cell, x, y) : checkUnits(layer, x, y);
		if ((units & (RouteCell::MAY_PASS | RouteCell::ENEMY_FIXED)) != RouteCell::MAY_PASS)
		{
			if (!m_map.m_isTunneling)
				continue;
			valid = false;
		}
		const Bool pinched = (look & RouteTerrain::PINCHED) != 0;
		if (valid && !pinched)
			m_map.m_isTunneling = false; // only after the check for units

		if (!(look & RouteTerrain::KEPT) && next != m_uncounted)
			++reached;

		const uint32_t turn = turnOf(-delta.x, -delta.y);
		UnsignedInt cost = parentCost + (i < 4 ? COST_ORTHOGONAL : COST_DIAGONAL) + turnCosts[turn];
		if (pinched)
			cost += COST_DIAGONAL + COST_ORTHOGONAL;
		if ((units & RouteCell::ALLY_MOVING) && abs(x - m_unitCell.x) < 10 && abs(y - m_unitCell.y) < 10)
			cost += 3 * COST_DIAGONAL;
		if (type == PathfindCell::CELL_CLIFF && !pinched)
		{
			const Real height = heightOf(x, y);
			if (WWMath::Fabs(from.z - height) < PATHFIND_CELL_SIZE_F)
				cost += 7 * COST_DIAGONAL;
		}
		cell.state &= ~RouteCell::BLOCKED_BY_ALLY;
		if (units & RouteCell::ALLY_FIXED)
		{
			cost += 3 * COST_DIAGONAL;
			if (!m_throughUnits)
				cell.state |= RouteCell::BLOCKED_BY_ALLY;
		}

		Int remaining = 0;
		if (m_goal)
		{
			if (m_attackDistance == 0)
				remaining = estimate(x, y);
			else
			{
				const Int dx = x - m_goalPlace.x, dy = y - m_goalPlace.y;
				remaining = COST_ORTHOGONAL * WWMath::Sqrt((float)(dx * dx + dy * dy));
				remaining = std::max(remaining - m_attackDistance / 2, 0);
				if (units & RouteCell::ALLY_GOAL)
					cost += m_obj->isKindOf(KINDOF_VEHICLE) ? 3 * COST_ORTHOGONAL : COST_ORTHOGONAL;
			}
		}
		if (next < m_groundEnd && !m_map.m_zoneManager.isPassable(x, y))
			cost += 100 * COST_ORTHOGONAL;
		if (type == PathfindCell::CELL_OBSTACLE)
			cost += 100 * COST_ORTHOGONAL;
		if (m_map.m_isTunneling)
		{
			if (!mayMoveTo(next, look))
				cost += 10 * COST_ORTHOGONAL;
			remaining = 0; // find the closest valid cell
		}
		const uint16_t shortCost = static_cast<uint16_t>(cost);
		list(next, id, turn, shortCost, static_cast<uint16_t>(shortCost + remaining));
		keep(next, true);
	}
	return reached;
}

// Pathfinder::prependCells: works backwards from the goal. The first node is where the unit is, not the middle of its cell.
void RouteSearch::addCells(Path *path, const Coord3D *from, RouteId goal, Bool center)
{
	Coord3D pos;
	RouteId id = goal, previous = NO_ROUTE_ID;
	ICoord2D place, previousPlace = { 0, 0 };
	const auto typeOf = [this](RouteId cell) { return static_cast<PathfindCell::CellType>(lookOf(cell) & RouteTerrain::TYPE); };
	for (; m_links[id].parent; id = m_links[id].parent)
	{
		place = id == m_start ? m_startPlace : placeOf(id);
		const PathfindLayerEnum layer = layerOf(id);
		m_map.m_zoneManager.setPassable(place.x, place.y, true);
		if (previous && place.x == previousPlace.x && place.y == previousPlace.y)
		{
			// from one layer to another
			path->getFirstNode()->setLayer(layer == LAYER_GROUND ? layerOf(previous) : layer);
			continue;
		}
		Bool canOptimize = true;
		if (typeOf(id) == PathfindCell::CELL_CLIFF)
		{
			if (previous && typeOf(previous) != PathfindCell::CELL_CLIFF && path->getFirstNode())
				path->getFirstNode()->setCanOptimize(false);
		}
		else if (previous && typeOf(previous) == PathfindCell::CELL_CLIFF)
			canOptimize = false;

		m_map.adjustCoordToCell(place.x, place.y, center, pos, layer);
		path->prependNode(&pos, layer);
		path->getFirstNode()->setCanOptimize(canOptimize);
		if (m_cells[id].state & RouteCell::BLOCKED_BY_ALLY)
			path->setBlockedByAlly(true);
		previous = id;
		previousPlace = place;
	}

	place = id == m_start ? m_startPlace : placeOf(id);
	const PathfindLayerEnum layer = layerOf(id);
	m_map.m_zoneManager.setPassable(place.x, place.y, true);
	if (id == goal)
	{
		m_map.adjustCoordToCell(place.x, place.y, center, pos, layer);
		path->prependNode(&pos, layer);
	}
	if (from->x != path->getFirstNode()->getPosition()->x || from->y != path->getFirstNode()->getPosition()->y)
		path->prependNode(from, layer);
}

void RouteSearch::optimize(Path *path, const Object *obj, LocomotorSurfaceTypeMask surfaces, Bool blocked)
{
	m_blocked.start();
	path->optimize(obj, surfaces, blocked);
	m_blocked.stop();
}

Path *RouteSearch::makePath(const Object *obj, LocomotorSurfaceTypeMask surfaces, const Coord3D *from, RouteId goal, Bool center, Bool blocked)
{
	Path *path = newInstance(Path);
	const RouteId parent = m_links[goal].parent;
	if (parent && (lookOf(goal) & RouteTerrain::PINCHED) && !(lookOf(parent) & RouteTerrain::PINCHED))
		goal = parent;
	addCells(path, from, goal, center);
	optimize(path, obj, surfaces, blocked);
	return path;
}
