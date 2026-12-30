// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: what the player does becomes messages. They pass the translators, which turn clicks and keys into orders. What reaches
// the end goes to TheCommandList: the orders that the match carries out, sends and records.
#pragma once
#include <memory>
#include <vector>
#include "Lib/BaseType.h"
#include "Common/GameCommon.h"
#include "Common/GameMemory.h"
#include "Common/SubsystemInterface.h"

class GameMessageList;
enum ObjectID CPP_11(: Int);
enum DrawableID CPP_11(: Int);
typedef UnsignedInt TranslatorID;
enum { TRANSLATOR_ID_INVALID = -1 };

union GameMessageArgumentType
{
	Int integer;
	Real real;
	Bool boolean;
	ObjectID objectID;
	DrawableID drawableID;
	UnsignedInt teamID;
	Coord3D location;
	ICoord2D pixel;
	IRegion2D pixelRegion;
	UnsignedInt timestamp;
	WideChar wChar;
};

enum GameMessageArgumentDataType CPP_11(: Int) ///< these numbers are sent and stand in replays
{
	ARGUMENTDATATYPE_INTEGER,
	ARGUMENTDATATYPE_REAL,
	ARGUMENTDATATYPE_BOOLEAN,
	ARGUMENTDATATYPE_OBJECTID,
	ARGUMENTDATATYPE_DRAWABLEID,
	ARGUMENTDATATYPE_TEAMID,
	ARGUMENTDATATYPE_LOCATION,
	ARGUMENTDATATYPE_PIXEL,
	ARGUMENTDATATYPE_PIXELREGION,
	ARGUMENTDATATYPE_TIMESTAMP,
	ARGUMENTDATATYPE_WIDECHAR,
	ARGUMENTDATATYPE_UNKNOWN
};

class GameMessage : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(GameMessage, "GameMessage")
public:
	enum Type
	{
#define X(name) name,
#define X_AT(name, number) name = number,
#include "Common/MessageTypes.inc"
#undef X
#undef X_AT
		MSG_COUNT
	};

	GameMessage(Type type); ///< from the player at this computer

	GameMessage *next() { return m_next; }
	const GameMessage *next() const { return m_next; }
	Type getType() const { return m_type; }
	const char *getCommandAsString() const { return getCommandTypeAsString(m_type); }
	static const char *getCommandTypeAsString(Type type);
	Int getPlayerIndex() const { return m_playerIndex; }
	void friend_setPlayerIndex(Int player) { m_playerIndex = player; }

	void appendIntegerArgument(Int v) { add(ARGUMENTDATATYPE_INTEGER).integer = v; }
	void appendRealArgument(Real v) { add(ARGUMENTDATATYPE_REAL).real = v; }
	void appendBooleanArgument(Bool v) { add(ARGUMENTDATATYPE_BOOLEAN).boolean = v; }
	void appendDrawableIDArgument(DrawableID v) { add(ARGUMENTDATATYPE_DRAWABLEID).drawableID = v; }
	void appendObjectIDArgument(ObjectID v) { add(ARGUMENTDATATYPE_OBJECTID).objectID = v; }
	void appendTeamIDArgument(UnsignedInt v) { add(ARGUMENTDATATYPE_TEAMID).teamID = v; }
	void appendLocationArgument(const Coord3D &v) { add(ARGUMENTDATATYPE_LOCATION).location = v; }
	void appendPixelArgument(const ICoord2D &v) { add(ARGUMENTDATATYPE_PIXEL).pixel = v; }
	void appendPixelRegionArgument(const IRegion2D &v) { add(ARGUMENTDATATYPE_PIXELREGION).pixelRegion = v; }
	void appendWideCharArgument(const WideChar &v) { add(ARGUMENTDATATYPE_WIDECHAR).wChar = v; }
	void appendTimestampArgument(UnsignedInt v) { add(ARGUMENTDATATYPE_TIMESTAMP).timestamp = v; }
	UnsignedByte getArgumentCount() const { return static_cast<UnsignedByte>(m_arguments.size()); }
	const GameMessageArgumentType *getArgument(Int i) const; ///< zero if there is none
	GameMessageArgumentDataType getArgumentDataType(Int i) const { return (size_t)i < m_arguments.size() ? m_arguments[i].type : ARGUMENTDATATYPE_UNKNOWN; }

	/// A message counts up to 255 arguments. Takes the objects that are too many out of a longer one and returns them as the message
	/// that has to follow it; nullptr if there are none.
	GameMessage *takeObjectsTooMany();

private:
	friend class GameMessageList;
	struct Argument { GameMessageArgumentDataType type; GameMessageArgumentType value; };
	GameMessageArgumentType &add(GameMessageArgumentDataType type) { m_arguments.push_back({type, {}}); return m_arguments.back().value; }

	GameMessage *m_next = nullptr, *m_prev = nullptr;
	GameMessageList *m_list = nullptr; ///< a message leaves its list when it is deleted
	Type m_type;
	Int m_playerIndex;
	std::vector<Argument> m_arguments;
};

class GameMessageList : public SubsystemInterface ///< owns its messages
{
public:
	~GameMessageList() override { destroyAllMessages(); }
	void init() override {}
	void reset() override {}
	void update() override {}
	GameMessage *getFirstMessage() { return m_firstMessage; }
	void appendMessage(GameMessage *msg) { insertMessage(msg, m_lastMessage); }
	void insertMessage(GameMessage *msg, GameMessage *after); ///< after nullptr: as the first
	void removeMessage(GameMessage *msg);
	Bool containsMessageOfType(GameMessage::Type type) const;

protected:
	void destroyAllMessages() { while (m_firstMessage) deleteInstance(m_firstMessage); }

	GameMessage *m_firstMessage = nullptr, *m_lastMessage = nullptr;
};

enum GameMessageDisposition CPP_11(: Int) { KEEP_MESSAGE, DESTROY_MESSAGE }; ///< destroyed: later translators do not see it

class GameMessageTranslator
{
public:
	virtual GameMessageDisposition translateGameMessage(const GameMessage *msg) = 0;
	virtual ~GameMessageTranslator() {}
};

class CommandList : public GameMessageList
{
public:
	void reset() override { destroyAllMessages(); }
};

class MessageStream : public GameMessageList
{
public:
	GameMessage *appendMessage(GameMessage::Type type) { return insertMessage(type, m_lastMessage); }
	GameMessage *insertMessage(GameMessage::Type type, GameMessage *after);
	void propagateMessages(); ///< through all translators, and what is left to TheCommandList

	TranslatorID attachTranslator(GameMessageTranslator *translator, UnsignedInt priority); ///< takes it over. The lowest priority sees a message first
	GameMessageTranslator *findTranslator(TranslatorID id);
	void removeTranslator(TranslatorID id);

private:
	struct Translator { TranslatorID id; UnsignedInt priority; std::unique_ptr<GameMessageTranslator> translator; };
	std::vector<Translator> m_translators; ///< in their order
	TranslatorID m_nextTranslatorID = 1;
};

extern MessageStream *TheMessageStream;
extern CommandList *TheCommandList; ///< filled faster than the match empties it

extern void buildRegion(const ICoord2D *anchor, const ICoord2D *dest, IRegion2D *region); ///< the rectangle between two points
