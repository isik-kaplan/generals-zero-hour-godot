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

/* $Header: /Commando/Code/wwmath/matrix3.h 36    5/11/01 7:11p Jani_p $ */
/***********************************************************************************************
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : WW3D                                                         *
 *                                                                                             *
 *                    File Name : MATRIX3.h                                                    *
 *                                                                                             *
 *               Org Programmer : Greg Hjelstrom                                               *
 *                                                                                             *
 *                       Author : Kenny Mitchell                                               *
 *                                                                                             *
 *                   Start Date : 06/02/97                                                     *
 *                                                                                             *
 *                  Last Update : June 6, 2002 [KM]                                            *
 *                                                                                             *
 * 06/26/02 KM Matrix name change to avoid MAX conflicts                                       *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "vector3.h"
#include "WWDebug/wwdebug.h"
#ifdef _UNIX
#include "osdep.h"
#endif

class Matrix3D;
class Matrix4x4;
class Quaternion;

class Matrix3x3
{
public:

	/*
	** Constructors
	*/
	WWINLINE Matrix3x3() {};
	WWINLINE Matrix3x3(const Matrix3x3 & m);

	WWINLINE explicit Matrix3x3(bool identity);
	WWINLINE explicit Matrix3x3(const Vector3 & v0, const Vector3 & v1, const Vector3 & v2);
	WWINLINE explicit Matrix3x3(
		float m11,float m12,float m13,
		float m21,float m22,float m23,
		float m31,float m32,float m33
	);

	/*
	** 'Set' functions
	*/
	void Set(const Matrix3D & m);
	void Set(const Matrix4x4 & m);
	WWINLINE void Set(const Vector3 & v0, const Vector3 & v1, const Vector3 & v2);
	WWINLINE void Set(
		float m11,float m12,float m13,
		float m21,float m22,float m23,
		float m31,float m32,float m33
	);
	WWINLINE void Set(const Vector3 & axis,float angle);
	WWINLINE void Set(const Vector3 & axis,float s_angle,float c_angle);
	void Set(const Quaternion & q);

	/*
	** Access operators
	*/
	WWINLINE Vector3 & operator [] (int i) { return Row[i]; }
	WWINLINE const Vector3 & operator [] (int i) const { return Row[i]; }

	/*
	** Transpose and Inverse
	*/
	WWINLINE Matrix3x3	Transpose	() const;

	/*
	** Assignment operators
	*/
	WWINLINE Matrix3x3 & operator = (const Matrix3x3 & m);
	Matrix3x3 & operator = (const Matrix3D & m);
	Matrix3x3 & operator = (const Matrix4x4 & m);

	WWINLINE Matrix3x3 & operator += (const Matrix3x3 & m);
	WWINLINE Matrix3x3 & operator -= (const Matrix3x3 & m);
	WWINLINE Matrix3x3 & operator *= (float d);
	WWINLINE Matrix3x3 & operator /= (float d);

	/*
	** These functions return a vector representing the direction an
   ** axis is pointing.
   */
	WWINLINE Vector3 Get_X_Vector() const;
	WWINLINE Vector3 Get_Z_Vector() const;
	WWINLINE void Get_X_Vector(Vector3 * set_x) const;
	WWINLINE void Get_Z_Vector(Vector3 * set_z) const;

	/*
	** Negation
	*/
	WWINLINE friend Matrix3x3 operator - (const Matrix3x3& a);

	/*
	** Scalar multiplication and division
	*/
	WWINLINE friend Matrix3x3 operator * (const Matrix3x3& a,float d);
	WWINLINE friend Matrix3x3 operator * (float d,const Matrix3x3& a);
	WWINLINE friend Matrix3x3 operator / (const Matrix3x3& a,float d);

	/*
	** matrix addition
	*/
	WWINLINE friend Matrix3x3 operator + (const Matrix3x3& a, const Matrix3x3& b);
	static WWINLINE void Add(const Matrix3x3 & a, const Matrix3x3 & b,Matrix3x3 * res);

	/*
	** matrix subtraction
	*/
	WWINLINE friend Matrix3x3 operator - (const Matrix3x3 & a, const Matrix3x3 & b);

	/*
	** matrix multiplication
	*/
	WWINLINE friend Matrix3x3 operator * (const Matrix3x3 & a, const Matrix3x3 & b);
	WWINLINE friend Matrix3x3 operator * (const Matrix3D & a, const Matrix3x3 & b);
	WWINLINE friend Matrix3x3 operator * (const Matrix3x3 & a, const Matrix3D & b);

	static void Multiply(const Matrix3D & a, const Matrix3x3 & b,Matrix3x3 * res);

	/*
	** Matrix-Vector multiplication
	*/
	WWINLINE friend Vector3 operator * (const Matrix3x3 & a, const Vector3 & v);

	/*
	** Comparison operators
	*/
	WWINLINE friend int operator == (const Matrix3x3 & a, const Matrix3x3 & b);
	WWINLINE friend int operator != (const Matrix3x3 & a, const Matrix3x3 & b);

	/*
	** Some useful pre-initialized Matrix3x3's
	*/
	static const Matrix3x3			Identity;
	static const Matrix3x3			RotateX90;
	static const Matrix3x3			RotateX180;
	static const Matrix3x3			RotateX270;
	static const Matrix3x3			RotateY90;
	static const Matrix3x3			RotateY180;
	static const Matrix3x3			RotateY270;
	static const Matrix3x3			RotateZ90;
	static const Matrix3x3			RotateZ180;
	static const Matrix3x3			RotateZ270;

protected:

	Vector3 Row[3];

};

WWINLINE Matrix3x3::Matrix3x3(bool identity)
{
	if (identity) {
		Row[0].Set(1.0,0.0,0.0);
		Row[1].Set(0.0,1.0,0.0);
		Row[2].Set(0.0,0.0,1.0);
	}
}

WWINLINE Matrix3x3::Matrix3x3(const Matrix3x3 & m)
{
	Row[0] = m.Row[0]; Row[1] = m.Row[1]; Row[2] = m.Row[2];
}

WWINLINE Matrix3x3::Matrix3x3(const Vector3 & r0, const Vector3 & r1, const Vector3 & r2)
{
	Row[0] = r0;
	Row[1] = r1;
	Row[2] = r2;
}

WWINLINE void Matrix3x3::Set(const Vector3 & r0, const Vector3 & r1, const Vector3 & r2)
{
	Row[0] = r0;
	Row[1] = r1;
	Row[2] = r2;
}

WWINLINE Matrix3x3::Matrix3x3
(
	float m11,float m12,float m13,
	float m21,float m22,float m23,
	float m31,float m32,float m33
)
{
	Row[0].Set(m11,m12,m13);
	Row[1].Set(m21,m22,m23);
	Row[2].Set(m31,m32,m33);
}

WWINLINE void Matrix3x3::Set
(
	float m11,float m12,float m13,
	float m21,float m22,float m23,
	float m31,float m32,float m33
)
{
	Row[0].Set(m11,m12,m13);
	Row[1].Set(m21,m22,m23);
	Row[2].Set(m31,m32,m33);
}

WWINLINE void Matrix3x3::Set(const Vector3 & axis,float angle)
{
	Set(axis,WWMath::Sinf(angle),WWMath::Cosf(angle));
}

WWINLINE void Matrix3x3::Set(const Vector3 & axis,float s,float c)
{
	WWASSERT(WWMath::Fabsf_Legacy(axis.Length2() - 1.0f) < 0.001f);

	Row[0].Set(
		(float)(axis[0]*axis[0] + c*(1.0f - axis[0]*axis[0])),
		(float)(axis[0]*axis[1]*(1.0f - c) - axis[2]*s),
		(float)(axis[2]*axis[0]*(1.0f - c) + axis[1]*s)
	);

	Row[1].Set(
		(float)(axis[0]*axis[1]*(1.0f - c) + axis[2]*s),
		(float)(axis[1]*axis[1] + c*(1.0f - axis[1]*axis[1])),
		(float)(axis[1]*axis[2]*(1.0f - c) - axis[0]*s)
	);

	Row[2].Set(
		(float)(axis[2]*axis[0]*(1.0f - c) - axis[1]*s),
		(float)(axis[1]*axis[2]*(1.0f - c) + axis[0]*s),
		(float)(axis[2]*axis[2] + c*(1 - axis[2]*axis[2]))
	);
}

WWINLINE Matrix3x3 Matrix3x3::Transpose() const
{
    return Matrix3x3(
			Vector3(Row[0][0], Row[1][0], Row[2][0]),
			Vector3(Row[0][1], Row[1][1], Row[2][1]),
			Vector3(Row[0][2], Row[1][2], Row[2][2])
	);
}

WWINLINE Matrix3x3 & Matrix3x3::operator = (const Matrix3x3 & m)
{
	Row[0] = m.Row[0]; Row[1] = m.Row[1]; Row[2] = m.Row[2];
	return *this;
}

WWINLINE Matrix3x3& Matrix3x3::operator += (const Matrix3x3 & m)
{
	Row[0] += m.Row[0]; Row[1] += m.Row[1]; Row[2] += m.Row[2];
	return *this;
}

WWINLINE Matrix3x3& Matrix3x3::operator -= (const Matrix3x3 & m)
{
	Row[0] -= m.Row[0]; Row[1] -= m.Row[1]; Row[2] -= m.Row[2];
	return *this;
}

WWINLINE Matrix3x3& Matrix3x3::operator *= (float d)
{
	Row[0] *= d; Row[1] *= d; Row[2] *= d;
	return *this;
}

WWINLINE Matrix3x3& Matrix3x3::operator /= (float d)
{
	Row[0] /= d; Row[1] /= d; Row[2] /= d;
	return *this;
}

WWINLINE Vector3 Matrix3x3::Get_X_Vector() const
{
   return Vector3(Row[0][0], Row[1][0], Row[2][0]);
}

WWINLINE Vector3 Matrix3x3::Get_Z_Vector() const
{
   return Vector3(Row[0][2], Row[1][2], Row[2][2]);
}

WWINLINE void Matrix3x3::Get_X_Vector(Vector3 * set) const
{
   set->Set(Row[0][0], Row[1][0], Row[2][0]);
}

WWINLINE void Matrix3x3::Get_Z_Vector(Vector3 * set) const
{
   set->Set(Row[0][2], Row[1][2], Row[2][2]);
}

WWINLINE Matrix3x3 operator - (const Matrix3x3 & a)
{
	return Matrix3x3(-a.Row[0], -a.Row[1], -a.Row[2]);
}

WWINLINE Matrix3x3 operator * (const Matrix3x3 & a, float d)
{
	return Matrix3x3(a.Row[0] * d, a.Row[1] * d, a.Row[2] * d);
}

WWINLINE Matrix3x3 operator * (float d, const Matrix3x3 & a)
{
	return a*d;
}

WWINLINE Matrix3x3 operator / (const Matrix3x3 & a, float d)
{
	float ood = 1.0f / d;
	return Matrix3x3(a.Row[0] * ood, a.Row[1] * ood, a.Row[2] * ood);
}

/*
** matrix addition
*/
WWINLINE Matrix3x3 operator + (const Matrix3x3 & a, const Matrix3x3 & b)
{
	return Matrix3x3(
				a.Row[0] + b.Row[0],
				a.Row[1] + b.Row[1],
				a.Row[2] + b.Row[2]
	);
}

WWINLINE void Matrix3x3::Add(const Matrix3x3 & a, const Matrix3x3 & b,Matrix3x3 * c)
{
	WWASSERT(c);
	Vector3::Add(a.Row[0],b.Row[0],&(c->Row[0]));
	Vector3::Add(a.Row[1],b.Row[1],&(c->Row[1]));
	Vector3::Add(a.Row[2],b.Row[2],&(c->Row[2]));
}

/*
** matrix subtraction
*/
WWINLINE Matrix3x3 operator - (const Matrix3x3 & a, const Matrix3x3 & b)
{
	return Matrix3x3(
				a.Row[0] - b.Row[0],
				a.Row[1] - b.Row[1],
				a.Row[2] - b.Row[2]
	);
}

/*
** matrix multiplication
*/
WWINLINE Matrix3x3 operator * (const Matrix3x3 & a, const Matrix3x3 & b)
{
	#define ROWCOL(i,j) a[i][0]*b[0][j] + a[i][1]*b[1][j] + a[i][2]*b[2][j]

	return Matrix3x3(
			Vector3(ROWCOL(0,0), ROWCOL(0,1), ROWCOL(0,2) ),
			Vector3(ROWCOL(1,0), ROWCOL(1,1), ROWCOL(1,2) ),
			Vector3(ROWCOL(2,0), ROWCOL(2,1), ROWCOL(2,2) )
	);

	#undef ROWCOL
}

/*
** Multiply a Matrix3x3 by a Vector3. Yeilds a Vector3 result
*/
WWINLINE Vector3 operator * (const Matrix3x3 & a, const Vector3 & v)
{
	return Vector3(
		a[0][0] * v[0] + a[0][1] * v[1] + a[0][2] * v[2],
		a[1][0] * v[0] + a[1][1] * v[1] + a[1][2] * v[2],
		a[2][0] * v[0] + a[2][1] * v[1] + a[2][2] * v[2]
	);
}

WWINLINE int operator == (const Matrix3x3 & a, const Matrix3x3 & b)
{
	return ((a [0] == b [0]) && (a [1] == b [1]) && (a [2] == b [2]));
}

WWINLINE int operator != (const Matrix3x3 & a, const Matrix3x3 & b)
{
	return (!(a == b));
}

