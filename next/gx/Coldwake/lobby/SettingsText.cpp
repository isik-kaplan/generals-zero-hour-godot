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

// The settings of a match as text. See SettingsText.h.

#include "PreRTS.h"
#include "lobby/SettingsText.h"

#include "Common/GameState.h"
#include "Common/MultiplayerSettings.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/MapUtil.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LANGameInfo.h"
#include "GeneralsX/AI/AIStrategyRegistry.h"
#include "ICU/utf8.h"
#include "Lib/PathUtil.h"

#include <cstring>
#include <string>
#include <vector>

namespace lobby
{
static bool isNamed(const char *variable)
{
	const char *value = getenv(variable);
	return value && strstr(value, "lobby");
}
const Mode mode = isNamed("ZHE_COMPARE") ? COMPARE : isNamed("ZHE_OLD") ? OLD : OURS;

// ---- small readers

// The next piece of a text that is cut at every separator. Empty pieces are passed over, as the original did.
static bool nextPiece(const std::string &text, size_t &at, char separator, std::string &piece)
{
	at = text.find_first_not_of(separator, at);
	if (at == std::string::npos)
	{
		at = text.size();
		piece.clear();
		return false;
	}
	const size_t end = std::min(text.find(separator, at), text.size());
	piece = text.substr(at, end - at);
	at = end;
	return true;
}

Bool readNumber(const char *text, Int &value)
{
	char *end = nullptr;
	const long long number = strtoll(text, &end, 10);
	if (end == text || *end || number < INT_MIN || number > INT_MAX)
		return false;
	value = (Int)number;
	return true;
}

static int hexDigit(char c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static std::string toUtf8(const UnicodeString &text)
{
	std::string result(Wide_To_Utf8_Len(text.str(), text.getLength()), '\0');
	if (!result.empty())
		Wide_To_Utf8(&result[0], result.size(), text.str(), text.getLength());
	return result;
}

static UnicodeString fromUtf8(const std::string &text)
{
	std::vector<WideChar> wide;
	const size_t length = Utf8_To_Wide_Len(text.data(), text.size());
	if (length == UTF8_INVALID) // very old recordings: one byte is one letter
		for (char c : text)
			wide.push_back((WideChar)(unsigned char)c);
	else if (length)
	{
		wide.resize(length);
		Utf8_To_Wide(wide.data(), length, text.data(), text.size());
	}
	for (WideChar &c : wide)
		if (c == L'\n' || c == L'\r')
			c = L' ';
	wide.push_back(0);
	return UnicodeString(wide.data());
}

// ---- what may come from the network

Bool isGoodName(const UnicodeString &name)
{
	Bool readable = false;
	for (Int i = 0; i < name.getLength(); ++i)
	{
		const UnsignedInt c = (UnsignedInt)name.getCharAt(i);
		if (c < 0x20 || (c >= 0x7F && c <= 0x9F) || c == ',' || c == ':' || c == ';' // the last three separate the settings
			|| c == 0x2028 || c == 0x2029 || (c >= 0xD800 && c <= 0xDFFF))
			return false;
		const Bool space = c == ' ' || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x202F || c == 0x205F || c == 0x3000;
		readable = readable || !space;
	}
	return readable;
}

// Every part must be a plain name on every system: no way up, no drive, no device of Windows, nothing that Windows shortens.
Bool isGoodMapName(const AsciiString &portable)
{
	std::string text = portable.str(), part;
	for (char &c : text)
	{
		if ((unsigned char)c < 0x20 || c == 0x7F || strchr(":*?\"<>|", c))
			return false;
		c = c == '\\' ? '/' : (char)tolower((unsigned char)c);
	}
	const size_t start = text.rfind("maps/", 0) == 0 ? 5 : text.rfind("userdata/maps/", 0) == 0 ? 14 : 0;
	if (!start || start >= text.size() || text.size() > 200 || text.find("//") != std::string::npos || text.back() == '/')
		return false;
	for (size_t at = start; nextPiece(text, at, '/', part);)
	{
		if (part.back() == '.' || part.back() == ' ' || part.front() == ' ')
			return false;
		static const char *const devices[] = { "con", "prn", "aux", "nul", "com", "lpt" };
		const std::string stem = part.substr(0, part.find('.'));
		for (int i = 0; i < 6; ++i)
			if (stem.rfind(devices[i], 0) == 0 && (i < 4 ? stem.size() == 3 : stem.size() == 4 && isdigit((unsigned char)stem[3])))
				return false;
	}
	return true;
}

Bool isPlayable(Int army)
{
	if (army < 0)
		return true; // by chance, or only watching
	const PlayerTemplate *t = ThePlayerTemplateStore->getNthPlayerTemplate(army);
	return t && t->getStartingBuilding().isNotEmpty();
}

static Bool makesSense(const GameSlot (&seats)[MAX_SLOTS])
{
	if (!seats[0].isHuman())
		return false; // the host
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (!seats[i].isOccupied())
			continue;
		if (!isPlayable(seats[i].getPlayerTemplate()))
			return false;
		if (!seats[i].isHuman())
			continue;
		if (!seats[i].getIP() || seats[i].getName().getLength() > 64 || !isGoodName(seats[i].getName()))
			return false;
		for (Int k = 0; k < i; ++k)
			if (seats[k].isPlayer(seats[i].getIP()))
				return false; // the relay tells people apart by their address
	}
	return true;
}

// ---- writing

static std::string encoded(const AsciiString &mapName)
{
	std::string result;
	char code[4];
	for (const char *c = mapName.str(); *c; ++c)
		if (strchr("%[];=", *c)) // they have a meaning in this text or in a recording's head
		{
			snprintf(code, sizeof(code), "%%%02X", (unsigned char)*c);
			result += code;
		}
		else
			result += *c;
	return result;
}

// "maps\name\name.map" is sent as "maps/name".
static AsciiString folderOf(AsciiString map)
{
	AsciiString folder, part;
	map.nextToken(&part, "\\/");
	while (getLastPathSeparator(map.str()))
	{
		if (!folder.isEmpty())
			folder.concat('/');
		folder.concat(part);
		map.nextToken(&part, "\\/");
	}
	return folder;
}

static std::string seatText(const GameSlot *seat, const std::string &name)
{
	char text[128];
	if (seat && seat->isHuman())
	{
		snprintf(text, sizeof(text), ",%X,%d,%c%c,%d,%d,%d,%d,%d:", seat->getIP(), seat->getPort(), seat->isAccepted() ? 'T' : 'F', seat->hasMap() ? 'T' : 'F',
			seat->getColor(), seat->getPlayerTemplate(), seat->getStartPos(), seat->getTeamNumber(), (Int)seat->getNATBehavior());
		return "H" + name + text;
	}
	if (seat && seat->isAI())
	{
		const GeneralsX::AI::AIStrategyDescriptor *other = GeneralsX::AI::findAIStrategyBySlotState(seat->getState());
		const char kind = seat->getState() == SLOT_EASY_AI ? 'E' : seat->getState() == SLOT_MED_AI ? 'M' : other ? other->wireCode : 'H';
		snprintf(text, sizeof(text), "C%c,%d,%d,%d,%d:", kind, seat->getColor(), seat->getPlayerTemplate(), seat->getStartPos(), seat->getTeamNumber());
		return text;
	}
	return seat && seat->getState() == SLOT_OPEN ? "O:" : "X:";
}

static std::string assemble(const GameInfo &game, const std::string (&names)[MAX_SLOTS])
{
	const AsciiString map = game.getMap().isEmpty() ? game.getMap() : folderOf(TheGameState->realMapPathToPortableMapPath(game.getMap()));
	char head[64], rest[256];
	snprintf(head, sizeof(head), "US=%d;M=%2.2x", game.getUseStats(), game.getMapContentsMask());
	snprintf(rest, sizeof(rest), ";MC=%X;MS=%d;SD=%d;C=%d;SR=%u;SC=%u;O=%c;S=", game.getMapCRC(), game.getMapSize(), game.getSeed(), game.getCRCInterval(),
		(unsigned)game.getSuperweaponRestriction(), game.getStartingCash().countMoney(), game.oldFactionsOnly() ? 'Y' : 'N');
	std::string text = head + encoded(map) + rest;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		text += seatText(game.getConstSlot(i), names[i]);
	return text + ";";
}

// Shortens the names so that they need only this many bytes together. Everybody keeps at least one letter.
static bool shorten(std::string (&names)[MAX_SLOTS], const bool (&used)[MAX_SLOTS], int room)
{
	int least[MAX_SLOTS] = {}, leastOfAll = 0, people = 0;
	for (int i = 0; i < MAX_SLOTS; ++i)
	{
		if (!used[i])
			continue;
		for (size_t n = 1; n <= names[i].size() && !least[i]; ++n)
			least[i] = (int)Utf8_Truncate_Len(names[i].data(), names[i].size(), n);
		if (!least[i])
			return false;
		leastOfAll += least[i];
		++people;
	}
	if (!people || room < leastOfAll)
		return false;
	for (int i = 0; i < MAX_SLOTS; ++i)
	{
		if (!used[i])
			continue;
		names[i].resize(Utf8_Truncate_Len(names[i].data(), names[i].size(), least[i] + (room - leastOfAll) / people));
		room -= (int)names[i].size();
		leastOfAll -= least[i];
		--people;
	}
	return true;
}

static AsciiString writeOurs(const GameInfo &game)
{
	std::string names[MAX_SLOTS];
	bool used[MAX_SLOTS] = {};
	int bytes = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *seat = game.getConstSlot(i);
		used[i] = seat && seat->isHuman();
		if (used[i])
			names[i] = toUtf8(seat->getName());
		bytes += (int)names[i].size();
	}
	std::string text = assemble(game, names);
	if (TheLAN && (Int)text.size() > m_lanMaxOptionsLength) // it has to fit into a message
	{
		if (!shorten(names, used, m_lanMaxOptionsLength - ((int)text.size() - bytes)))
			return AsciiString::TheEmptyString;
		text = assemble(game, names);
		if ((Int)text.size() > m_lanMaxOptionsLength)
			return AsciiString::TheEmptyString;
	}
	return AsciiString(text.c_str());
}

// ---- reading

struct Read
{
	GameSlot seats[MAX_SLOTS];
	AsciiString map, sentMap;
	Int mask = 0, seed = 0, checkEvery = 100, useStats = TRUE;
	UnsignedInt mapSum = 0, mapSize = 0;
	UnsignedShort superweapons = 0;
	Money cash;
	Bool oldArmies = FALSE;
};

static bool readBounded(const std::string &text, size_t &at, Int low, Int high, Int &value)
{
	std::string piece;
	if (!nextPiece(text, at, ',', piece))
		return false;
	value = atoi(piece.c_str());
	return value >= low && value <= high;
}

// Colour, army, place and team: the same for people and computers.
static bool readChoices(const std::string &text, size_t &at, GameSlot &seat)
{
	Int color, army, place, team;
	if (!readBounded(text, at, -1, TheMultiplayerSettings->getNumColors() - 1, color)
		|| !readBounded(text, at, PLAYERTEMPLATE_MIN, ThePlayerTemplateStore->getPlayerTemplateCount() - 1, army)
		|| !readBounded(text, at, -1, MAX_SLOTS - 1, place) || !readBounded(text, at, -1, MAX_SLOTS / 2 - 1, team))
		return false;
	seat.setColor(color);
	seat.setPlayerTemplate(army); // may forget the place, so that comes after it
	seat.setStartPos(place);
	seat.setTeamNumber(team);
	return true;
}

static bool readSeat(const std::string &text, GameSlot &seat)
{
	size_t at = 0;
	std::string piece;
	if (!nextPiece(text, at, ',', piece))
		return false;
	switch (piece[0])
	{
	case 'O':
		seat.setState(SLOT_OPEN);
		return true;
	case 'X':
		seat.setState(SLOT_CLOSED);
		return true;
	case 'C':
	{
		const char kind = piece.size() > 1 ? piece[1] : 0;
		const GeneralsX::AI::AIStrategyDescriptor *other = GeneralsX::AI::findAIStrategyByWireCode(kind);
		if (kind != 'E' && kind != 'M' && kind != 'H' && !other)
			return false;
		seat.setState(kind == 'E' ? SLOT_EASY_AI : kind == 'M' ? SLOT_MED_AI : kind == 'H' ? SLOT_BRUTAL_AI : (SlotState)other->slotState);
		return readChoices(text, at, seat);
	}
	case 'H':
	{
		const UnicodeString name = fromUtf8(piece.substr(1));
		UnsignedInt address = 0, port = 0;
		if (!nextPiece(text, at, ',', piece))
			return false;
		sscanf(piece.c_str(), "%x", &address);
		if (!nextPiece(text, at, ',', piece))
			return false;
		sscanf(piece.c_str(), "%u", &port);
		if (!nextPiece(text, at, ',', piece) || piece.size() != 2)
			return false;
		seat.setState(SLOT_PLAYER, name, address);
		seat.setPort((UnsignedShort)port);
		if (piece[0] == 'T')
			seat.setAccept();
		seat.setMapAvailability(piece[1] == 'T');
		Int router;
		if (!readChoices(text, at, seat) || !readBounded(text, at, FirewallHelperClass::FIREWALL_MIN, FirewallHelperClass::FIREWALL_MAX, router))
			return false;
		seat.setNATBehavior((FirewallHelperClass::FirewallBehaviorType)router);
		return true;
	}
	default:
		return false;
	}
}

static bool readMap(const std::string &value, Read &r)
{
	if (value.size() < 3)
		return false;
	const int high = hexDigit(value[0]), low = hexDigit(value[1]);
	r.mask = high < 0 ? 0 : low < 0 ? high : high * 16 + low;

	std::string name;
	for (size_t i = 2; i < value.size(); ++i)
	{
		// Only a complete code of two digits is one, everything else is meant as it stands.
		const int a = value[i] == '%' && i + 2 < value.size() ? hexDigit(value[i + 1]) : -1, b = a < 0 ? -1 : hexDigit(value[i + 2]);
		if (b < 0)
			name += value[i];
		else
		{
			if (a * 16 + b == 0)
				return false; // would end the text for some and not for others
			name += (char)(a * 16 + b);
			i += 2;
		}
	}
	r.sentMap = name.c_str();

	// "maps/name" stands for "maps\name\name.map"
	AsciiString left = r.sentMap, part, path;
	left.nextToken(&part, "\\/");
	while (!left.isEmpty())
	{
		path.concat(part);
		path.concat('\\');
		left.nextToken(&part, "\\/");
	}
	const AsciiString folder = part;
	path.concat(folder);
	path.concat('\\');
	path.concat(folder);
	path.concat('.');
	path.concat(TheMapCache->getMapExtension());
	r.map = TheGameState->portableMapPathToRealMapPath(path); // empty when it lies outside the map folders
	if (r.map.isEmpty()) // some recordings name the file and not its folder
	{
		path = r.sentMap;
		path.concat('.');
		path.concat(TheMapCache->getMapExtension());
		r.map = TheGameState->portableMapPathToRealMapPath(path);
	}
	return !r.map.isEmpty();
}

static bool readAll(const AsciiString &whole, Read &r, bool once)
{
	enum { MAP = 1, MAP_SUM = 2, MAP_SIZE = 4, SEED = 8, CHECKS = 16, SEATS = 32, NEEDED = 63, STATS = 64, WEAPONS = 128, CASH = 256, ARMIES = 512 };
	int seen = 0;
	r.cash = TheGlobalData->m_defaultStartingCash;
	const std::string text = whole.str();
	std::string item;
	for (size_t at = 0; nextPiece(text, at, ';', item);)
	{
		size_t in = 0;
		std::string key, value;
		nextPiece(item, in, '=', key);
		if (in < item.size())
			++in;
		nextPiece(item, in, '\n', value);
		if (value.empty())
			return false;
		const char *v = value.c_str();
		int what;
		if (key == "US") { what = STATS; r.useStats = atoi(v); }
		else if (key == "M") { what = MAP; if (!readMap(value, r)) return false; }
		else if (key == "MC") { what = MAP_SUM; r.mapSum = 0; sscanf(v, "%X", &r.mapSum); }
		else if (key == "MS") { what = MAP_SIZE; r.mapSize = atoi(v); }
		else if (key == "SD") { what = SEED; r.seed = atoi(v); }
		else if (key == "C") { what = CHECKS; r.checkEvery = atoi(v); }
		else if (key == "SR") { what = WEAPONS; r.superweapons = (UnsignedShort)atoi(v); }
		else if (key == "SC") { what = CASH; r.cash.init(); r.cash.deposit((UnsignedInt)strtoul(v, nullptr, 10), FALSE, FALSE); }
		else if (key == "O") { what = ARMIES; r.oldArmies = value == "Y" || value == "y"; }
		else if (key == "S")
		{
			what = SEATS;
			std::string seat;
			size_t from = 0;
			for (Int i = 0; i < MAX_SLOTS; ++i)
				if (!nextPiece(value, from, ':', seat) || !readSeat(seat, r.seats[i]))
					return false;
		}
		else
			return false;
		if (once && (seen & what))
			return false;
		seen |= what;
	}
	return (seen & NEEDED) == NEEDED; // the original game does not write the others
}

// A recording can name a map that has moved: then the one with the same content is meant.
static void findMovedMap(Read &r)
{
	if (TheMapCache->findMap(r.map))
		return;
	const MapMetaData *found = nullptr;
	for (const auto &m : *TheMapCache)
	{
		if (m.second.m_CRC != r.mapSum)
			continue;
		const Bool sameSize = m.second.m_filesize == r.mapSize;
		if (sameSize || !found)
			found = &m.second;
		if (sameSize)
			break;
	}
	if (!found)
		return;
	r.map = found->m_fileName;
	fprintf(stderr, "ZHE the map was found under another name: %s\n", r.map.str());
}

static Bool readOurs(GameInfo *into, const AsciiString &text, Int stepsPerSecond, Source from)
{
	if (from == NETWORK && text.getLength() > m_lanMaxOptionsLength)
		return false;
	Read r;
	if (!readAll(text, r, from == NETWORK))
		return false;
	if (from == NETWORK && (!isGoodMapName(r.sentMap) || !makesSense(r.seats)))
		return false;
	findMovedMap(r);
	if (WouldMapTransfer(r.map)) // a map of another player never takes the place of one of this computer: it gets a folder of its own
	{
		const MapMetaData *own = TheMapCache->findMap(r.map);
		if (!own || own->m_CRC != r.mapSum || own->m_filesize != r.mapSize)
		{
			AsciiString folder = r.map, received;
			folder.truncateBy((Int)strlen(getFileName(r.map.str())) + 1);
			received.format("%s%08X%c%s%c%s", getReceivedMapDir().str(), r.mapSum, getNativePathSeparator(), getFileName(folder.str()), getNativePathSeparator(), getFileName(r.map.str()));
#ifdef _WIN32
			received.toLower();
#endif
			if (from == NETWORK || dynamic_cast<LANGameInfo *>(into) || TheMapCache->findMap(received))
				r.map = received;
		}
	}
	if (!into)
		return true;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		into->setSlot(i, r.seats[i]);
	into->setMap(r.map);
	into->setMapCRC(r.mapSum);
	into->setMapSize(r.mapSize);
	into->setMapContentsMask(r.mask);
	into->setSeed(r.seed);
	into->setCRCInterval(r.checkEvery, GameInfo::crcIntervalForRate(stepsPerSecond));
	into->setUseStats(r.useStats);
	into->setSuperweaponRestriction(r.superweapons);
	into->setStartingCash(r.cash);
	into->setOldFactionsOnly(r.oldArmies);
	return true;
}

// ---- the two that everybody calls

[[noreturn]] static void differs(const char *what, const AsciiString &text, const AsciiString &old, const AsciiString &now)
{
	printf("LOBBY DIFFERENT in %s\n  text %s\n  old  %s\n  new  %s\n", what, text.str(), old.str(), now.str());
	fflush(stdout);
	_Exit(9);
}

AsciiString write(const GameInfo &settings)
{
	if (mode == OLD)
		return oldGameInfoToAsciiString(&settings);
	const AsciiString text = writeOurs(settings);
	if (mode == COMPARE)
	{
		const AsciiString old = oldGameInfoToAsciiString(&settings);
		if (old.compare(text) != 0)
			differs("writing", AsciiString::TheEmptyString, old, text);
	}
	return text;
}

Bool read(GameInfo *into, const AsciiString &text, Int stepsPerSecond, Source from)
{
	if (mode == OLD)
		return oldParseAsciiStringToGameInfo(into, text, stepsPerSecond);
	if (mode == COMPARE && from == STORED && into)
	{
		// Both read into settings of nobody, and both results are written down again.
		SkirmishGameInfo a, b;
		const Bool old = oldParseAsciiStringToGameInfo(&a, text, stepsPerSecond), now = readOurs(&b, text, stepsPerSecond, from);
		if (old != now)
			differs("reading: one refused", text, old ? "taken" : "refused", now ? "taken" : "refused");
		if (old && writeOurs(a).compare(writeOurs(b)) != 0)
			differs("reading", text, writeOurs(a), writeOurs(b));
		if (old && sumOf(a) != sumOf(b))
			differs("the sum", text, writeOurs(a), writeOurs(b));
	}
	return readOurs(into, text, stepsPerSecond, from);
}

UnsignedInt sumOf(const GameInfo &g)
{
	UnsignedInt sum = 2166136261u;
	const auto add = [&sum](UnsignedInt value)
	{
		for (int i = 0; i < 4; ++i)
			sum = (sum ^ (value >> (8 * i) & 0xFF)) * 16777619u;
	};
	add(g.getSeed());
	add(g.getMapCRC());
	add(g.getMapSize());
	add(g.getCRCInterval());
	add(g.getSuperweaponRestriction());
	add(g.getStartingCash().countMoney());
	add(g.oldFactionsOnly() ? 1 : 0);
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *seat = g.getConstSlot(i);
		if (!seat || !seat->isOccupied()) // open and closed seats are both empty in a match
		{
			add(0xFFFFFFFF);
			continue;
		}
		add(seat->getState());
		add(seat->isHuman() ? seat->getIP() : 0);
		add(seat->getColor());
		add(seat->getPlayerTemplate());
		add(seat->getStartPos());
		add(seat->getTeamNumber());
	}
	return sum;
}
} // namespace lobby

AsciiString GameInfoToAsciiString(const GameInfo *game)
{
	return game ? lobby::write(*game) : AsciiString::TheEmptyString;
}

Bool ParseAsciiStringToGameInfo(GameInfo *game, AsciiString options, Int simulationRate)
{
	return lobby::read(game, options, simulationRate, lobby::STORED);
}
