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

/* $Header: /Commando/Code/wwmath/plane.h 16    5/05/01 5:48p Jani_p $ */
/***********************************************************************************************
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Voxel Technology                                             *
 *                                                                                             *
 *                    File Name : PLANE.h                                                      *
 *                                                                                             *
 *                   Programmer : Greg Hjelstrom                                               *
 *                                                                                             *
 *                   Start Date : 03/17/97                                                     *
 *                                                                                             *
 *                  Last Update : March 17, 1997 [GH]                                          *
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "vector3.h"
#include "sphere.h"

/*
** PlaneClass
**
** 3D-planes.  This class uses the Normal+Distance description of a plane.
** The relationship for all points (p) on the plane is given by:
**
**   N.X * p.X + N.Y * p.Y + N.Z * p.Z = D
**
** BEWARE, if you are used to the Ax + By + Cz + D = 0 description, the
** sign of the D value is inverted.
*/

class PlaneClass
{
public:

	enum { FRONT = 0, BACK, ON };

	enum IntersectionResType
	{
		NO_INTERSECTION = 0, // No intersection when the line is parallel to the plane
		INSIDE_SEGMENT = 1, // The segment INSIDE point A and B intersects the plane
		OUTSIDE_LINE = 2, // The infinite line OUTSIDE point A and B intersects the plane
	};

	Vector3	N;			// Normal of the plane
	float		D;			// Distance along the normal from the origin

	PlaneClass() : N(0.0f,0.0f,1.0f), D(0.0f) { }

	PlaneClass(const Vector3 & normal,const Vector3 & point);
	PlaneClass(const Vector3 & point1,const Vector3 & point2,const Vector3 & point3);

	inline void Set(float a,float b,float c,float d);
	inline void Set(const Vector3 & normal,float dist);
	inline void Set(const Vector3 & normal,const Vector3 & point);
	inline void Set(const Vector3 & point1,const Vector3 & point2,const Vector3 & point3);

	PlaneClass::IntersectionResType Compute_Intersection(const Vector3 & p0,const Vector3 & p1,float * set_t) const;

};

inline PlaneClass::PlaneClass(const Vector3 & normal,const Vector3 & point)
{
	Set(normal,point);
}

inline PlaneClass::PlaneClass(const Vector3 & point1, const Vector3 & point2, const Vector3 & point3)
{
	Set(point1,point2,point3);
}

inline void PlaneClass::Set(float a,float b,float c,float d)
{
	N.X = a;
	N.Y = b;
	N.Z = c;
	D = d;
}

inline void PlaneClass::Set(const Vector3 & normal,float dist)
{
	N = normal;
	D = dist;
}

inline void PlaneClass::Set(const Vector3 & normal,const Vector3 & point)
{
	N = normal;
	D = Vector3::Dot_Product(normal , point);
}

inline void PlaneClass::Set(const Vector3 & point1, const Vector3 & point2, const Vector3 & point3)
{
	Vector3::Cross_Product((point2 - point1), (point3 - point1), &N);
	if (N != Vector3(0.0f, 0.0f, 0.0f)) {
		// Points are not colinear. Normalize N and calculate D.
		N.Normalize();
		D = Vector3::Dot_Product(N, point1);
	} else {
		// They are colinear - return default plane (constructors can't fail).
		N = Vector3(0.0f, 0.0f, 1.0f);
		D = 0.0f;
	}
}

inline PlaneClass::IntersectionResType PlaneClass::Compute_Intersection(const Vector3 & p0,const Vector3 & p1,float * set_t) const
{
	float num,den;
	den = Vector3::Dot_Product(N,p1-p0);

	/*
	** If the denominator is zero, the ray is parallel to the plane
	*/
	if (den == 0.0f) {
		return PlaneClass::NO_INTERSECTION;
	}

	num = -(Vector3::Dot_Product(N,p0) - D);

	*set_t = num/den;

	/*
	** If t is not between 0 and 1, the line containing the segment intersects
	** the plane but the segment does not
	*/
	if ((*set_t < 0.0f) || (*set_t > 1.0f)) {
		return PlaneClass::OUTSIDE_LINE;
	}

	return PlaneClass::INSIDE_SEGMENT;
}

