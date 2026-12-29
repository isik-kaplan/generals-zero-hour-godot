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
 *                 Project Name : WW3D                                                         *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/ww3dformat.cpp                         $*
 *                                                                                             *
 *              Original Author:: Hector Yee                                                   *
 *                                                                                             *
 *                       Author : Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 06/27/02 1:27p                                              $*
 *                                                                                             *
 *                    $Revision:: 14                                                          $*
 *                                                                                             *
 * 06/27/02 KM Z Format support																						*
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "ww3dformat.h"
#include "WWMath/vector4.h"
#include "WWDebug/wwdebug.h"
#include "WWLib/TARGA.h"
#include <d3d8.h>

 /*
	WW3D_FORMAT_UNKNOWN=0,
	WW3D_FORMAT_R8G8B8,
	WW3D_FORMAT_A8R8G8B8,
	WW3D_FORMAT_X8R8G8B8,
	WW3D_FORMAT_R5G6B5,
	WW3D_FORMAT_X1R5G5B5,
	WW3D_FORMAT_A1R5G5B5,
	WW3D_FORMAT_A4R4G4B4,
	WW3D_FORMAT_R3G3B2,
	WW3D_FORMAT_A8,
	WW3D_FORMAT_A8R3G3B2,
	WW3D_FORMAT_X4R4G4B4,
	WW3D_FORMAT_A8P8,
	WW3D_FORMAT_P8,
	WW3D_FORMAT_L8,
	WW3D_FORMAT_A8L8,
	WW3D_FORMAT_A4L4,
	WW3D_FORMAT_COUNT	// Used only to determine number of surface formats
*/

// ----------------------------------------------------------------------------
//
// Utility function for determining WW3D format from TGA file header.
//
// ----------------------------------------------------------------------------

unsigned Get_Bytes_Per_Pixel(WW3DFormat format)
{
	switch (format) {
	case WW3D_FORMAT_A8R8G8B8:
	case WW3D_FORMAT_X8R8G8B8:
	case WW3D_FORMAT_X8L8V8U8:
		return 4;
	case WW3D_FORMAT_R8G8B8:
		return 3;
	case WW3D_FORMAT_R5G6B5:
	case WW3D_FORMAT_X1R5G5B5:
	case WW3D_FORMAT_A1R5G5B5:
	case WW3D_FORMAT_A4R4G4B4:
	case WW3D_FORMAT_A8R3G3B2:
	case WW3D_FORMAT_X4R4G4B4:
	case WW3D_FORMAT_A8P8:
	case WW3D_FORMAT_A8L8:
	case WW3D_FORMAT_U8V8:
	case WW3D_FORMAT_L6V5U5:
		return 2;
	case WW3D_FORMAT_R3G3B2:
	case WW3D_FORMAT_A8:
	case WW3D_FORMAT_P8:
	case WW3D_FORMAT_L8:
	case WW3D_FORMAT_A4L4:
		return 1;

	default:	WWASSERT(0); break;
	}
	return 0;
}

unsigned ARGB_Color_To_WW3D_Color(WW3DFormat format, unsigned argb)
{
	unsigned a = (argb >> 24) & 0xFF;
	unsigned r = (argb >> 16) & 0xFF;
	unsigned g = (argb >>  8) & 0xFF;
	unsigned b = (argb >>  0) & 0xFF;

	switch (format)
	{
	case WW3D_FORMAT_R8G8B8:
		return (r << 16) | (g << 8) | b;

	case WW3D_FORMAT_A8R8G8B8:
		return (a << 24) | (r << 16) | (g << 8) | b;

	case WW3D_FORMAT_X8R8G8B8:
		return (0xFF << 24) | (r << 16) | (g << 8) | b;

	case WW3D_FORMAT_R5G6B5:
		return ((r >> 3) << 11) |
					 ((g >> 2) << 5)  |
					 ((b >> 3) << 0);

	case WW3D_FORMAT_X1R5G5B5:
		return ( 1       << 15) |
					 ((r >> 3) << 10) |
					 ((g >> 3) << 5)  |
					 ((b >> 3) << 0);

	case WW3D_FORMAT_A1R5G5B5:
		return ((a >> 7) << 15) |
					 ((r >> 3) << 10) |
					 ((g >> 3) << 5)  |
					 ((b >> 3) << 0);

	case WW3D_FORMAT_A4R4G4B4:
		return ((a >> 4) << 12) |
					 ((r >> 4) << 8)  |
					 ((g >> 4) << 4)  |
					 ((b >> 4) << 0);

	case WW3D_FORMAT_R3G3B2:
		return ((r >> 5) << 5) |
					 ((g >> 5) << 2) |
					 ((b >> 6) << 0);

	case WW3D_FORMAT_A8:
		return a;

	case WW3D_FORMAT_A8R3G3B2:
		return ( a       << 8) |
					 ((r >> 5) << 5) |
					 ((g >> 5) << 2) |
					 ((b >> 6) << 0);

	case WW3D_FORMAT_X4R4G4B4:
		return ( 0xF     << 12) |
					 ((r >> 4) << 8) |
					 ((g >> 4) << 4) |
					 ((b >> 4) << 0);

	case WW3D_FORMAT_L8:
	{
			unsigned l = (r * 77 + g * 150 + b * 29) >> 8;
			return l;
	}

	case WW3D_FORMAT_A8L8:
	{
			unsigned l = (r * 77 + g * 150 + b * 29) >> 8;
			return (a << 8) | l;
	}

	case WW3D_FORMAT_A4L4:
	{
			unsigned l = (r * 77 + g * 150 + b * 29) >> 8;
			return ((a >> 4) << 4) | (l >> 4);
	}

	// Palettized, bump-map, and compressed formats
	// cannot be represented by a single ARGB color
	case WW3D_FORMAT_P8:
	case WW3D_FORMAT_A8P8:
	case WW3D_FORMAT_U8V8:
	case WW3D_FORMAT_L6V5U5:
	case WW3D_FORMAT_X8L8V8U8:
	case WW3D_FORMAT_DXT1:
	case WW3D_FORMAT_DXT2:
	case WW3D_FORMAT_DXT3:
	case WW3D_FORMAT_DXT4:
	case WW3D_FORMAT_DXT5:
	default:
			return 0;
	}
}

