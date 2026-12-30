// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "Common/MessageStream.h"
#include <algorithm>
#include "Common/HostApp.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"

MessageStream *TheMessageStream = nullptr;
CommandList *TheCommandList = nullptr;

GameMessage::GameMessage(Type type) : m_type(type), m_playerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex()) {}

GameMessage::~GameMessage()
{
	if (m_list) m_list->removeMessage(this);
}

const GameMessageArgumentType *GameMessage::getArgument(Int i) const
{
	static const GameMessageArgumentType zero = {0};
	return (size_t)i < m_arguments.size() ? &m_arguments[i].value : &zero;
}

GameMessage *GameMessage::takeObjectsTooMany()
{
	if (m_arguments.size() <= 255) return nullptr;
	const Bool select = m_type == MSG_CREATE_SELECTED_GROUP || m_type == MSG_CREATE_SELECTED_GROUP_NO_SOUND;
	const Bool team = m_type >= MSG_CREATE_TEAM0 && m_type <= MSG_CREATE_TEAM9;
	if (!select && !team && m_type != MSG_REMOVE_FROM_SELECTED_GROUP) return nullptr;

	GameMessage *rest = newInstance(GameMessage)(m_type);
	rest->m_playerIndex = m_playerIndex;
	if (select) rest->appendBooleanArgument(FALSE); // added to the first part
	else if (team) rest->appendObjectIDArgument(INVALID_ID); // the same, see Player::processCreateTeamGameMessage
	const size_t kept = 200; // all fit into one packet of the network
	rest->m_arguments.insert(rest->m_arguments.end(), m_arguments.begin() + kept, m_arguments.end());
	m_arguments.resize(kept);
	return rest;
}

const char *GameMessage::getCommandTypeAsString(Type type)
{
	switch (type)
	{
#define X(name) case name: return #name;
#define X_AT(name, number) X(name)
#include "Common/MessageTypes.inc"
#undef X
#undef X_AT
		default: return type >= MSG_COUNT ? "Invalid command" : "UnknownMessage";
	}
}

void GameMessageList::insertMessage(GameMessage *msg, GameMessage *after)
{
	msg->m_list = this;
	msg->m_prev = after;
	msg->m_next = after ? after->m_next : m_firstMessage;
	(msg->m_next ? msg->m_next->m_prev : m_lastMessage) = msg;
	(after ? after->m_next : m_firstMessage) = msg;
}

void GameMessageList::removeMessage(GameMessage *msg)
{
	(msg->m_next ? msg->m_next->m_prev : m_lastMessage) = msg->m_prev;
	(msg->m_prev ? msg->m_prev->m_next : m_firstMessage) = msg->m_next;
	msg->m_list = nullptr; // its own links stay: who goes through the list may be at this message
}

Bool GameMessageList::containsMessageOfType(GameMessage::Type type) const
{
	for (const GameMessage *msg = m_firstMessage; msg; msg = msg->next()) if (msg->getType() == type) return true;
	return false;
}

GameMessage *MessageStream::insertMessage(GameMessage::Type type, GameMessage *after)
{
	GameMessage *msg = newInstance(GameMessage)(type);
	GameMessageList::insertMessage(msg, after);
	return msg;
}

TranslatorID MessageStream::attachTranslator(GameMessageTranslator *translator, UnsignedInt priority)
{
	const auto at = std::upper_bound(m_translators.begin(), m_translators.end(), priority, [](UnsignedInt p, const Translator &t) { return p < t.priority; });
	m_translators.insert(at, Translator{m_nextTranslatorID, priority, std::unique_ptr<GameMessageTranslator>(translator)});
	return m_nextTranslatorID++;
}

GameMessageTranslator *MessageStream::findTranslator(TranslatorID id)
{
	for (const Translator &t : m_translators) if (t.id == id) return t.translator.get();
	return nullptr;
}

void MessageStream::removeTranslator(TranslatorID id)
{
	m_translators.erase(std::remove_if(m_translators.begin(), m_translators.end(), [id](const Translator &t) { return t.id == id; }), m_translators.end());
}

/// Letting go of a selection just before another takes its place, and all but the last place of the camera: not worth sending.
static Bool isRedundant(const GameMessage *msg)
{
	const GameMessage *next = msg->next();
	if (msg->getType() == GameMessage::MSG_DESTROY_SELECTED_GROUP && next)
	{
		const GameMessage::Type then = next->getType();
		if (then == GameMessage::MSG_CREATE_SELECTED_GROUP || then == GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND) return next->getArgumentCount() >= 1 && next->getArgument(0)->boolean;
		return then == GameMessage::MSG_DESTROY_SELECTED_GROUP || (then >= GameMessage::MSG_SELECT_TEAM0 && then <= GameMessage::MSG_SELECT_TEAM9);
	}
	if (msg->getType() == GameMessage::MSG_SET_REPLAY_CAMERA)
		for (; next; next = next->next()) if (next->getType() == GameMessage::MSG_SET_REPLAY_CAMERA) return TRUE;
	return FALSE;
}

void MessageStream::propagateMessages()
{
	for (const Translator &t : m_translators)
		for (GameMessage *msg = m_firstMessage, *next; msg; msg = next)
		{
			const Bool destroyed = t.translator && t.translator->translateGameMessage(msg) == DESTROY_MESSAGE;
			next = msg->next(); // only now: a translator adds messages
			if (destroyed) deleteInstance(msg);
		}

	for (GameMessage *msg = m_firstMessage; msg; msg = msg->next()) // a selection of more than 254 objects goes on in further messages
		if (GameMessage *rest = msg->takeObjectsTooMany()) GameMessageList::insertMessage(rest, msg);

	while (GameMessage *msg = m_firstMessage) { removeMessage(msg); TheCommandList->appendMessage(msg); }
	for (GameMessage *msg = TheCommandList->getFirstMessage(), *next; msg; msg = next)
	{
		next = msg->next();
		if (isRedundant(msg)) deleteInstance(msg);
	}
	if (TheHostApp.messagesReady) TheHostApp.messagesReady();
}

void buildRegion(const ICoord2D *anchor, const ICoord2D *dest, IRegion2D *region)
{
	region->lo.x = std::min(anchor->x, dest->x);
	region->lo.y = std::min(anchor->y, dest->y);
	region->hi.x = std::max(anchor->x, dest->x);
	region->hi.y = std::max(anchor->y, dest->y);
}
