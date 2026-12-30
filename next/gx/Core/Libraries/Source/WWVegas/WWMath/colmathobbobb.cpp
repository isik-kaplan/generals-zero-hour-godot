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
 *                     $Archive:: /Commando/Code/wwmath/colmathobbobb.cpp                     $*
 *                                                                                             *
 *                       Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                     $Modtime:: 1/04/02 6:29p                                               $*
 *                                                                                             *
 *                    $Revision:: 15                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "colmath.h"
#include "obbox.h"
#include "aabox.h"
#include "WWDebug/wwdebug.h"

/*
** Separating Axes have to be rejected if their length is smaller than some epsilon.
** Otherwise, erroneous results can be reported.
*/
#define AXISLEN_EPSILON2	WWMATH_EPSILON * WWMATH_EPSILON	// squared length of a separating axis must be larger than this

enum
{
	/* Axes used in Box-Box intersection tests */
	INTERSECTION = 0,
	AXIS_A0,
	AXIS_A1,
	AXIS_A2,
	AXIS_B0,
	AXIS_B1,
	AXIS_B2,
	AXIS_A0B0,
	AXIS_A0B1,
	AXIS_A0B2,
	AXIS_A1B0,
	AXIS_A1B1,
	AXIS_A1B2,
	AXIS_A2B0,
	AXIS_A2B1,
	AXIS_A2B2
};

/********************************************************************************

	OBBox-OBBox intersection detection

   As with most of the collision detection functions, this code is based on the theorem
	that given any two non-intersecting convex polyhedra, a separating plane/axis
	can be found that will be defined by one of the face normals of one of the polyhedra
	or the cross product of an edge from each polyhedra.

	In the case of two oriented 3D boxes, 15 separating axes must be tested.
	Each of the basis vectors from box A, each of the basis vectors from box B, and
	the cross products of any combination of a basis vector from A and a basis vector
	from B.  Some of these separating axis tests can be optimized.  For example, if
	the axis being tested is a basis vector from the first box, then that box's
	extent does not need to be projected onto the axis...

	The first batch of functions in this module implement a intersection test.
	A boolean is returned indicating whether the two boxes intersect each other
	in any way.

   The OBB-ABB and ABB-OBB functions are also implemented in a way that	re-uses
	the OBB-OBB code.

********************************************************************************/

/**
** ObbIntersectionStruct
** Contains all of the intermediate and temporary values used by
** the set of functions used in detecting intersection for obb's
*/
struct ObbIntersectionStruct
{

	Vector3					C;						// Vector from the center0 to center1
	Vector3					A[3];					// basis vectors for box0
	Vector3					B[3];					// basis vectors for box1
	float						AB[3][3];			// dot products of the basis vectors

	const OBBoxClass &	Box0;
	const OBBoxClass &	Box1;

private:
	//not implemented
	ObbIntersectionStruct(const ObbIntersectionStruct&);
	ObbIntersectionStruct & operator = (const ObbIntersectionStruct&);
};

/********************************************************************************

	OBBox-OBBox collision detection

	This batch of functions implement collision detection for moving oriented
	boxes.  Assuming that the two arbitrarily oriented boxes are moving at a constant
	velocity along a path and not rotating, the time of collision can be found.
	The OBB-ABB and ABB-OBB functions are also implemented in a way that	re-uses
	the OBB-OBB code.

	For the code which computes the point of collision and collision normal, you'll
	have to refer to the paper by Dave Eberly on oriented bounding boxes.  The
	formulas for the collision point are the only part of this I was unable to
	derive myself (they are pretty nasty...)

********************************************************************************/

/**
** ObbCollisionStruct
** Contains all of the intermediate and temporary values used by
** the set of functions used in detecting collisions for obb's
*/
struct ObbCollisionStruct
{

	bool						StartBad;			// Initial configuration is intersecting?
	float						MaxFrac;				// Longest move allowed so far
	int						AxisId;				// Last separating axis
	int						Side;					// which side of the interval

	int						TestAxisId;			// Axis 'id' we're working on
	Vector3					TestAxis;			// Axis that we're working on

	Vector3					C;						// Vector from the center0 to center1
	Vector3					M;						// Move vector relative to stationary box0

	Vector3					A[3];					// basis vectors for box0
	Vector3					B[3];					// basis vectors for box1
	float						AB[3][3];			// dot products of the basis vectors

	const OBBoxClass &	Box0;
	const Vector3 &		Move0;
	const OBBoxClass &	Box1;
	const Vector3 &		Move1;

private:
	//not implemented
	ObbCollisionStruct(const ObbCollisionStruct&);
	ObbCollisionStruct & operator = (const ObbCollisionStruct&);
};

