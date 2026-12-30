// SPDX-License-Identifier: GPL-3.0-or-later
// What every menu needs: its windows by name, and buttons made after the pattern of others.
#pragma once

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "GameClient/GameWindow.h"

namespace menus
{
Int id(const char *name);                                  // the number of a window's full name, such as "MainMenu.wnd:ButtonExit"
GameWindow *window(GameWindow *parent, const char *name);  // null when the player's own file does not have it
void show(GameWindow *window, Bool shown = TRUE);          // nothing for null

// A new button beside this one with the same look, for files that do not have it. A label is a name in the texts of the game.
GameWindow *copyButton(GameWindow *like, const char *name, const char *label, Int x, Int y);
void grow(GameWindow *window, Int height);                 // higher by so much; nothing for null

// For the input of a menu: Escape presses this button of it.
WindowMsgHandledType escape(GameWindow *menu, UnsignedInt msg, WindowMsgData key, WindowMsgData state, const char *button);
}
