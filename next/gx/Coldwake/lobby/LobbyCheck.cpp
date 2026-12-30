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

// A check of the settings text, see LobbyCheck.h.

#include "PreRTS.h"
#include "lobby/LobbyCheck.h"
#include "lobby/MapFiles.h"
#include "lobby/SettingsText.h"

#include "Common/GameState.h"
#include "Common/MultiplayerSettings.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/MapUtil.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/LANGameInfo.h"

#include <random>
#include <string>

// Which files a host may write on this computer when the map "UserData\Maps\received\0000ABCD\My Map\My Map.map" was chosen.
static Int checkPlaces()
{
	static const struct
	{
		const char *name;
		Bool good;
	} files[] = { { "UserData\\Maps\\My Map\\My Map.map", true }, { "userdata\\maps\\my map\\my map.tga", false }, { "UserData\\Maps\\My Map\\map.ini", false },
		{ "UserData\\Maps\\My Map\\solo.ini", false }, { "userdata\\maps\\my map\\map.str", true },
		{ "UserData\\Maps\\My Map\\readme.txt", true }, { "UserData\\Maps\\My Map\\other.ini", false }, { "UserData\\Maps\\Other\\Other.map", false },
		{ "UserData\\Maps\\My Map\\..\\..\\Options.ini", false }, { "UserData\\Maps\\..\\map.ini", false }, { "Maps\\My Map\\My Map.map", false }, { "Save\\00000001.sav", false },
		{ "UserData\\Maps\\My Map/../map.ini", false }, { "C:\\Windows\\map.ini", false }, { "/etc/map.ini", false }, { "UserData\\Maps\\My Map\\map.ini:x", false }, { "", false } };
	GameInfo *before = TheGameInfo;
	SkirmishGameInfo game;
	game.setMap(TheGameState->portableMapPathToRealMapPath("UserData\\Maps\\received\\0000ABCD\\My Map\\My Map.map"));
	TheGameInfo = &game;
	Int wrong = 0;
	for (const auto &file : files)
	{
		const AsciiString place = lobby::placeForFile(file.name);
		if (place.isNotEmpty() != file.good && ++wrong)
			printf("LOBBY CHECK place of '%s': '%s'\n", file.name, place.str());
	}
	static const char *const bad[] = { "maps/..", "maps/con", "userdata/maps/com1.x", "maps/a:b", "maps/x.", "maps/", "save/x", "maps//x", "../maps/x", "maps/a/../../b" };
	for (const char *name : bad)
		if (lobby::isGoodMapName(name) && ++wrong)
			printf("LOBBY CHECK took the map name '%s'\n", name);
	wrong += !lobby::isGoodMapName("maps/twilight flame") + !lobby::isGoodMapName("userdata/maps/My Map [v1.2]") + !lobby::isGoodMapName("maps/console");
	TheGameInfo = before;
	return wrong;
}

void lobby::check()
{
	std::mt19937 dice(20261229);
	const auto pick = [&](Int low, Int high) { return low + (Int)(dice() % (UnsignedInt)(high - low + 1)); };
	const Int texts = std::max(1, atoi(getenv("ZHE_LOBBY_CHECK")));
	Int same = 0, network = 0, damaged = 0, taken = 0, takenNetwork = 0, wrong = checkPlaces(), stored = 0, readable = 0;
	if (FILE *file = getenv("ZHE_LOBBY_TEXTS") ? fopen(getenv("ZHE_LOBBY_TEXTS"), "r") : nullptr)
	{
		for (char line[2000]; fgets(line, sizeof(line), file);)
		{
			line[strcspn(line, "\r\n")] = 0;
			SkirmishGameInfo game;
			++stored;
			if (read(&game, line, 60, STORED))
				++readable;
			else
				printf("LOBBY CHECK not readable: %s\n", line);
		}
		fclose(file);
	}
	for (Int n = 0; n < texts; ++n)
	{
		SkirmishGameInfo a, b, c;
		auto map = TheMapCache->begin();
		std::advance(map, pick(0, (Int)TheMapCache->size() - 1));
		a.setMap(map->second.m_fileName);
		a.setMapCRC(map->second.m_CRC);
		a.setMapSize(map->second.m_filesize);
		a.setMapContentsMask(pick(0, 127));
		a.setSeed((Int)dice());
		a.setSuperweaponRestriction((UnsignedShort)pick(0, 1));
		a.setOldFactionsOnly(pick(0, 1) != 0);
		Money cash;
		cash.deposit(pick(0, 100) * 1000, FALSE, FALSE);
		a.setStartingCash(cash);
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			GameSlot seat;
			const Int kind = i == 0 ? 0 : pick(0, 5);
			UnicodeString name;
			for (Int k = pick(1, 12); k > 0; --k)
				name.concat((WideChar)(pick(0, 3) ? pick('a', 'z') : pick(0xC0, 0x4FF)));
			if (kind <= 1)
				seat.setState(SLOT_PLAYER, name, 0x64400001 + i);
			else
				seat.setState(kind == 2 ? SLOT_OPEN : kind == 3 ? SLOT_CLOSED : kind == 4 ? SLOT_MED_AI : SLOT_BRUTAL_AI);
			if (seat.isOccupied())
			{
				Int army = pick(-1, ThePlayerTemplateStore->getPlayerTemplateCount() - 1);
				if (!isPlayable(army))
					army = -1;
				seat.setPlayerTemplate(army);
				seat.setColor(pick(-1, TheMultiplayerSettings->getNumColors() - 1));
				seat.setStartPos(pick(-1, MAX_SLOTS - 1));
				seat.setTeamNumber(pick(-1, MAX_SLOTS / 2 - 1));
			}
			a.setSlot(i, seat);
		}
		const AsciiString text = write(a);
		const Bool ok = read(&b, text, 60, STORED) && sumOf(a) == sumOf(b) && write(b).compare(text) == 0;
		same += ok;
		if (!ok && wrong++ < 3)
			printf("LOBBY CHECK wrong: %s\n                 : %s\n", text.str(), write(b).str());
		network += text.getLength() <= m_lanMaxOptionsLength && read(&c, text, 60, NETWORK) && sumOf(a) == sumOf(c);

		// A damaged text must leave everything as it was, or be read completely.
		std::string broken = text.str();
		for (Int k = pick(1, 4); k > 0 && !broken.empty(); --k)
		{
			const Int at = pick(0, (Int)broken.size() - 1);
			switch (pick(0, 3))
			{
			case 0: broken[at] = (char)pick(1, 255); break;
			case 1: broken.erase(at, pick(1, 12)); break;
			case 2: broken.insert(at, broken.substr(pick(0, (Int)broken.size() - 1), pick(1, 30))); break;
			default: broken.resize(at); break;
			}
		}
		++damaged;
		SkirmishGameInfo d;
		const UnsignedInt before = sumOf(d);
		if (read(&d, broken.c_str(), 60, NETWORK))
			++takenNetwork;
		else if (sumOf(d) != before && wrong++ < 3)
			printf("LOBBY CHECK changed by a refused text: %s\n", broken.c_str());
		SkirmishGameInfo e;
		taken += read(&e, broken.c_str(), 60, STORED);
	}
	printf("LOBBY CHECK %s texts=%d same=%d fitForNetwork=%d damaged=%d takenStored=%d takenNetwork=%d stored=%d readable=%d compare=%d\n", wrong || same != texts ? "FAILED" : "PASS", texts, same,
		network, damaged, taken, takenNetwork, stored, readable, mode == COMPARE);
	fflush(stdout);
	_Exit(wrong || same != texts ? 9 : 0);
}
