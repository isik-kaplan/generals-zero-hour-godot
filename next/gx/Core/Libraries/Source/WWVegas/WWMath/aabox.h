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
 *                     $Archive:: /Commando/Code/wwmath/aabox.h                               $*
 *                                                                                             *
 *                       Author:: Greg_h                                                       *
 *                                                                                             *
 *                     $Modtime:: 5/08/01 6:35p                                               $*
 *                                                                                             *
 *                    $Revision:: 30                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "matrix3d.h"
#include "lineseg.h"
#include "colmath.h"

class AABoxClass;
class MinMaxAABoxClass;
class OBBoxClass;
class TriClass;
class PlaneClass;
struct CastResultStruct;

/*
** AABoxClass
**
** Axis-Aligned Boxes.  I've coded these similar to the OrientedBoxClass only
** without a rotation matrix.  A similar algorithm is used to test the box
** for intersection.
*/
class AABoxClass
{

public:

	WWINLINE AABoxClass() { }

	WWINLINE AABoxClass(const Vector3 & center,const Vector3 & extent) :
		Center(center),
		Extent(extent)
	{ }

	AABoxClass(const MinMaxAABoxClass & minmaxbox) { Init(minmaxbox); }

	AABoxClass(Vector3 * points,int num) { Init(points,num); }

	bool operator== (const AABoxClass &src);
	bool operator!= (const AABoxClass &src);

	WWINLINE void		Init(const Vector3& center,const Vector3 & extent) { Center = center; Extent = extent; }
	WWINLINE void		Init(Vector3 * points,int num);
	WWINLINE void		Init(const MinMaxAABoxClass & minmaxbox);
	void		Init(const LineSegClass & line);
	void		Init_Min_Max(const Vector3 & min,const Vector3 & max);

	void		Transform(const Matrix3D & tm);

	Vector3	Center;			// world space center
	Vector3	Extent;			// size of the box in the three directions

};

/*
** MinMaxAABoxClass
** This is another form of an AABox.  It can be faster to build one of these
** and then convert it into a center-extent AABox in some cases.  Its purpose
** is basically that.
*/
class MinMaxAABoxClass
{
public:

	WWINLINE MinMaxAABoxClass() { }

	WWINLINE MinMaxAABoxClass(const Vector3 & min_corner,const Vector3 & max_corner) :
		MinCorner(min_corner),
		MaxCorner(max_corner)
	{
	}

	WWINLINE void		Init(Vector3 * points,int num);
	WWINLINE void		Init(const AABoxClass & box);

	void		Add_Box(const AABoxClass & box);

	void		Transform(const Matrix3D & tm);

	Vector3	MinCorner;
	Vector3	MaxCorner;
};

// Note that this function expands the box to enclose its transformed form.
WWINLINE void	AABoxClass::Transform(const Matrix3D & tm)
{
	Vector3 oldcenter = Center;
	Vector3 oldextent = Extent;
	tm.Transform_Center_Extent_AABox(oldcenter,oldextent,&Center,&Extent);
}

WWINLINE  bool AABoxClass::operator== (const AABoxClass &src)
{
	return (Center == src.Center) && (Extent == src.Extent);
}

WWINLINE bool AABoxClass::operator!= (const AABoxClass &src)
{
	return (Center != src.Center) || (Extent != src.Extent);
}

WWINLINE void AABoxClass::Init(Vector3 * points,int num)
{
	Vector3 Min = points[0];
	Vector3 Max = points[0];

	for (int i=1; i<num; i++) {
		if (Min.X > points[i].X) Min.X = points[i].X;
		if (Min.Y > points[i].Y) Min.Y = points[i].Y;
		if (Min.Z > points[i].Z) Min.Z = points[i].Z;

		if (Max.X < points[i].X) Max.X = points[i].X;
		if (Max.Y < points[i].Y) Max.Y = points[i].Y;
		if (Max.Z < points[i].Z) Max.Z = points[i].Z;
	}

	Center = (Max + Min) * 0.5f;
	Extent = (Max - Min) * 0.5f;
}

WWINLINE void AABoxClass::Init(const MinMaxAABoxClass & mmbox)
{
	Center = (mmbox.MaxCorner + mmbox.MinCorner) * 0.5f;
	Extent = (mmbox.MaxCorner - mmbox.MinCorner) * 0.5f;
}

WWINLINE void AABoxClass::Init(const LineSegClass & line)
{
	Vector3 min_corner = line.Get_P0();
	Vector3 max_corner = line.Get_P0();

	if (min_corner.X > line.Get_P1().X) min_corner.X = line.Get_P1().X;
	if (min_corner.Y > line.Get_P1().Y) min_corner.Y = line.Get_P1().Y;
	if (min_corner.Z > line.Get_P1().Z) min_corner.Z = line.Get_P1().Z;

	if (max_corner.X < line.Get_P1().X) max_corner.X = line.Get_P1().X;
	if (max_corner.Y < line.Get_P1().Y) max_corner.Y = line.Get_P1().Y;
	if (max_corner.Z < line.Get_P1().Z) max_corner.Z = line.Get_P1().Z;

	Center = (max_corner + min_corner) * 0.5f;
	Extent = (max_corner - min_corner) * 0.5f;
}

WWINLINE void AABoxClass::Init_Min_Max(const Vector3 & min,const Vector3 & max)
{
	Center = (max + min) * 0.5f;
	Extent = (max - min) * 0.5f;
}

WWINLINE void MinMaxAABoxClass::Init(Vector3 * points,int num)
{
	assert(num > 0);
	assert(points != nullptr);
	MinCorner = points[0];
	MaxCorner = points[0];
	for (int i=0; i<num; i++) {
		MinCorner.Update_Min(points[i]);
		MaxCorner.Update_Max(points[i]);
	}
}

WWINLINE void MinMaxAABoxClass::Init(const AABoxClass & box)
{
	MinCorner = box.Center - box.Extent;
	MaxCorner = box.Center + box.Extent;
}

WWINLINE void MinMaxAABoxClass::Add_Box(const AABoxClass & box)
{
	if (box.Extent == Vector3(0.0f, 0.0f, 0.0f)) return;

	MinCorner.Update_Min(box.Center - box.Extent);
	MaxCorner.Update_Max(box.Center + box.Extent);
}

// Updates this box to enclose its transformed version.
WWINLINE void MinMaxAABoxClass::Transform(const Matrix3D & tm)
{
	Vector3 oldmin = MinCorner;
	Vector3 oldmax = MaxCorner;
	tm.Transform_Min_Max_AABox(oldmin,oldmax,&MinCorner,&MaxCorner);
}

