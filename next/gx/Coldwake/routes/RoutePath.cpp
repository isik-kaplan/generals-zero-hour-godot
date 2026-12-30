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

// A finished route: leaving out the nodes a unit can go past in a straight line, and following the rest.

#include "PreRTS.h"
#include "routes/RouteSearch.h"
#include "GameLogic/AI.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "WWMath/wwmath.h"

#include <cstring>

// Whether the nodes between two nodes lie on a horizontal, vertical or diagonal line, which can always be walked. The original
// uses the differences of the last step it looked at in the next test, instead of those of the whole line; so do we.
static Bool isStraight(PathNode *anchor, PathNode *node)
{
	Int dx = node->getPosition()->x - anchor->getPosition()->x;
	Int dy = node->getPosition()->y - anchor->getPosition()->y;
	Bool straight = false;
	const auto forSteps = [&](auto &&look)
	{
		straight = true;
		for (PathNode *n = node->getPrevious(); n && n != anchor; n = n->getPrevious())
			look(*n->getPosition(), *n->getNext()->getPosition());
	};
	if (dx == 0)
		forSteps([&](const Coord3D &a, const Coord3D &b) { dx = b.x - a.x; straight = straight && dx == 0; });
	if (dy == 0)
		forSteps([&](const Coord3D &a, const Coord3D &b) { dy = b.y - a.y; straight = straight && dy == 0; });
	if (dx == dy)
		forSteps([&](const Coord3D &a, const Coord3D &b) { dx = b.x - a.x; dy = b.y - a.y; straight = straight && dy == dx; });
	if (dx == -dy)
		forSteps([&](const Coord3D &a, const Coord3D &b) { dx = b.x - a.x; dy = b.y - a.y; straight = straight && dy == -dx; });
	return straight;
}

// From every node goes on to the farthest one that can be reached in a straight line. isWay(from, to, layer) says which can.
template <typename IsWay>
static void shorten(PathNode *first, const PathNode *last, Bool stopsAtFixedNodes, IsWay &&isWay)
{
	for (PathNode *anchor = first; anchor != last; anchor = anchor->getNextOptimized())
	{
		// Up to three steps next to a bridge may be left out; beyond that the ends of the bridge stay in the route.
		PathfindLayerEnum layer = anchor->getLayer(), current = layer;
		PathNode *node = anchor->getNext();
		for (Int count = 1; node->getNext(); node = node->getNext(), ++count)
		{
			if (current == LAYER_GROUND)
			{
				if (node->getLayer() != current)
				{
					layer = node->getLayer();
					if (count > 3)
						break;
				}
			}
			else if (node->getNext()->getLayer() != current && count > 3)
				break;
			current = node->getLayer();
			if (stopsAtFixedNodes && !node->getCanOptimize())
				break;
		}
		if (stopsAtFixedNodes && anchor == first)
			layer = first->getLayer();
		while (node != anchor->getNext() && !isWay(anchor, node, layer) && !isStraight(anchor, node))
			node = node->getPrevious();
		anchor->setNextOptimized(node);
	}
}

void Path::newOptimize(const Object *obj, LocomotorSurfaceTypeMask surfaces, Bool blocked)
{
	Pathfinder &map = *TheAI->pathfinder();
	shorten(m_path, m_pathTail, true, [&](PathNode *from, PathNode *to, PathfindLayerEnum layer) -> Bool
	{
		const PathfindCell *cell = map.getCell(layer, to->getPosition());
		if (cell && cell->getType() == PathfindCell::CELL_CLIFF && !cell->getPinched())
			return true;
		const Int dx = to->getPosition()->x - from->getPosition()->x, dy = to->getPosition()->y - from->getPosition()->y;
		if (IABS(dx) == PATHFIND_CELL_SIZE && IABS(dy) == PATHFIND_CELL_SIZE)
			return true;
		return map.isLinePassable(obj, surfaces, layer, *from->getPosition(), *to->getPosition(), blocked, false);
	});
	m_isOptimized = true;
}

void Path::newOptimizeGroundPath(Bool crusher, Int diameter)
{
	Pathfinder &map = *TheAI->pathfinder();
	shorten(m_path, m_pathTail, false, [&](PathNode *from, PathNode *to, PathfindLayerEnum layer)
	{
		return map.isGroundPathPassable(crusher, *from->getPosition(), layer, *to->getPosition(), diameter);
	});
	// Leave out corners that are less than two cells away.
	for (PathNode *node = m_path; node; node = node->getNextOptimized())
	{
		PathNode *next = node->getNextOptimized();
		if (!next || !next->getNextOptimized())
			continue;
		const Real dx = next->getPosition()->x - node->getPosition()->x;
		const Real dy = next->getPosition()->y - node->getPosition()->y;
		if (dx * dx + dy * dy < sqr(PATHFIND_CELL_SIZE_F) * 3.9f)
			node->setNextOptimized(next->getNextOptimized());
	}
	m_isOptimized = true;
}

void Path::collectWays()
{
	Ways &w = m_ways;
	w.from.clear();
	for (std::vector<Real> *values : { &w.x, &w.y, &w.dirX, &w.dirY, &w.length, &w.before })
		values->clear();
	w.whole = 0;
	const PathNode *node = m_path;
	Coord2D dir;
	Real length;
	for (; const PathNode *next = node->getNextOptimized(&dir, &length); node = next)
	{
		node->watch(&m_waysKnown);
		w.from.push_back(node);
		w.x.push_back(node->getPosition()->x);
		w.y.push_back(node->getPosition()->y);
		w.dirX.push_back(dir.x);
		w.dirY.push_back(dir.y);
		w.length.push_back(length);
		w.before.push_back(w.whole);
		w.whole += length;
	}
	node->watch(&m_waysKnown);
	m_waysKnown = true;
}

// Where a unit at pos should go next to follow the route, and how far it is to the end. Every moving unit asks this on every
// step. All arithmetic is the original's, in its order: every machine has to come to the same bits.
void Path::newComputePointOnPath(const Object *obj, const LocomotorSet &locomotorSet, const Coord3D &pos, ClosestPointOnPathInfo &out)
{
	out.layer = LAYER_GROUND;
	out.posOnPath.zero();
	out.distAlongPath = 0;
	if (!m_path)
	{
		m_cpopValid = false;
		return;
	}
	const Real CLOSE_ENOUGH = 0.1f;
	if (m_cpopValid && m_cpopCountdown > 0 && WWMath::Fabs(pos.x - m_cpopIn.x) <= CLOSE_ENOUGH && WWMath::Fabs(pos.y - m_cpopIn.y) <= CLOSE_ENOUGH
		&& WWMath::Fabs(pos.z - m_cpopIn.z) <= CLOSE_ENOUGH)
	{
		out = m_cpopOut;
		--m_cpopCountdown;
		return;
	}
	m_cpopCountdown = MAX_CPOP;
	out.layer = m_path->getLayer();
	out.posOnPath = *m_pathTail->getPosition();

	// The way closest to the unit. All but the last are compared together, as many at once as the processor can.
	if (!m_waysKnown)
		collectWays();
	const PathNode *start = nullptr;
	Real closest = 99999999.9f, lengthToPos = 0.0f, length;
	const Real wholeLength = m_ways.whole;
	Coord2D dir;
	if (const size_t ways = m_ways.from.size())
	{
		const Real *ax = m_ways.x.data(), *ay = m_ways.y.data(), *dirX = m_ways.dirX.data(), *dirY = m_ways.dirY.data(), *lengths = m_ways.length.data();
		const size_t last = ways - 1;
		size_t best = ways;
		const auto alongWay = [&](size_t i)
		{
			const Real along = dirX[i] * (pos.x - ax[i]) + dirY[i] * (pos.y - ay[i]);
			return along < 0.0f ? 0.0f : along;
		};
		for (size_t begin = 0; begin < last; begin += 32)
		{
			const size_t count = std::min<size_t>(32, last - begin);
			Real distances[32];
			for (size_t k = 0; k < count; ++k)
			{
				const size_t i = begin + k;
				const Real along = alongWay(i);
				const Real dx = pos.x - (ax[i] + along * dirX[i]), dy = pos.y - (ay[i] + along * dirY[i]);
				const Real distance = dx * dx + dy * dy;
				distances[k] = along > lengths[i] ? 99999999.9f : distance; // past its end, the next one will do better
			}
			for (size_t k = 0; k < count; ++k)
				if (distances[k] < closest)
				{
					closest = distances[k];
					best = begin + k;
				}
		}
		// The last one ends at the goal.
		Real along = alongWay(last), x = ax[last] + along * dirX[last], y = ay[last] + along * dirY[last];
		if (along > lengths[last])
		{
			along = lengths[last];
			x = m_ways.from[last]->getNextOptimized()->getPosition()->x;
			y = m_ways.from[last]->getNextOptimized()->getPosition()->y;
		}
		const Real dx = pos.x - x, dy = pos.y - y;
		if (dx * dx + dy * dy < closest)
			best = last;
		else if (best < last)
			along = alongWay(best);
		if (best < ways)
		{
			start = m_ways.from[best];
			lengthToPos = m_ways.before[best] + along;
		}
	}

	if (const PathNode *next = start ? start->getNextOptimized(&dir, &length) : nullptr)
	{
		const Coord3D &a = *start->getPosition(), &b = *next->getPosition();
		const PathNode *previous = start->getPrevious();
		if ((previous && previous->getLayer() > LAYER_GROUND) || start->getLayer() > LAYER_GROUND)
			out.layer = start->getLayer();
		if (next->getLayer() > LAYER_GROUND)
			out.layer = next->getLayer();

		const Real x = pos.x - a.x, y = pos.y - a.y;
		Real along = dir.x * x + dir.y * y;
		if (along < 0.0f)
			along = 0.0f;
		const Real toDistSqr = sqr(x) + sqr(y);
		const Real offsetSqr = toDistSqr - sqr(along);
		const Real offset = offsetSqr <= 0.0 ? 0.0 : WWMath::Sqrt(offsetSqr);
		// 0: on the route, go to the next node. 1: three cells or more away, go to the closest point.
		const Real maxPathError = 3.0f * PATHFIND_CELL_SIZE_F;
		const Real maxPathErrorInv = 1.0f / maxPathError;
		Real k = offset * maxPathErrorInv;
		if (k > 1.0f)
			k = 1.0f;

		const auto isWay = [&](PathfindLayerEnum layer, const Coord3D &to)
		{
			return TheAI->pathfinder()->isLinePassable(obj, locomotorSet.getValidSurfaces(), layer, pos, to, false, true);
		};
		const auto pointAt = [&](Real distance)
		{
			out.posOnPath.x = a.x + distance * dir.x;
			out.posOnPath.y = a.y + distance * dir.y;
			out.posOnPath.z = a.z;
		};
		// Coldwake: a dozer sent behind the building beside it stopped at the corner and turned to and fro there. Two changes, for dozers only:
		// - the building it is just coming out of is no obstacle for its steering either, as it is none for its route;
		// - when the next node is hidden but the way behind it is open, it drives on instead of turning back to the node.
		const Bool isDozer = obj->isKindOf(KINDOF_DOZER) && obj->getAI();
		if (isDozer)
			TheAI->pathfinder()->setIgnoreObstacleID(obj->getAI()->getIgnoredObstacleID());
		const PathNode *after = isDozer && along > length * 0.5 && next->getCanOptimize() && start->getLayer() == next->getLayer() && obj->getLayer() == LAYER_GROUND
			? next->getNextOptimized() : nullptr;
		Coord3D beyond = b;
		if (after)
		{
			beyond.x = (b.x + after->getPosition()->x) * 0.5;
			beyond.y = (b.y + after->getPosition()->y) * 0.5;
		}

		Bool done = false;
		if (isWay(out.layer, b))
		{
			done = true;
			out.posOnPath = b;
			// Past the middle of the segment, aim at the middle of the next one.
			const Bool veryClose = length - along < 1.0f;
			const Bool tryAhead = veryClose || (along > length * 0.5 && next->getCanOptimize() && start->getLayer() == next->getLayer() && obj->getLayer() == LAYER_GROUND);
			const PathNode *ahead = tryAhead ? next->getNextOptimized() : nullptr;
			if (ahead)
			{
				Coord3D middle;
				middle.x = (b.x + ahead->getPosition()->x) * 0.5;
				middle.y = (b.y + ahead->getPosition()->y) * 0.5;
				middle.z = b.z;
				if (veryClose || isWay(next->getLayer(), middle))
					out.posOnPath = middle;
			}
		}
		else if (after && isWayBeside(obj, locomotorSet.getValidSurfaces(), next->getLayer(), pos, beyond))
		{
			done = true;
			out.posOnPath = beyond;
		}
		else if (k > 0.5f)
		{
			const Real distance = along + (0.5) * (length - along);
			pointAt(distance);
			done = isWay(out.layer, out.posOnPath);
		}
		if (isDozer)
			TheAI->pathfinder()->setIgnoreObstacleID(INVALID_ID);
		if (!done)
		{
			along += (1.0f - k) * (length - along);
			if (along > length)
				out.posOnPath = b;
			else
			{
				pointAt(along);
				const Real dx = WWMath::Fabs(pos.x - out.posOnPath.x), dy = WWMath::Fabs(pos.y - out.posOnPath.y);
				if (dx < 1 && dy < 1 && next->getNextOptimized())
					out.posOnPath = *next->getNextOptimized()->getPosition();
			}
		}
	}
	TheAI->pathfinder()->setDebugPathPosition(&out.posOnPath);

	out.distAlongPath = wholeLength - lengthToPos;
	Coord3D delta;
	delta.x = out.posOnPath.x - pos.x;
	delta.y = out.posOnPath.y - pos.y;
	delta.z = 0;
	const Real distance = delta.length();
	if (distance > out.distAlongPath && out.distAlongPath > PATHFIND_CLOSE_ENOUGH)
		out.distAlongPath = distance;

	m_cpopIn = pos;
	m_cpopOut = out;
	m_cpopValid = true;
}

// The distance an aircraft has left along its route; 0 when it is past the goal. goalPos: the node it is flying to.
Real Path::newComputeFlightDistToGoal(const Coord3D *pos, Coord3D &goalPos)
{
	goalPos.zero();
	if (!m_path)
		return 0.0f;
	if (!m_cpopRecentStart)
		m_cpopRecentStart = m_path;
	const PathNode *node = m_cpopRecentStart;
	goalPos = *node->getPosition();
	Real distance = 0;
	Bool ahead = false;
	for (const PathNode *next = node->getNextOptimized(); next; node = next, next = next->getNextOptimized())
	{
		const Coord3D &a = *node->getPosition(), &b = *next->getPosition();
		if (!ahead)
			goalPos = b;
		Coord2D dir;
		dir.x = b.x - a.x;
		dir.y = b.y - a.y;
		dir.normalize();
		const Real left = (b.x - pos->x) * dir.x + (b.y - pos->y) * dir.y;
		if (left >= 0)
		{
			distance += left;
			ahead = true;
		}
		else if (!ahead)
			m_cpopRecentStart = next;
	}
	return distance;
}

// -------- the calls of the rest of the game --------

struct Path::Compared
{
	std::vector<const PathNode *> nodes;
	Bool isOptimized, valid;
	Int countdown;
	Coord3D in, posOnPath;
	Real distAlongPath;
	Int layer;
	const PathNode *recentStart;

	explicit Compared(const Path &p) : isOptimized(p.m_isOptimized), valid(p.m_cpopValid), countdown(p.m_cpopCountdown), in(p.m_cpopIn), posOnPath(p.m_cpopOut.posOnPath),
		distAlongPath(p.m_cpopOut.distAlongPath), layer(p.m_cpopOut.layer), recentStart(p.m_cpopRecentStart)
	{
		for (const PathNode *n = p.m_path; n; n = n->getNext())
			nodes.push_back(n->getNextOptimized());
	}
	void restore(Path &p, Bool withNodes) const
	{
		p.m_isOptimized = isOptimized;
		p.m_cpopValid = valid;
		p.m_cpopCountdown = countdown;
		p.m_cpopIn = in;
		p.m_cpopOut.posOnPath = posOnPath;
		p.m_cpopOut.distAlongPath = distAlongPath;
		p.m_cpopOut.layer = static_cast<PathfindLayerEnum>(layer);
		p.m_cpopRecentStart = recentStart;
		size_t i = 0;
		for (PathNode *n = p.m_path; withNodes && n; n = n->getNext())
			n->setNextOptimized(const_cast<PathNode *>(nodes[i++]));
	}
	bool operator==(const Compared &o) const
	{
		return nodes == o.nodes && isOptimized == o.isOptimized && valid == o.valid && countdown == o.countdown && memcmp(&in, &o.in, sizeof(in)) == 0
			&& memcmp(&posOnPath, &o.posOnPath, sizeof(posOnPath)) == 0 && memcmp(&distAlongPath, &o.distAlongPath, sizeof(Real)) == 0 && layer == o.layer
			&& recentStart == o.recentStart;
	}
};

template <typename New, typename Old>
void Path::ask(const char *what, Bool changesNodes, New &&byNew, Old &&byOld)
{
	if (TheRouteMode == ROUTES_NEW)
		byNew();
	else if (TheRouteMode == ROUTES_OLD)
		byOld();
	else
	{
		const Compared before(*this);
		byNew();
		const Compared now(*this);
		before.restore(*this, changesNodes);
		byOld();
		const Compared old(*this);
		if (!(old == now))
		{
			printf("  %.9g %.9g left %.9g layer %d, and %.9g %.9g left %.9g layer %d\n", old.posOnPath.x, old.posOnPath.y, old.distAlongPath, old.layer,
				now.posOnPath.x, now.posOnPath.y, now.distAlongPath, now.layer);
			stopRoutes(what, 0, 1);
		}
		static unsigned count = 0;
		if (++count % 100000 == 0)
			printf("ROUTES compared: %u questions to paths, all the same\n", count);
	}
}

void Path::optimize(const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, Bool blocked)
{
	ask("Path::optimize", true, [&] { newOptimize(obj, acceptableSurfaces, blocked); }, [&] { oldOptimize(obj, acceptableSurfaces, blocked); });
}

void Path::optimizeGroundPath(Bool crusher, Int diameter)
{
	ask("Path::optimizeGroundPath", true, [&] { newOptimizeGroundPath(crusher, diameter); }, [&] { oldOptimizeGroundPath(crusher, diameter); });
}

void Path::computePointOnPath(const Object *obj, const LocomotorSet &locomotorSet, const Coord3D &pos, ClosestPointOnPathInfo &out)
{
	ClosestPointOnPathInfo now;
	ask("Path::computePointOnPath", false, [&] { newComputePointOnPath(obj, locomotorSet, pos, out); now = out; }, [&] { oldComputePointOnPath(obj, locomotorSet, pos, out); });
	if (TheRouteMode == ROUTES_COMPARED && (memcmp(&now.posOnPath, &out.posOnPath, sizeof(Coord3D)) != 0 || now.distAlongPath != out.distAlongPath || now.layer != out.layer))
		stopRoutes("Path::computePointOnPath, answer", 0, 1);
}

Real Path::computeFlightDistToGoal(const Coord3D *pos, Coord3D &goalPos)
{
	Coord3D nowGoal;
	Real now = 0, distance = 0;
	ask("Path::computeFlightDistToGoal", false, [&] { now = distance = newComputeFlightDistToGoal(pos, goalPos); nowGoal = goalPos; }, [&] { distance = oldComputeFlightDistToGoal(pos, goalPos); });
	if (TheRouteMode == ROUTES_COMPARED && (memcmp(&now, &distance, sizeof(Real)) != 0 || memcmp(&nowGoal, &goalPos, sizeof(Coord3D)) != 0))
		stopRoutes("Path::computeFlightDistToGoal, answer", 0, 1);
	return distance;
}
