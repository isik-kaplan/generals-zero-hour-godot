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

/* $Header: /Commando/Code/wwmath/vector2.h 24    7/06/01 9:43a Byon_g $ */
/***********************************************************************************************
 ***                  Confidential - Westwood Studios                                        ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Westwood 3D                                                  *
 *                                                                                             *
 *                    File Name : VECTOR2.h                                                    *
 *                                                                                             *
 *                   Programmer : Greg Hjelstrom                                               *
 *                                                                                             *
 *                   Start Date : 02/24/97                                                     *
 *                                                                                             *
 *                  Last Update : February 24, 1997 [GH]                                       *
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "wwmath.h"
#include <math.h>

/*
** 2-Dimensional Vectors
*/

class Vector2
{

public:

	union {
		float	X;
		float U;
	};

	union {
		float	Y;
		float V;
	};

	// Constructors
	WWINLINE Vector2() {};
	WWINLINE Vector2(const Vector2 & v) { X = v.X; Y = v.Y; }
	WWINLINE Vector2(float x, float y) { X = x; Y = y; }
	WWINLINE Vector2(const float vector[2]) { X = vector[0]; Y = vector[1]; }

	// Assignment
	WWINLINE Vector2 & operator = (const Vector2 & v) { X = v[0]; Y = v[1]; return *this; }
	WWINLINE void	Set(float x, float y) { X = x; Y = y; }
	WWINLINE void	Set(const Vector2 & v) { X = v.X; Y = v.Y; }

	// Array access
	WWINLINE float &	operator [](int i) { return (&X)[i]; }
	WWINLINE const float &  operator [](int i) const { return (&X)[i]; }

	// normalize, compute length
	WWINLINE void	Normalize();
	WWINLINE float Length() const;
	WWINLINE float Length2() const;

	// unary operators
	WWINLINE Vector2 operator-() const { return Vector2(-X,-Y); }
	WWINLINE Vector2 operator+() const { return *this; }

	WWINLINE Vector2 & operator += (const Vector2 & v) { X += v.X; Y += v.Y; return *this; }
	WWINLINE Vector2 & operator -= (const Vector2 & v) { X -= v.X; Y -= v.Y; return *this; }
	WWINLINE Vector2 & operator *= (float k) { X = (float)(X*k); Y=(float)(Y*k); return *this; }
	WWINLINE Vector2 & operator /= (float k) { k=1.0f/k; X*=k; Y*=k; return *this; }

	// scalar multiplication, division
	WWINLINE friend Vector2 operator * (const Vector2 &a,float k);
	WWINLINE friend Vector2 operator * (float k,const Vector2 &a);
 	WWINLINE friend Vector2 operator / (const Vector2 &a,float k);

	// vector addition,subtraction
	WWINLINE friend Vector2 operator + (const Vector2 &a,const Vector2 &b);
	WWINLINE friend Vector2 operator - (const Vector2 &a,const Vector2 &b);

	// dot product / inner product
	WWINLINE friend float operator * (const Vector2 &a,const Vector2 &b);
	static WWINLINE float Dot_Product(const Vector2 &a,const Vector2 &b);

	// dot product between a and perpendicular vector to b
	static float Perp_Dot_Product(const Vector2 &a,const Vector2 &b);

	// Equality operators
	friend bool operator == (const Vector2 &a,const Vector2 &b);
	friend bool operator != (const Vector2 &a,const Vector2 &b);

	// Rotation
	WWINLINE void Rotate(float theta);
	WWINLINE void Rotate(float s, float c);

	// verify that none of the members of this vector are invalid floats
	WWINLINE bool Is_Valid() const;

};

WWINLINE Vector2 operator * (const Vector2 &a,float k)
{
	float a0k(a[0] * k);
	float a1k(a[1] * k);
	return Vector2(a0k,a1k);
}

WWINLINE Vector2 operator * (float k, const Vector2 &a)
{
	float a0k(a[0] * k);
	float a1k(a[1] * k);
	return Vector2(a0k,a1k);
}

WWINLINE Vector2 operator / (const Vector2 &a,float k)
{
	float ook=1.0f/k;
	float a0ook(a[0] * ook);
	float a1ook(a[1] * ook);
	return Vector2(a0ook,a1ook);
}

WWINLINE Vector2 operator + (const Vector2 &a,const Vector2 &b)
{
	return Vector2(
							a.X + b.X,
							a.Y + b.Y
						);
}

WWINLINE Vector2 operator - (const Vector2 &a,const Vector2 &b)
{
	return Vector2(
							a.X - b.X,
							a.Y - b.Y
						);
}

WWINLINE float operator * (const Vector2 &a,const Vector2 &b)
{
	return	a.X*b.X + a.Y*b.Y;
}

WWINLINE float Vector2::Dot_Product(const Vector2 &a,const Vector2 &b)
{
	return a*b;
}

WWINLINE float Vector2::Perp_Dot_Product(const Vector2 &a,const Vector2 &b)
{
	return a.X * -b.Y + a.Y * b.X;
}

WWINLINE bool operator == (const Vector2 &a,const Vector2 &b)
{
	bool a0b0(a[0] == b[0]);
	bool a1b1(a[1] == b[1]);
	return ( a0b0 & a1b1);
}

WWINLINE bool operator != (const Vector2 &a,const Vector2 &b)
{
	bool a0b0(a[0] != b[0]);
	bool a1b1(a[1] != b[1]);
	return ( a0b0 | a1b1);
}

WWINLINE void Vector2::Normalize()
{
	float len2 = Length2();
	if (len2 != 0.0f) {
		float oolen = WWMath::Inv_Sqrt_Legacy(len2);
		X *= oolen;
		Y *= oolen;
	}
}

WWINLINE Vector2 Normalize(const Vector2 & vec)
{
	float len2 = vec.Length2();
	if (len2 != 0.0f) {
		float oolen = WWMath::Inv_Sqrt_Legacy(len2);
		return vec / oolen;
	}
	return Vector2(0.0f,0.0f);
}

WWINLINE float Vector2::Length() const
{
	return WWMath::Sqrt(Length2());
}

// Returns the square of the length of the vector.
WWINLINE float Vector2::Length2() const
{
	return (X*X + Y*Y);
}

WWINLINE void Vector2::Rotate(float theta)
{
	Rotate(WWMath::Sinf_Legacy(theta), WWMath::Cosf_Legacy(theta));
}

WWINLINE void Vector2::Rotate(float s, float c)
{
	float new_x = X * c + Y * -s;
	float new_y = X * s + Y * c;
	X = new_x;
	Y = new_y;
}

WWINLINE bool Vector2::Is_Valid() const
{
	return (WWMath::Is_Valid_Float(X) && WWMath::Is_Valid_Float(Y));
}

