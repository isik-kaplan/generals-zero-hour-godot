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

// The beginning and the end of a picture in Targa format, as they are in the file.
#pragma once
#include <cstdint>

#pragma pack(push, 1)
struct TGAHeader
{
	char IDLength, ColorMapType, ImageType;
	int16_t CMapStart, CMapLength;
	char CMapDepth;
	int16_t XOffset, YOffset, Width, Height;
	char PixelDepth, ImageDescriptor;
};

#define TGA2_SIGNATURE "TRUEVISION-XFILE"

struct TGA2Footer
{
	int32_t Extension, Developer;
	char Signature[16], RsvdChar, BZST; // the signature, a point and a zero
};
#pragma pack(pop)
static_assert(sizeof(TGAHeader) == 18 && sizeof(TGA2Footer) == 26);
