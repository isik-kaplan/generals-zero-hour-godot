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

// FILE: W3DDisplayString.cpp /////////////////////////////////////////////////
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
// File name:  W3DDisplayString.cpp
//
// Created:    Colin Day, July 2001
//
// Desc:       Display string W3D implementation, display strings hold
//						 double byte characters and all the data we need to render
//						 those strings to the screen.
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
#include <stdlib.h>

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "GameClient/Display.h"
#include "GameClient/GameClient.h"
#include "W3DDevice/GameClient/W3DDisplayString.h"
#include "flat/font.h"
#include "GameClient/HotKey.h"
#include "GameClient/GameFont.h"
#include "GameClient/GlobalLanguage.h"

// DEFINES ////////////////////////////////////////////////////////////////////

// PRIVATE TYPES //////////////////////////////////////////////////////////////

// PRIVATE DATA ///////////////////////////////////////////////////////////////

// PUBLIC DATA ////////////////////////////////////////////////////////////////

// PRIVATE PROTOTYPES /////////////////////////////////////////////////////////

// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

// W3DDisplayString::W3DDisplayString =========================================
/** */
//=============================================================================
W3DDisplayString::W3DDisplayString()
{
	m_built = FALSE;
	m_useHotKey = FALSE;
	m_hotKeyPos.zero();
	m_hotKeyColor = GameMakeColor(255,255,255,255);
	m_size.zero();
	m_clipRegion.lo.zero();
	m_clipRegion.hi.zero();
	m_clipped = FALSE;
	m_lastResourceFrame = 0;
}

// W3DDisplayString::~W3DDisplayString ========================================
/** */
//=============================================================================
W3DDisplayString::~W3DDisplayString()
{

}

// W3DDisplayString::textChanged ==============================================
/** This method automatically gets called from some methods in the display
	* class so that we can write our own code here to to appropriate things
	* on the changing of string data */
//=============================================================================
void W3DDisplayString::notifyTextChanged()
{

	// extend functionality
	DisplayString::notifyTextChanged();
	if(TheGlobalLanguageData)
		m_text.cutWords = m_key.cutWords = TheGlobalLanguageData->m_useHardWrap;

	// get our new text extents
	computeExtents();
	m_text.clear();
	m_key.clear();
	m_built = FALSE;
}

// W3DDisplayString::Draw =====================================================
/** Draw the text at the specified location in in the specified colors
	* in the parameters.  Since we keep an instance of the rendered text
	* texture around, this is the time to check to see if any of our
	* properties have changed since the last render, like color, or
	* position, or content.  If they have, we need to rebuild the sentence
	* texture for rendering */
//=============================================================================
void W3DDisplayString::draw( Int x, Int y, Color color, Color dropColor )
{
	draw(x,y, color, dropColor, 1, 1);
}
void W3DDisplayString::draw( Int x, Int y, Color color, Color dropColor, Int xDrop, Int yDrop )
{
	if( getTextLength() == 0 )
		return;  // nothing to draw

	if( !m_built )
	{
		m_text.build( getText().str(), &m_hotKeyPos );
		if (m_useHotKey)
		{
			UnicodeString key;
			key.translate(TheHotKeyManager->searchHotKey(getText()));
			m_key.build( key.str() );
		}
		m_built = TRUE;
	}

	const RectClass region( m_clipRegion.lo.x, m_clipRegion.lo.y, m_clipRegion.hi.x, m_clipRegion.hi.y );
	const RectClass *window = m_clipped ? &region : nullptr;
	const flat::Text::Shadow shadow = { xDrop, yDrop, (uint32)dropColor };
	m_key.draw( x + m_hotKeyPos.x, y + m_hotKeyPos.y, m_hotKeyColor, window );
	m_text.draw( x, y, color, window, &shadow );

	// we are for sure using display resources now
	if( TheGameClient )
		m_lastResourceFrame = TheGameClient->getFrame();

}

// W3DDisplayString::getSize ==================================================
/** Get the render size width and height of the string in this instance
	* with the font associated with it */
//=============================================================================
void W3DDisplayString::getSize( Int *width, Int *height )
{

	// assign the width and height we have stored to parameters present
	if( width )
		*width = m_size.x;
	if( height )
		*height = m_size.y;

}

// DisplayString::appendChar ==================================================
/** Get text with up to charPos characters, -1 = all characters */
//=============================================================================

Int W3DDisplayString::getWidth( Int charPos )
{
	Int width = 0;
	flat::Font *font = m_text.font();
	if ( font )
	{
		for ( const WideChar *text = m_textString.str(); *text && charPos != 0; ++text, --charPos )
		{
			if ( *text != L'\n' )
				width += font->advance( *text );
		}
	}
	return width;
}

// W3DDisplayString::setFont ==================================================
/** Set the font for this particular display string */
//=============================================================================
void W3DDisplayString::setFont( GameFont *font )
{

	// sanity
	if( font == nullptr )
		return;

	// if the new font is the same as our existing font do nothing
	if( m_font == font )
		return;

	// extending functionality
	DisplayString::setFont( font );

	m_text.setFont( static_cast<flat::Font *>(m_font->fontData) );
	if( GameFont *boldFont = TheFontLibrary->getFont( font->nameString, font->pointSize, TRUE ) )
		m_key.setFont( static_cast<flat::Font *>(boldFont->fontData) );

	// recompute extents for text with new font
	computeExtents();
	m_built = FALSE;
}

// W3DDisplayString::setClipRegion ============================================
/** Set the clipping region for the text */
//=============================================================================
void W3DDisplayString::setClipRegion( IRegion2D *region )
{

	// extend functionality
	DisplayString::setClipRegion( region );

	// only consider regions that are actual changes
	if( region->lo.x != m_clipRegion.lo.x ||
			region->lo.y != m_clipRegion.lo.y ||
			region->hi.x != m_clipRegion.hi.x ||
			region->hi.y != m_clipRegion.hi.y )
	{
		m_clipRegion = *region;
		m_clipped = TRUE;
	}

}

// W3DDisplayString::computeExtents ===========================================
/** Update the width and height of our string */
//=============================================================================
void W3DDisplayString::computeExtents()
{
	UnsignedInt len = getTextLength();

	// if we have no string, or no font we don't have a size yet
	if( len == 0 || m_font == nullptr )
	{

		m_size.x = 0;
		m_size.y = 0;

	}
	else
	{
		m_size = m_text.measure( getText().str() );
	}

}

// W3DDisplayString::setWordWrap ===========================================
/** Set the wordwrap of the m_textRenderer */
//=============================================================================
void W3DDisplayString::setWordWrap( Int wordWrap )
{
	if (m_text.wrap == wordWrap)
		return;
	m_text.wrap = wordWrap;
	notifyTextChanged();
}

void W3DDisplayString::setUseHotkey( Bool useHotkey, Color hotKeyColor )
{
	// TheSuperHackers @performance arcticdolphin 08/10/2026 Skip the rebuild when the request is unchanged.
	if( m_useHotKey == useHotkey && m_hotKeyColor == hotKeyColor )
		return;

	m_useHotKey = useHotkey;
	m_hotKeyColor = hotKeyColor;
	m_text.hotKeys = useHotkey;
	notifyTextChanged();
}

// W3DDisplayString::setWordWrapCentered ======================================
/** Set the whether or not we want to center each new line in a text string */
//=============================================================================
void W3DDisplayString::setWordWrapCentered( Bool isCentered )
{
	if (m_text.centered == (isCentered != FALSE))
		return;
	m_text.centered = isCentered != FALSE;
	notifyTextChanged();
}
