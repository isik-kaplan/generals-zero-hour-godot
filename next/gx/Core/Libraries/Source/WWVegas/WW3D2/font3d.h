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
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Commando / G 3D Library                                      *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/font3d.h                               $*
 *                                                                                             *
 *                      $Author:: Byon_g                                                      $*
 *                                                                                             *
 *                     $Modtime:: 4/05/01 2:19p                                               $*
 *                                                                                             *
 *                    $Revision:: 4                                                           $*
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*/

#pragma once

#include "WWLib/always.h"
#include "WWMath/vector4.h"
#include "WWLib/widestring.h"
#include "WWMath/rect.h"

class TextureClass;
class SurfaceClass;

/******************************************************************
**
** Font3DDataClass
**
** This class provides an interface to a font texture.  Once
** created and loaded with a font, the object can return texture
** u v coordinate for any character in the font, as well as the
** character width for proportional fonts.  Fonts are loaded as
** 16-bit Targa files, then converted to proportional fonts by
** finding the minimum bounding box for each chacter.  The font
** texture is then minimized to a 256x256 or 128x128 texture
** material by re-stacking chars by their minimum bounding box.
**
** During use, this class is really no more than a data table accessor
** Only during creation is any real code run.
**
** Since the space char nevers needs to be drawn, do not use
** the conventional method of acessing and drawing chars (which will
** still work). Instead, call Get_Space_Width to determine the user-
** settable width, and skip the drawing.
**
*******************************************************************/
class Font3DDataClass : public RefCountClass {

public:

	virtual ~Font3DDataClass() override;

	// the name of the font data (used for name matching and the like.)
	char		*Name;

	/*
	** access character width and height in pixels (clamp char to 0.255)
	*/



	/*
	** access texture material
	*/
	TextureClass *	Peek_Texture()								{ return Texture; }

private:
	/*
	** The material (texture) which holds the font
	*/
	TextureClass *		Texture;

	/*
	** Normalized texture page offsets for each character
	*/
	float				UOffsetTable[ 256 ];
	float				VOffsetTable[ 256 ];
	float				UWidthTable[ 256 ];
	float				VHeight;

	unsigned char	CharWidthTable[ 256 ];
	unsigned char	CharHeight;


};

