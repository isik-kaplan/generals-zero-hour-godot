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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: W3DGameFont.cpp //////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
// Project:    RTS3
//
// File name:  W3DGameFont.cpp
//
// Created:    Colin Day, June 2001
//
// Desc:       W3D implementation for managing font definitions
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <initializer_list>

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "Common/Debug.h"
#include "W3DDevice/GameClient/W3DGameFont.h"
#include "models/store.h"
#include "flat/font.h"
#include "GameClient/GlobalLanguage.h"

namespace
{
// The first of these fonts that has the signs. Else the first that exists at all, if any will do.
flat::Font *firstWith(std::initializer_list<const char *> names, const GameFont *font, std::initializer_list<unsigned> signs, bool any)
{
	flat::Font *some = nullptr;
	for (const char *name : names)
	{
		if (!*name || font->nameString == name) continue;
		flat::Font *found = WW3DAssetManager::Get_Instance()->Get_FontChars(name, font->pointSize, font->bold);
		if (!found) continue;
		if (std::all_of(signs.begin(), signs.end(), [&](unsigned sign) { return found->has(sign); })) { REF_PTR_RELEASE(some); return found; }
		if (any && !some) some = found; else found->Release_Ref();
	}
	return some;
}

bool isOneOf(const AsciiString &name, std::initializer_list<const char *> all)
{
	return std::any_of(all.begin(), all.end(), [&](const char *one) { return name == one; });
}
}

// DEFINES ////////////////////////////////////////////////////////////////////

// PRIVATE TYPES //////////////////////////////////////////////////////////////

// PRIVATE DATA ///////////////////////////////////////////////////////////////

// PUBLIC DATA ////////////////////////////////////////////////////////////////

// PRIVATE PROTOTYPES /////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

// W3DFontLibrary::loadFontData ===============================================
/** Load a font */
//=============================================================================
Bool W3DFontLibrary::loadFontData( GameFont *font )
{
	// sanity
	if( font == nullptr )
		return FALSE;

	const AsciiString &name = font->nameString;
	flat::Font *fontChar = WW3DAssetManager::Get_Instance()->Get_FontChars( name.str(), font->pointSize, font->bold );
	if( fontChar == nullptr )
	{
		DEBUG_CRASH(( "Unable to find font '%s'", name.str() ));
		return FALSE;
	}
	font->fontData = fontChar;
	font->height = fontChar->height();

	// Letters from 256 on and the signs of companies come from other fonts. The two signs are triangles that the menus use.
	if (isOneOf(name, {"fa-brands-400", "Font Awesome 6 Brands Regular", "Font Awesome 6 Brands", "FontAwesome6Brands-Regular"}))
		return TRUE;
	fontChar->brands = firstWith({"Font Awesome 6 Brands Regular", "Font Awesome 6 Brands", "fa-brands-400"}, font, {0xF179, 0xF17A, 0xF17C}, false);
	if (!isOneOf(name, {"Arial Unicode MS", "Arial Unicode", "DejaVu Sans"}))
		fontChar->others = firstWith({"Arial Unicode MS", "Arial Unicode", "Liberation Sans", "Liberation Serif", "Arial", "Helvetica Neue", "Helvetica", "Noto Sans",
			"Noto Sans CJK SC", "Noto Sans CJK JP", "DejaVu Sans", TheGlobalLanguageData ? TheGlobalLanguageData->m_unicodeFontName.str() : ""}, font, {0x25B2, 0x25BC}, true);

	return TRUE;
}

// W3DFontLibrary::releaseFontData ============================================
/** Release font data */
//=============================================================================
void W3DFontLibrary::releaseFontData( GameFont *font )
{
	if (!font || !font->fontData) return;
	flat::Font *data = (flat::Font *)font->fontData;
	REF_PTR_RELEASE(data->brands);
	REF_PTR_RELEASE(data->others);
	data->Release_Ref();
	font->fontData = nullptr;
}

// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////

