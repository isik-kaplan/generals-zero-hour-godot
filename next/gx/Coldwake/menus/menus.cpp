// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"

#include "menus/menus.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/Gadget.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/KeyDefs.h"

namespace menus
{
Int id(const char *name) { return (Int)TheNameKeyGenerator->nameToKey(name); }

GameWindow *window(GameWindow *parent, const char *name) { return TheWindowManager->winGetWindowFromId(parent, id(name)); }

void show(GameWindow *window, Bool shown)
{
	if (window) window->winHide(!shown);
}

GameWindow *copyButton(GameWindow *like, const char *name, const char *label, Int x, Int y)
{
	WinInstanceData data = *like->winGetInstanceData();
	data.m_text = nullptr;
	data.m_tooltip = nullptr;
	data.m_videoBuffer = nullptr;
	data.m_id = id(name);
	data.m_decoratedNameString = name;
	data.m_textLabelString = label;
	data.m_tooltipString.clear();
	Int width, height;
	like->winGetSize(&width, &height);
	GameWindow *made = TheWindowManager->gogoGadgetPushButton(like->winGetParent(), like->winGetStatus(), x, y, width, height, &data, nullptr, FALSE);
	if (made && like->winGetFont()) made->winSetFont(like->winGetFont());
	return made;
}

void grow(GameWindow *window, Int height)
{
	if (!window) return;
	Int x, y;
	window->winGetSize(&x, &y);
	window->winSetSize(x, y + height);
}

WindowMsgHandledType escape(GameWindow *menu, UnsignedInt msg, WindowMsgData key, WindowMsgData state, const char *button)
{
	if (msg != GWM_CHAR || (UnsignedByte)key != KEY_ESC) return MSG_IGNORED;
	if (BitIsSet((UnsignedByte)state, KEY_STATE_UP)) TheWindowManager->winSendSystemMsg(menu, GBM_SELECTED, (WindowMsgData)window(menu, button), id(button));
	return MSG_HANDLED;
}
}
