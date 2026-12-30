/*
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

// Builds without NGMP (SAGE_USE_NGMP=OFF) still compile the online menus. The calls they make end here and do nothing.

#include "PreRTS.h"

#if defined(SAGE_USE_GAMESPY) // the browser program has no online menus at all
#if defined(min)
#undef min
#endif
#if defined(max)
#undef max
#endif
#include "GameNetwork/GeneralsOnline/NGMPGame.h"
#include "GameNetwork/GeneralsOnline/NetworkMesh.h"
#include "GameNetwork/GeneralsOnline/OnlineServices_Manager.h"
#include "GameNetwork/GeneralsOnline/NGMPWebSocket.h"
#include "GameNetwork/GeneralsOnline/OnlineServices_LobbyInterface.h"
#include "GameNetwork/GeneralsOnline/OnlineServices_RoomsInterface.h"

NGMPGame *TheNGMPGame = nullptr;

NGMP_OnlineServicesManager::NGMP_OnlineServicesManager() = default;
NGMP_OnlineServicesManager::~NGMP_OnlineServicesManager() {}

NGMP_OnlineServicesManager &NGMP_OnlineServicesManager::getInstance()
{
	static NGMP_OnlineServicesManager instance;
	return instance;
}

NGMPGameSlot *NGMPGame::getGameSpySlot(Int) { return nullptr; }
void WebSocket::SendData_ChangeName(UnicodeString &) {}
void NGMP_OnlineServices_RoomsInterface::SendChatMessageToCurrentRoom(UnicodeString &, bool) {}
void NGMP_OnlineServices_LobbyInterface::UpdateCurrentLobby_Map(AsciiString, AsciiString, bool, int) {}
void NGMP_OnlineServices_LobbyInterface::LeaveCurrentLobby() {}
void NetworkMesh::Disconnect() {}
void NetworkMesh::StopLoadingKeepalive() {}
NGMP::NGMPWebSocket::~NGMPWebSocket() {}
#endif
