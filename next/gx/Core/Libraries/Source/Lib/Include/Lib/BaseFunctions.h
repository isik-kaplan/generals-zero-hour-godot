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

#include <Utility/bit_adapter.h>
#include "BaseDefines.h"
#include "Debug.h"

#ifndef IS_FINITE_DEFINED
#define IS_FINITE_DEFINED 1

#if defined(_MSC_VER) && _MSC_VER < 1300
#include <float.h>
#else
#include <cmath>
#endif

// GeneralsX @bugfix fbraz3 15/10/2026 Finite float check compatible with VC6 and modern C++
template <typename T>
__forceinline bool isFinite(T val)
{
#if defined(_MSC_VER) && _MSC_VER < 1300
	return _finite(static_cast<double>(val)) != 0;
#else
	return std::isfinite(val);
#endif
}

#endif // IS_FINITE_DEFINED

#include <gmath.h>

//-----------------------------------------------------------------------------
inline Real rad2deg(Real rad) { return rad * (180/PI); }
inline Real deg2rad(Real rad) { return rad * (PI/180); }

//-------------------------------------------------------------------------------------------------

// note, this function depends on the cpu rounding mode, which we set to CHOP every frame,
// but apparently tends to be left in unpredictable modes by various system bits of
// code, so use this function with caution -- it might not round in the way you want.
__forceinline long fast_float2long_round(float f)
{
	long i;

#if defined(_MSC_VER) && _MSC_VER < 1300
	__asm {
		fld [f]
		fistp [i]
	}
#else
	i = lroundf(f);
#endif

	return i;
}


		#define REAL_TO_INT_CEIL(x) (fast_float2long_round(gm_ceilf(x)))
		#define REAL_TO_INT_FLOOR(x) (fast_float2long_round(gm_floorf(x)))

//-------------------------------------------------------------------------------------------------
// Checking whether a size matches the bit flags count from an enum definition:
// enum MyEnum
// {
//   MyEnumValue1 = 1<<0,
//   MyEnumValue2 = 1<<1,
//   MyEnumValue3 = 1<<2,
//   MyEnumEnd
// }
// static_assert(equalsEnumBitFlagsCount(3, MyEnumEnd), "Incorrect size");
//
template <typename EnumType>
constexpr inline Bool equalsEnumBitFlagsCount(size_t expectedSize, EnumType bitFlagsEnd)
{
	return 1 << (expectedSize - 1) == static_cast<size_t>(bitFlagsEnd) - 1;
}

//-------------------------------------------------------------------------------------------------
// Casts a value to a narrower or different type and asserts that the value survives the cast.
//
template <typename T, typename U>
inline T check_cast(U value)
{
	const T result = static_cast<T>(value);
	DEBUG_ASSERTCRASH(static_cast<U>(result) == value && (result < T()) == (value < U()), ("check_cast changed the value"));
	return result;
}
