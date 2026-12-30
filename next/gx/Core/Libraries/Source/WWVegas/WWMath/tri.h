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

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : WWMath                                                       *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/wwmath/tri.h                                 $*
 *                                                                                             *
 *                       Author:: Greg_h                                                       *
 *                                                                                             *
 *                     $Modtime:: 5/04/01 8:35p                                               $*
 *                                                                                             *
 *                    $Revision:: 14                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "vector4.h"
#include "vector3.h"
#include "vector2.h"
#include <assert.h>

/**
** TriClass
** When the math library needs to deal with triangles, this will be the form used.
** The initial reason for this class is for Commando's collision detection code.  Initially
** I wrote custom code inside the render object for the terrain to perform collision
** detection. Moving the low-level geometrical collision code into the math library makes it
** more re-usable and independent from changes in the rendering code.
*/
class TriClass
{
public:

	const Vector3 *	N;
	const Vector3 *	V[3];

	void Compute_Normal()
	{
		assert(N);
		assert(V[0]);
		assert(V[1]);
		assert(V[2]);

		Vector3::Cross_Product(*(V[1])-*(V[0]),*(V[2])-*(V[0]),(Vector3 *)N);
		((Vector3 *)N)->Normalize();
	}

	bool Contains_Point(const Vector3 & ipoint) const;
};

/*
** Utility functions:
** Functions which have to do with triangles but not neccessarily with TriClass - usually used
** by TriClass but also available for use elsewhere.
*/

// Enums for raycast flags (currently used only for semi-infinite axis-aligned rays)
enum
{
	TRI_RAYCAST_FLAG_NONE			= 0x00,
	TRI_RAYCAST_FLAG_HIT_EDGE		= 0x01,
	TRI_RAYCAST_FLAG_START_IN_TRI	= 0x02
};

// This function does a pure 2D point-in-triangle test. We pass in 3D points both for the
// triangle and test points, but we also pass in the two axes to use (the third axis is ignored,
// so we are actually testing the projection of the four points onto one of the axis planes). The
// triangle points are not assumed to be in any particular winding order (that is checked for
// internally). It is used internally by TriClass::Contains_Point(), and may be used elsewhere.
// If the ray intersects the camera at an edge we also count it as an intersection. We set a bit
// in 'flags' to true in this case (some users of this function need this extra information and
// it is very cheap to compute). We do not modify 'flags' if no edges are hit, so it must be
// initialized outside this function if its value is to be used.
inline bool Point_In_Triangle_2D(const Vector3 &tri_point0, const Vector3 &tri_point1,
	const Vector3 &tri_point2, const Vector3 &test_point, int axis_1, int axis_2,
	unsigned char &flags)
{
	// The function is based on checking signs of determinants, or in a more visually intuitive
	// sense, checking on which side of a line a point lies. For example, if the points run in
	// counter-clockwise order, the interior of the triangle is the intersection of the three
	// half-planes to the left of the directed infinite lines along P0 to P1, P1 to P2, P2 to P0.
	// Therefore the test point is in the triangle iff it is to the left of all three lines (if
	// the points are in clockwise order, we check if it is to the right of the lines).
	Vector2 p0p1(tri_point1[axis_1] - tri_point0[axis_1], tri_point1[axis_2] - tri_point0[axis_2]);
	Vector2 p1p2(tri_point2[axis_1] - tri_point1[axis_1], tri_point2[axis_2] - tri_point1[axis_2]);
	Vector2 p2p0(tri_point0[axis_1] - tri_point2[axis_1], tri_point0[axis_2] - tri_point2[axis_2]);

	// Check which side P2 is relative to P0P1. The sign of this test must equal the sign of all
	// three tests between the lines and the test point for the test point to be inside the
	// triangle. (this test will also tell us if the three points are colinear - if the triangle
	// is degenerate).
	Vector2 p0p2(tri_point2[axis_1] - tri_point0[axis_1], tri_point2[axis_2] - tri_point0[axis_2]);
	float p0p1p2 = Vector2::Perp_Dot_Product(p0p1, p0p2);
	if (p0p1p2 != 0.0f) {

		// The triangle is not degenerate - test three sides
		float side_factor = p0p1p2 > 0.0f ? 1.0f : -1.0f;
		float factors[3];

		// Now perform tests
		Vector2 p0pT(test_point[axis_1] - tri_point0[axis_1], test_point[axis_2] - tri_point0[axis_2]);
		factors[0] = Vector2::Perp_Dot_Product(p0p1, p0pT);
		if (factors[0] * side_factor < 0.0f) {
			return false;
		}
		Vector2 p1pT(test_point[axis_1] - tri_point1[axis_1], test_point[axis_2] - tri_point1[axis_2]);
		factors[1] = Vector2::Perp_Dot_Product(p1p2, p1pT);
		if (factors[1] * side_factor < 0.0f) {
			return false;
		}
		Vector2 p2pT(test_point[axis_1] - tri_point2[axis_1], test_point[axis_2] - tri_point2[axis_2]);
		factors[2] = Vector2::Perp_Dot_Product(p2p0, p2pT);
		if (factors[2] * side_factor < 0.0f) {
			return false;
		}
		if ((factors[0] == 0.0f) || (factors[1] == 0.0f) || (factors[2] == 0.0f)) flags |= TRI_RAYCAST_FLAG_HIT_EDGE;
		return true;

	} else {

		// The triangle is degenerate. This should be a rare case, so it does not matter much if it
		// is a little slower than the non-colinear case.

		// Find the two outer points along the triangle's line ('start' and 'end' points)
		float p0p1dist2 = p0p1.Length2();
		float p1p2dist2 = p1p2.Length2();
		float p2p0dist2 = p1p2.Length2();
		float max_dist2;
		Vector2 pSpE, pSpT;	// 'end' point, test point - both in 'start' points' frame
		if (p0p1dist2 > p1p2dist2) {
			if (p0p1dist2 > p2p0dist2) {
				// points 0 and 1 are the 'outer' points. 0 is 'start' and 1 is 'end'.
				pSpE = p0p1;
				pSpT.Set(test_point[axis_1] - tri_point0[axis_1], test_point[axis_2] - tri_point0[axis_2]);
				max_dist2 = p0p1dist2;
			} else {
				// points 0 and 2 are the 'outer' points. 2 is 'start' and 0 is 'end'.
				pSpE = p2p0;
				pSpT.Set(test_point[axis_1] - tri_point2[axis_1], test_point[axis_2] - tri_point2[axis_2]);
				max_dist2 = p2p0dist2;
			}
		} else {
			if (p1p2dist2 > p2p0dist2) {
				// points 1 and 2 are the 'outer' points. 1 is 'start' and 2 is 'end'.
				pSpE = p1p2;
				pSpT.Set(test_point[axis_1] - tri_point1[axis_1], test_point[axis_2] - tri_point1[axis_2]);
				max_dist2 = p1p2dist2;
			} else {
				// points 0 and 2 are the 'outer' points. 2 is 'start' and 0 is 'end'.
				pSpE = p2p0;
				pSpT.Set(test_point[axis_1] - tri_point2[axis_1], test_point[axis_2] - tri_point2[axis_2]);
				max_dist2 = p2p0dist2;
			}
		}

		if (max_dist2 != 0.0f) {
			// Triangle is line segment, check if test point is colinear with it
			if (Vector2::Perp_Dot_Product(pSpE, pSpT)) {
				// Not colinear
				return false;
			} else {
				// Colinear - is test point's distance from start and end <= segment length?
				Vector2 pEpT = pSpT - pSpE;
				if (pSpT.Length2() <= max_dist2 && pEpT.Length2() <= max_dist2) {
					flags |= TRI_RAYCAST_FLAG_HIT_EDGE;
					return true;
				} else {
					return false;
				}
			}
		} else {
			// All triangle points coincide, check if test point coincides with them
			if (pSpT.Length2() == 0.0f) {
				flags |= TRI_RAYCAST_FLAG_HIT_EDGE;
				return true;
			} else {
				return false;
			}
		}
	}
}

