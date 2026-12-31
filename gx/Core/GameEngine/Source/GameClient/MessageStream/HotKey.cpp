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

// FILE: HotKey.cpp /////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Electronic Arts Pacific.
//
//                       Confidential Information
//                Copyright (C) 2002 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
//	created:	Sep 2002
//
//	Filename: 	HotKey.cpp
//
//	author:		Chris Huybregts
//
//	purpose:
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------------------
// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
//-----------------------------------------------------------------------------
// USER INCLUDES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "GameClient/HotKey.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Keyboard.h"
#include "GameClient/GameText.h"
#include "Common/AudioEventRTS.h"
#include "Common/HostApp.h"
#include "Common/NameKeyGenerator.h"
#include "GameLogic/GameLogic.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/Shell.h"
//-----------------------------------------------------------------------------
// DEFINES ////////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
GameMessageDisposition HotKeyTranslator::translateGameMessage(const GameMessage *msg)
{
	GameMessageDisposition disp = KEEP_MESSAGE;
	GameMessage::Type t = msg->getType();

	if ( t == GameMessage::MSG_RAW_KEY_UP)
	{
		const KeyDefType key = (KeyDefType)msg->getArgument(0)->integer;
		const KeyState keyState = (KeyState)msg->getArgument(1)->integer;
		if( keyState & KEY_STATE_MODIFIERS )
			return disp;
		if( TheHostApp.keys.arrow( key ) != key ) // moves the view now
			return disp;

		// The generals' powers, for a bar without the stars (BarSettings) and for everybody who likes a key.
		if( key == KEY_F10 )
		{
			GameWindow *stars = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ButtonGeneral" ) );
			if( !stars || !stars->winGetParent() || stars->winGetParent()->winIsHidden() || stars->winIsHidden() || !BitIsSet( stars->winGetStatus(), WIN_STATUS_ENABLED )
				|| TheGameLogic->isInShellGame() )
				return disp;
			TheWindowManager->winSendSystemMsg( stars->winGetParent(), GBM_SELECTED, (WindowMsgData)stars, stars->winGetWindowId() );
			return DESTROY_MESSAGE;
		}

		WideChar printableKey = TheKeyboard->getPrintableKey(key, 0);
		UnicodeString uKey;
		uKey.concat(printableKey);
		AsciiString aKey;
		aKey.translate(uKey);
		if(TheHotKeyManager && TheHotKeyManager->executeHotKey(aKey))
			disp = DESTROY_MESSAGE;
	}
	return disp;
}

//-----------------------------------------------------------------------------
HotKey::HotKey()
{
	m_win = nullptr;
	m_key.clear();
}

//-----------------------------------------------------------------------------
HotKeyManager::HotKeyManager()
{

}

//-----------------------------------------------------------------------------
HotKeyManager::~HotKeyManager()
{
	m_hotKeyMap.clear();
}

//-----------------------------------------------------------------------------
void HotKeyManager::init()
{
	m_hotKeyMap.clear();
}

//-----------------------------------------------------------------------------
void HotKeyManager::reset()
{
	m_hotKeyMap.clear();
	m_playersKeys.clear();
}

//-----------------------------------------------------------------------------
void HotKeyManager::addHotKey( GameWindow *win, const AsciiString& keyIn)
{
	AsciiString key = keyIn;
	key.toLower();
	HotKeyMap::iterator it = m_hotKeyMap.find(key);
	if( it != m_hotKeyMap.end() )
	{
		DEBUG_CRASH(("Hotkey %s is already mapped to window %s, current window is %s", key.str(), it->second.m_win->winGetInstanceData()->m_decoratedNameString.str(), win->winGetInstanceData()->m_decoratedNameString.str()));
		return;
	}
	HotKey newHK;
	newHK.m_key.set(key);
	newHK.m_win = win;
	m_hotKeyMap[key] = newHK;
}

//-----------------------------------------------------------------------------
static Bool pressButton( GameWindow *win )
{
	if( !win )
		return FALSE;
	if( !BitIsSet( win->winGetStatus(), WIN_STATUS_HIDDEN ) )
	{
		if( BitIsSet( win->winGetStatus(), WIN_STATUS_ENABLED ) )
 		{
 			TheWindowManager->winSendSystemMsg( win->winGetParent(), GBM_SELECTED, (WindowMsgData)win, win->winGetWindowId() );

 			// here we make the same click sound that the GUI uses when you click a button
 			AudioEventRTS buttonClick("GUIClick");

 			if( TheAudio )
 			{
 				TheAudio->addAudioEvent( &buttonClick );
 			}
			return TRUE;
 		}

		AudioEventRTS disabledClick( "GUIClickDisabled" );
		if( TheAudio )
		{
			TheAudio->addAudioEvent( &disabledClick );
		}
	}
	return FALSE;
}

//-----------------------------------------------------------------------------
Bool HotKeyManager::executeHotKey( const AsciiString& keyIn )
{
	AsciiString key = keyIn;
	key.toLower();
	HotKeyMap::iterator it = m_hotKeyMap.find(key);
	if( it == m_hotKeyMap.end() )
		return FALSE;
	return pressButton( it->second.m_win );
}

//-----------------------------------------------------------------------------
static const CommandButton *commandOf( GameWindow *button )
{
	return button && BitIsSet( button->winGetStyle(), GWS_PUSH_BUTTON ) ? (const CommandButton *)GadgetButtonGetData( button ) : nullptr;
}

//-----------------------------------------------------------------------------
/** Did the player change the key of this button? */
//-----------------------------------------------------------------------------
static Bool changedKey( GameWindow *win, const CommandButton *command, KeySettings::Key &key )
{
	const KeySettings &keys = TheHostApp.keys;
	static const char place[] = "ControlBar.wnd:ButtonCommand";
	const AsciiString &name = win->winGetInstanceData()->m_decoratedNameString;
	if( keys.byPlace && command->getCommandType() != GUI_COMMAND_SELL && name.startsWith( place ) ) // a wrong key would sell the building at once
	{
		key = KeySettings::ofPlace( atoi( name.str() + sizeof place - 1 ) - 1 );
		if( !key.none() )
			return TRUE;
	}
	if( keys.keys.empty() || command->getTextLabel().isEmpty() )
		return FALSE;
	const KeySettings::Key *k = keys.find( command->getTextLabel().str() );
	if( !k && command->getTextLabel().compareNoCase( "CONTROLBAR:Stop" ) == 0 )
		k = keys.find( "stop" ); // the button and the entry of CommandMap.ini are one thing for the player
	if( k )
		key = *k;
	return k != nullptr;
}

//-----------------------------------------------------------------------------
void HotKeyManager::addButton( GameWindow *win, const CommandButton *command )
{
	for( auto it = m_playersKeys.begin(); it != m_playersKeys.end(); )
	{
		if( it->second == win ) it = m_playersKeys.erase( it ); else ++it;
	}
	KeySettings::Key key;
	if( changedKey( win, command, key ) )
	{
		if( !key.none() )
			m_playersKeys.emplace( key, win ); // of two buttons with the same key the first one has it
		return;
	}
	const AsciiString hotKey = searchHotKey( command->getTextLabel() );
	if( hotKey.isNotEmpty() )
		addHotKey( win, hotKey );
}

//-----------------------------------------------------------------------------
Bool HotKeyManager::playersKey( Int code, Int mods, Bool down, Bool again )
{
	if( m_playersKeys.empty() || (TheShell && TheShell->isShellActive()) )
		return FALSE;
	if( down && again )
		return code == m_heldCode;
	if( down )
	{
		m_heldCode = 0;
		KeySettings::Key key;
		key.code = code;
		key.mods = mods;
		const auto it = m_playersKeys.find( key );
		if( it == m_playersKeys.end() || BitIsSet( it->second->winGetStatus(), WIN_STATUS_HIDDEN ) )
			return FALSE;
		m_heldCode = code;
		m_heldButton = it->second;
		m_heldCommand = commandOf( it->second );
		return TRUE;
	}
	if( !m_heldCode || code != m_heldCode )
		return FALSE;
	m_heldCode = 0;
	// Another command may have come to this button since then.
	for( const auto &k : m_playersKeys )
	{
		if( k.first.code == code && k.second == m_heldButton && commandOf( m_heldButton ) == m_heldCommand )
		{
			pressButton( m_heldButton );
			break;
		}
	}
	return TRUE;
}

//-----------------------------------------------------------------------------
UnicodeString HotKeyManager::keyName( const KeySettings::Key& key )
{
	UnicodeString s;
	if( key.mods & KeySettings::CTRL ) s.concat( L"Ctrl+" );
	if( key.mods & KeySettings::ALT ) s.concat( L"Alt+" );
	if( key.mods & KeySettings::SHIFT ) s.concat( L"Shift+" );
	if( key.code < (Int)TheHostApp.keyNames.size() && !TheHostApp.keyNames[ key.code ].empty() )
		s.concat( TheHostApp.keyNames[ key.code ].c_str() );
	else if( const char *name = KeySettings::codeName( key.code ) )
		for( ; *name; ++name ) s.concat( (WideChar)toupper( *name ) );
	return s;
}

//-----------------------------------------------------------------------------
UnicodeString HotKeyManager::keyInForce( GameWindow *button )
{
	const CommandButton *command = commandOf( button );
	if( !command || command->getTextLabel().isEmpty() )
		return UnicodeString::TheEmptyString;
	KeySettings::Key key;
	if( changedKey( button, command, key ) )
		return keyName( key );
	AsciiString letter = searchHotKey( command->getTextLabel() );
	if( letter.isEmpty() )
		return UnicodeString::TheEmptyString;
	letter.toLower();
	key.code = KeySettings::codeOf( [&]( Int code ) { return TheKeyboard->getPrintableKey( (KeyDefType)code, 0 ) == (WideChar)(UnsignedByte)letter.getCharAt( 0 ); } );
	if( key.code )
		return keyName( key );
	UnicodeString s;
	s.concat( (WideChar)toupper( (UnsignedByte)letter.getCharAt( 0 ) ) );
	return s;
}

//-----------------------------------------------------------------------------
UnicodeString HotKeyManager::nameWithKey( const UnicodeString& name, GameWindow *button )
{
	const CommandButton *command = commandOf( button );
	if( !command )
		return name;
	const UnicodeString key = keyInForce( button );
	std::wstring text = name.str();
	const size_t at = text.find( L'&' );
	const Bool own = at != std::wstring::npos && at + 1 < text.size();
	if( own ? key.getLength() == 1 && towupper( key.getCharAt( 0 ) ) == towupper( text[ at + 1 ] ) : key.isEmpty() )
		return name;
	if( own )
		text.erase( at, 1 );
	if( own && at > 0 && at + 1 < text.size() && ((text[ at - 1 ] == L'[' && text[ at + 1 ] == L']') || (text[ at - 1 ] == L'(' && text[ at + 1 ] == L')')) )
		text.replace( at - 1, 3, key.isEmpty() ? L"" : text[ at - 1 ] + std::wstring( key.str() ) + text[ at + 1 ] );
	else if( !key.isEmpty() )
		text += L" [" + std::wstring( key.str() ) + L"]";
	return UnicodeString( text.c_str() );
}

//-----------------------------------------------------------------------------
AsciiString HotKeyManager::searchHotKey( const AsciiString& label)
{
	return searchHotKey(TheGameText->fetch(label));
}

//-----------------------------------------------------------------------------
AsciiString HotKeyManager::searchHotKey( const UnicodeString& uStr )
{
	if(uStr.isEmpty())
		return AsciiString::TheEmptyString;

	const WideChar *marker = (const WideChar *)uStr.str();
	while (marker && *marker)
	{
		if (*marker == L'&')
		{
			// found a '&' - now look for the next char
			UnicodeString tmp = UnicodeString::TheEmptyString;
			tmp.concat(*(marker+1));
			AsciiString retStr;
			retStr.translate(tmp);
			return retStr;
		}
		marker++;
	}
	return AsciiString::TheEmptyString;
}

//-----------------------------------------------------------------------------
HotKeyManager *TheHotKeyManager = nullptr;

//-----------------------------------------------------------------------------
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

