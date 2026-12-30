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
 *                     $Archive:: /Commando/Code/WWMath/tri.cpp                               $*
 *                                                                                             *
 *                       Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                     $Modtime:: 5/03/01 3:41p                                               $*
 *                                                                                             *
 *                    $Revision:: 8                                                           $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "tri.h"
#include "vector2.h"


struct FDPRec
{
	int axis1;
	int axis2;
	int axis3;
};

static inline void find_dominant_plane_fast(const TriClass & tri, FDPRec& info)
{
	static const FDPRec dominance[3] =
	{
		{ 1, 2, 0 },		// Dominant is the X axis
		{ 0, 2, 1 },		// Dominant is the Y axis
		{ 0, 1, 2 }			// Dominant is the Z axis
	};

	/*
	** Find the largest component of the normal
	*/
	float x = WWMath::Fabsf_Legacy(tri.N->X);
	float y = WWMath::Fabsf_Legacy(tri.N->Y);
	float z = WWMath::Fabsf_Legacy(tri.N->Z);

	float val = x;
	int ni = 0;

	if (y > val)
	{
		ni = 1;
		val = y;
	}

	if (z > val)
	{
		ni = 2;
	}

	info = dominance[ni];
}

static inline void find_dominant_plane(const TriClass & tri, int * axis1,int * axis2,int * axis3)
{
	/*
	** Find the largest component of the normal
	*/
	int ni = 0;
	float x = WWMath::Fabsf_Legacy(tri.N->X);
	float y = WWMath::Fabsf_Legacy(tri.N->Y);
	float z = WWMath::Fabsf_Legacy(tri.N->Z);
	float val = x;

	if (y > val) {
		ni = 1;
		val = y;
	}

	if (z > val) {
		ni = 2;
	}

	/*
	** return the indices of the two axes perpendicular
	*/
	switch (ni)
	{
	case 0:
		// Dominant is the X axis
		*axis1 = 1;
		*axis2 = 2;
		*axis3 = 0;
		break;
	case 1:
		// Dominant is the Y axis
		*axis1 = 0;
		*axis2 = 2;
		*axis3 = 1;
		break;
	case 2:
		// Dominant is the Z axis
		*axis1 = 0;
		*axis2 = 1;
		*axis3 = 2;
		break;
	}
}



void TriClass::Find_Dominant_Plane(int * axis1,int * axis2) const
{
	/*
	** Find the largest component of the normal
	*/
	int ni = 0;
	float x = WWMath::Fabsf_Legacy(N->X);
	float y = WWMath::Fabsf_Legacy(N->Y);
	float z = WWMath::Fabsf_Legacy(N->Z);
	float val = x;

	if (y > val) {
		ni = 1;
		val = y;
	}

	if (z > val) {
		ni = 2;
	}

	/*
	** return the indices of the two axes perpendicular
	*/
	switch (ni)
	{
	case 0:
		// Dominant is the X axis
		*axis1 = 1;
		*axis2 = 2;
		break;
	case 1:
		// Dominant is the Y axis
		*axis1 = 0;
		*axis2 = 2;
		break;
	case 2:
		// Dominant is the Z axis
		*axis1 = 0;
		*axis2 = 1;
		break;
	}
}


// Performs a 2D point-in-triangle test.
// WARNING: Assumes that the point is in the plane of the triangle... use this after you've
// intersected a ray with the plane of the triangle.
bool TriClass::Contains_Point(const Vector3 & ipoint) const
{
/*
** New cross-product based point-containment
*/


/*
** "Optimized" version
*/
	int vi;
	int axis1 = 0;
	int axis2 = 0;
	int axis3 = 0;

	find_dominant_plane(*this,&axis1,&axis2,&axis3);

	bool side[3];

	/*
	** Compute the 2D cross product of edge0 with a vector to the point
	*/
	Vector2 edge;
	Vector2 dp;

	for (vi=0; vi<3; vi++) {

		int va=vi;
		int vb=(vi+1)%3;

		edge.Set((*V[vb])[axis1] - (*V[va])[axis1] , (*V[vb])[axis2] - (*V[va])[axis2]);
		dp.Set(ipoint[axis1] - (*V[va])[axis1] , ipoint[axis2] - (*V[va])[axis2]);
		float cross = edge.X * dp.Y - edge.Y * dp.X;
		side[vi] = (cross >= 0.0f);
	}

	bool my_intersect = ((side[0] == side[1]) && (side[1] == side[2]));
	return my_intersect;


}
