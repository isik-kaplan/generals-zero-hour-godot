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

// FILE: ControlBarScheme.cpp /////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Electronic Arts Pacific.
//
//                       Confidential Information
//                Copyright (C) 2002 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
//	created:	Apr 2002
//
//	Filename: 	ControlBarScheme.cpp
//
//	author:		Chris Huybregts
//
//	purpose:	Contains all the Command bar goodness in terms of how it looks
//						For instructions on how to use, please see its .h file
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------------------
// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// USER INCLUDES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/HostApp.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "Common/Recorder.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/Display.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Image.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/HotKey.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameInfo.h"

//-----------------------------------------------------------------------------
// DEFINES ////////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
enum{
	COMMAND_BAR_SIZE_OFFSET = 0
};

const FieldParse ControlBarSchemeManager::m_controlBarSchemeFieldParseTable[] =
{

	{ "ImagePart",						ControlBarSchemeManager::parseImagePart,			nullptr, 0 },
	{ "AnimatingPart",				ControlBarSchemeManager::parseAnimatingPart,	nullptr, 0 },
	{ "ScreenCreationRes",		INI::parseICoord2D,						nullptr, offsetof( ControlBarScheme, m_ScreenCreationRes ) },
	{ "Side",									INI::parseAsciiString,				nullptr, offsetof( ControlBarScheme, m_side ) },
	{ "QueueButtonImage",			INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_buttonQueueImage ) },
	{ "RightHUDImage",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_rightHUDImage ) },
	{ "BuildUpClockColor",		INI::parseColorInt,						nullptr, offsetof( ControlBarScheme, m_buildUpClockColor ) },
	{ "ButtonBorderBuildColor",			INI::parseColorInt,						nullptr, offsetof( ControlBarScheme, m_borderBuildColor ) },
	{ "CommandBarBorderColor",			INI::parseColorInt,						nullptr, offsetof( ControlBarScheme, m_commandBarBorderColor ) },
	{ "ButtonBorderActionColor",		INI::parseColorInt,						nullptr, offsetof( ControlBarScheme, m_borderActionColor ) },
	{ "ButtonBorderUpgradeColor",		INI::parseColorInt,						nullptr, offsetof( ControlBarScheme, m_borderUpgradeColor ) },
	{ "ButtonBorderSystemColor",		INI::parseColorInt,						nullptr, offsetof( ControlBarScheme, m_borderSystemColor ) },
	{ "OptionsButtonEnable",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_optionsButtonEnable ) },
	{ "OptionsButtonHightlited",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_optionsButtonHightlited ) },
	{ "OptionsButtonPushed",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_optionsButtonPushed ) },
	{ "OptionsButtonDisabled",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_optionsButtonDisabled ) },
	{ "IdleWorkerButtonEnable",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_idleWorkerButtonEnable ) },
	{ "IdleWorkerButtonHightlited",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_idleWorkerButtonHightlited ) },
	{ "IdleWorkerButtonPushed",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_idleWorkerButtonPushed ) },
	{ "IdleWorkerButtonDisabled",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_idleWorkerButtonDisabled ) },
	{ "BuddyButtonEnable",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_buddyButtonEnable ) },
	{ "BuddyButtonHightlited",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_buddyButtonHightlited ) },
	{ "BuddyButtonPushed",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_buddyButtonPushed ) },
	{ "BuddyButtonDisabled",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_buddyButtonDisabled) },
	{ "BeaconButtonEnable",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_beaconButtonEnable ) },
	{ "BeaconButtonHightlited",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_beaconButtonHightlited ) },
	{ "BeaconButtonPushed",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_beaconButtonPushed ) },
	{ "BeaconButtonDisabled",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_beaconButtonDisabled ) },
	{ "GenBarButtonIn",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_genBarButtonIn ) },
	{ "GenBarButtonOn",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_genBarButtonOn ) },
	{ "ToggleButtonUpIn",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_toggleButtonUpIn ) },
	{ "ToggleButtonUpOn",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_toggleButtonUpOn ) },
	{ "ToggleButtonUpPushed",		INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_toggleButtonUpPushed ) },
	{ "ToggleButtonDownIn",			INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_toggleButtonDownIn ) },
	{ "ToggleButtonDownOn", 		INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_toggleButtonDownOn ) },
	{ "ToggleButtonDownPushed",	INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_toggleButtonDownPushed ) },

	{ "GeneralButtonEnable",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_generalButtonEnable ) },
	{ "GeneralButtonHightlited",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_generalButtonHightlited ) },
	{ "GeneralButtonPushed",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_generalButtonPushed ) },
	{ "GeneralButtonDisabled",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_generalButtonDisabled ) },

	{ "UAttackButtonEnable",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_uAttackButtonEnable ) },
	{ "UAttackButtonHightlited",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_uAttackButtonHightlited ) },
	{ "UAttackButtonPushed",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_uAttackButtonPushed ) },

	{ "GenArrow",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_genArrow) },

	{ "MinMaxButtonEnable",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_minMaxButtonEnable ) },
	{ "MinMaxButtonHightlited",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_minMaxButtonHightlited ) },
	{ "MinMaxButtonPushed",				INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_minMaxButtonPushed ) },

	{ "MinMaxUL", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_minMaxUL ) },
	{ "MinMaxLR", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_minMaxLR ) },

	{ "GeneralUL", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_generalUL ) },
	{ "GeneralLR", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_generalLR ) },

	{ "UAttackUL", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_uAttackUL ) },
	{ "UAttackLR", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_uAttackLR ) },

	{ "OptionsUL", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_optionsUL ) },
	{ "OptionsLR", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_optionsLR ) },

	{ "WorkerUL", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_workerUL ) },
	{ "WorkerLR", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_workerLR ) },

	{ "ChatUL", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_chatUL ) },
	{ "ChatLR", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_chatLR ) },

	{ "BeaconUL", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_beaconUL ) },
	{ "BeaconLR", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_beaconLR ) },

	{ "PowerBarUL", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_powerBarUL ) },
	{ "PowerBarLR", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_powerBarLR ) },

	{ "MoneyUL", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_moneyUL ) },
	{ "MoneyLR", 		INI::parseICoord2D,				nullptr, offsetof( ControlBarScheme, m_moneyLR ) },

	{ "CommandMarkerImage",		INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_commandMarkerImage) },
	{ "ExpBarForegroundImage",		INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_expBarForeground) },
	{ "PowerPurchaseImage",			INI::parseMappedImage,				nullptr, offsetof( ControlBarScheme, m_powerPurchaseImage) },

	{ nullptr,										nullptr,													nullptr, 0 }

};

// used to parse the anim types that each animation part of a scheme can have
static const LookupListRec AnimTypeNames[] =
{
	{ "SLIDE_RIGHT", ControlBarSchemeAnimation::CB_ANIM_SLIDE_RIGHT },
	{ nullptr, 0	}
};
static_assert(ARRAY_SIZE(AnimTypeNames) == ControlBarSchemeAnimation::CB_ANIM_MAX + 1, "Incorrect array size");

static void animSlideRight( ControlBarSchemeAnimation *anim );

//-----------------------------------------------------------------------------
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
ControlBarSchemeImage::ControlBarSchemeImage()
{
	m_name.clear();
	m_position.x = m_position.y = 0;
	m_size.x = m_size.y = 0;
	m_image = nullptr;
	m_layer = 0;
}

ControlBarSchemeImage::~ControlBarSchemeImage()
{
	m_image = nullptr;
}

ControlBarSchemeAnimation::ControlBarSchemeAnimation()
{
	m_animDuration = 0;
	m_finalPos.x = m_finalPos.y = 0;
	m_name.clear();
	m_animType = 0;
	m_animImage = nullptr;
	m_startPos.x = m_startPos.y = 0;
	m_currentFrame = 0;
}

ControlBarSchemeAnimation::~ControlBarSchemeAnimation()
{
	m_animImage = nullptr;
}


void ControlBarScheme::reset()
{
	for (Int i = 0; i < MAX_CONTROL_BAR_SCHEME_IMAGE_LAYERS; i++)
	{
		ControlBarSchemeImageList::iterator it = m_layer[i].begin();

		while (it != m_layer[i].end())
		{
			ControlBarSchemeImage *im = *it;
			delete im;
			it ++;
		}
		m_layer[i].clear();

	}


	ControlBarSchemeAnimationList::iterator it = m_animations.begin();

	while (it != m_animations.end())
	{
		ControlBarSchemeAnimation *anim = *it;
		delete anim;
		it ++;
	}
	m_animations.clear();

	m_name.clear();
	m_ScreenCreationRes.x = m_ScreenCreationRes.y = 0;
	m_side.clear();
	m_buttonQueueImage = nullptr;
	m_rightHUDImage = nullptr;
		m_optionsButtonEnable = nullptr;
	m_optionsButtonHightlited = nullptr;
	m_optionsButtonPushed = nullptr;
	m_optionsButtonDisabled = nullptr;

	m_idleWorkerButtonEnable = nullptr;
	m_idleWorkerButtonHightlited = nullptr;
	m_idleWorkerButtonPushed = nullptr;
	m_idleWorkerButtonDisabled = nullptr;

	m_buddyButtonEnable = nullptr;
	m_buddyButtonHightlited = nullptr;
	m_buddyButtonPushed = nullptr;
	m_buddyButtonDisabled = nullptr;

	m_beaconButtonEnable = nullptr;
	m_beaconButtonHightlited = nullptr;
	m_beaconButtonPushed = nullptr;
	m_beaconButtonDisabled = nullptr;

	m_genBarButtonIn = nullptr;
	m_genBarButtonOn = nullptr;

	m_toggleButtonUpIn = nullptr;
	m_toggleButtonUpOn = nullptr;
	m_toggleButtonUpPushed = nullptr;
	m_toggleButtonDownIn = nullptr;
	m_toggleButtonDownOn = nullptr;
	m_toggleButtonDownPushed = nullptr;

	m_commandMarkerImage = nullptr;
	m_expBarForeground = nullptr;
	m_powerPurchaseImage = nullptr;

}

ControlBarScheme::~ControlBarScheme()
{
	reset();
}

ControlBarScheme::ControlBarScheme()
{

	m_animations.clear();
	for (Int i = 0; i < MAX_CONTROL_BAR_SCHEME_IMAGE_LAYERS; i++)
		m_layer[i].clear();
	m_name.clear();
	m_ScreenCreationRes.x = m_ScreenCreationRes.y = 0;
	m_side.clear();
	m_buttonQueueImage = nullptr;
	m_rightHUDImage = nullptr;
	m_buildUpClockColor = GameMakeColor(0,0,0,100);
	m_borderBuildColor = GAME_COLOR_UNDEFINED;
	m_borderActionColor = GAME_COLOR_UNDEFINED;
	m_borderUpgradeColor = GAME_COLOR_UNDEFINED;
	m_borderSystemColor = GAME_COLOR_UNDEFINED;
	//m_buttonQueueImage = TheMappedImageCollection("")
	m_optionsButtonEnable = nullptr;
	m_optionsButtonHightlited = nullptr;
	m_optionsButtonPushed = nullptr;
	m_optionsButtonDisabled = nullptr;

	m_commandBarBorderColor = 0;

	m_idleWorkerButtonEnable = nullptr;
	m_idleWorkerButtonHightlited = nullptr;
	m_idleWorkerButtonPushed = nullptr;
	m_idleWorkerButtonDisabled = nullptr;

	m_buddyButtonEnable = nullptr;
	m_buddyButtonHightlited = nullptr;
	m_buddyButtonPushed = nullptr;
	m_buddyButtonDisabled= nullptr;

	m_beaconButtonEnable = nullptr;
	m_beaconButtonHightlited = nullptr;
	m_beaconButtonPushed = nullptr;
	m_beaconButtonDisabled= nullptr;

	m_genBarButtonIn = nullptr;
	m_genBarButtonOn = nullptr;

	m_toggleButtonUpIn = nullptr;
	m_toggleButtonUpOn = nullptr;
	m_toggleButtonUpPushed = nullptr;
	m_toggleButtonDownIn = nullptr;
	m_toggleButtonDownOn = nullptr;
	m_toggleButtonDownPushed = nullptr;

	m_commandMarkerImage = nullptr;
	m_expBarForeground = nullptr;

	m_powerPurchaseImage = nullptr;

	m_generalButtonEnable = nullptr;
	m_generalButtonHightlited = nullptr;
	m_generalButtonPushed = nullptr;
	m_generalButtonDisabled = nullptr;

	m_uAttackButtonEnable = nullptr;
	m_uAttackButtonHightlited = nullptr;
	m_uAttackButtonPushed = nullptr;

	m_genArrow = nullptr;

	m_minMaxButtonEnable = nullptr;
	m_minMaxButtonHightlited = nullptr;
	m_minMaxButtonPushed = nullptr;
	m_minMaxUL.x = 0;
	m_minMaxLR.x = 0;

	m_generalUL.x = 0;
	m_generalLR.x = 0;

	m_uAttackUL.x = 0;
	m_uAttackLR.x = 0;

	m_optionsUL.x = 0;
	m_optionsLR.x = 0;

	m_workerUL.x = 0;
	m_workerLR.x = 0;

	m_chatUL.x = 0;
	m_chatLR.x = 0;

	m_beaconUL.x = 0;
	m_beaconLR.x = 0;

	m_powerBarUL.x = 0;
	m_powerBarLR.x = 0;

	m_minMaxUL.y = 0;
	m_minMaxLR.y = 0;

	m_generalUL.y = 0;
	m_generalLR.y = 0;

	m_uAttackUL.y = 0;
	m_uAttackLR.y = 0;

	m_optionsUL.y = 0;
	m_optionsLR.y = 0;

	m_workerUL.y = 0;
	m_workerLR.y = 0;

	m_chatUL.y = 0;
	m_chatLR.y = 0;

	m_beaconUL.y = 0;
	m_beaconLR.y = 0;

	m_powerBarUL.y = 0;
	m_powerBarLR.y = 0;

	m_moneyUL.x = 0;
	m_moneyUL.y = 0;

	m_moneyLR.x = 0;
	m_moneyLR.y = 0;
}


void ControlBarScheme::validate() const
{
	if (m_ScreenCreationRes.x <= 0 || m_ScreenCreationRes.y <= 0)
	{
		DEBUG_CRASH(("ControlBarScheme '%s' has an invalid screen creation resolution (%d, %d)",
			m_name.str(), m_ScreenCreationRes.x, m_ScreenCreationRes.y));
		throw INI_INVALID_DATA;
	}
}

// Coldwake: our layout of the Control Bar Pro add-on (its picture covers 1920x512 at the bottom of a 1920x1080
// screen). The star button sits in the box in the middle, the money to its left and the army to its right, the block
// of buttons on the right is gone, and the inside of the panels lets the map shine through. The observer's bar and
// every other bar stay as they are.
static const Int CLEAR_ALPHA = 100; // of 255

static Bool isClearBar( const ControlBarSchemeImage *part )
{
	return part && part->m_image && part->m_size.x == 1920 && part->m_size.y == 512 && part->m_image->getName().endsWithNoCase( "ProCommandBar" )
		&& !part->m_image->getName().startsWithNoCase( "Obs" );
}

// The user's own bar (pictures SBar...): a colour for each general, three fields above the commands, the name of the general
// is part of the picture in the right one, and the panels are clear already.
static Bool isOwnBar( const ControlBarSchemeImage *part )
{
	return part && part->m_image && part->m_size.x == 1920 && part->m_size.y == 512 && part->m_image->getName().startsWithNoCase( "SBar" );
}

// The rank beside the stars, 1 to 5.
static void drawLevel( Int x0, Int y0, Int x1, Int y1 )
{
	const Player *player = TheControlBar->getCurrentlyViewedPlayer();
	GameWindow *money = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:MoneyDisplay" ) );
	if (!player || !money || !money->winGetFont()) return;
	static DisplayString *level = TheDisplayStringManager->newDisplayString();
	static Int shown = -1;
	if (shown != player->getRankLevel() || level->getFont() != money->winGetFont())
	{
		shown = player->getRankLevel();
		UnicodeString text;
		text.format( L"%d", shown );
		level->setFont( money->winGetFont() );
		level->setText( text );
	}
	Int w, h;
	level->getSize( &w, &h );
	level->draw( (x0 + x1 - w) / 2, (y0 + y1 - h) / 2, GameMakeColor( 255, 214, 74, 255 ), GameMakeColor( 0, 0, 0, 255 ) );
}

// The player's changes to our bar (HostApp::bar). It has three groups, each grows from the edge of the screen it stands at; with
// the radar on the right the outer two change places and their frames are mirrored. All in the 1920x1080 of the scheme.
struct BarGroup
{
	Real scale, fromX, toX, side; // side -1: mirrored
	static BarGroup at( Int x )
	{
		const BarSettings &s = TheHostApp.bar;
		const Real bar = s.bar / 100.0f, side = s.radarRight ? -1.0f : 1.0f;
		if (x < 592) return { s.radar / 100.0f, 0, s.radarRight ? 1920.0f : 0.0f, side };
		if (x < 1500) return { bar, 959, 959, 1 };
		return { bar, 1920, s.radarRight ? 0.0f : 1920.0f, side };
	}
	Real x( Real v ) const { return toX + (v - fromX) * scale * side; }
	Real y( Real v ) const { return 1080 + (v - 1080) * scale; }
};

static Bool s_changed = FALSE; // the bar shown now is ours and follows the player's changes
static Int s_raised = 0;       // pixels that its parent window begins higher, so that a larger radar still gets the mouse

Int ownBarRaised() { return s_raised; }

// How far a thing at the edge of the screen that ends at the line bottom must go up, so that the group of the bar below it has room.
Int ownBarRoom( Bool right, Int bottom )
{
	const BarSettings &s = TheHostApp.bar;
	if (!s_changed) return 0;
	const Real top = right == s.radarRight ? 1080 - 340 * s.radar / 100.0f : 1080 - 210 * s.bar / 100.0f;
	return std::max( 0.0f, bottom - top ) * TheDisplay->getHeight() / 1080;
}

// Windows keep their places from the files here while they stand elsewhere.
struct BarWindow { Int id; ICoord2D pos, size; };
static std::vector<BarWindow> s_barWindows;

static GameWindow *barParent() { return TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ControlBarParent" ) ); }

// A font of this size or the next smaller one that shows this text within this width: at a few sizes a font can come out empty.
static GameFont *barFont( const AsciiString &name, Int size, Bool bold, const WideChar *text = L"0", Int width = 10000 )
{
	static DisplayString *sample = TheDisplayStringManager->newDisplayString();
	for (; size > 6; --size)
	{
		GameFont *font = TheWindowManager->winFindFont( name, size, bold );
		if (!font) continue;
		Int w = 0, h = 0;
		sample->setFont( font );
		sample->setText( text );
		sample->getSize( &w, &h );
		if (w > 0 && h > 0 && w <= width) return font;
	}
	return TheWindowManager->winFindFont( name, size, bold );
}

static GameFont *s_moneyFont = nullptr; // from the window's file, while a smaller or larger one is used

static GameWindow *moneyWindow() { return TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:MoneyDisplay" ) ); }

static Bool s_watched = FALSE; // the money stands in the strip of drawWatchedPlayer

static void takeBackBarChanges()
{
	s_watched = FALSE;
	if (GameWindow *money = s_moneyFont ? moneyWindow() : nullptr) money->winSetFont( s_moneyFont );
	s_moneyFont = nullptr;
	s_changed = FALSE;
	s_raised = 0;
	for (const BarWindow &w : s_barWindows)
		if (GameWindow *win = TheWindowManager->winGetWindowFromId( nullptr, w.id ))
		{
			win->winSetPosition( w.pos.x, w.pos.y );
			win->winSetSize( w.size.x, w.size.y );
		}
	s_barWindows.clear();
}

static BarWindow rememberBarWindow( GameWindow *win )
{
	BarWindow w;
	w.id = win->winGetWindowId();
	win->winGetPosition( &w.pos.x, &w.pos.y );
	win->winGetSize( &w.size.x, &w.size.y );
	s_barWindows.push_back( w );
	return w;
}

static void scaleBarChildren( GameWindow *parent, Real scale )
{
	for (GameWindow *win = parent->winGetChild(); win; win = win->winGetNext())
	{
		const BarWindow w = rememberBarWindow( win );
		const Int x = w.pos.x * scale, y = w.pos.y * scale;
		win->winSetPosition( x, y );
		win->winSetSize( (Int)((w.pos.x + w.size.x) * scale) - x, (Int)((w.pos.y + w.size.y) * scale) - y );
		scaleBarChildren( win, scale );
	}
}

static void applyBarChanges( Coord2D multi, Int originX )
{
	GameWindow *parent = barParent();
	if (!parent) return;
	s_changed = TRUE;
	const BarWindow whole = rememberBarWindow( parent );
	s_raised = std::max( 0, whole.pos.y - (Int)((1080 - 348 * TheHostApp.bar.radar / 100.0f) * multi.y) );
	parent->winSetPosition( whole.pos.x, whole.pos.y - s_raised );
	parent->winSetSize( whole.size.x, whole.size.y + s_raised );
	GameWindow *money = moneyWindow();
	if (money && money->winGetFont())
	{
		Int x = 0, y = 0, width = 0, height = 0;
		const Int spare = 1000 / TheHostApp.bar.bar + 2; // a text window keeps 10 pixels free, too many of a small screen's; this is scaled below
		money->winGetPosition( &x, &y );
		money->winGetSize( &width, &height );
		money->winSetPosition( x - spare / 2, y );
		money->winSetSize( width + spare, height );
		s_moneyFont = money->winGetFont();
		money->winSetFont( barFont( s_moneyFont->nameString, s_moneyFont->pointSize * TheHostApp.bar.bar / 100, s_moneyFont->bold, L"$ 1000000", width * TheHostApp.bar.bar / 100 ) );
	}
	const Int left = whole.pos.x - originX;
	for (GameWindow *win = parent->winGetChild(); win; win = win->winGetNext())
	{
		const BarWindow w = rememberBarWindow( win );
		const Real x0 = (w.pos.x + left) / multi.x, y0 = (w.pos.y + whole.pos.y) / multi.y, x1 = x0 + w.size.x / multi.x, y1 = y0 + w.size.y / multi.y;
		if (x1 - x0 > 1000 || y0 < 700) { win->winSetPosition( w.pos.x, w.pos.y + s_raised ); continue; } // markers for the whole screen, and what is not used
		const BarGroup g = BarGroup::at( (x0 + x1) / 2 );
		const Int newX = g.x( g.side < 0 ? x1 : x0 ) * multi.x, newY = g.y( y0 ) * multi.y;
		win->winSetPosition( newX - left, newY - whole.pos.y + s_raised );
		win->winSetSize( (Int)(g.x( g.side < 0 ? x0 : x1 ) * multi.x) - newX, (Int)(g.y( y1 ) * multi.y) - newY );
		scaleBarChildren( win, g.scale );
	}
}

// The player's name in the field of the general's name, in a smaller font when it is long.
static void drawPlayerName( Int x0, Int y0, Int x1, Int y1 )
{
	Player *player = TheControlBar->getCurrentlyViewedPlayer();
	GameWindow *money = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:MoneyDisplay" ) );
	if (!player || !money || !money->winGetFont()) return;
	static DisplayString *name = TheDisplayStringManager->newDisplayString();
	static UnicodeString shown;
	static Int shownRoom = 0;
	Int w, h;
	const Int room = x1 - x0 - 6;
	const UnicodeString now = TheGameLogic->isInShellGame() ? UnicodeString( L"Your name" ) : player->getPlayerDisplayName();
	const GameFont *font = money->winGetFont();
	static const GameFont *shownFont = nullptr;
	if (shownRoom != room || shownFont != font || shown.compare( now ) != 0)
	{
		shown = now;
		shownFont = font;
		shownRoom = room;
		Int size = font->pointSize;
		do
		{
			name->setFont( barFont( font->nameString, size, font->bold ) );
			name->setText( shown );
			name->getSize( &w, &h );
		} while (w > room && --size >= 7);
	}
	name->getSize( &w, &h );
	IRegion2D inside;
	inside.lo.x = x0; inside.lo.y = y0; inside.hi.x = x1; inside.hi.y = y1;
	name->setClipRegion( &inside );
	name->draw( std::max( x0 + 3, (x0 + x1 - w) / 2 ), (y0 + y1 - h) / 2, GameMakeColor( 240, 244, 248, 255 ), GameMakeColor( 0, 0, 0, 255 ) );
}

// The letter that presses a button of the commands, in its corner, when the player wants it there.
void drawBarLetter( GameWindow *window )
{
	if (!s_changed || !TheHostApp.bar.letters || !TheHotKeyManager) return;
	if (!window->winGetInstanceData()->m_decoratedNameString.startsWith( "ControlBar.wnd:ButtonCommand" )) return;
	const CommandButton *command = (const CommandButton *)GadgetButtonGetData( window );
	if (!command || command->getTextLabel().isEmpty()) return;
	const AsciiString key = TheHotKeyManager->searchHotKey( command->getTextLabel() );
	if (key.isEmpty()) return;
	static std::map<char, DisplayString *> made;
	const char letter = (char)toupper( (unsigned char)key.getCharAt( 0 ) );
	Int x, y;
	window->winGetScreenPosition( &x, &y );
	const Int size = std::max( 8, (Int)(TheDisplay->getHeight() * TheHostApp.bar.bar / 8000) );
	static GameFont *font = nullptr;
	static Int fontFor = 0;
	if (fontFor != size) { fontFor = size; font = barFont( "Arial", size, TRUE ); }
	DisplayString *&text = made[letter];
	if (!text) text = TheDisplayStringManager->newDisplayString();
	if (text->getFont() != font)
	{
		text->setFont( font );
		UnicodeString s;
		s.concat( (WideChar)(unsigned char)letter );
		text->setText( s );
	}
	Int tw, th;
	text->getSize( &tw, &th );
	TheDisplay->drawFillRect( x + 1, y + 1, tw + 5, th, GameMakeColor( 0, 0, 0, 170 ) );
	text->draw( x + 3, y + 1, GameMakeColor( 255, 255, 255, 255 ), GameMakeColor( 0, 0, 0, 255 ) );
}

static void drawClearBar( const ControlBarSchemeImage *bar, Coord2D multi, ICoord2D offset )
{
	struct Part { Short x0, y0, x1, y1; Bool clear; };
	static const Part parts[] =
	{
		{ 0, 740, 340, 753 }, { 0, 753, 5, 1075 }, { 327, 753, 340, 1075 }, { 0, 1075, 340, 1080 }, { 5, 753, 327, 1075, TRUE }, // radar
		{ 592, 870, 1326, 921 }, { 592, 921, 605, 1075 }, { 1313, 921, 1326, 1075 }, { 592, 1075, 1326, 1080 }, { 605, 921, 1313, 1075, TRUE }, // commands
		{ 1625, 870, 1821, 884 }, { 1625, 884, 1640, 1075 }, { 1915, 884, 1920, 1075 }, { 1625, 1075, 1920, 1080 }, { 1640, 884, 1915, 1075, TRUE }, // selection
	};
	static Image *piece = newInstance( Image );
	const Image *whole = bar->m_image;
	piece->setFilename( whole->getFilename() );
	piece->setStatus( whole->getStatus() );
	const Region2D *uv = whole->getUV();
	const Real u = (uv->hi.x - uv->lo.x) / bar->m_size.x, v = (uv->hi.y - uv->lo.y) / bar->m_size.y;
	auto X = [&]( Int x ) { return (Int)(x * multi.x) + offset.x; };
	auto Y = [&]( Int y ) { return (Int)(y * multi.y) + offset.y; };
	auto draw = [&]( const Part &p, Int fromX0, Int fromX1 )
	{
		Region2D r;
		r.lo.x = uv->lo.x + (fromX0 - bar->m_position.x) * u; r.hi.x = uv->lo.x + (fromX1 - bar->m_position.x) * u;
		r.lo.y = uv->lo.y + (p.y0 - bar->m_position.y) * v; r.hi.y = uv->lo.y + (p.y1 - bar->m_position.y) * v;
		piece->setUV( &r );
		TheDisplay->drawImage( piece, X( p.x0 ), Y( p.y0 ), X( p.x1 ), Y( p.y1 ), GameMakeColor( 255, 255, 255, p.clear ? CLEAR_ALPHA : 255 ) );
	};

	// what lies behind the money and the name of the army
	if (isOwnBar( bar ))
	{
		const Color color = GameMakeColor( 255, 255, 255, 255 * TheHostApp.bar.opacity / 100 );
		// a part of the screen and the part of the picture for it
		auto show = [&]( const Part &p, const Part &from )
		{
			const BarGroup g = BarGroup::at( (p.x0 + p.x1) / 2 );
			const Bool turned = g.side < 0;
			Region2D r;
			r.lo.x = uv->lo.x + ((turned ? from.x1 : from.x0) - bar->m_position.x) * u; r.hi.x = uv->lo.x + ((turned ? from.x0 : from.x1) - bar->m_position.x) * u;
			r.lo.y = uv->lo.y + (from.y0 - bar->m_position.y) * v; r.hi.y = uv->lo.y + (from.y1 - bar->m_position.y) * v;
			piece->setUV( &r );
			TheDisplay->drawImage( piece, (Int)(g.x( turned ? p.x1 : p.x0 ) * multi.x) + offset.x, (Int)(g.y( p.y0 ) * multi.y) + offset.y,
				(Int)(g.x( turned ? p.x0 : p.x1 ) * multi.x) + offset.x, (Int)(g.y( p.y1 ) * multi.y) + offset.y, color );
		};
		static const Part outer[] = { { 0, 740, 340, 1080 }, { 1625, 870, 1821, 1080 }, { 1821, 884, 1920, 1080 } };
		for (const Part &p : outer) show( p, p );
		show( { 1821, 870, 1920, 884 }, { 1746, 870, 1820, 884 } );
		const BarGroup middle = BarGroup::at( 959 );
		auto MX = [&]( Int x ) { return (Int)(middle.x( x ) * multi.x) + offset.x; };
		auto MY = [&]( Int y ) { return (Int)(middle.y( y ) * multi.y) + offset.y; };
		static const Part commands = { 592, 870, 1326, 1080 };
		if (TheHostApp.bar.beside == BarSettings::GENERAL || !s_changed)
			show( commands, commands );
		else // the general's name is in the picture: the empty field of the money instead
		{
			static const Part around[] = { { 592, 870, 1031, 1080 }, { 1031, 870, 1127, 881 }, { 1031, 901, 1127, 1080 }, { 1127, 870, 1326, 1080 } };
			for (const Part &p : around) show( p, p );
			show( { 1031, 881, 1127, 901 }, { 795, 881, 889, 901 } );
			if (TheHostApp.bar.beside == BarSettings::PLAYER) drawPlayerName( MX( 1031 ), MY( 879 ), MX( 1127 ), MY( 904 ) );
		}
		drawLevel( MX( 992 ), MY( 879 ), MX( 1026 ), MY( 904 ) );
		return;
	}
	const Color back = GameMakeColor( 4, 14, 18, 130 ), edge = GameMakeColor( 92, 122, 142, 255 );
	const Int fields[2][2] = { { 600, 866 }, { 1052, 1318 } };
	for (const auto &f : fields)
	{
		TheDisplay->drawFillRect( X( f[0] ), Y( 871 ), X( f[1] ) - X( f[0] ), Y( 894 ) - Y( 871 ), back );
		TheDisplay->drawFillRect( X( f[0] ), Y( 870 ), X( f[1] ) - X( f[0] ), 1, edge );
	}
	for (const Part &p : parts) draw( p, p.x0, p.x1 );
	drawLevel( X( 992 ), Y( 873 ), X( 1026 ), Y( 904 ) );
	draw( { 1821, 870, 1920, 884 }, 1746, 1820 ); // where the block of buttons stood: the edge beside it, continued

	const Player *player = TheControlBar->getCurrentlyViewedPlayer();
	GameWindow *money = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:MoneyDisplay" ) );
	if (!player || !player->getPlayerTemplate() || !money || !money->winGetFont()) return;
	static DisplayString *army = TheDisplayStringManager->newDisplayString();
	const GameSlot *slot = TheGameInfo && TheGameInfo->getLocalSlotNum() >= 0 ? TheGameInfo->getConstSlot( TheGameInfo->getLocalSlotNum() ) : nullptr;
	const Int team = slot ? slot->getTeamNumber() + 1 : 0; // 0 without teams
	const Int room = X( fields[1][1] ) - X( fields[1][0] ) - 8;
	static UnicodeString shownArmy;
	static Int shownTeam = -1, shownRoom = 0;
	Int w, h;
	if (shownTeam != team || shownRoom != room || shownArmy.compare( player->getPlayerTemplate()->getDisplayName() ) != 0)
	{
		shownArmy = player->getPlayerTemplate()->getDisplayName();
		shownTeam = team;
		shownRoom = room;
		// "Team 1" when there is room, else "(1)", and a smaller font when that is still too long
		const GameFont *font = money->winGetFont();
		army->setFont( money->winGetFont() );
		for (const WideChar *form : { L"%ls, Team %d", L"%ls (%d)" })
		{
			UnicodeString text = shownArmy;
			if (team > 0) text.format( form, shownArmy.str(), team );
			army->setText( text );
			army->getSize( &w, &h );
			if (w <= room) break;
		}
		for (Int size = font->pointSize - 1; w > room && size >= 7; --size)
		{
			army->setFont( TheWindowManager->winFindFont( font->nameString, size, font->bold ) );
			army->getSize( &w, &h );
		}
	}
	army->getSize( &w, &h );
	army->draw( (X( fields[1][0] ) + X( fields[1][1] ) - w) / 2, (Y( 870 ) + Y( 894 ) - h) / 2, money->winGetEnabledTextColor(), money->winGetEnabledTextBorderColor() );
}

// The player's own bars have the wrench twice in their file: wide, which the scheme names, and in the 54x35 of this button.
static const Image *smallWrench( const Image *whole, Int left )
{
	static std::map<const Image *, Image *> made;
	if (!whole || whole->getTextureSize()->x != 1024 || whole->getTextureSize()->y != 1024) return whole;
	Image *&part = made[whole];
	if (!part)
	{
		Region2D uv;
		uv.lo.x = left / 1024.0f;
		uv.lo.y = 934 / 1024.0f;
		uv.hi.x = (left + 54) / 1024.0f;
		uv.hi.y = 969 / 1024.0f;
		ICoord2D size;
		size.x = 54;
		size.y = 35;
		part = newInstance( Image );
		part->setFilename( whole->getFilename() );
		part->setStatus( whole->getStatus() );
		part->setTextureWidth( whole->getTextureSize()->x );
		part->setTextureHeight( whole->getTextureSize()->y );
		part->setUV( &uv );
		part->setImageSize( &size );
	}
	return part;
}

static void placeInClearBar( const char *name, Int x0, Int y0, Int x1, Int y1, Coord2D multi, Int originX )
{
	GameWindow *win = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( name ) );
	if (!win) return;
	Int parX = 0, parY = 0;
	if (win->winGetParent()) win->winGetParent()->winGetScreenPosition( &parX, &parY );
	win->winSetPosition( x0 * multi.x + originX - parX, y0 * multi.y - parY );
	win->winSetSize( (x1 - x0) * multi.x, (y1 - y0) * multi.y );
}

// Who watches a player sees the upper strip of that player's bar at the bottom of the screen: money, stars, rank and name.
// The panel that opens with a click on the player's flag has its own place for the money, then there is no strip.
static void drawWatchedPlayer( const ControlBarScheme *watcher, const ControlBarScheme *his, const Player *player, Coord2D multi, ICoord2D offset )
{
	GameWindow *money = moneyWindow();
	const ControlBarSchemeImage *bar = nullptr;
	if (his)
		for (const auto &layer : his->m_layer)
			for (const ControlBarSchemeImage *part : layer) if (isOwnBar( part )) bar = part;
	if (!money || !money->winGetFont()) return;
	const Int originX = TheDisplay->getUILayoutOriginX();
	if (!bar)
	{
		if (!s_watched) return;
		s_watched = FALSE;
		if (s_moneyFont) money->winSetFont( s_moneyFont );
		s_moneyFont = nullptr;
		placeInClearBar( "ControlBar.wnd:MoneyDisplay", watcher->m_moneyUL.x, watcher->m_moneyUL.y, watcher->m_moneyLR.x, watcher->m_moneyLR.y, multi, originX );
		return;
	}
	const Int down = 1080 - 906; // the strip ends at the line 906 of the bar
	const BarGroup middle = BarGroup::at( 959 );
	auto X = [&]( Int x ) { return (Int)(middle.x( x ) * multi.x) + offset.x; };
	auto Y = [&]( Int y ) { return (Int)(middle.y( y + down ) * multi.y) + offset.y; };

	static Image *piece = newInstance( Image );
	piece->setFilename( bar->m_image->getFilename() );
	piece->setStatus( bar->m_image->getStatus() );
	const Region2D *uv = bar->m_image->getUV();
	const Real u = (uv->hi.x - uv->lo.x) / bar->m_size.x, v = (uv->hi.y - uv->lo.y) / bar->m_size.y;
	struct Part { Short x0, y0, x1, y1, from; }; // from: left edge in the picture
	auto show = [&]( const Part &p )
	{
		Region2D r;
		r.lo.x = uv->lo.x + (p.from - bar->m_position.x) * u; r.hi.x = r.lo.x + (p.x1 - p.x0) * u;
		r.lo.y = uv->lo.y + (p.y0 - bar->m_position.y) * v; r.hi.y = uv->lo.y + (p.y1 - bar->m_position.y) * v;
		piece->setUV( &r );
		TheDisplay->drawImage( piece, X( p.x0 ), Y( p.y0 ), X( p.x1 ), Y( p.y1 ), GameMakeColor( 255, 255, 255, 255 * TheHostApp.bar.opacity / 100 ) );
	};
	if (TheHostApp.bar.beside == BarSettings::GENERAL)
		show( { 760, 870, 1158, 906, 760 } );
	else // the general's name is in the picture: the empty field of the money instead
		for (const Part &p : { Part{ 760, 870, 1031, 906, 760 }, Part{ 1031, 870, 1127, 881, 1031 }, Part{ 1031, 881, 1127, 901, 794 }, Part{ 1031, 901, 1127, 906, 1031 }, Part{ 1127, 870, 1158, 906, 1127 } }) show( p );
	const Image *stars = player->getSciencePurchasePoints() > 0 ? his->m_generalButtonHightlited : his->m_generalButtonEnable;
	if (stars) TheDisplay->drawImage( stars, X( 899 ), Y( 873 ), X( 990 ), Y( 904 ) );

	placeInClearBar( "ControlBar.wnd:MoneyDisplay", middle.x( 792 ), middle.y( 879 + down ), middle.x( 891 ), middle.y( 904 + down ), multi, originX );
	Int x, y, width, height;
	money->winGetPosition( &x, &y );
	money->winGetSize( &width, &height );
	money->winSetPosition( x - 5, y ); // a text window keeps 10 pixels free
	money->winSetSize( width + 10, height );
	static Int shownLength = 0, shownWidth = 0;
	UnicodeString text = GadgetStaticTextGetText( money ); // with the income it is longer
	if (text.getLength() < 9) text = L"$ 1000000";
	if (!s_watched || shownLength != text.getLength() || shownWidth != width)
	{
		if (!s_moneyFont) s_moneyFont = money->winGetFont();
		money->winSetFont( barFont( s_moneyFont->nameString, s_moneyFont->pointSize * TheHostApp.bar.bar / 100, s_moneyFont->bold, text.str(), width ) );
		shownLength = text.getLength();
		shownWidth = width;
		s_watched = TRUE;
	}
	if (TheHostApp.bar.beside == BarSettings::PLAYER) drawPlayerName( X( 1031 ), Y( 879 ), X( 1127 ), Y( 904 ) );
	drawLevel( X( 992 ), Y( 879 ), X( 1026 ), Y( 904 ) );
}

void ControlBarScheme::init()
{
	takeBackBarChanges();
	if(TheControlBar)
	{
		TheControlBar->switchControlBarStage(CONTROL_BAR_STAGE_DEFAULT);
		TheControlBar->updateBuildQueueDisabledImages( m_buttonQueueImage );
		TheControlBar->updateRightHUDImage(m_rightHUDImage);
		TheControlBar->updateBuildUpClockColor( m_buildUpClockColor );
		TheControlBar->updateCommandBarBorderColors(m_borderBuildColor, m_borderActionColor, m_borderUpgradeColor,m_borderSystemColor);
		TheControlBar->updateBorderColor(m_commandBarBorderColor);
		//TheControlBar->updateCommandMarkerImage(m_commandMarkerImage);
		TheControlBar->updateSlotExitImage(m_commandMarkerImage);
		TheControlBar->updateUpDownImages(m_toggleButtonUpIn, m_toggleButtonUpOn, m_toggleButtonUpPushed, m_toggleButtonDownIn, m_toggleButtonDownOn, m_toggleButtonDownPushed, m_generalButtonEnable, m_generalButtonHightlited);
		TheControlBar->setArrowImage( m_genArrow);
	}
	GameWindow *win = nullptr;
	Coord2D resMultiplier;
	// GeneralsX @feature ClaudeCode 22/11/2026 Scheme positions are laid out in the centred UI layout rect.
	const Int uiOriginX = TheDisplay->getUILayoutOriginX();
	resMultiplier.x = TheDisplay->getUILayoutWidth()/INT_TO_REAL(m_ScreenCreationRes.x) ;
	resMultiplier.y = TheDisplay->getHeight()/INT_TO_REAL(m_ScreenCreationRes.y);

	win= TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:PopupCommunicator" ) );
	if(win)
	{
//		DEBUG_ASSERTCRASH(m_buddyButtonEnable,     ("No enable button image for communicator in scheme %s!", m_name.str()));
//		DEBUG_ASSERTCRASH(m_buddyButtonHightlited, ("No hilite button image for communicator in scheme %s!", m_name.str()));
//		DEBUG_ASSERTCRASH(m_buddyButtonPushed,     ("No pushed button image for communicator in scheme %s!", m_name.str()));
		GadgetButtonSetEnabledImage(win, m_buddyButtonEnable);
		GadgetButtonSetHiliteImage(win, m_buddyButtonHightlited);
		GadgetButtonSetHiliteSelectedImage(win, m_buddyButtonPushed);
		GadgetButtonSetDisabledImage(win, m_buddyButtonDisabled);

		Int x, y;
		GameWindow* parent =win->winGetParent();
		if(parent)
		{
			Int parX, parY;
			parent->winGetScreenPosition(&parX, &parY);
			x = m_chatUL.x * resMultiplier.x + uiOriginX - parX;
			y = m_chatUL.y * resMultiplier.y - parY;
		}
		else
		{
			x = m_chatUL.x * resMultiplier.x + uiOriginX;
			y = m_chatUL.y * resMultiplier.y;
		}
		win->winSetPosition(x,y );
		win->winSetSize((m_chatLR.x - m_chatUL.x)*resMultiplier.x + static_cast<float>(COMMAND_BAR_SIZE_OFFSET),(m_chatLR.y - m_chatUL.y)*resMultiplier.y+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET));
	}
	win= TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ButtonIdleWorker" ) );
	if(win)
	{
		GadgetButtonSetEnabledImage(win, m_idleWorkerButtonEnable);
		GadgetButtonSetHiliteImage(win, m_idleWorkerButtonHightlited);
		GadgetButtonSetHiliteSelectedImage(win, m_idleWorkerButtonPushed);
		GadgetButtonSetDisabledImage(win, m_idleWorkerButtonDisabled);

		Int x, y;
		GameWindow* parent =win->winGetParent();
		if(parent)
		{
			Int parX, parY;
			parent->winGetScreenPosition(&parX, &parY);
			x = m_workerUL.x * resMultiplier.x + uiOriginX - parX;
			y = m_workerUL.y * resMultiplier.y - parY;
		}
		else
		{
			x = m_workerUL.x * resMultiplier.x + uiOriginX;
			y = m_workerUL.y * resMultiplier.y;
		}
		win->winSetPosition(x,y );

		win->winSetSize((m_workerLR.x - m_workerUL.x)*resMultiplier.x+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET),(m_workerLR.y - m_workerUL.y)*resMultiplier.y+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET));

	}
	win= TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ExpBarForeground" ) );
	if(win)
	{
		win->winSetEnabledImage(0, m_expBarForeground);
	}
	win= TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ButtonOptions" ) );
	if(win)
	{
		GadgetButtonSetEnabledImage(win, m_optionsButtonEnable);
		GadgetButtonSetHiliteImage(win, m_optionsButtonHightlited);
		GadgetButtonSetHiliteSelectedImage(win, m_optionsButtonPushed);
		GadgetButtonSetDisabledImage(win, m_optionsButtonDisabled);
		Int x, y;
		GameWindow* parent =win->winGetParent();
		if(parent)
		{
			Int parX, parY;
			parent->winGetScreenPosition(&parX, &parY);
			x = m_optionsUL.x * resMultiplier.x + uiOriginX - parX;
			y = m_optionsUL.y * resMultiplier.y - parY;
		}
		else
		{
			x = m_optionsUL.x * resMultiplier.x + uiOriginX;
			y = m_optionsUL.y * resMultiplier.y;
		}
		win->winSetPosition(x,y );
		win->winSetSize((m_optionsLR.x - m_optionsUL.x)*resMultiplier.x+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET),(m_optionsLR.y - m_optionsUL.y)*resMultiplier.y+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET));
	}
	win= TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ButtonPlaceBeacon" ) );
	if(win)
	{
		GadgetButtonSetEnabledImage(win, m_beaconButtonEnable);
		GadgetButtonSetHiliteImage(win, m_beaconButtonHightlited);
		GadgetButtonSetHiliteSelectedImage(win, m_beaconButtonPushed);
		GadgetButtonSetDisabledImage(win, m_beaconButtonDisabled);

		Int x, y;
		GameWindow* parent =win->winGetParent();
		if(parent)
		{
			Int parX, parY;
			parent->winGetScreenPosition(&parX, &parY);
			x = m_beaconUL.x * resMultiplier.x + uiOriginX - parX;
			y = m_beaconUL.y * resMultiplier.y - parY;
		}
		else
		{
			x = m_beaconUL.x * resMultiplier.x + uiOriginX;
			y = m_beaconUL.y * resMultiplier.y;
		}
		win->winSetPosition(x,y );
		win->winSetSize((m_beaconLR.x - m_beaconUL.x)*resMultiplier.x+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET),(m_beaconLR.y - m_beaconUL.y)*resMultiplier.y+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET));
	}

	win= TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:MoneyDisplay" ) );
	if(win)
	{

		Int x, y;
		GameWindow* parent =win->winGetParent();
		if(parent)
		{
			Int parX, parY;
			parent->winGetScreenPosition(&parX, &parY);
			x = m_moneyUL.x * resMultiplier.x + uiOriginX - parX;
			y = m_moneyUL.y * resMultiplier.y - parY;
		}
		else
		{
			x = m_moneyUL.x * resMultiplier.x + uiOriginX;
			y = m_moneyUL.y * resMultiplier.y;
		}
		win->winSetPosition(x,y );
		win->winSetSize((m_moneyLR.x - m_moneyUL.x)*resMultiplier.x+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET),(m_moneyLR.y - m_moneyUL.y)*resMultiplier.y+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET));
	}

	win= TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:PowerWindow" ) );
	if(win)
	{

		Int x, y;
		GameWindow* parent =win->winGetParent();
		if(parent)
		{
			Int parX, parY;
			parent->winGetScreenPosition(&parX, &parY);
			x = m_powerBarUL.x * resMultiplier.x + uiOriginX - parX;
			y = m_powerBarUL.y * resMultiplier.y - parY;
		}
		else
		{
			x = m_powerBarUL.x * resMultiplier.x + uiOriginX;
			y = m_powerBarUL.y * resMultiplier.y;
		}
		win->winSetPosition(x,y );
		win->winSetSize((m_powerBarLR.x - m_powerBarUL.x)*resMultiplier.x+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET),(m_powerBarLR.y - m_powerBarUL.y)*resMultiplier.y+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET));
		DEBUG_LOG(("Power Bar UL X:%d Y:%d LR X:%d Y:%d size X:%d Y:%d",m_powerBarUL.x, m_powerBarUL.y,m_powerBarLR.x, m_powerBarLR.y, (m_powerBarLR.x - m_powerBarUL.x)*resMultiplier.x+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET),(m_powerBarLR.y - m_powerBarUL.y)*resMultiplier.y+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET)  ));
	}

	win= TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ButtonGeneral" ) );
	if(win)
	{

		GadgetButtonSetEnabledImage(win, m_generalButtonEnable);
		GadgetButtonSetHiliteImage(win, m_generalButtonHightlited);
		GadgetButtonSetHiliteSelectedImage(win, m_generalButtonPushed);
		GadgetButtonSetDisabledImage(win, m_generalButtonDisabled);

				Int x, y;
		GameWindow* parent =win->winGetParent();
		if(parent)
		{
			Int parX, parY;
			parent->winGetScreenPosition(&parX, &parY);
			x = m_generalUL.x * resMultiplier.x + uiOriginX - parX;
			y = m_generalUL.y * resMultiplier.y - parY;
		}
		else
		{
			x = m_generalUL.x * resMultiplier.x + uiOriginX;
			y = m_generalUL.y * resMultiplier.y;
		}
		win->winSetPosition(x,y );
		win->winSetSize((m_generalLR.x - m_generalUL.x)*resMultiplier.x+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET),(m_generalLR.y - m_generalUL.y)*resMultiplier.y+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET));
	}

	win= TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ButtonLarge" ) );
	if(win)
	{
		// The images are set above
//		GadgetButtonSetEnabledImage(win, m_minMaxButtonEnable);
//		GadgetButtonSetHiliteImage(win, m_minMaxButtonHightlited);
//		GadgetButtonSetHiliteSelectedImage(win, m_minMaxButtonPushed);

				Int x, y;
		GameWindow* parent =win->winGetParent();
		if(parent)
		{
			Int parX, parY;
			parent->winGetScreenPosition(&parX, &parY);
			x = m_minMaxUL.x * resMultiplier.x + uiOriginX - parX;
			y = m_minMaxUL.y * resMultiplier.y - parY;
		}
		else
		{
			x = m_minMaxUL.x * resMultiplier.x + uiOriginX;
			y = m_minMaxUL.y * resMultiplier.y;
		}
		win->winSetPosition(x,y );
		win->winSetSize((m_minMaxLR.x - m_minMaxUL.x)*resMultiplier.x + static_cast<float>(COMMAND_BAR_SIZE_OFFSET),(m_minMaxLR.y - m_minMaxUL.y)*resMultiplier.y + static_cast<float>(COMMAND_BAR_SIZE_OFFSET));
	}

	win= TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:WinUAttack" ) );
	if(win)
	{
		win->winSetEnabledImage(0,m_uAttackButtonEnable);
		win->winSetDisabledImage(0,m_uAttackButtonHightlited);

		Int x, y;
		GameWindow* parent =win->winGetParent();
		if(parent)
		{
			Int parX, parY;
			parent->winGetScreenPosition(&parX, &parY);
			x = m_uAttackUL.x * resMultiplier.x + uiOriginX - parX;
			y = m_uAttackUL.y * resMultiplier.y - parY;
		}
		else
		{
			x = m_uAttackUL.x * resMultiplier.x + uiOriginX;
			y = m_uAttackUL.y * resMultiplier.y;
		}
		win->winSetPosition(x,y );
		win->winSetSize((m_uAttackLR.x - m_uAttackUL.x)*resMultiplier.x+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET),(m_uAttackLR.y - m_uAttackUL.y)*resMultiplier.y+ static_cast<float>(COMMAND_BAR_SIZE_OFFSET));
	}

	win = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "GeneralsExpPoints.wnd:GenExpParent" ) );
	if(win)
	{
		win->winSetEnabledImage(0,m_powerPurchaseImage);
		if( m_powerPurchaseImage )
		{
			win->winSetSize(m_powerPurchaseImage->getImageWidth() * resMultiplier.x, m_powerPurchaseImage->getImageHeight() * resMultiplier.y);
		}
	}

	Bool clear = FALSE, own = FALSE;
	for (const ControlBarSchemeImageList &layer : m_layer)
		for (const ControlBarSchemeImage *part : layer) { own = own || isOwnBar( part ); clear = clear || own || isClearBar( part ); }
	for (const char *name : { "ControlBar.wnd:ButtonLarge", "ControlBar.wnd:ControlBarProBlockInputGenPowerButton" })
		if ((win = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( name ) )) != nullptr) win->winHide( clear );
	if (clear)
	{
		const Coord2D multi = { resMultiplier.x, resMultiplier.y };
		placeInClearBar( "ControlBar.wnd:ButtonGeneral", 899, 873, 990, 904, multi, uiOriginX );
		if (own)
		{
			placeInClearBar( "ControlBar.wnd:MoneyDisplay", 792, 879, 891, 904, multi, uiOriginX );
			static const char *const side[BarSettings::BUTTONS] = { "ControlBar.wnd:ButtonOptions", "ControlBar.wnd:ButtonIdleWorker", "ControlBar.wnd:ButtonPlaceBeacon", "ControlBar.wnd:PopupCommunicator" };
			for (Int i = 0; i < BarSettings::BUTTONS; ++i) placeInClearBar( side[TheHostApp.bar.order[i]], 609, 925 + i * 37, 663, 960 + i * 37, multi, uiOriginX );
			if ((win = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ButtonIdleWorker" ) )) != nullptr)
			{
				GadgetButtonSetEnabledImage( win, smallWrench( m_idleWorkerButtonEnable, 0 ) );
				GadgetButtonSetHiliteImage( win, smallWrench( m_idleWorkerButtonHightlited, 64 ) );
				GadgetButtonSetHiliteSelectedImage( win, smallWrench( m_idleWorkerButtonPushed, 128 ) );
				GadgetButtonSetDisabledImage( win, smallWrench( m_idleWorkerButtonDisabled, 192 ) );
			}
		}
		else
			placeInClearBar( "ControlBar.wnd:MoneyDisplay", 600, 870, 866, 894, multi, uiOriginX );
		placeInClearBar( "ControlBar.wnd:ControlBarProBlockInputMoney", 592, 870, 1326, 894, multi, uiOriginX );
		if (own) applyBarChanges( multi, uiOriginX );
	}
}

//
// Add an animation to the animation list
//-----------------------------------------------------------------------------
void ControlBarScheme::addAnimation( ControlBarSchemeAnimation *schemeAnim )
{
	if( !schemeAnim )
	{
		DEBUG_CRASH(("Trying to add a null animation to the controlbarscheme"));
		return;
	}
	m_animations.push_back( schemeAnim );
}

//
// Add an image to the proper layer list
//-----------------------------------------------------------------------------
void ControlBarScheme::addImage( ControlBarSchemeImage *schemeImage )
{
	if( !schemeImage )
	{
		DEBUG_CRASH(("Trying to add a null image to the controlbarscheme"));
		return;
	}

	if(schemeImage->m_layer < 0 || schemeImage->m_layer >= MAX_CONTROL_BAR_SCHEME_IMAGE_LAYERS)
	{
		DEBUG_CRASH(("SchemeImage %s attempted to be added to layer %d which is not Between to %d, %d",
								 schemeImage->m_name.str(), schemeImage->m_layer, 0, MAX_CONTROL_BAR_SCHEME_IMAGE_LAYERS));
		// bring the foobar to the front so we make it obvious that something's wrong
		schemeImage->m_layer = 0;
	}

	m_layer[schemeImage->m_layer].push_back(schemeImage);
}

//
// Update the position of the image that's animating
//-----------------------------------------------------------------------------
void ControlBarScheme::updateAnim (ControlBarSchemeAnimation * anim)
{
	switch(anim->m_animType)
	{
		case ControlBarSchemeAnimation::CB_ANIM_SLIDE_RIGHT:
		{
			animSlideRight( anim );
			break;
		}
		default:
		{
			DEBUG_CRASH(("We tried to animate but not animate function was found %d", anim->m_animType));
		}
	}
}

//
// Add an image to the proper layer list
//-----------------------------------------------------------------------------
void ControlBarScheme::update()
{
	ControlBarSchemeAnimationList::iterator it = m_animations.begin();

	while (it != m_animations.end())
	{
		ControlBarSchemeAnimation *anim = *it;
		if( !anim )
		{
			DEBUG_CRASH(("THere's no Animation in the ControlBarSchemeAnimationList:m_animations"));
			return;
		}
		updateAnim( anim );
		it ++;
	}

}

//
// Loop through the proper lists and draw everything for the foreground
//-----------------------------------------------------------------------------
void ControlBarScheme::drawForeground( Coord2D multi, ICoord2D offset )
{
	for(Int i = CONTROL_BAR_SCHEME_FOREGROUND_IMAGE_LAYERS - 1; i >= 0; i--)
	{
		ControlBarSchemeImageList::iterator it = m_layer[i].begin();
		while (it != m_layer[i].end())
		{
			ControlBarSchemeImage *schemeImage = *it;
			if( !schemeImage )
			{
				DEBUG_CRASH(("There is no ControlBarSchemeImage found in the m_layer list"));
				it++;
				continue;
			}

			// if we dont' have an image, don't try to draw it
			if(!schemeImage->m_image)
			{
				it++;
				continue;
			}

			// draw the image
			TheDisplay->drawImage(schemeImage->m_image, schemeImage->m_position.x * multi.x + offset.x,
														schemeImage->m_position.y * multi.y + offset.y,
														(schemeImage->m_position.x + schemeImage->m_size.x) * multi.x + offset.x,
														(schemeImage->m_position.y + schemeImage->m_size.y) * multi.y + offset.y);

			it ++;
		}
	}
}

//
// Add an image to the proper layer list
//-----------------------------------------------------------------------------
void ControlBarScheme::drawBackground( Coord2D multi, ICoord2D offset )
{

	for(Int i = MAX_CONTROL_BAR_SCHEME_IMAGE_LAYERS - 1; i >= CONTROL_BAR_SCHEME_FOREGROUND_IMAGE_LAYERS; i--)
	{
		ControlBarSchemeImageList::iterator it = m_layer[i].begin();
		while (it != m_layer[i].end())
		{
			ControlBarSchemeImage *schemeImage = *it;
			if( !schemeImage )
			{
				DEBUG_CRASH(("There is no ControlBarSchemeImage found in the m_layer list"));
				it++;
				continue;
			}

			// if we don't have an image, don't try to draw it
			if(!schemeImage->m_image)
			{
				it++;
				continue;
			}

			if (isClearBar( schemeImage ) || isOwnBar( schemeImage ))
			{
				drawClearBar( schemeImage, multi, offset );
				it++;
				continue;
			}

			// draw it
			TheDisplay->drawImage(schemeImage->m_image, schemeImage->m_position.x * multi.x + offset.x,
														schemeImage->m_position.y * multi.y + offset.y,
														(schemeImage->m_position.x + schemeImage->m_size.x) * multi.x + offset.x,
														(schemeImage->m_position.y + schemeImage->m_size.y) * multi.y + offset.y);

			it ++;
		}
	}
}


//
// Constructor for the manager
//-----------------------------------------------------------------------------
ControlBarSchemeManager::ControlBarSchemeManager()
{
	m_currentScheme = nullptr;
	m_schemeList.clear();
	m_multiplier.x = m_multiplier.y = 1;
}

//
// Destructor for the Manager
//-----------------------------------------------------------------------------
ControlBarSchemeManager::~ControlBarSchemeManager()
{
	ControlBarSchemeList::iterator it = m_schemeList.begin();

	// iterate through the list and return the scheme that we're looking for
	while (it != m_schemeList.end())
	{
		ControlBarScheme *CBScheme = *it;
		delete CBScheme;
		it ++;
	}
	m_schemeList.clear();
	m_currentScheme = nullptr;

}

//
// Parse the Image Part of the command bar
//-----------------------------------------------------------------------------
void ControlBarSchemeManager::parseImagePart(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
{
	static const FieldParse myFieldParse[] =
		{
			{ "Position",				INI::parseICoord2D,				nullptr, offsetof( ControlBarSchemeImage, m_position ) },
			{ "Size",						INI::parseICoord2D,				nullptr, offsetof( ControlBarSchemeImage, m_size ) },
      { "ImageName",			INI::parseMappedImage,		nullptr, offsetof( ControlBarSchemeImage, m_image ) },
			{ "Layer",					INI::parseInt,						nullptr, offsetof( ControlBarSchemeImage, m_layer ) },
			{ nullptr,							nullptr,											nullptr, 0 }
		};

	ControlBarSchemeImage *schemeImage = NEW ControlBarSchemeImage;
	ini->initFromINI(schemeImage, myFieldParse);
	((ControlBarScheme*)instance)->addImage(schemeImage);

}

//
// each animation part contains and image, parse it
//-----------------------------------------------------------------------------
void ControlBarSchemeManager::parseAnimatingPartImage(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
{
	static const FieldParse myFieldParse[] =
		{
			{ "Position",				INI::parseICoord2D,				nullptr, offsetof( ControlBarSchemeImage, m_position ) },
			{ "Size",						INI::parseICoord2D,				nullptr, offsetof( ControlBarSchemeImage, m_size ) },
      { "ImageName",			INI::parseMappedImage,		nullptr, offsetof( ControlBarSchemeImage, m_image ) },
			{ "Layer",					INI::parseInt,						nullptr, offsetof( ControlBarSchemeImage, m_layer ) },
			{ nullptr,							nullptr,											nullptr, 0 }
		};

	ControlBarSchemeImage *schemeImage = NEW ControlBarSchemeImage;
	ini->initFromINI(schemeImage, myFieldParse);
	((ControlBarSchemeAnimation*)instance)->m_animImage = schemeImage;

}

//
// parse the animating part of the control bar scheme
//-----------------------------------------------------------------------------
void ControlBarSchemeManager::parseAnimatingPart(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
{
	static const FieldParse myFieldParse[] =
		{
			{ "Name",						INI::parseAsciiString,		nullptr, offsetof( ControlBarSchemeAnimation, m_name ) },
      { "Animation",			INI::parseLookupList,			AnimTypeNames, offsetof( ControlBarSchemeAnimation, m_animType ) },
			{ "Duration",				INI::parseDurationUnsignedInt,			nullptr, offsetof( ControlBarSchemeAnimation, m_animDuration ) },
			{ "FinalPos",				INI::parseICoord2D,			nullptr, offsetof( ControlBarSchemeAnimation, m_finalPos ) },
			{ "ImagePart",			ControlBarSchemeManager::parseAnimatingPartImage,	nullptr, 0 },
			{ nullptr,							nullptr,											nullptr, 0 }
		};

	ControlBarSchemeAnimation *schemeAnim = NEW ControlBarSchemeAnimation;
	ini->initFromINI(schemeAnim, myFieldParse);
	((ControlBarScheme*)instance)->addAnimation(schemeAnim);
	((ControlBarScheme*)instance)->addImage(schemeAnim->m_animImage);
}


//
// Create a new control bar and return it.  Link it into our control bar list
//-----------------------------------------------------------------------------
ControlBarScheme *ControlBarSchemeManager::newControlBarScheme( AsciiString name )
{
	ControlBarScheme *cbScheme = 	findControlBarScheme(name);
	if(cbScheme)
	{
		DEBUG_CRASH(("We're overwriting a previous control bar scheme %s",name.str()));
		cbScheme->reset();
		cbScheme->m_name.set( name );
		cbScheme->m_name.toLower();
		return cbScheme;
	}

	cbScheme = NEW ControlBarScheme;

	if( !cbScheme  || name.isEmpty() )
	{
		DEBUG_CRASH(("Could not create controlbar %s", name.str()));
		return nullptr;
	}

	cbScheme->m_name.set( name );
	cbScheme->m_name.toLower();

	m_schemeList.push_back(cbScheme);

	return cbScheme;
}

//
// Find a scheme based on name
//-----------------------------------------------------------------------------
ControlBarScheme *ControlBarSchemeManager::findControlBarScheme( AsciiString name )
{
	name.toLower();

	ControlBarSchemeList::iterator it = m_schemeList.begin();

	// iterate through the list and return the scheme that we're looking for
	while (it != m_schemeList.end())
	{
		ControlBarScheme *CBScheme = *it;
		if( !CBScheme )
		{
			DEBUG_CRASH(("There's no ControlBarScheme in the ControlBarSchemeList:m_schemeList"));
			return nullptr;
		}
		if(CBScheme->m_name.compareNoCase( name ) == 0)
			return CBScheme;
		it ++;
	}
	return nullptr;
}

//
// Preload assets
//-----------------------------------------------------------------------------
void ControlBarSchemeManager::preloadAssets( TimeOfDay timeOfDay )
{
	for (ControlBarSchemeList::iterator it = m_schemeList.begin(); it != m_schemeList.end(); ++it)
	{
		ControlBarScheme *CBScheme = *it;
		if( !CBScheme )
		{
			DEBUG_CRASH(("There's no ControlBarScheme in the ControlBarSchemeList:m_schemeList"));
			continue;
		}

		if (CBScheme->m_buttonQueueImage)
		{
			TheDisplay->preloadTextureAssets(CBScheme->m_buttonQueueImage->getFilename());
		}

		if (CBScheme->m_rightHUDImage)
		{
			TheDisplay->preloadTextureAssets(CBScheme->m_rightHUDImage->getFilename());
		}

		for (Int layer = 0; layer < MAX_CONTROL_BAR_SCHEME_IMAGE_LAYERS; ++layer)
		{
			for (ControlBarScheme::ControlBarSchemeImageList::iterator listIt = CBScheme->m_layer[layer].begin(); listIt != CBScheme->m_layer[layer].end(); ++listIt)
			{
				ControlBarSchemeImage *cbImage = *listIt;
				if (cbImage)
				{
					const Image *image = TheMappedImageCollection->findImageByName( cbImage->m_name );
					if (image)
					{
						TheDisplay->preloadTextureAssets(image->getFilename());
					}
				}
			}
		}
	}
}

//
// Find a scheme based on name
//-----------------------------------------------------------------------------
void ControlBarSchemeManager::init()
{

	INI ini;
	// Read from INI all the ControlBarSchemes
	ini.loadFileDirectory( "Data\\INI\\Default\\ControlBarScheme", INI_LOAD_OVERWRITE, nullptr );
	ini.loadFileDirectory( "Data\\INI\\ControlBarScheme", INI_LOAD_OVERWRITE, nullptr );

//	//Load the user modified control bar schemes
//	WIN32_FIND_DATA findData;
//	AsciiString userDataPath;
//	if(TheGlobalData)
//	{
//		userDataPath.format("%sINI\\ControlBarScheme",TheGlobalData->getPath_UserData().str());
//		if	(FindFirstFile(userDataPath.str(), &findData) !=INVALID_HANDLE_VALUE)
//			ini.loadFileDirectory(userDataPath,  INI_LOAD_OVERWRITE, nullptr );
//	}
	if( m_schemeList.empty() )
	{
		DEBUG_CRASH(("There's no ControlBarScheme in the ControlBarSchemeList:m_schemeList that was just read from the INI file"));
		return;
	}

}

//
// only recommended to use if you know what you're doing, cause you could actually load in
// a control bar built for 16x12 into an 8x6 screen which would use a lot more memory then it should
//-----------------------------------------------------------------------------
void ControlBarSchemeManager::setControlBarScheme(AsciiString schemeName)
{
	ControlBarScheme *tempScheme = findControlBarScheme( schemeName );
	if(tempScheme)
	{
		// setup the multiplier value
		m_multiplier.x = (Real)TheDisplay->getUILayoutWidth() / (Real)tempScheme->m_ScreenCreationRes.x;
		m_multiplier.y = (Real)TheDisplay->getHeight() / tempScheme->m_ScreenCreationRes.y;
		m_currentScheme = tempScheme;
	}
	else
	{
		DEBUG_CRASH(("There's no ControlBarScheme in the ControlBarSchemeList:m_schemeList"));
		m_currentScheme = nullptr;
	}
	if(m_currentScheme)
		m_currentScheme->init();
}

//
// Update calls all the animation update calls for the
//-----------------------------------------------------------------------------
void ControlBarSchemeManager::update()
{
	if(m_currentScheme)
		m_currentScheme->update();
}

//-----------------------------------------------------------------------------
void ControlBarSchemeManager::drawForeground( ICoord2D offset )
{
	// GeneralsX @feature ClaudeCode 22/11/2026 Scheme art is positioned in the centred UI layout rect.
	offset.x += TheDisplay->getUILayoutOriginX();

	if(m_currentScheme)
		m_currentScheme->drawForeground( m_multiplier, offset);
}
//-----------------------------------------------------------------------------
void ControlBarSchemeManager::drawBackground( ICoord2D offset )
{
	// GeneralsX @feature ClaudeCode 22/11/2026 Scheme art is positioned in the centred UI layout rect.
	offset.x += TheDisplay->getUILayoutOriginX();

	if(m_currentScheme)
		m_currentScheme->drawBackground( m_multiplier, offset );
	if (!m_currentScheme || !TheControlBar->isObserverControlBarOn()) return;
	const Player *player = TheControlBar->getObserverLookAtPlayer();
	GameWindow *panel = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ObserverPlayerInfoWindow" ) );
	const ControlBarScheme *his = nullptr;
	if (player && (!panel || panel->winIsHidden()))
		for (const ControlBarScheme *scheme : m_schemeList)
			if (scheme && scheme->m_side.compareNoCase( player->getSide() ) == 0 && (!his || his->m_ScreenCreationRes.x < scheme->m_ScreenCreationRes.x)) his = scheme;
	drawWatchedPlayer( m_currentScheme, his, player, m_multiplier, offset );
}

//-----------------------------------------------------------------------------
void ControlBarSchemeManager::setControlBarSchemeByPlayerTemplate( const PlayerTemplate *pt, Bool useSmall)
{
	if(!pt)
		return;
	AsciiString side = pt->getSide();
	if(useSmall)
		side.concat("Small");
	if(m_currentScheme && (m_currentScheme->m_side.compare(side) == 0))
	{
		m_currentScheme->init();

		DEBUG_LOG(("setControlBarSchemeByPlayer already is using %s as its side", side.str()));
		return;
	}

	// if we don't have a side, set it to Observer shell
	if(side.isEmpty())
		side.set("Observer");
	DEBUG_LOG(("setControlBarSchemeByPlayer used %s as its side", side.str()));
	ControlBarScheme *tempScheme = nullptr;

	ControlBarSchemeList::iterator it = m_schemeList.begin();

	// iterate through the list and return the scheme that we're looking for
	while (it != m_schemeList.end())
	{
		ControlBarScheme *CBScheme = *it;
		if( !CBScheme )
		{
			DEBUG_CRASH(("There's no ControlBarScheme in the ControlBarSchemeList:m_schemeList"));
			it++;
			continue;
		}
		// find the scheme that best matches our resolution
		if(CBScheme->m_side.compareNoCase( side ) == 0)
		{

			if((!tempScheme || tempScheme->m_ScreenCreationRes.x < CBScheme->m_ScreenCreationRes.x) )//&& TheDisplay->getWidth() >= CBScheme->m_ScreenCreationRes.x )
				tempScheme = CBScheme;
		}
		it ++;
	}

	if(tempScheme)
	{
		// setup the multiplier value
		m_multiplier.x = (Real)TheDisplay->getUILayoutWidth() / (Real)tempScheme->m_ScreenCreationRes.x;
		m_multiplier.y = TheDisplay->getHeight() / (Real)tempScheme->m_ScreenCreationRes.y;
		m_currentScheme = tempScheme;
	}
	else
	{
		// well, we couldn't find
		m_currentScheme = findControlBarScheme("Default");
		DEBUG_LOG(("There's no ControlBarScheme with a side of %s", side.str()));
//		m_currentScheme = nullptr;
	}
	if(m_currentScheme)
		m_currentScheme->init();
}
//-----------------------------------------------------------------------------
void ControlBarSchemeManager::setControlBarSchemeByPlayer(Player *p)
{
	GameWindow *communicatorButton = TheWindowManager->winGetWindowFromId( nullptr, NAMEKEY("ControlBar.wnd:PopupCommunicator") );
	if (communicatorButton && TheControlBar)
	{
		if (TheRecorder->isMultiplayer())
			TheControlBar->setControlCommand(communicatorButton, TheControlBar->findCommandButton("NonCommand_Communicator") );
		else
			TheControlBar->setControlCommand(communicatorButton, TheControlBar->findCommandButton("NonCommand_BriefingHistory") );
	}

	if(!p)
		return;
	AsciiString side = p->getSide();
	if(m_currentScheme && (m_currentScheme->m_side.compare(side) == 0))
	{
		m_currentScheme->init();

		DEBUG_LOG(("setControlBarSchemeByPlayer already is using %s as its side", side.str()));
		return;
	}

	// if we don't have a side, set it to Observer shell
	if(side.isEmpty())
		side.set("Observer");
	DEBUG_LOG(("setControlBarSchemeByPlayer used %s as its side", side.str()));
	ControlBarScheme *tempScheme = nullptr;

	ControlBarSchemeList::iterator it = m_schemeList.begin();

	// iterate through the list and return the scheme that we're looking for
	while (it != m_schemeList.end())
	{
		ControlBarScheme *CBScheme = *it;
		if( !CBScheme )
		{
			DEBUG_CRASH(("There's no ControlBarScheme in the ControlBarSchemeList:m_schemeList"));
			it++;
			continue;
		}
		// find the scheme that best matches our resolution
		if(CBScheme->m_side.compareNoCase( side ) == 0)
		{

			if((!tempScheme || tempScheme->m_ScreenCreationRes.x < CBScheme->m_ScreenCreationRes.x) )//&& TheDisplay->getWidth() >= CBScheme->m_ScreenCreationRes.x )
				tempScheme = CBScheme;
		}
		it ++;
	}

	if(tempScheme)
	{
		// setup the multiplier value
		m_multiplier.x = (Real)TheDisplay->getUILayoutWidth() / (Real)tempScheme->m_ScreenCreationRes.x;
		m_multiplier.y = TheDisplay->getHeight() / (Real)tempScheme->m_ScreenCreationRes.y;
		m_currentScheme = tempScheme;
	}
	else
	{
		// well, we couldn't find
		m_currentScheme = findControlBarScheme("Default");
		DEBUG_LOG(("There's no ControlBarScheme with a side of %s", side.str()));
//		m_currentScheme = nullptr;
	}
	if(m_currentScheme)
		m_currentScheme->init();
}


//-----------------------------------------------------------------------------
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
static void animSlideRight( ControlBarSchemeAnimation *anim )
{
	if(!anim->m_animImage || (anim->m_animDuration == 0))
		return;

	UnsignedInt currentFrame = anim->getCurrentFrame();
	ICoord2D startPos = anim->getStartPos();
	// if we're at the end, bring us to the beginning
	if(currentFrame == anim->m_animDuration)
	{
		anim->m_animImage->m_position.x = startPos.x;
		anim->m_animImage->m_position.y = startPos.y;
		anim->setCurrentFrame( 0 );
		return;
	}
	else if(currentFrame == 0)
	{
		// if we're at the beginning, save off the start position
		startPos.x = anim->m_animImage->m_position.x;
		startPos.y = anim->m_animImage->m_position.y;
		anim->setStartPos(startPos);
	}

	// now lets animate this bad boy!

	// now increment the frame
	currentFrame++;
	anim->setCurrentFrame(currentFrame);

	// now lets find what position we should be at.
	anim->m_animImage->m_position.x = startPos.x + (((anim->m_finalPos.x - startPos.x) * currentFrame) / anim->m_animDuration);


}

