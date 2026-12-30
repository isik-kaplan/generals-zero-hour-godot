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
 *                     $Archive:: /Commando/Code/wwmath/colmathobbtri.cpp                     $*
 *                                                                                             *
 *                       Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                     $Modtime:: 11/28/01 5:56p                                              $*
 *                                                                                             *
 *                    $Revision:: 16                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "colmath.h"
#include "obbox.h"
#include "tri.h"
#include "WWDebug/wwdebug.h"

/*
** Separating Axes have to be rejected if their length is smaller than some epsilon.
** Otherwise, erroneous results can be reported.
*/
#define AXISLEN_EPSILON2	WWMATH_EPSILON * WWMATH_EPSILON	// squared length of a separating axis must be larger than this

/*
** Axes used in Box-Tri intersection tests
** The axes of the box are A0,A1,A2.  N is the normal of the triangle,
** E0,E1,E2 are direction vectors for the edges of the triangle.
** (the box axes are labeled A0,A1,A2 as a holdover from the obbox-obbox
** collision code which this was derived from where there are two boxes
** A and B)
*/
enum
{
	INTERSECTION = 0,
	AXIS_N,					// normal of the triangle
	AXIS_A0,					// first basis vector of the box
	AXIS_A1,					// second basis vector of the box
	AXIS_A2,					// third basis vector of the box

	AXIS_A0E0,				// box0 x edge0...
	AXIS_A1E0,
	AXIS_A2E0,
	AXIS_A0E1,
	AXIS_A1E1,
	AXIS_A2E1,
	AXIS_A0E2,
	AXIS_A1E2,
	AXIS_A2E2
};

/******************************************************************************************

	OBBox->Triangle collision

   As with most of the collision detection functions, this code is based on the theorem
	that given any two non-intersecting convex polyhedra, a separating plane/axis
	can be found that will be defined by one of the face normals of one of the polyhedra
	or the cross product of an edge from each polyhedra.  The key optimization for
	boxes is that many of these axes are the same.  The normal to a face is the same
	as the axis for four of the edges of the box, etc.

	This test must be done using the tri normal, the three basis vectors
	for the box, and three vectors defined by the cross products of the basis
	and edge vectors.  When testing the basis vectors, there will be two extents for
	the tri (the other two vectors projected onto the axis being tested).
	The appropriate extent must be used in the test (largest value which is pointing
	towards the direction of the box). In addition, I've found that I must test axes
	defined by the cross products of	the move vector and the box axes.  These tests
	catch "false collisions" where the box passes very close to the triangle but does
	not actually hit it.

	Each axis test will use the following logic:
	Project D onto the axis being used, it is the separation distance.  If the
	projection of the extent of the box + the projection of the extent of the
	tri is greater than D*axis then the two intersect

******************************************************************************************/

/**
** BoxTriColStruct
** Scratchpad variables for the OBBox-Triangle collision detection functions.  One instance
** of this structure will be used for all of the local variables and its pointer will be
** handed of to various inline functions for the axis tests.
** Note that much of the code needs the un-normalized triangle normal.  For this reason,
** I have to compute N rather than copying it from the triangle.  (commenting this to
** avoid re-generating a difficult to find bug that I had)
**
** Note that the MaxFrac variable starts negative so that we can accept slightly negative
** fractions (interpenetrations).  But we clamp the returned result to 0.0 so that we never
** allow an object to get more embedded, just to possibly break itself free if it is within
** the epsilon.  This is important because sometimes objects seem to intersect simply due to
** floating point roundoff error...
*/
struct BTCollisionStruct
{

	void Reset()
	{
		StartBad = true;				// true until an axis clears it
		MaxFrac = -1.0f;				// maximum move allowed so far (accept slightly negative but clamp to zero at end)
		AxisId = INTERSECTION;		// axis that allowed the longest move
		Point = 0;						// index of triangle point that was closest to the box
		Side = 0;						// side of the interval

		Vector3::Subtract(*Tri.V[0],Box.Center,&D);				// vector from center of box to vertex 0
		Vector3::Subtract(BoxMove,TriMove,&Move);						// move vector relative to stationary triangle

		Vector3::Subtract(*Tri.V[1],*Tri.V[0],&E[0]);
		Vector3::Subtract(*Tri.V[2],*Tri.V[0],&E[1]);
		Vector3::Subtract(E[1],E[0],&E[2]);

		A[0].Set(Box.Basis[0][0],Box.Basis[1][0],Box.Basis[2][0]);
		A[1].Set(Box.Basis[0][1],Box.Basis[1][1],Box.Basis[2][1]);
		A[2].Set(Box.Basis[0][2],Box.Basis[1][2],Box.Basis[2][2]);

		Vector3::Cross_Product(E[0],E[1],&N);
	}

	bool						StartBad;			// Initial configuration is intersecting?
	float						MaxFrac;				// Longest move allowed so far
	int						AxisId;				// Last separating axis
	int						Point;				// Index of the "closest" triangle point (or one of them)
	int						Side;					// which side of the interval

	int						TestSide;			// Was the axis we're working on flipped
	int						TestAxisId;			// Axis 'id' we're working on
	int						TestPoint;			// Index of the closest vertex
	Vector3					TestAxis;			// Axis we're working on

	Vector3					D;						// Vector from the center of the box to v0
	Vector3					Move;					// Move vector relative to stationary triangle
	float						AE[3][3];			// Dot products of the Basis vectors and edges
	float						AN[3];				// Dot products of the Basis vectors and the normal
	Vector3					AxE[3][3];			// Cross produts of the Basis vectors and edges

	Vector3					A[3];					// basis vectors for the box
	Vector3					E[3];					// edge vectors for the triangle
	Vector3					N;						// normal (NOT normalized!!!)
	Vector3					FinalD;				// Vector from center of box to v0 at end of move

	const OBBoxClass &	Box;
	const TriClass &		Tri;
	const Vector3 &		BoxMove;
	const Vector3 &		TriMove;

private:

	// not implemented
	BTCollisionStruct(const BTCollisionStruct &);
	BTCollisionStruct & operator = (const BTCollisionStruct &);
};

/***********************************************************************************************

	OBBox-Triangle Intersection

	The following code implements a simple boolean intersection check.  It uses the same
	algorithm as the collision function but can avoid some of the calculations.  For a very
	simple implementation of this algorithm, see Oriented_Box_Intersects_Tri in obbox.h

***********************************************************************************************/

/**
** BTIntersectStruct
** Scratchpad variables for the OBBox-Triangle intersection functions.  One instance
** of this structure will be used for all of the local variables and its pointer will be
** handed of to various inline functions for the axis tests.
** Note that much of the code needs the un-normalized triangle normal.  For this reason,
** I have to compute N rather than copying it from the triangle.  (commenting this to
** avoid re-generating a difficult to find bug that I had)
*/
struct BTIntersectStruct
{

	Vector3					D;						// Vector from the center of the box to v0
	float						AE[3][3];			// Dot products of the Basis vectors and edges
	float						AN[3];				// Dot products of the Basis vectors and the normal
	Vector3					AxE[3][3];			// Cross produts of the Basis vectors and edges

	Vector3					A[3];					// basis vectors for the box
	Vector3					E[3];					// edge vectors for the triangle
	Vector3					N;						// normal (NOT normalized!!!)

	Vector3					TestAxis;			// separating axis currently being tested

	const OBBoxClass &	Box;
	const TriClass &		Tri;

private:

	// not implemented
	BTIntersectStruct(const BTIntersectStruct &);
	BTIntersectStruct & operator = (const BTIntersectStruct &);
};

