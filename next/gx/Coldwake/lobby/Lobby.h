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

// Coldwake: the lobby. Finds games and people, lets people into a game and keeps everybody's settings the same until the match
// starts. The menus call it through LANAPI, whose functions it replaces (derived from EA's LANAPI, with the community's fixes).
//
// The host alone decides: guests ask for a change, the host checks it and sends the settings to everybody. A message is believed
// only from the address that may say such a thing; the names inside it are never proof of who sent it.
#pragma once

#include "GameNetwork/LANAPI.h"

#include <map>
#include <string>

class Lobby : public LANAPI
{
public:
	Lobby() {}
	~Lobby() override;

	void init() override;
	void reset() override;
	void update() override;
	void setIsActive(Bool isActive) override;

	void RequestLocations() override;
	void RequestGameJoin(LANGameInfo *game, UnsignedInt ip = 0) override;
	void RequestGameJoinDirectConnect(UnsignedInt ipaddress) override;
	void RequestGameLeave() override;
	void RequestAccept() override;
	void RequestHasMap() override;
	void RequestChat(UnicodeString message, ChatType format) override;
	void RequestPlayerChat(UnicodeString message) override;
	void RequestGameStart() override;
	void repeatGameStart(); // for a guest who did not get it
	void RequestGameStartTimer(Int seconds) override;
	void RequestGameOptions(AsciiString gameOptions, Bool isPublic, UnsignedInt ip = 0) override;
	void RequestGameCreate(UnicodeString gameName, Bool isDirectConnect) override;
	void RequestGameAnnounce() override;
	void RequestSetName(UnicodeString newName) override;
	void RequestLobbyLeave(Bool forced) override;
	void ResetGameStartTimer() override;

	void OnGameList(LANGameInfo *gameList) override;
	void OnPlayerList(LANPlayer *playerList) override;
	void OnGameJoin(ReturnType ret, LANGameInfo *theGame) override;
	void OnPlayerJoin(Int slot, UnicodeString playerName) override;
	void OnHostLeave() override;
	void OnPlayerLeave(UnicodeString player) override;
	void OnAccept(UnsignedInt playerIP, Bool status) override;
	void OnHasMap(UnsignedInt playerIP, Bool status) override;
	void OnChat(UnicodeString player, UnsignedInt ip, UnicodeString message, ChatType format) override;
	void OnGameStart() override;
	void OnGameStartTimer(Int seconds) override;
	void OnGameOptions(UnsignedInt playerIP, Int playerSlot, AsciiString options) override;
	void OnGameCreate(ReturnType ret) override;
	void OnNameChange(UnsignedInt IP, UnicodeString newName) override;
	void OnInActive(UnsignedInt IP) override {}

	LANGameInfo *LookupGame(UnicodeString gameName) override;
	LANGameInfo *LookupGameByListOffset(Int offset) override;
	LANGameInfo *LookupGameByHost(UnsignedInt hostIP) override;
	LANPlayer *LookupPlayer(UnsignedInt playerIP) override;
	Bool SetLocalIP(UnsignedInt localIP) override;
	void SetLocalIP(AsciiString localIP) override;
	Bool AmIHost() override;
	void fillInLANMessage(LANMessage *msg) override;
	void checkMOTD() override {} // a file of EA's testers

private:
	// ---- sending (LobbyMessages.cpp)
	LANMessage message(LANMessage::Type type);
	void send(LANMessage &msg, UnsignedInt to = 0, Bool only60 = false, UnsignedInt replyFrom = 0);
	void sendToPeers(LANMessage &msg, UnsignedInt except);
	Bool describeGame(LANMessage &msg);           // the current game, for the lists of others
	void sendSettings(UnsignedInt to = 0);        // host: to everybody in the room, also to those who have just lost their seat
	void tellSettings(UnsignedInt to);            // host: only to this address
	void stampStart(LANMessage &msg, Int seconds);

	// ---- arriving (LobbyMessages.cpp)
	void take(const UnsignedByte *data, Int length, UnsignedInt from);
	Bool belongsToRoom(const LANMessage &msg, Int rate, UnsignedInt from);
	void askedWhere(const LANMessage &msg, UnsignedInt from, Int rate);
	void heardOfGame(const LANMessage &msg, UnsignedInt from, Int rate);
	void heardOfPlayer(const LANMessage &msg, UnsignedInt from);
	void askedToJoin(const LANMessage &msg, UnsignedInt from, Int rate);
	void letIn(const LANMessage &msg, UnsignedInt from, Int rate);
	void refused(const LANMessage &msg);
	void left(const LANMessage &msg, UnsignedInt from);
	void said(const LANMessage &msg, UnsignedInt from);
	void started(const LANMessage &msg);
	void inactive(UnsignedInt from);

	// ---- state
	Bool inRoom() const { return !m_inLobby && m_currentGame && !m_currentGame->isGameInProgress(); }
	Int seatOf(UnsignedInt address);              // in the current game, -1: none
	void seatLeft(Int seat);                      // a guest is gone
	void hostLeft();
	void dropGame(LANGameInfo *game);             // out of the list and gone
	void leaveRoom();                             // forgets the current game, back in the lobby
	void endAction() { m_pendingAction = ACT_NONE; m_expiration = 0; m_directConnectRemoteIP = 0; }
	void meetPlayer(UnsignedInt address, const UnicodeString &name, const AsciiString &host, const AsciiString &login);
	void forgetPlayer(LANPlayer *player);
	void forgetTheSilent(UnsignedInt now);
	void countDown(UnsignedInt now);
	void tellSystem(const UnicodeString &text);
	void savePreferences();
	void guestAsks(Int seat, const std::string &key, const char *value);

	std::map<const LANGameInfo *, UnsignedInt> m_announcers;    // who told us about a game
	std::map<UnsignedInt, std::pair<UnsignedInt, Int>> m_talkers; // when somebody's current second of talking began, lines in it
	UnsignedInt m_seated[MAX_SLOTS] = {};                       // who got the settings last
	UnsignedInt m_missing[MAX_SLOTS] = {};                      // host: the map that a guest lacks, already told
	Bool m_saidStart = false;                                   // host: everybody was told that the match begins
	Bool m_starting = false;                                    // nothing may change any more
	Bool m_gamesChanged = false, m_playersChanged = false;      // shown once, after all messages
};

LANAPI *newLobby(); // EA's with ZHE_OLD=lobby
