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
 *                 Project Name : wwmath                                                       *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/wwmath/obbox.h                               $*
 *                                                                                             *
 *                    Org Author:: Greg_h                                                       *
 *                                                                                             *
 *                       Author : Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 06/26/02 4:04p                                             $*
 *                                                                                             *
 *                    $Revision:: 24                                                          $*
 *                                                                                             *
 * 06/26/02 KM Matrix name change to avoid MAX conflicts                                       *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "vector3.h"
#include "matrix3.h"
#include "matrix3d.h"
#include "wwmath.h"
#include "castres.h"

class TriClass;
class AABoxClass;
class PlaneClass;

/*
** OBBoxClass
**
** Oriented-Bounding-Box Class.
** This is a collision box in world space.
** Center - position of the center of the box
** Extents - size of the box
** Basis - rotation matrix defining the orientation of the box
**
** To find the world space coordinates of the "+x,+y,+z" corner of
** the bounding box you could use this equation:
** Vector3 corner = Center + Basis * Extent;
*/
class OBBoxClass
{
public:

	OBBoxClass() { }

	OBBoxClass(const OBBoxClass & that) :
		Basis(that.Basis),
		Center(that.Center),
		Extent(that.Extent)
	{ }

	OBBoxClass(const Vector3 & center,const Vector3 & extent) :
		Basis(1),
		Center(center),
		Extent(extent)
	{ }

	bool operator== (const OBBoxClass &src);
	bool operator!= (const OBBoxClass &src);

	Matrix3x3	Basis;
	Vector3		Center;
	Vector3		Extent;

	static void	Transform(const Matrix3D & tm,const OBBoxClass & in,OBBoxClass * out);
};

inline void OBBoxClass::Transform
(
	const Matrix3D &		tm,
	const OBBoxClass &	in,
	OBBoxClass *			out
)
{
	WWASSERT(out);
	WWASSERT(out!=&in);

	out->Extent = in.Extent;
	Matrix3D::Transform_Vector(tm,in.Center,&(out->Center));
	Matrix3x3::Multiply(tm,in.Basis,&(out->Basis));
}

inline bool OBBoxClass::operator== (const OBBoxClass &src)
{
	return (Center == src.Center) && (Extent == src.Extent) && (Basis == src.Basis);
}

inline bool OBBoxClass::operator!= (const OBBoxClass &src)
{
	return (Center != src.Center) || (Extent != src.Extent) || (Basis != src.Basis);
}
