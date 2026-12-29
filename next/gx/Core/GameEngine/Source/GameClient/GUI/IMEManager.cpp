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

//----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//----------------------------------------------------------------------------
//
// Project:   Ganerals
//
// Module:    IME
//
// File name: IMEManager.cpp
//
// Created:		11/14/01 TR
//
//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
//         Includes
//----------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#ifdef _WIN32
#include <mbstring.h>
#else
#include "mbstring_compat.h"
#endif

#include "Common/Debug.h"
#include "Common/Language.h"
#include "Common/UnicodeString.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/IMEManager.h"
#include "GameClient/Mouse.h"
#include "GameClient/Color.h"
#include "Common/NameKeyGenerator.h"


//----------------------------------------------------------------------------
//         Externals
//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
//         Public Data
//----------------------------------------------------------------------------

IMEManagerInterface *TheIMEManager = nullptr;

// GeneralsX @build BenderAI 12/02/2026 Windows-specific IME (Input Method Editor) for CJK text input
// SDL3 builds handle text input via SDL_StartTextInput + SDL_EVENT_TEXT_INPUT

//============================================================================
// Linux stub - IME handled by system services (ibus/fcitx) via SDL
//============================================================================

IMEManagerInterface *CreateIMEManagerInterface( void )
{
	// Linux doesn't need Windows IME manager - text input handled by SDL3
	// All TheIMEManager call sites are already null-checked
	return nullptr;
}

