// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "zhe_orders.h"
#include "Common/MapOrders.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include "GameClient/Mouse.h"

namespace
{
// b yes/no, i integer, o object, r number, l location, w character; a trailing * repeats the last argument, at least once.
// A type may have several forms; the first one that fits counts.
struct Rule { GameMessage::Type type; const char *args; };
#define TEN(name) {GameMessage::name##0, ""}, {GameMessage::name##1, ""}, {GameMessage::name##2, ""}, {GameMessage::name##3, ""}, {GameMessage::name##4, ""}, \
	{GameMessage::name##5, ""}, {GameMessage::name##6, ""}, {GameMessage::name##7, ""}, {GameMessage::name##8, ""}, {GameMessage::name##9, ""}
#define TEN_WITH(name, args) {GameMessage::name##0, args}, {GameMessage::name##1, args}, {GameMessage::name##2, args}, {GameMessage::name##3, args}, {GameMessage::name##4, args}, \
	{GameMessage::name##5, args}, {GameMessage::name##6, args}, {GameMessage::name##7, args}, {GameMessage::name##8, args}, {GameMessage::name##9, args}
const Rule s_rules[] = {
	{GameMessage::MSG_CREATE_SELECTED_GROUP, "bo*"}, {GameMessage::MSG_CREATE_SELECTED_GROUP, "b"},
	{GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND, "bo*"}, {GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND, "b"},
	{GameMessage::MSG_DESTROY_SELECTED_GROUP, ""},
	{GameMessage::MSG_REMOVE_FROM_SELECTED_GROUP, "o*"}, {GameMessage::MSG_REMOVE_FROM_SELECTED_GROUP, ""},
	TEN_WITH(MSG_CREATE_TEAM, "o*"), TEN(MSG_CREATE_TEAM), TEN(MSG_SELECT_TEAM), TEN(MSG_ADD_TEAM),
	{GameMessage::MSG_DO_WEAPON, "ii"},
	{GameMessage::MSG_DO_WEAPON_AT_LOCATION, "ilio"}, {GameMessage::MSG_DO_WEAPON_AT_LOCATION, "ili"},
	{GameMessage::MSG_DO_WEAPON_AT_OBJECT, "ioi"},
	{GameMessage::MSG_DO_SPECIAL_POWER, "iio"},
	{GameMessage::MSG_DO_SPECIAL_POWER_AT_LOCATION, "ilroio"},
	{GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT, "ioio"},
	{GameMessage::MSG_DO_SPECIAL_POWER_OVERRIDE_DESTINATION, "lio"},
	{GameMessage::MSG_SET_RALLY_POINT, "ol"},
	{GameMessage::MSG_PURCHASE_SCIENCE, "i"},
	{GameMessage::MSG_QUEUE_UPGRADE, "oi"},
	{GameMessage::MSG_CANCEL_UPGRADE, "i"},
	{GameMessage::MSG_QUEUE_UNIT_CREATE, "ii"},
	{GameMessage::MSG_CANCEL_UNIT_CREATE, "i"},
	{GameMessage::MSG_DOZER_CONSTRUCT, "ilr"},
	{GameMessage::MSG_DOZER_CONSTRUCT_LINE, "ilrl"},
	{GameMessage::MSG_DOZER_CANCEL_CONSTRUCT, ""},
	{GameMessage::MSG_SELL, ""},
	{GameMessage::MSG_EXIT, "o"},
	{GameMessage::MSG_EVACUATE, "l"}, {GameMessage::MSG_EVACUATE, ""},
	{GameMessage::MSG_EXECUTE_RAILED_TRANSPORT, ""},
	{GameMessage::MSG_COMBATDROP_AT_LOCATION, "l"},
	{GameMessage::MSG_COMBATDROP_AT_OBJECT, "o"},
	{GameMessage::MSG_DO_ATTACK_OBJECT, "o"},
	{GameMessage::MSG_DO_FORCE_ATTACK_OBJECT, "o"},
	{GameMessage::MSG_DO_FORCE_ATTACK_GROUND, "l"},
	{GameMessage::MSG_GET_REPAIRED, "o"},
	{GameMessage::MSG_GET_HEALED, "o"},
	{GameMessage::MSG_DO_REPAIR, "o"},
	{GameMessage::MSG_RESUME_CONSTRUCTION, "o"},
	{GameMessage::MSG_ENTER, "oo"},
	{GameMessage::MSG_DOCK, "o"},
	{GameMessage::MSG_DO_MOVETO, "l"},
	{GameMessage::MSG_DO_ATTACKMOVETO, "l"},
	{GameMessage::MSG_DO_FORCEMOVETO, "l"},
	{GameMessage::MSG_ADD_WAYPOINT, "l"},
	{GameMessage::MSG_DO_SALVAGE, "l"},
	{GameMessage::MSG_DO_GUARD_POSITION, "li"},
	{GameMessage::MSG_DO_GUARD_OBJECT, "oi"},
	{GameMessage::MSG_DO_STOP, ""},
	{GameMessage::MSG_DO_SCATTER, ""},
	{GameMessage::MSG_INTERNET_HACK, ""},
	{GameMessage::MSG_DO_CHEER, ""},
	{GameMessage::MSG_TOGGLE_OVERCHARGE, ""},
	{GameMessage::MSG_SWITCH_WEAPONS, "i"},
	{GameMessage::MSG_PLACE_BEACON, "l"},
	{GameMessage::MSG_REMOVE_BEACON, ""},
	{GameMessage::MSG_SET_BEACON_TEXT, "w*"},
	{GameMessage::MSG_SELF_DESTRUCT, "b"},
	{GameMessage::MSG_CREATE_FORMATION, ""},
	{GameMessage::MSG_SET_MINE_CLEARING_DETAIL, ""},
	{GameMessage::MSG_ENABLE_RETALIATION_MODE, "ib"}, {GameMessage::MSG_ENABLE_RETALIATION_MODE, "b"},
	{GameMessage::MSG_CLEAR_INGAME_POPUP_MESSAGE, ""},
};
#undef TEN
#undef TEN_WITH

void put(std::vector<uint8_t> &out, uint32_t v, int n) { for (int i = 0; i < n; ++i) out.push_back((uint8_t)(v >> (8 * i))); }
void putFloat(std::vector<uint8_t> &out, float f) { uint32_t v; memcpy(&v, &f, 4); put(out, v, 4); }

struct Reader
{
	const uint8_t *p; size_t left; bool ok;
	uint32_t get(int n)
	{
		if (left < (size_t)n) { ok = false; left = 0; return 0; }
		uint32_t v = 0;
		for (int i = 0; i < n; ++i) v |= (uint32_t)p[i] << (8 * i);
		p += n; left -= n;
		return v;
	}
	float real() { const uint32_t v = get(4); float f; memcpy(&f, &v, 4); if (!std::isfinite(f) || std::fabs(f) > 100000.0f) { ok = false; return 0; } return f; }
};
} // namespace

std::vector<int> zheOrderTypes()
{
	std::vector<int> out;
	for (const Rule &r : s_rules) out.push_back((int)r.type);
	return out;
}

std::vector<uint8_t> zheEncode(GameMessage::Type type, const std::vector<ZheArg> &args)
{
	std::vector<uint8_t> out;
	put(out, (uint32_t)type, 2);
	size_t index = 0;
	for (ZheArg a : args)
	{
		if (a.kind == 'i') a.i = MapOrders::toOrder(type, index, a.i);
		++index;
		if (a.kind == 'b') put(out, a.i, 1);
		else if (a.kind == 'w') put(out, (uint32_t)a.i, 2);
		else if (a.kind == 'r') putFloat(out, a.x);
		else if (a.kind == 'l') { putFloat(out, a.x); putFloat(out, a.y); putFloat(out, a.z); }
		else put(out, (uint32_t)a.i, 4);
	}
	return out;
}

static char kindOf(GameMessageArgumentDataType type)
{
	switch (type)
	{
		case ARGUMENTDATATYPE_INTEGER: return 'i';
		case ARGUMENTDATATYPE_REAL: return 'r';
		case ARGUMENTDATATYPE_BOOLEAN: return 'b';
		case ARGUMENTDATATYPE_OBJECTID: return 'o';
		case ARGUMENTDATATYPE_LOCATION: return 'l';
		case ARGUMENTDATATYPE_WIDECHAR: return 'w';
		case ARGUMENTDATATYPE_PIXEL: return 'p';
		default: return '?';
	}
}

static bool fits(const char *rule, const std::string &kinds)
{
	size_t i = 0;
	for (; *rule; ++rule)
	{
		if (i >= kinds.size() || kinds[i] != *rule) return false;
		++i;
		if (rule[1] == '*') { while (i < kinds.size() && kinds[i] == *rule) ++i; ++rule; }
	}
	return i == kinds.size();
}

// The arguments of an order; false when the list has no order with these.
static bool argumentsOf(const GameMessage &msg, std::string &kinds, std::vector<ZheArg> &args)
{
	for (int i = 0; i < msg.getArgumentCount(); ++i)
	{
		const GameMessageArgumentType &a = *msg.getArgument(i);
		const char kind = kindOf(msg.getArgumentDataType(i));
		kinds += kind;
		if (kind == 'r') args.push_back(ZheArg::real(a.real));
		else if (kind == 'b') args.push_back({'b', *(const uint8_t *)&a.boolean, 0, 0, 0}); // from a file it can be any byte
		else if (kind == 'l') args.push_back(ZheArg::location(a.location.x, a.location.y, a.location.z));
		else if (kind == 'w') args.push_back({'w', (int32_t)a.wChar, 0, 0, 0});
		else if (kind == 'o') args.push_back(ZheArg::object((uint32_t)a.objectID));
		else args.push_back(ZheArg::integer(a.integer));
	}
	bool known = false;
	for (const Rule &r : s_rules) known |= r.type == msg.getType() && fits(r.args, kinds);
	return known;
}

std::vector<std::vector<uint8_t>> zheEncodeMessage(const GameMessage &msg)
{
	std::vector<std::vector<uint8_t>> out;
	std::string kinds;
	std::vector<ZheArg> args;
	if (!argumentsOf(msg, kinds, args)) { fprintf(stderr, "ZHE order %d (%s) with arguments \"%s\" is not sent\n", (int)msg.getType(), msg.getCommandAsString(), kinds.c_str()); return out; }

	const size_t most = 200; // objects in one order
	if (args.size() <= most) { out.push_back(zheEncode(msg.getType(), args)); return out; }
	const bool team = msg.getType() >= GameMessage::MSG_CREATE_TEAM0 && msg.getType() <= GameMessage::MSG_CREATE_TEAM9;
	const bool group = kinds[0] == 'b';
	if (!group && kinds[0] != 'o') return out; // a very long beacon text
	for (size_t i = group ? 1 : 0; i < args.size(); i += most)
	{
		std::vector<ZheArg> part;
		if (group) part.push_back(ZheArg::boolean(args[0].i != 0 && i == 1)); // the rest is added to the first part
		else if (team && i > 0) part.push_back(ZheArg::object(INVALID_ID)); // the same for a team, see Player::processCreateTeamGameMessage
		part.insert(part.end(), args.begin() + i, args.begin() + std::min(i + most, args.size()));
		out.push_back(zheEncode(msg.getType(), part));
	}
	return out;
}

static bool readArgs(const char *a, Reader &r, std::vector<ZheArg> &args)
{
	while (r.ok && *a)
	{
		if (*a == 'b') { const uint32_t v = r.get(1); if (v > 1) r.ok = false; args.push_back(ZheArg::boolean(v != 0)); }
		else if (*a == 'r') args.push_back(ZheArg::real(r.real()));
		else if (*a == 'w') args.push_back({'w', (int32_t)r.get(2), 0, 0, 0});
		else if (*a == 'l') { const float x = r.real(), y = r.real(), z = r.real(); args.push_back(ZheArg::location(x, y, z)); }
		else { const uint32_t v = r.get(4); args.push_back(*a == 'o' ? ZheArg::object(v) : ZheArg::integer((int32_t)v)); }
		if (a[1] != '*') ++a;
		else if (r.left == 0) break;
	}
	return r.ok && r.left == 0;
}

GameMessage *zheDecode(const std::vector<uint8_t> &bytes, int playerIndex)
{
	Reader head{bytes.data(), bytes.size(), true};
	const int type = (int)head.get(2);
	if (!head.ok) return nullptr;
	const Rule *rule = nullptr;
	std::vector<ZheArg> args;
	for (const Rule &candidate : s_rules)
	{
		if ((int)candidate.type != type) continue;
		Reader r = head;
		args.clear();
		if (readArgs(candidate.args, r, args)) { rule = &candidate; break; }
	}
	if (!rule) return nullptr;
	if (type == GameMessage::MSG_ENABLE_RETALIATION_MODE && args.size() == 2 && args[0].i != playerIndex) return nullptr; // only for oneself

	GameMessage *msg = newInstance(GameMessage)(rule->type);
	msg->friend_setPlayerIndex(playerIndex);
	size_t index = 0;
	for (ZheArg v : args)
	{
		if (v.kind == 'i') v.i = MapOrders::fromOrder(rule->type, index, v.i);
		++index;
		if (v.kind == 'b') msg->appendBooleanArgument(v.i != 0);
		else if (v.kind == 'r') msg->appendRealArgument(v.x);
		else if (v.kind == 'l') { Coord3D c; c.x = v.x; c.y = v.y; c.z = v.z; msg->appendLocationArgument(c); }
		else if (v.kind == 'w') msg->appendWideCharArgument((WideChar)v.i);
		else if (v.kind == 'o') msg->appendObjectIDArgument((ObjectID)v.i);
		else msg->appendIntegerArgument(v.i);
	}
	return msg;
}

bool zheReplayOrderFits(const GameMessage &msg, int playerIndex)
{
	std::string kinds;
	std::vector<ZheArg> args;
	if (argumentsOf(msg, kinds, args))
	{
		GameMessage *order = zheDecode(zheEncode(msg.getType(), args), playerIndex);
		if (!order) return false;
		deleteInstance(order);
		return true;
	}
	if (msg.getType() == GameMessage::MSG_LOGIC_CRC) return kinds == "i" || kinds == "ib"; // the original game adds a yes/no
	if (msg.getType() != GameMessage::MSG_SET_REPLAY_CAMERA || (kinds != "lrrrip" && kinds != "lrrripll")) return false;
	const auto sane = [](float v) { return std::isfinite(v) && std::fabs(v) <= 100000.0f; };
	for (const ZheArg &a : args) if (!sane(a.x) || !sane(a.y) || !sane(a.z)) return false;
	const ICoord2D mouse = msg.getArgument(5)->pixel;
	return args[4].i >= 0 && args[4].i < Mouse::NUM_MOUSE_CURSORS && sane((float)mouse.x) && sane((float)mouse.y);
}
