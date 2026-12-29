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


#pragma once

#ifndef INTERSEC_INL
#define INTERSEC_INL

#include "WW3D2/camera.h"


/// debug code that will be tossed

#ifdef DEBUG_NORMALS

#include "d:/g/app/main/debug_o.h"

inline bool Verify_Normal(Vector3 &Normal, Vector3 &loc1, Vector3 &loc2, Vector3 &loc3)
{

	double d1 = Vector3::Dot_Product(Normal, loc1);
	double d2 = Vector3::Dot_Product(Normal, loc2);
	double d3 = Vector3::Dot_Product(Normal, loc3);

	double e1 = d1 - d2;
	double e2 = d2 - d3;
	double e3 = d3 - d1;

	if((fabs(e1) > 0.001) || (fabs(e2) > 0.001) || (fabs(e3) > 0.001)) {
		Debug.Print("----------\n");
		Debug.Print("dots", Vector3(d1,d2,d3));
		Debug.Print("err", Vector3(e1,e2,e3));
		return false;
	}
	return true;
}

inline void Verify_Normal2(Vector3 &Normal, Vector3 &loc1, Vector3 &loc2, Vector3 &loc3)
{
	Vector3 v1 = loc2 - loc1;
	Vector3 v2 = loc3 - loc1;
	Vector3 normal = Vector3::Cross_Product(v1,v2);
	normal.Normalize();
	if(!Verify_Normal(Normal, loc1,loc2,loc3)) {
		Vector3 diff = Normal - normal;
		if(Verify_Normal(normal, loc1,loc2,loc3)) {
			Debug.Print("calculated worked.\n");

		}
	}
//	Normal = normal;
}

#endif

//// end of debug code to toss

/*
**	Determine the ray that corresponds to the specified screen coordinates with respect
** to the camera location, direction and projection information.
*/









/*
**	Determines the point of intersection, if any between the line segments AB and CD.
**	If an intersection occurs, then the UV values are interpolated along AB.
**	Disregards the Z value and considers only the X/Y data except for determining
**	the Z value of the intersection.
**	This function could be easily modified to support other axes.
* /
void IntersectionClass::_Intersect_Lines_Z(
	Vector3 &A,
	Vector3 &B,
	Vector2 &UVStart,
	Vector2 &UVEnd,
	Vector3 &C,
	Vector3 &D,
	Vector3 ClippedPoints[6],
	Vector2 ClippedUV[6],
	int &DestIndex)
{
	/*
		Let A,B,C,D be 2-space position vectors.  Then the directed line segments AB & CD are given by:

				AB=A+r(B-A), r in [0,1]
				CD=C+s(D-C), s in [0,1]
		If AB & CD intersect, then

				A+r(B-A)=C+s(D-C), or

				Ax+r(Bx-Ax)=Cx+s(Dx-Cx)
				Ay+r(By-Ay)=Cy+s(Dy-Cy)  for some r,s in [0,1]
		Solving the above for r and s yields

					(Ay-Cy)(Dx-Cx)-(Ax-Cx)(Dy-Cy)
				r = -----------------------------  (eqn 1)
					(Bx-Ax)(Dy-Cy)-(By-Ay)(Dx-Cx)
					(Ay-Cy)(Bx-Ax)-(Ax-Cx)(By-Ay)
				s = -----------------------------  (eqn 2)
					(Bx-Ax)(Dy-Cy)-(By-Ay)(Dx-Cx)
		Let P be the position vector of the intersection point, then

				P=A+r(B-A) or

				Px=Ax+r(Bx-Ax)
				Py=Ay+r(By-Ay)
		By examining the values of r & s, you can also determine some other limiting conditions:

				If 0<=r<=1 & 0<=s<=1, intersection exists
					r<0 or r>1 or s<0 or s>1 line segments do not intersect
		If the denominator in eqn 1 is zero, AB & CD are parallel

		If the numerator in eqn 1 is also zero, AB & CD are coincident

		If the intersection point of the 2 lines are needed (lines in this context mean infinite lines) regardless whether the two line segments intersect, then

		If r>1, P is located on extension of AB
		If r<0, P is located on extension of BA
		If s>1, P is located on extension of CD
		If s<0, P is located on extension of DC
	* /

	// the numerator is required for all execution routes
	float numerator =   (A[AXIS_2] - C[AXIS_2]) * (D[AXIS_1] - C[AXIS_1]) - (A[AXIS_1] - C[AXIS_1]) * (D[AXIS_2] - C[AXIS_2]);

	// if the denominator is zero, then the segments are parallel.
	float denominator = (B[AXIS_1] - A[AXIS_1]) * (D[AXIS_2] - C[AXIS_2]) - (B[AXIS_2] - A[AXIS_2]) * (D[AXIS_1] - C[AXIS_1]);

	// r & s are percentages through the line segment.
	float r, s;

	// check to see if they are parallel
	if(denominator == 0) {

		// check to see if they are coincident
		// a numerator of zero with a denominator of zero indicates coincident lines.
		if (numerator != 0) {

			// parallel, not coincident lines (and segments) do not intersect.
			return;
		}

		// perform special case for parallel segments

		// determine relative position 0..1 of C and D on one of the 1d vectors of A-B
		float len = B[AXIS_1] - A[AXIS_1];
		float cpos,dpos;

		// if the length of the edge on the first axis is zero, use the other axis instead.
		if(len) {
			len = 1.0 / len;
			cpos = (C[AXIS_1] - A[AXIS_1]) * len;
			dpos = (D[AXIS_1] - A[AXIS_1]) * len;
		} else {
			len = B[AXIS_2] - A[AXIS_2];

			// degenerate triangle test
			if(len == 0)
				return;

			len = 1.0 / len;
			cpos = (C[AXIS_2] - A[AXIS_2]) * len;
			dpos = (D[AXIS_2] - A[AXIS_2]) * len;
		}

		// check to see if there's any overlap
		// one of the two pos values must be 0>pos>1 or there is no intersection.
		// this test will ensure that cpos & dpos will not both be outside the same end of the segment.
		if(((cpos < 0) && (dpos < 0)) || ((cpos > 1) && (dpos > 1)))
			return;

		if(cpos < 0) {
			// C is outside, therefore D is inside or on other side.
			// use the original vertex.
			ClippedPoints[DestIndex] = A;
			ClippedUV[DestIndex++] = UVStart;
		} else if (cpos > 1) {
			// C is outside far side, therefore D is inside or on other side.
			// use the far vertex.
			ClippedPoints[DestIndex] = B;
			ClippedUV[DestIndex++] = UVEnd;
		} else {
			// C is inside.
			// Use C as the vertex, and interpolate the UV coords.
			ClippedPoints[DestIndex] = C;
			ClippedUV[DestIndex++] = (UVEnd - UVStart) * cpos + UVStart;
		}

		if(dpos < 0) {
			// D is outside near vertex, therefore C is inside or outside far vertex
			// use near vertex
			ClippedPoints[DestIndex] = A;
			ClippedUV[DestIndex++] = UVStart;
		} else if (dpos > 1) {
			// D is outside far vertex, therefore C is inside or outside the near vertex.
			// use the far vertex.
			ClippedPoints[DestIndex] = B;
			ClippedUV[DestIndex++] = UVEnd;
		} else {
			// D is inside.
			// Use D as the vertex, and interpolate the UV coords.
			ClippedPoints[DestIndex] = D;
			ClippedUV[DestIndex++] = (UVEnd - UVStart) * dpos + UVStart;
		}
		return;

	}

	// determine the percentage into the line segments that the intersection occurs.
	// an intersection of segments will produce r & s values between 0 & 1.
	denominator = 1.0 / denominator;
	r = numerator * denominator;

	numerator = (A[AXIS_2] - C[AXIS_2]) * (B[AXIS_1] - A[AXIS_1]) - (A[AXIS_1] - C[AXIS_1]) * (B[AXIS_2] - A[AXIS_2]);
	s = numerator * denominator;

	// determine if the line intersect within the defined segments.
	if((0.0 <= r) && (r <= 1.0) && (0.0 <= s) && (s <= 1.0)) {

		// they intersect.
		// determine intersection point
		Vector3 v = D - C;
//		float len = v.Length();
		ClippedPoints[DestIndex] = C + v * s;

		// interpolate UV values
		Vector2 uv = UVEnd - UVStart;
//		len = uv.Length();
		ClippedUV[DestIndex++] = UVStart + uv * r;
	}
}

/*
	A failed attempt to use a graphics gem vol 2 example


	// Compute a1, b1, c1, where line joining points 1 and 2
    // is "a1 x  +  b1 y  +  c1  =  0".
	float a1 = B[AXIS_2] - A[AXIS_2];
	float b1 = B[AXIS_1] - A[AXIS_1];
	float c1 = B[AXIS_2] * A[AXIS_1] - A[AXIS_1] * B[AXIS_2];

	// Compute r3 & r4, the sign values
    float r3 = a1 * C[AXIS_1] + b1 * C[AXIS_2] + c1;
    float r4 = a1 * D[AXIS_1] + b1 * D[AXIS_2] + c1;

	// Check signs of r3 and r4.  If both point 3 and point 4 lie on
    // same side of line 1, the line segments do not intersect.
    if ( r3 != 0 && r4 != 0 && (((r3 < 0) && (r4 < 0)) || ((r3 > 0) && (r4 > 0)))
        return; // ( DONT_INTERSECT );

    // Compute a2, b2, c2
    float a2 = D[AXIS_2] - C[AXIS_2];
    float b2 = C[AXIS_1] - D[AXIS_1];
    float c2 = D[AXIS_1] * C[AXIS_2] - C[AXIS_1] * D[AXIS_2];

    // Compute r1 and r2
    float r1 = a2 * A[AXIS_1] + b2 * A[AXIS_2] + c2;
    float r2 = a2 * B[AXIS_1] + b2 * B[AXIS_2] + c2;

    // Check signs of r1 and r2.  If both point 1 and point 2 lie
    // on same side of second line segment, the line segments do
    // not intersect.
    if ( r1 != 0 && r2 != 0 && (((r1 < 0) && (r2 < 0)) || ((r1 > 0) && (r2 > 0))))
        return; // ( DONT_INTERSECT );

    // Line segments intersect: compute intersection point.
    float denom = a1 * b2 - a2 * b1;
    if ( denom == 0 )
        return; // ( COLLINEAR );

    float offset = denom < 0 ? - denom * 0.5f : denom * 0.5f;

    // The denom/2 is to get rounding instead of truncating.  It
    // is added or subtracted to the numerator, depending upon the
    // sign of the numerator.

    float num = b1 * c2 - b2 * c1;
    float x = ( num < 0 ? num - offset : num + offset ) / denom;

    num = a2 * c1 - a1 * c2;
    float y = ( num < 0 ? num - offset : num + offset ) / denom;

	ClippedPoints[DestIndex] = Vector3(x,y,0);
	ClippedUV[DestIndex++] = Vector3
    return; //( DO_INTERSECT );  // lines_intersect
*/


#define EMIT(p,uv) OutPoints[outnum] = p; OutUVs[outnum] = uv; outnum++;


/*
**	This function will fill the passed array with the set of points & uv values that represent
**	the boolean operation of the anding of the ClipPoints with the TrianglePoints. The UV values
**	provided for the TrianglePoints triangle are used to generate accurate UV values for any
**	new points created by this operation.
**	This function returns the number of vertices it required to define the intersection.
* /
int IntersectionClass::_Intersect_Triangles_Z(
	Vector3 ClipPoints[3],
	Vector3 TrianglePoints[3],
	Vector2 UV[3],
	Vector3 ClippedPoints[6],
	Vector2 ClippedUV[6]
)
{
	// first, check to see if all triangle points are inside clip area
	// the point in polygon will drop any inside points to the clip triangle plane.
	bool inside[3];

	bool noclip;
	noclip =  inside[0] = _Point_In_Polygon_Z(TrianglePoints[0], ClipPoints);
	noclip &= inside[1] = _Point_In_Polygon_Z(TrianglePoints[1], ClipPoints);
	noclip &= inside[2] = _Point_In_Polygon_Z(TrianglePoints[2], ClipPoints);

	// if all points are inside clip area, then copy the triangle points &
	// UV's to the destination & return 3 (the number of points in the clipped polygon).
	if(noclip) {
		ClippedPoints[0] = TrianglePoints[0];
		ClippedPoints[1] = TrianglePoints[1];
		ClippedPoints[2] = TrianglePoints[2];
		ClippedUV[0] = UV[0];
		ClippedUV[1] = UV[1];
		ClippedUV[2] = UV[2];

		return 3;
	}

	int points = 0;	// number of output polygon points

	//	not all uv triangle points are inside the clip triangle.
	//	Test to see if any clip points are inside the uv triangle
	float alpha, beta;
	if(_Point_In_Polygon(ClipPoints[0], TrianglePoints[0], TrianglePoints[1], TrianglePoints[2], 0, 1, alpha, beta)) {
		ClippedPoints[points] = ClipPoints[0];
		Vector2 uv1 = UV[1] - UV[0];
		Vector2 uv2 = UV[2] - UV[0];
		ClippedUV[points++] = UV[0] + alpha * uv1 + beta * uv2;
	}

	if(_Point_In_Polygon(ClipPoints[1], TrianglePoints[0], TrianglePoints[1], TrianglePoints[2], 0, 1, alpha, beta)) {
		ClippedPoints[points] = ClipPoints[1];
		Vector2 uv1 = UV[1] - UV[0];
		Vector2 uv2 = UV[2] - UV[0];
		ClippedUV[points++] = UV[0] + alpha * uv1 + beta * uv2;
	}

	if(_Point_In_Polygon(ClipPoints[2], TrianglePoints[0], TrianglePoints[1], TrianglePoints[2], 0, 1, alpha, beta)) {
		ClippedPoints[points] = ClipPoints[2];
		Vector2 uv1 = UV[1] - UV[0];
		Vector2 uv2 = UV[2] - UV[0];
		ClippedUV[points++] = UV[0] + alpha * uv1 + beta * uv2;
	}

	// if all 3 clip points are inside the decal triangle then return
	if(points == 3)
		return;

	//	The clip triangle does not fully contain the uv triangle, and the uv triangle
	//	does not fully contain the clip triangle.
	//	Intersect any edge which has at least one outside point with all of the clip edges.
	//	First, determine which edges to test. Those points that are already clipped (by being inside)
	//	are immediately copied to the clipped point & uv arrays.

	//	these bools indicate which edges of the triangle to be clipped are to be tested.
	bool test_01 = false;
	bool test_02 = false;
	bool test_12 = false;

	if( inside[0] )	{	ClippedPoints[points] = TrianglePoints[0]; ClippedUV[points++] = UV[0];	}
	else {	test_01 = test_02 = true; }

	if( inside[1] )	{	ClippedPoints[points] = TrianglePoints[1]; ClippedUV[points++] = UV[1];	}
	else {	test_01 = test_12 = true; }

	if( inside[2] )	{	ClippedPoints[points] = TrianglePoints[2]; ClippedUV[points++] = UV[2];}
	else {	test_02 = test_12 = true; }

	//	Now test each indicated segment.
	//	Intersect_2D_Lines will interpolate the clipped UV values if an intersection occurs, and it
	//	will also increment the points variable (passed as a reference).
	//	Any intersections are stored in the passed ClippedPoints array.
	if(test_01) {
		_Intersect_Lines_Z(	TrianglePoints[0], TrianglePoints[1],
							UV[0], UV[1],
							ClipPoints[0], ClipPoints[1],
							ClippedPoints,
							ClippedUV,
							points);
		_Intersect_Lines_Z(	TrianglePoints[0], TrianglePoints[1],
							UV[0], UV[1],
							ClipPoints[0], ClipPoints[2],
							ClippedPoints,
							ClippedUV,
							points);
		_Intersect_Lines_Z(	TrianglePoints[0], TrianglePoints[1],
							UV[0], UV[1],
							ClipPoints[1], ClipPoints[2],
							ClippedPoints,
							ClippedUV,
							points);
	}
	if(test_02) {
		_Intersect_Lines_Z(	TrianglePoints[0], TrianglePoints[2],
							UV[0], UV[2],
							ClipPoints[0], ClipPoints[1],
							ClippedPoints,
							ClippedUV,
							points);
		_Intersect_Lines_Z(	TrianglePoints[0], TrianglePoints[2],
							UV[0], UV[2],
							ClipPoints[0], ClipPoints[2],
							ClippedPoints,
							ClippedUV,
							points);
		_Intersect_Lines_Z(	TrianglePoints[0], TrianglePoints[2],
							UV[0], UV[2],
							ClipPoints[1], ClipPoints[2],
							ClippedPoints,
							ClippedUV,
							points);
	}
	if(test_12) {
		_Intersect_Lines_Z(	TrianglePoints[1], TrianglePoints[2],
							UV[1], UV[2],
							ClipPoints[0], ClipPoints[1],
							ClippedPoints,
							ClippedUV,
							points);
		_Intersect_Lines_Z(	TrianglePoints[1], TrianglePoints[2],
							UV[1], UV[2],
							ClipPoints[0], ClipPoints[2],
							ClippedPoints,
							ClippedUV,
							points);
		_Intersect_Lines_Z(	TrianglePoints[1], TrianglePoints[2],
							UV[1], UV[2],
							ClipPoints[1], ClipPoints[2],
							ClippedPoints,
							ClippedUV,
							points);
	}

	//	If no intersections have occurred, then the triangle must be completely outside
	//	the clipping area.
/*
	//	if it is determined that no intersections have occurred, then copy the clip triangle points
	//	into the destination array and determine the correct UV values for the subset of the
	//	triangle that was clipped.
	if(points == 0) {
		ClippedPoints[0] = ClipPoints[0];
		ClippedPoints[1] = ClipPoints[1];
		ClippedPoints[2] = ClipPoints[2];
		ClippedUV[0] = UV[0];
		ClippedUV[1] = UV[1];
		ClippedUV[2] = UV[2];

		return 3;
	}
* /
	// points will be 0, 3, 4, 5 or 6
	if(!((points == 0) || (points == 3) || (points == 4) || (points == 5) || (points == 6))) {
		Debug.Print("points", points);
		return 0; //_Intersect_Triangles_Z(	ClipPoints, TrianglePoints, UV, ClippedPoints, ClippedUV);
	}

	return points;

}
*/


#endif
