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
// Coldwake: the map of units, searches in it, and pairs of units that share a cell. Derived from EA's PartitionManager.cpp.
#include "PreRTS.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include <bit>

namespace nearby
{
static bool named(const char *variable) { const char *v = getenv(variable); return v && strstr(v, "near"); }
const Mode mode = named("ZHE_OLD") ? OLD : named("ZHE_COMPARE") ? COMPARE : OURS;
UnsignedInt compared[15];
Int searching;
Tape *tape;

void report()
{
	fprintf(stderr, "ZHE_COMPARE=near, step %u, equal so far: %u searches, %u filter calls, %u collisions, %u pairs, %u cell lists, %u fog rounds, %u unit sights, %u sorted lists, %u searches by filters, %u remembered counts, %u free places, %u lines, %u worths, %u clips, %u models without lamps\n",
		TheGameLogic->getFrame(), compared[0], compared[1], compared[2], compared[3], compared[4], compared[5], compared[6], compared[7], compared[8], compared[9], compared[10], compared[11], compared[12], compared[13], compared[14]);
}

void differs(const char *what, ...)
{
	va_list args; va_start(args, what);
	char text[512]; vsnprintf(text, sizeof text, what, args);
	va_end(args);
	for (FILE *f : {stdout, stderr}) { fprintf(f, "ZHE_COMPARE=near: DIFFERENT at step %u: %s\n", TheGameLogic ? TheGameLogic->getFrame() : 0, text); fflush(f); }
	_Exit(9);
}

static bool ask(PartitionFilter **filters, Object *object)
{
	for (; filters && *filters; ++filters) if (!(*filters)->allow(object)) return false;
	return true;
}

Bool allows(PartitionFilter **filters, Object *object)
{
	if (!tape) return ask(filters, object);
	if (tape->replay)
	{
		if (tape->next >= tape->said.size()) differs("filter call %zu is one too many, unit %d", tape->next, object->getID());
		const auto &said = tape->said[tape->next++];
		if (said.object != object) differs("filter call %zu asks about unit %d, before it was %d", tape->next - 1, object->getID(), said.object->getID());
		++compared[FILTERS];
		if (said.searched) { ++compared[NESTED]; ThePartitionManager->m_near.setSeen(said.seen); }
		return said.yes;
	}
	Tape *const mine = tape; // a filter may search too
	tape = nullptr;
	const Map &map = ThePartitionManager->m_near;
	const UnsignedInt before = map.latest();
	const Bool yes = ask(filters, object), searched = map.latest() != before;
	tape = mine;
	tape->said.push_back({object, yes, searched, searched ? map.seen() : std::vector<PartitionData *>()});
	return yes;
}

void Unit::placed(const Object *object)
{
	const Coord3D &p = *object->getPosition(); const GeometryInfo &g = object->getGeometryInfo();
	x = p.x; y = p.y; z = p.z;
	circle = g.getBoundingCircleRadius(); sphere = g.getBoundingSphereRadius(); toCenter = g.getZDeltaToCenterPosition();
}

// ---- the grid

Int Map::cellOf(Real x, Real y) const
{
	const Int cx = down((x - m_left) * m_inverse), cy = down((y - m_top) * m_inverse);
	return (UnsignedInt)cx < (UnsignedInt)m_width && (UnsignedInt)cy < (UnsignedInt)m_height ? cy * m_width + cx : -1;
}

void Map::open(Int width, Int height, Real cellSize, Real left, Real top)
{
	close();
	m_width = width; m_height = height; m_cellSize = cellSize; m_inverse = (Real)(1.0 / cellSize); m_left = left; m_top = top;
	const size_t cells = (size_t)width * height;
	m_first.assign(cells, nullptr);
	m_words = (width + 63) / 64;
	m_used.assign((size_t)m_words * height, 0);
	m_level.assign(cells * MAX_PLAYER_COUNT, 1); m_hide.assign(cells * MAX_PLAYER_COUNT, 0);
	m_danger.assign(cells * MAX_PLAYER_COUNT, 0); m_value.assign(cells * MAX_PLAYER_COUNT, 0);
	// Two units in neighbouring cells may touch, so one cell of the way does not count.
	const Real w = width * cellSize, h = height * cellSize;
	m_maxRing = REAL_TO_INT_CEIL(WWMath::Sqrt(w * w + h * h) / cellSize);
	m_ring.resize(cells);
	for (Int y = 0; y < height; ++y)
		for (Int x = 0; x < width; ++x)
		{
			const Real dx = std::max(0, x - 1) * cellSize, dy = std::max(0, y - 1) * cellSize;
			m_ring[y * width + x] = REAL_TO_INT_CEIL(WWMath::Sqrtf(dx * dx + dy * dy) / cellSize);
		}
}

void Map::close()
{
	m_first.clear(); m_used.clear(); m_ring.clear(); m_level.clear(); m_hide.clear(); m_danger.clear(); m_value.clear(); pairs.clear();
	m_width = m_height = m_words = 0;
}

// ---- which cells a unit touches

void Map::enter(PartitionData *who, Int room)
{
	Unit &u = who->m_near;
	if (u.touch != u.few) delete[] u.touch;
	u.touch = room <= 4 ? u.few : new Touch[room];
	u.room = room; u.touches = 0;
	u.object = who->getObject();
	u.collides = !u.object || !u.object->isKindOf(KINDOF_NO_COLLIDE);
	if (u.object) u.placed(u.object);
}

void Map::leave(PartitionData *who)
{
	Unit &u = who->m_near;
	for (Int i = 0; i < u.touches; ++i)
	{
		const Touch &t = u.touch[i];
		if (t.next) t.next->prev = t.prev;
		if (t.prev) t.prev->next = t.next;
		else if (!(m_first[t.cell] = t.next)) m_used[t.cell / m_width * m_words + t.cell % m_width / 64] &= ~(1ull << t.cell % m_width % 64);
	}
	u.touches = 0;
}

void Map::touch(PartitionData *who, Int cell)
{
	Unit &u = who->m_near;
	if (u.touches >= u.room) return;
	Touch &t = u.touch[u.touches++], *&first = m_first[cell];
	t = {who, first, nullptr, cell};
	if (first) first->prev = &t;
	else m_used[cell / m_width * m_words + cell % m_width / 64] |= 1ull << cell % m_width % 64;
	first = &t;
}

void Map::touchOnce(PartitionData *who, Int x, Int y)
{
	if ((UnsignedInt)x >= (UnsignedInt)m_width || (UnsignedInt)y >= (UnsignedInt)m_height) return;
	const Int cell = y * m_width + x;
	const Unit &u = who->m_near;
	for (Int i = u.touches; i-- > 0;) if (u.touch[i].cell == cell) return;
	touch(who, cell);
}

void Map::cover(PartitionData *who, GeometryType type, Bool isSmall, const Coord3D &at, Real angle, Real major, Real minor)
{
	leave(who);
	if (isSmall)
	{
		const Real r = std::min(major, m_cellSize * 0.5f);
		const Int x1 = down((at.x - r - m_left) * m_inverse), y1 = down((at.y - r - m_top) * m_inverse);
		const Int x2 = down((at.x + r - m_left) * m_inverse), y2 = down((at.y + r - m_top) * m_inverse);
		for (Int x = x1; x <= x2; ++x) for (Int y = y1; y <= y2; ++y)
			if ((UnsignedInt)x < (UnsignedInt)m_width && (UnsignedInt)y < (UnsignedInt)m_height) touch(who, y * m_width + x);
	}
	else if (type != GEOMETRY_BOX)
	{
		const Int cx = down((at.x - m_left) * m_inverse), cy = down((at.y - m_top) * m_inverse), radius = std::max<Int>(1, REAL_TO_INT_CEIL(major * m_inverse));
		if ((size_t)radius >= m_circles.size()) m_circles.resize(radius + 1);
		std::vector<ICoord2D> &circle = m_circles[radius];
		if (circle.empty())
		{
			const auto line = [&](Int half, Int y)
			{
				for (Int x = -half; x <= half; ++x)
					if (std::none_of(circle.begin(), circle.end(), [&](const ICoord2D &c) { return c.x == x && c.y == y; })) circle.push_back({x, y});
			};
			for (Int x = 0, y = radius - 1, d = 3 - 2 * radius; x <= y; ++x)
			{
				line(x, y); line(x, -y); line(y, x); line(y, -x);
				if (d >= 0) { d += (1 - y) << 2; --y; }
				d += (x << 2) + 6;
			}
		}
		for (const ICoord2D &c : circle)
			if ((UnsignedInt)(cx + c.x) < (UnsignedInt)m_width && (UnsignedInt)(cy + c.y) < (UnsignedInt)m_height) touch(who, (cy + c.y) * m_width + cx + c.x);
	}
	else
	{
		// Samples the box in steps of half a cell. The rounding of these sums decides about cells at the edge.
		const Real c = Cos(angle), s = Sin(angle), step = m_cellSize * 0.5f, perStep = 2.0f * (1.0f / step);
		const Real ydx = s * step, ydy = -c * step, xdx = c * step, xdy = s * step;
		const Int nx = REAL_TO_INT_CEIL(major * perStep), ny = REAL_TO_INT_CEIL(minor * perStep);
		Real left = at.x - major * c - minor * s, top = at.y + minor * c - major * s;
		for (Int iy = 0; iy < ny; ++iy, left += ydx, top += ydy)
		{
			Real x = left, y = top;
			for (Int ix = 0; ix < nx; ++ix, x += xdx, y += xdy) touchOnce(who, down((x - m_left) * m_inverse), down((y - m_top) * m_inverse));
		}
	}
}

Int Map::count(Int cell) const
{
	Int n = 0;
	for (const Touch *t = m_first[cell]; t; t = t->next) ++n;
	return n;
}

// ---- searches

// Gathers the units in range from the cells that have any, sorts them into the order in which the cells would be visited, and only then asks the
// filters: they see the same units in the same order as with EA's code, which walked through all cells. For the single closest unit the rings
// are taken in rounds, and the first unit that passes ends the search after its own ring.
Object *Map::closest(const Object *self, const Coord3D &from, Real maxDist, Int how, PartitionFilter **filters, SimpleObjectIterator *all, Real &bestSqr)
{
	bestSqr = maxDist * maxDist;
	const Real limit = bestSqr;
	Object *best = nullptr;
	const Int reach = maxDist < HUGE_DIST ? std::min<Int>(REAL_TO_INT_CEIL(maxDist * m_inverse), m_maxRing) : m_maxRing;
	if (reach < 0 || m_first.empty()) return best;
	const bool space = how == FROM_CENTER_3D || how == FROM_BOUNDINGSPHERE_3D, edges = how == FROM_BOUNDINGSPHERE_2D || how == FROM_BOUNDINGSPHERE_3D;
	const GeometryInfo *const g = self && edges ? &self->getGeometryInfo() : nullptr;
	const Real z = from.z + (g ? g->getZDeltaToCenterPosition() : 0.0f), size = g ? space ? g->getBoundingSphereRadius() : g->getBoundingCircleRadius() : 0.0f;
	const Int cx = down((from.x - m_left) * m_inverse), cy = down((from.y - m_top) * m_inverse);

	const auto away = [&](const Unit &u) // squared
	{
		const Real dx = u.x - from.x, dy = u.y - from.y;
		Real sqrDist = dx * dx + dy * dy;
		if (space) { const Real dz = (edges ? u.z + u.toCenter : u.z) - z; sqrDist += dz * dz; }
		if (edges)
		{
			const Real sizes = size + (space ? u.sphere : u.circle);
			if (sizes > 0.0f) { const Real rest = WWMath::Sqrtf(sqrDist) - sizes; sqrDist = rest <= 0.0f ? 0.0f : rest * rest; }
		}
		return sqrDist;
	};
	uint64_t lastRing = reach;

	// A filter may search too: "can I attack this" asks whether the unit would collide there. All of EA's searches share one mark for "seen". So after
	// that the outer search has forgotten what it saw, and skips what the inner one came across. The results depend on it, so both then go
	// through the cells one by one as EA's code does. "after" is the place where the outer one was interrupted.
	const auto walk = [&](bool begun, uint64_t after)
	{
		std::vector<uint64_t> places;
		for (Int y = 0; y < m_height; ++y) for (Int word = 0; word < m_words; ++word)
			for (uint64_t used = m_used[y * m_words + word]; used; used &= used - 1)
			{
				const Int x = word * 64 + std::countr_zero(used);
				if (abs(y - cy) >= m_height || abs(x - cx) >= m_width) continue;
				const uint64_t ring = m_ring[(size_t)abs(y - cy) * m_width + abs(x - cx)], order = ring << 48 | (uint64_t)(y - cy + m_height) << 32 | (uint64_t)(x - cx + m_width) << 16;
				if (ring <= lastRing && (!begun || order >= (after & ~0xFFFFull))) places.push_back(order);
			}
		std::sort(places.begin(), places.end());
		for (uint64_t order : places)
		{
			if (order >> 48 > lastRing) break;
			const Int y = (Int)(order >> 32 & 0xFFFF) - m_height + cy, x = (Int)(order >> 16 & 0xFFFF) - m_width + cx;
			for (const Touch *t = m_first[y * m_width + x]; t; t = t->next, ++order)
			{
				Unit &u = t->who->m_near;
				if ((begun && order <= after) || !u.object || u.object == self || u.seen == m_search) continue;
				u.seen = m_search;
				const Real sqrDist = away(u);
				if (!(sqrDist < bestSqr) || !allows(filters, u.object)) continue;
				if (all) { all->insert(u.object, sqrDist); continue; }
				if (!best) lastRing = order >> 48;
				best = u.object; bestSqr = sqrDist;
			}
		}
	};
	const UnsignedInt search = ++m_search;
	if (searching > 1) { walk(false, 0); return best; }

	std::vector<Found> found; // taken from the map and given back
	found.swap(m_found); found.clear();
	for (Int inner = -1, outer = all ? reach : std::min<Int>(reach, 8);; inner = outer, outer = std::min<Int>(reach, outer * 2))
	{
		const size_t start = found.size();
		const Int right = std::min(outer + 1, m_width - 1), under = std::min(outer + 1, m_height - 1);
		const Int x1 = std::max(0, cx - right), x2 = std::min(m_width - 1, cx + right), y1 = std::max(0, cy - under), y2 = std::min(m_height - 1, cy + under);
		if (x1 <= x2) for (Int y = y1; y <= y2; ++y)
		{
			const UnsignedShort *const rings = &m_ring[(size_t)abs(y - cy) * m_width];
			for (Int word = x1 / 64; word <= x2 / 64; ++word)
			{
				uint64_t used = m_used[y * m_words + word];
				if (word == x1 / 64) used &= ~0ull << x1 % 64;
				if (word == x2 / 64) used &= ~0ull >> (63 - x2 % 64);
				for (; used; used &= used - 1)
				{
					const Int x = word * 64 + std::countr_zero(used), ring = rings[abs(x - cx)];
					if (ring <= inner || ring > outer) continue;
					uint64_t order = (uint64_t)ring << 48 | (uint64_t)(y - cy + m_height) << 32 | (uint64_t)(x - cx + m_width) << 16;
					for (const Touch *t = m_first[y * m_width + x]; t; t = t->next, ++order)
					{
						Unit &u = t->who->m_near;
						if (u.seen == search) // it touches more than one cell: the first one counts
						{
							if (u.found >= 0 && order < found[u.found].order) found[u.found].order = order;
							continue;
						}
						const Object *const object = u.object;
						if (!object || object == self) continue;
						if (mode == COMPARE)
						{
							Unit now; now.placed(object);
							if (now.x != u.x || now.y != u.y || now.z != u.z || now.circle != u.circle || now.sphere != u.sphere || now.toCenter != u.toCenter) differs("our copy of the place or size of unit %d is old", object->getID());
						}
						const Real sqrDist = away(u);
						u.seen = search; u.found = -1;
						if (!(sqrDist < limit)) continue;
						u.found = (Int)found.size();
						found.push_back({order, sqrDist, t->who});
					}
				}
			}
		}
		std::sort(found.begin() + start, found.end(), [](const Found &a, const Found &b) { return a.order < b.order; });
		for (size_t i = start; i < found.size() && found[i].order >> 48 <= lastRing; ++i)
		{
			const Real sqrDist = found[i].sqr;
			Object *const object = found[i].who->m_near.object;
			if (!(sqrDist < bestSqr)) continue;
			if (allows(filters, object))
			{
				if (all) all->insert(object, sqrDist);
				else
				{
					if (!best) lastRing = found[i].order >> 48;
					best = object; bestSqr = sqrDist;
				}
			}
			if (m_search != search) { walk(true, found[i].order); found.swap(m_found); return best; }
		}
		if (best || outer >= reach) break;
	}
	found.swap(m_found);
	return best;
}

std::vector<PartitionData *> Map::seen() const
{
	std::vector<PartitionData *> units;
	for (const Touch *t : m_first) for (; t; t = t->next) if (t->who->m_near.seen == m_search) units.push_back(t->who);
	return units;
}

void Map::setSeen(const std::vector<PartitionData *> &units)
{
	++m_search;
	for (PartitionData *who : units) who->m_near.seen = m_search;
}

// ---- pairs of units that share a cell

void Map::startPairs()
{
	pairs.clear();
	++m_pairRound;
}

// Every pair once, by whoever comes first. The later one of a pair begins with those that found it already.
void Map::addPairs(PartitionData *who)
{
	Unit &u = who->m_near;
	if (!u.collides) return;
	const auto begin = [&](Unit &unit) { if (unit.pairRound != m_pairRound) { unit.pairRound = m_pairRound; unit.lastPair = -1; unit.paired = false; } };
	const UnsignedInt search = ++m_search;
	begin(u);
	if (u.paired) { for (const Pair &p : pairs) if (p.a == who) p.b->m_near.seen = search; } // cannot happen: once in an update
	u.paired = true;
	for (Int i = u.lastPair; i >= 0; i = pairs[i].next) if (pairs[i].a) pairs[i].a->m_near.seen = search;
	for (Int i = 0; i < u.touches; ++i)
		for (const Touch *t = m_first[u.touch[i].cell]; t; t = t->next)
		{
			PartitionData *const other = t->who;
			Unit &o = other->m_near;
			if (o.seen == search || other == who) continue;
			o.seen = search;
			if (!o.collides || !o.object) continue;
			begin(o);
			pairs.push_back({who, other, o.lastPair});
			o.lastPair = (Int)pairs.size() - 1;
		}
}

void Map::forget(PartitionData *who)
{
	for (Pair &p : pairs) if (p.a == who || p.b == who) p.a = p.b = nullptr;
}
}
