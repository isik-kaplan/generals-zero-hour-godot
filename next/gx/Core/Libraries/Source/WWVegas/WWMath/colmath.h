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
 *                     $Archive:: /Commando/Code/wwmath/colmath.h                             $*
 *                                                                                             *
 *                       Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                     $Modtime:: 5/04/01 8:25p                                               $*
 *                                                                                             *
 *                    $Revision:: 19                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "vector3.h"
#include "castres.h"

class AAPlaneClass;
class PlaneClass;
class LineSegClass;
class TriClass;
class SphereClass;
class AABoxClass;
class OBBoxClass;
class FrustumClass;

/*
** #define COLMATH_STAT_TRACKING to enable stat tracking for the collision math functions
*/

/**
** CollisionMath
** This is a collection of the low-level math functions for collision detection.
*/
class CollisionMath
{
public:

	////////////////////////////////////////////////////////////////////////////////////////
	// Overlap Functions.
	// Classify the second operand with respect to the first operand.
	// For example Overlap_Test(plane,point) tests whether 'point' is in front of or
	// behind 'plane'.
	// OverlapType: This enumeration is the result of an overlap test.
	// It indicates whether the the object is in the positive (front/outside) space
	// of the volume, the negative (back/inside) space of the volume, or both (overlapping)
	////////////////////////////////////////////////////////////////////////////////////////
	enum OverlapType
	{
		POS				= 0x01,
		NEG				= 0x02,
		ON					= 0x04,
		BOTH				= 0x08,
		OUTSIDE			= POS,
		INSIDE			= NEG,
		OVERLAPPED		= BOTH,
		FRONT				= POS,
		BACK				= NEG
	};

	static OverlapType	Overlap_Test(const PlaneClass & plane,const SphereClass & sphere);

	// AABox functions. Where is operand B with respect to the AABox
	static OverlapType	Overlap_Test(const AABoxClass & box,const Vector3 & point);
	static OverlapType	Overlap_Test(const AABoxClass & box,const LineSegClass & line);

	static OverlapType	Overlap_Test(const FrustumClass & frustum,const SphereClass & sphere);

	// Miscellaneous other Overlap tests
	static OverlapType	Overlap_Test(const Vector3 & min,const Vector3 & max,const LineSegClass & line);

	////////////////////////////////////////////////////////////////////////////////////////
	// Collision Functions.
	// Collide the first operand into the last operand.
	// For example Collide(box,move,tri) tests for collision between a box moving into
	// a triangle.
	////////////////////////////////////////////////////////////////////////////////////////

	static bool		Collide(const LineSegClass & line,const TriClass & tri,CastResultStruct * result);
	static bool		Collide(const LineSegClass & line,const AABoxClass & box,CastResultStruct * result);
	static bool		Collide(const LineSegClass & line,const OBBoxClass & box,CastResultStruct * result);

	////////////////////////////////////////////////////////////////////////////////////////
	// Stats
	// Note that these functions will only work if you have stat tracking enabled
	////////////////////////////////////////////////////////////////////////////////////////
	struct ColmathStatsStruct
	{
		ColmathStatsStruct();
		void Reset();

		int TotalCollisionCount;
		int TotalCollisionHitCount;

		int CollisionRayTriCount;
		int CollisionRayTriHitCount;

		int CollisionAABoxTriCount;
		int CollisionAABoxTriHitCount;
		int CollisionAABoxAABoxCount;
		int CollisionAABoxAABoxHitCount;

		int CollisionOBBoxTriCount;
		int CollisionOBBoxTriHitCount;
		int CollisionOBBoxAABoxCount;
		int CollisionOBBoxAABoxHitCount;
		int CollisionOBBoxOBBoxCount;
		int CollisionOBBoxOBBoxHitCount;
	};

private:

	static ColmathStatsStruct				Stats;
};

/*
** Stat tracking Macros
*/
#define TRACK_COLLISION_RAY_TRI
#define TRACK_COLLISION_RAY_TRI_HIT
#define TRACK_COLLISION_AABOX_TRI
#define TRACK_COLLISION_AABOX_TRI_HIT
#define TRACK_COLLISION_AABOX_AABOX
#define TRACK_COLLISION_AABOX_AABOX_HIT
#define TRACK_COLLISION_OBBOX_TRI
#define TRACK_COLLISION_OBBOX_TRI_HIT
#define TRACK_COLLISION_OBBOX_AABOX
#define TRACK_COLLISION_OBBOX_AABOX_HIT
#define TRACK_COLLISION_OBBOX_OBBOX
#define TRACK_COLLISION_OBBOX_OBBOX_HIT
