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
 *                     $Archive:: /Commando/Code/wwmath/wwmath.h                              $*
 *                                                                                             *
 *                       Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                     $Modtime:: 8/26/01 2:22p                                               $*
 *                                                                                             *
 *                    $Revision:: 64                                                          $*
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include <Utility/bit_adapter.h>
#include <math.h>
#include <float.h>
#include <assert.h>
#include "Lib/BaseDefines.h"

#include <gmath.h>
#include <Utility/algorithm_adapter.h>

/*
** Some global constants.
*/
#define WWMATH_EPSILON		0.0001f
#define WWMATH_EPSILON2		WWMATH_EPSILON * WWMATH_EPSILON
#define WWMATH_HALF_PI		1.570796327f
#define WWMATH_PI			3.141592654f
#define WWMATH_TWO_PI		6.283185308f
#define WWMATH_FLOAT_MAX	(FLT_MAX)
#define WWMATH_FLOAT_MIN	(FLT_MIN)
#define WWMATH_SQRT2		1.414213562f
#define WWMATH_SQRT3		1.732050808f
#define WWMATH_OOSQRT2		0.707106781f
#define WWMATH_OOSQRT3		0.577350269f

/*
**	Macros to convert between degrees and radians
*/
#ifndef RAD_TO_DEG
#define RAD_TO_DEG(x)	(((double)x)*180.0/WWMATH_PI)
#endif

#ifndef DEG_TO_RAD
#define DEG_TO_RAD(x)	(((double)x)*WWMATH_PI/180.0)
#endif

#ifndef RAD_TO_DEGF
#define RAD_TO_DEGF(x)	(((float)x)*180.0f/WWMATH_PI)
#endif

#ifndef DEG_TO_RADF
#define DEG_TO_RADF(x)	(((float)x)*WWMATH_PI/180.0f)
#endif

const int ARC_TABLE_SIZE=1024;
const int SIN_TABLE_SIZE=1024;
extern float _FastAcosTable[ARC_TABLE_SIZE];
extern float _FastAsinTable[ARC_TABLE_SIZE];
extern float _FastSinTable[SIN_TABLE_SIZE];
extern float _FastInvSinTable[SIN_TABLE_SIZE];

/*
** Some simple math functions which work on the built-in types.
** Include the various other header files in the WWMATH library
** in order to get matrices, quaternions, etc.
*/
// TheSuperHackers @todo The Legacy functions can be removed when retail compatibility is abandoned.
class WWMath
{
public:

// Initialization and Shutdown.  Other math sub-systems which require initialization and
// shutdown processing will be handled in these functions
static void				Init();
static void				Shutdown();

// The float overloads of Sqrt, Acos, Asin, Atan, Atan2, Cos, Sin, Tan and Fabs keep a float argument
// from being promoted to the double overload. With deterministic math they call the single-precision
// GameMath functions (gm_*f), which are guaranteed to be cross-platform bit-identical, whereas the
// double-precision ones (gm_*) can diverge by 1 ULP due to FPU precision differences (x87 vs NEON).
static WWINLINE double Pow(double x, double y);
static WWINLINE float  Powf(float x, float y);
static WWINLINE float  Sqrt(float x);
static WWINLINE double Sqrt(double x);
static WWINLINE float  Sqrtf(float x);
static WWINLINE float  Inv_Sqrt_Legacy(float a);

static WWINLINE float  Fast_Acos(float val);
static WWINLINE float  Acos(float x);
static WWINLINE float  Acosf(float x);
static WWINLINE float  Asinf(float x);
static WWINLINE float  Atan2(float x, float y);

static WWINLINE float  Fast_Sin(float val);
static WWINLINE float  Cos(float val);
static WWINLINE double Cos(double val);
static WWINLINE float  Cosf(float val);
static WWINLINE float  Cosf_Legacy(float val);
static WWINLINE float  Sin(float val);
static WWINLINE double Sin(double val);
static WWINLINE float  Sinf(float val);
static WWINLINE float  Sinf_Legacy(float val);

static WWINLINE float  Fabs(float x);
static WWINLINE double Fabs(double x);
static WWINLINE float  Fabsf(float x);
static WWINLINE float  Fabsf_Legacy(float val);

static WWINLINE double Ceil(double x);
static WWINLINE float  Ceilf(float x);
static WWINLINE float  Floorf(float x);
static WWINLINE float  Roundf(float x) { return Floorf(x + 0.5f); }

static float			Random_Float();

static WWINLINE float	Random_Float(float min,float max);
static WWINLINE float	Clamp(float val, float min = 0.0f, float max = 1.0f);
static WWINLINE float	Min(float a, float b);
static WWINLINE float	Max(float a, float b);

// Linearly interpolates between a and b using parameter t in [0, 1].
// t = 0 returns a, t = 1 returns b, values in between return a proportionate blend.
static WWINLINE float	Lerp(float a, float b, float t);

// Computes the interpolation parameter t such that v = Lerp(a, b, t).
// Returns where v lies between a and b as a ratio, typically in [0, 1].
static WWINLINE float	Inverse_Lerp(float a, float b, float v);

static WWINLINE bool	Is_Valid_Float(float x);

static WWINLINE int		Float_To_Int_Floor(float f);
static WWINLINE long	Float_To_Long(float f);

static WWINLINE float	Normalize_Angle(float angle); // Normalizes the angle to the range -PI..PI

static WWINLINE float	Div_Safe(float dividend, float divisor, float epsilon = WWMATH_EPSILON);

};

WWINLINE double WWMath::Pow(double x, double y)
{
	return (double)gm_powf((float)x, (float)y); // gm_pow diverges on x87, gm_powf is bit-identical
}

WWINLINE float WWMath::Powf(float x, float y)
{
	return gm_powf(x, y);
}

// The processor's square roots are correctly rounded (IEEE 754), as those of the software library are, so both give the same
// bits on every machine.
WWINLINE float WWMath::Sqrt(float x)
{
	return sqrtf(x);
}

WWINLINE double WWMath::Sqrt(double x)
{
	return sqrt(x);
}

WWINLINE float WWMath::Sqrtf(float x)
{
	return sqrtf(x);
}

WWINLINE float WWMath::Inv_Sqrt_Legacy(float a)
{
	return 1.0f / sqrtf(a);

}

WWINLINE float WWMath::Fast_Acos(float val)
{
	// Near -1 and +1, the table becomes too inaccurate
	if (Fabsf_Legacy(val) > 0.975f) {
		return Acos(val);
	}

	val*=float(ARC_TABLE_SIZE/2);

	int idx0=Float_To_Int_Floor(val);
	int idx1=idx0+1;
	float frac=val-(float)idx0;

	idx0+=ARC_TABLE_SIZE/2;
	idx1+=ARC_TABLE_SIZE/2;

	// we dont even get close to the edge of the table...
	assert((idx0 >= 0) && (idx0 < ARC_TABLE_SIZE));
	assert((idx1 >= 0) && (idx1 < ARC_TABLE_SIZE));

	// compute and return the interpolated value
	return (1.0f - frac) * _FastAcosTable[idx0] + frac * _FastAcosTable[idx1];
}

WWINLINE float WWMath::Acos(float x)
{
	return gm_acosf(x);
}

WWINLINE float WWMath::Acosf(float x)
{
	return gm_acosf(x);
}

WWINLINE float WWMath::Asinf(float x)
{
	return gm_asinf(x);
}

WWINLINE float WWMath::Atan2(float x, float y)
{
	return gm_atan2f(x, y);
}

WWINLINE float WWMath::Fast_Sin(float val)
{
	val*=float(SIN_TABLE_SIZE) / (2.0f * WWMATH_PI);

	int idx0=Float_To_Int_Floor(val);
	int idx1=idx0+1;
	float frac=val-(float)idx0;

	idx0 = ((unsigned)idx0) & (SIN_TABLE_SIZE-1);
	idx1 = ((unsigned)idx1) & (SIN_TABLE_SIZE-1);

	return (1.0f - frac) * _FastSinTable[idx0] + frac * _FastSinTable[idx1];
}

WWINLINE float WWMath::Cos(float val)
{
	return gm_cosf(val);
}

WWINLINE double WWMath::Cos(double val)
{
	return gm_cos(val);
}

WWINLINE float WWMath::Cosf(float val)
{
	return gm_cosf(val);
}

WWINLINE float WWMath::Cosf_Legacy(float val)
{
	return gm_cosf(val);

}

WWINLINE float WWMath::Sin(float val)
{
	return gm_sinf(val);
}

WWINLINE double WWMath::Sin(double val)
{
	return gm_sin(val);
}

WWINLINE float WWMath::Sinf(float val)
{
	return gm_sinf(val);
}

WWINLINE float WWMath::Sinf_Legacy(float val)
{
	return gm_sinf(val);

}

WWINLINE float WWMath::Fabs(float x)
{
	return gm_fabsf(x);
}

WWINLINE double WWMath::Fabs(double x)
{
	return gm_fabs(x);
}

WWINLINE float WWMath::Fabsf(float x)
{
	return gm_fabsf(x);
}

WWINLINE float WWMath::Fabsf_Legacy(float val)
{
	return gm_fabsf(val);

}

WWINLINE double WWMath::Ceil(double x)
{
	return gm_ceil(x);
}

WWINLINE float WWMath::Ceilf(float x)
{
	return gm_ceilf(x);
}

WWINLINE float WWMath::Floorf(float x)
{
	return gm_floorf(x);
}

WWINLINE float WWMath::Random_Float(float min,float max)
{
	return Random_Float() * (max-min) + min;
}

WWINLINE float WWMath::Clamp(float val, float min /*= 0.0f*/, float max /*= 1.0f*/)
{
	if(val < min) return min;
	if(val > max) return max;
	return val;
}

WWINLINE float WWMath::Min(float a, float b)
{
	if (a<b) return a;
	return b;
}

WWINLINE float WWMath::Max(float a, float b)
{
	if (a>b) return a;
	return b;
}

WWINLINE float WWMath::Lerp(float a, float b, float t)
{
	return (a + (b - a)*t);
}

WWINLINE float WWMath::Inverse_Lerp(float a, float b, float v)
{
	// GeneralsX @bugfix Bender 01/04/2026 Avoid division by zero on degenerate interpolation ranges.
	if (a == b) {
		return 0.0f;
	}
	return (v - a) / (b - a);
}

WWINLINE bool WWMath::Is_Valid_Float(float x)
{
	// GeneralsX @bugfix elmeriniemela 18/10/2026 unsigned long is 8 bytes on 64-bit Linux, so reading the
	// float through an unsigned long pointer read 4 bytes past it.
	uint32_t bits = std::bit_cast<uint32_t>(x);
	uint32_t exponent = (bits & 0x7F800000) >> (32-9);

	// if exponent is 0xFF, this is a NAN
	if (exponent == 0xFF) {
		return false;
	}
	return true;
}

WWINLINE long WWMath::Float_To_Long(float f)
{
	return gm_lrintf(f);

}

WWINLINE int WWMath::Float_To_Int_Floor(float f)
{
	int a			= std::bit_cast<int>(f);			// take bit pattern of float into a register
	int sign		= (a>>31);												// sign = 0xFFFFFFFF if original value is negative, 0 if positive
	a&=0x7fffffff;															// we don't need the sign any more

	int exponent	= (a>>23)-127;										// extract the exponent
	int expsign	= ~(exponent>>31);									// 0xFFFFFFFF if exponent is positive, 0 otherwise
	int imask		= ( (1<<(31-(exponent))))-1;					// mask for true integer values
	int mantissa	= (a&((1<<23)-1));								// extract mantissa (without the hidden bit)
	int r			= ((unsigned int)(mantissa|(1<<23))<<8)>>(31-exponent);	// ((1<<exponent)*(mantissa|hidden bit))>>24 -- (we know that mantissa > (1<<24))

	r = ((r & expsign) ^ (sign)) + ((!((mantissa<<8)&imask)&(expsign^((a-1)>>31)))&sign);	// if (fabs(value)<1.0) value = 0; copy sign; if (value < 0 && value==(int)(value)) value++;
	return r;
}

WWINLINE float WWMath::Normalize_Angle(float angle)
{
	return angle - (WWMATH_TWO_PI * Floorf((angle + WWMATH_PI) / WWMATH_TWO_PI));
}

WWINLINE float WWMath::Div_Safe(float dividend, float divisor, float epsilon)
{
	return dividend / std::max(epsilon, divisor);
}

