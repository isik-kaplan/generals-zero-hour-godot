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

// Coldwake: do two shapes touch, and how far apart are they? Derived from EA's PartitionManager.cpp; every formula keeps its order,
// because all computers in a match must get the same bits.
#include "PreRTS.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

namespace nearby
{
// Sine and cosine of the angles units have at the moment: most of them stand still or drive straight on.
struct Turn { Real c, s; };
static Turn turn(Real angle)
{
	struct Known { Real angle; Turn turn; bool used; };
	static Known known[2048];
	Known &k = known[std::bit_cast<UnsignedInt>(angle) * 2654435769u >> 21];
	if (!k.used || std::bit_cast<UnsignedInt>(k.angle) != std::bit_cast<UnsignedInt>(angle)) k = {angle, {Cos(angle), Sin(angle)}, true};
	return k.turn;
}

Shape::Shape(const Coord3D &at, const GeometryInfo &g, Real a) :
	x(at.x), y(at.y), z(at.z), angle(a), major(g.getMajorRadius()), minor(g.getMinorRadius()), height(g.getMaxHeightAbovePosition()), type(g.getGeomType()) {}

static bool circles(const Shape &a, const Shape &b, Coord3D *where)
{
	Coord3D way; way.x = b.x - a.x; way.y = b.y - a.y; way.z = 0.0f;
	if (!(sqr(way.x) + sqr(way.y) <= sqr(a.major + b.major))) return false;
	if (where)
	{
		way.normalize();
		where->x = a.x + way.x * a.major; where->y = a.y + way.y * a.major; where->z = a.z + way.z * a.major;
	}
	return true;
}

// The corners of a that lie in b. Round shapes count as squares.
static Int cornersInside(const Shape &a, const Shape &b, Coord2D &sum)
{
	const Real aMinor = a.type == GEOMETRY_BOX ? a.minor : a.major, bMinor = b.type == GEOMETRY_BOX ? b.minor : b.major;
	const auto [c, s] = turn(a.angle);
	const Real exc = a.major * c, eyc = aMinor * c, exs = a.major * s, eys = aMinor * s;
	const Coord2D corners[4] = {{a.x - exc - eys, a.y + eyc - exs}, {a.x + exc - eys, a.y + eyc + exs}, {a.x - exc + eys, a.y - eyc - exs}, {a.x + exc + eys, a.y - eyc + exs}};
	const auto [bc, bs] = turn(-b.angle);
	Int inside = 0;
	for (const Coord2D &p : corners)
	{
		const Real dx = p.x - b.x, dy = p.y - b.y;
		if (fabsf(dx * bc - dy * bs) <= b.major && fabsf(dx * bs + dy * bc) <= bMinor) { sum.x += p.x; sum.y += p.y; ++inside; }
	}
	return inside;
}

static bool boxes(const Shape &a, const Shape &b, Coord3D *where)
{
	Coord2D sum; sum.x = sum.y = 0.0f;
	Int n = cornersInside(a, b, sum);
	if (n > 0 && !where) return true;
	n += cornersInside(b, a, sum);
	if (n == 0) return false;
	if (where) { where->x = sum.x / n; where->y = sum.y / n; where->z = (a.z + b.z) * 0.5f; }
	return true;
}

static bool flat(const Shape &a, const Shape &b, Coord3D *where)
{
	if (b.type != GEOMETRY_BOX) return a.type != GEOMETRY_BOX ? circles(a, b, where) : boxes(a, b, where);
	return a.type != GEOMETRY_BOX ? boxes(b, a, where) : boxes(a, b, where);
}

static bool sphereAndOther(const Shape &a, const Shape &b, Coord3D *where)
{
	const Real bottom = b.z, top = b.z + b.above();
	if (a.z >= bottom && a.z <= top)
	{
		if (!flat(a, b, where)) return false;
		if (where) where->z = a.z;
		return true;
	}
	// Above or below: take the circle that the sphere has at that height.
	Shape cut = a;
	if (a.z < bottom && a.z + a.major >= bottom) { cut.z = bottom; cut.major = WWMath::Sqrtf(sqr(a.major) - sqr(bottom - a.z)); }
	else if (a.z > top && a.z - a.major <= top) { cut.z = top; cut.major = WWMath::Sqrtf(sqr(a.major) - sqr(a.z - top)); }
	else return false;
	return flat(cut, b, where);
}

bool collide(const Shape &a, const Shape &b, Coord3D *where)
{
	if (a.type == GEOMETRY_SPHERE && b.type == GEOMETRY_SPHERE)
	{
		Coord3D way; way.x = b.x - a.x; way.y = b.y - a.y; way.z = b.z - a.z;
		if (!(sqr(way.x) + sqr(way.y) + sqr(way.z) <= sqr(a.major + b.major))) return false;
		if (where) { way.normalize(); where->x = a.x + way.x * a.major; where->y = a.y + way.y * a.major; where->z = a.z + way.z * a.major; }
		return true;
	}
	if (a.type == GEOMETRY_SPHERE) return sphereAndOther(a, b, where);
	if (b.type == GEOMETRY_SPHERE) return sphereAndOther(b, a, where);
	const Real smallest = std::min(std::min(a.major, a.minor), std::min(b.major, b.minor));
	if (sqr(smallest) > sqr(a.x - b.x) + sqr(a.y - b.y))
	{
		if (where) { where->x = a.x; where->y = a.y; } // EA leaves these two undefined here
	}
	else if (!flat(a, b, where)) return false;
	if (where) where->z = b.z > a.z ? (b.z + a.z + a.above()) * 0.5f : (a.z + b.z + b.above()) * 0.5f;
	return true;
}

bool objectsCollide(const Object *one, const Object *two, Coord3D *where)
{
	if (one->isKindOf(KINDOF_NO_COLLIDE) || two->isKindOf(KINDOF_NO_COLLIDE)) return false;
	// Most pairs only share a cell. No corner is farther out than 1.4143 times the longer side.
	const Coord3D &p = *one->getPosition(), &q = *two->getPosition();
	const GeometryInfo &g = one->getGeometryInfo(), &h = two->getGeometryInfo();
	const Real reach = std::max(g.getMajorRadius(), g.getMinorRadius()) + std::max(h.getMajorRadius(), h.getMinorRadius());
	if (sqr(p.x - q.x) + sqr(p.y - q.y) > sqr(reach) * 2.01f + 1.0f) return false;
	const Shape a(p, g, one->getOrientation()), b(q, h, two->getOrientation());
	return a.z + a.above() >= b.z - b.below() && a.z - a.below() <= b.z + b.above() && collide(a, b, where);
}

Real distance(Int how, const Coord3D &a, const GeometryInfo *ga, const Coord3D &b, const GeometryInfo *gb, Coord3D *way)
{
	const bool space = how == FROM_CENTER_3D || how == FROM_BOUNDINGSPHERE_3D, edges = how == FROM_BOUNDINGSPHERE_2D || how == FROM_BOUNDINGSPHERE_3D;
	Coord3D d; d.x = b.x - a.x; d.y = b.y - a.y; d.z = 0.0f;
	Real square = sqr(d.x) + sqr(d.y);
	if (space)
	{
		d.z = !edges ? b.z - a.z : (b.z + (gb ? gb->getZDeltaToCenterPosition() : 0.0f)) - (a.z + (ga ? ga->getZDeltaToCenterPosition() : 0.0f));
		square += sqr(d.z);
	}
	if (edges)
	{
		const Real size = space ? (ga ? ga->getBoundingSphereRadius() : 0.0f) + (gb ? gb->getBoundingSphereRadius() : 0.0f)
			: (ga ? ga->getBoundingCircleRadius() : 0.0f) + (gb ? gb->getBoundingCircleRadius() : 0.0f);
		if (size > 0.0f)
		{
			const Real whole = WWMath::Sqrtf(square), rest = whole - size, part = rest <= 0.0f ? 0.0f : rest / whole;
			square = rest <= 0.0f ? 0.0f : sqr(rest);
			d.x *= part; d.y *= part; d.z *= part;
		}
	}
	if (way) *way = d;
	return square;
}

Real cosineTo(const Object *from, const Coord3D &to)
{
	const Coord3D at = *from->getPosition();
	const Real x = to.x - at.x, y = to.y - at.y, dist = (Real)WWMath::Sqrtf(x * x + y * y);
	if (dist == 0.0f) return 1.0f; // EA: angle 0
	const Coord3D *const looks = from->getUnitDirectionVector2D();
	const Real inverse = 1.0f / dist, c = looks->x * (x * inverse) + looks->y * (y * inverse);
	return c < -1.0f ? -1.0f : c > 1.0f ? 1.0f : c;
}

bool angleBeyond(Real cosine, Real limit)
{
	static Real limits[4], cosines[4];
	static Int known = 0;
	Int i = 0;
	while (i < known && limits[i] != limit) ++i;
	if (i == 4) return (Real)ACos(cosine) > limit;
	if (i == known) { limits[i] = limit; cosines[i] = Cos(limit); ++known; }
	const bool exact = mode == OURS && fabsf(cosine - cosines[i]) > 0.001f ? cosine < cosines[i] : (Real)ACos(cosine) > limit;
	if (mode == COMPARE && fabsf(cosine - cosines[i]) > 0.001f && exact != (cosine < cosines[i])) differs("angle of cosine %.9g against %.9g", cosine, limit);
	return exact;
}
}
