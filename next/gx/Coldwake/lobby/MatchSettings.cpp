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

// Coldwake: the seats and the settings of a match, from the lobby until its end. The classes are declared in GameInfo.h and
// LANGameInfo.h, where the whole game knows them. Derived from EA's GameInfo.cpp and LANGameInfo.cpp.

#include "PreRTS.h"
#include "lobby/MapFiles.h"

#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/CRCDebug.h"
#include "Common/MultiplayerSettings.h"
#include "Common/PlayerTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/GameText.h"
#include "GameClient/MapUtil.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LANGameInfo.h"
#include "GameNetwork/LANInterfaceDevice.h"
#include "GeneralsX/AI/AIStrategyRegistry.h"
#include "Lib/PathUtil.h"

GameInfo *TheGameInfo = nullptr;
LANGameInfo *TheLANGameInfo = nullptr;

// ---- one seat

GameSlot::GameSlot()
{
	reset();
}

void GameSlot::reset() // the name stays, as it always did
{
	m_state = SLOT_CLOSED;
	m_isAccepted = m_isMuted = m_hasSavedOriginalSetup = m_disconnected = false;
	m_hasMap = true;
	m_color = m_startPos = m_playerTemplate = m_teamNumber = -1;
	m_origColor = m_origStartPos = m_origPlayerTemplate = -1;
	m_IP = 0;
	m_port = 0;
	m_NATBehavior = FirewallHelperClass::FIREWALL_TYPE_SIMPLE;
	m_lastFrameInGame = 0;
}

void GameSlot::saveOriginalSetup()
{
	m_origPlayerTemplate = m_playerTemplate;
	m_origStartPos = m_startPos;
	m_origColor = m_color;
	m_hasSavedOriginalSetup = true;
}

// Whether the player at this computer may know what chance has given to this seat: their own, an ally's, or all when watching.
static Bool mayKnow(const GameSlot *seat)
{
	const Int here = TheGameInfo->getLocalSlotNum();
	const GameSlot *own = here < 0 ? nullptr : TheGameInfo->getConstSlot(here);
	Bool taken = false;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		taken = taken || TheGameInfo->getConstSlot(i) == seat;
	return taken && own && (own == seat || (seat->getTeamNumber() >= 0 && seat->getTeamNumber() == own->getTeamNumber()) || own->getOriginalPlayerTemplate() == PLAYERTEMPLATE_OBSERVER);
}

UnicodeString GameSlot::getApparentPlayerTemplateDisplayName() const
{
	if (TheMultiplayerSettings && TheMultiplayerSettings->showRandomPlayerTemplate() && m_origPlayerTemplate == PLAYERTEMPLATE_RANDOM && !mayKnow(this))
		return TheGameText->fetch("GUI:Random");
	if (m_origPlayerTemplate == PLAYERTEMPLATE_OBSERVER)
		return TheGameText->fetch("GUI:Observer");
	return m_playerTemplate < 0 ? TheGameText->fetch("GUI:Random") : ThePlayerTemplateStore->getNthPlayerTemplate(m_playerTemplate)->getDisplayName();
}

Int GameSlot::getApparentPlayerTemplate() const
{
	return TheMultiplayerSettings && TheMultiplayerSettings->showRandomPlayerTemplate() && !mayKnow(this) ? m_origPlayerTemplate : m_playerTemplate;
}

Int GameSlot::getApparentColor() const
{
	if (TheMultiplayerSettings && m_origPlayerTemplate == PLAYERTEMPLATE_OBSERVER)
		return TheMultiplayerSettings->getColor(PLAYERTEMPLATE_OBSERVER)->getColor();
	return TheMultiplayerSettings && TheMultiplayerSettings->showRandomColor() && !mayKnow(this) ? m_origColor : m_color;
}

Int GameSlot::getApparentStartPos() const
{
	return TheMultiplayerSettings && TheMultiplayerSettings->showRandomStartPos() && !mayKnow(this) ? m_origStartPos : m_startPos;
}

void GameSlot::unAccept()
{
	if (isHuman())
		m_isAccepted = false;
}

void GameSlot::setMapAvailability(Bool hasMap)
{
	if (isHuman())
		m_hasMap = hasMap;
}

static UnicodeString nameOfState(SlotState state)
{
	switch (state)
	{
	case SLOT_OPEN: return TheGameText->fetch("GUI:Open");
	case SLOT_EASY_AI: return TheGameText->fetch("GUI:EasyAI");
	case SLOT_MED_AI: return TheGameText->fetch("GUI:MediumAI");
	case SLOT_BRUTAL_AI: return TheGameText->fetch("GUI:HardAI");
	default: break;
	}
	const GeneralsX::AI::AIStrategyDescriptor *other = GeneralsX::AI::findAIStrategyBySlotState(state);
	return other ? UnicodeString(other->displayName) : TheGameText->fetch("GUI:Closed");
}

static Bool isComputer(SlotState state)
{
	return state == SLOT_EASY_AI || state == SLOT_MED_AI || state == SLOT_BRUTAL_AI || GeneralsX::AI::isCustomAISlotState(state);
}

void GameSlot::setState(SlotState state, UnicodeString name, UnsignedInt IP)
{
	if (state == SLOT_PLAYER)
	{
		reset();
		m_name = name;
	}
	else
	{
		if (!(isAI() && isComputer(state))) // another difficulty keeps the army, the colour, the place and the team
			m_color = m_startPos = m_playerTemplate = m_teamNumber = -1;
		m_name = nameOfState(state);
		m_isAccepted = m_hasMap = true;
	}
	m_state = state;
	m_IP = IP;
}

Bool GameSlot::isHuman() const { return m_state == SLOT_PLAYER; }
Bool GameSlot::isAI() const { return isComputer(m_state); }
Bool GameSlot::isOccupied() const { return isHuman() || isAI(); }
Bool GameSlot::isOpen() const { return m_state == SLOT_OPEN; }
Bool GameSlot::isPlayer(UnicodeString userName) const { return isHuman() && m_name.compareNoCase(userName) == 0; }
Bool GameSlot::isPlayer(UnsignedInt ip) const { return isHuman() && m_IP == ip; }
Bool GameSlot::isPlayer(AsciiString userName) const
{
	UnicodeString name;
	name.translate(userName);
	return isPlayer(name);
}

// ---- the settings

GameInfo::GameInfo() : m_slot{}, m_localIP(0)
{
	reset();
}

GameInfo::~GameInfo()
{
	if (TheGameInfo == this)
		TheGameInfo = nullptr;
}

void GameInfo::init()
{
	reset();
}

void GameInfo::reset() // the address of this computer stays
{
	setCRCInterval(NET_CRC_INTERVAL);
	m_inGame = m_inProgress = m_surrendered = m_oldFactionsOnly = false;
	m_gameID = 0;
	m_mapName = "NOMAP";
	m_mapCRC = m_mapSize = 0;
	m_mapMask = 0;
	m_seed = GetTickCount();
	m_useStats = TRUE;
	m_superweaponRestriction = 0;
	m_startingCash = TheGlobalData->m_defaultStartingCash;
	for (GameSlot *seat : m_slot)
		if (seat)
			seat->reset();
}

void GameInfo::clearSlotList()
{
	for (GameSlot *seat : m_slot)
		if (seat)
			seat->setState(SLOT_CLOSED);
}

Int GameInfo::getNumPlayers() const
{
	Int count = 0;
	for (const GameSlot *seat : m_slot)
		count += seat && seat->isOccupied();
	return count;
}

Int GameInfo::getNumNonObserverPlayers() const
{
	Int count = 0;
	for (const GameSlot *seat : m_slot)
		count += seat && seat->isOccupied() && seat->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER;
	return count;
}

Int GameInfo::getMaxPlayers() const
{
	const MapMetaData *map = TheMapCache ? TheMapCache->findMap(m_mapName) : nullptr;
	return map ? map->m_numPlayers : -1;
}

void GameInfo::enterGame()
{
	reset();
	m_inGame = true;
}

void GameInfo::leaveGame()
{
	reset();
}

void GameInfo::startGame(Int gameID)
{
	m_gameID = gameID;
	closeOpenSlots();
	m_inProgress = true;
}

void GameInfo::endGame()
{
	m_inGame = m_inProgress = false;
}

GameSlot *GameInfo::getSlot(Int slotNum)
{
	return slotNum >= 0 && slotNum < MAX_SLOTS ? m_slot[slotNum] : nullptr;
}

const GameSlot *GameInfo::getConstSlot(Int slotNum) const
{
	return slotNum >= 0 && slotNum < MAX_SLOTS ? m_slot[slotNum] : nullptr;
}

void GameInfo::setSlot(Int slotNum, GameSlot slotInfo)
{
	GameSlot *seat = getSlot(slotNum);
	if (!seat)
		return;
	if (slotNum == 0) // the host is always ready
	{
		slotInfo.setAccept();
		slotInfo.setMapAvailability(true);
	}
	*seat = slotInfo;
}

void GameInfo::setSlotPointer(Int index, GameSlot *slot)
{
	if (index >= 0 && index < MAX_SLOTS)
		m_slot[index] = slot;
}

Int GameInfo::getLocalSlotNum() const
{
	for (Int i = 0; m_inGame && i < MAX_SLOTS; ++i)
		if (m_slot[i] && m_slot[i]->isPlayer(m_localIP))
			return i;
	return -1;
}

Int GameInfo::getSlotNum(AsciiString userName) const
{
	for (Int i = 0; m_inGame && i < MAX_SLOTS; ++i)
		if (m_slot[i] && m_slot[i]->isPlayer(userName))
			return i;
	return -1;
}

Bool GameInfo::amIHost() const
{
	return m_inGame && m_slot[0] && m_slot[0]->isPlayer(m_localIP);
}

void GameInfo::setMap(AsciiString mapName)
{
	m_mapName = mapName;
	if (m_inGame && amIHost())
		m_mapMask = TheMapCache->findMap(mapName) ? lobby::filesBeside(mapName) : 0;
}

void GameInfo::setMapContentsMask(Int mask) { m_mapMask = mask; }
void GameInfo::setSeed(Int seed) { m_seed = seed; }
void GameInfo::setSuperweaponRestriction(UnsignedShort restriction) { m_superweaponRestriction = restriction; }
void GameInfo::setStartingCash(const Money &startingCash) { m_startingCash = startingCash; }

// Whether this computer has the map that is meant, and not just one of the same name.
static Bool isMapHere(const AsciiString &name, UnsignedInt sum, const UnsignedInt *size)
{
	const MapMetaData *map = TheMapCache->findMap(name);
	return map && map->m_CRC == sum && (!size || map->m_filesize == *size) && isMapPathMatching(name.str(), map->m_fileName.str()) && TheFileSystem
		&& TheFileSystem->doesFileExist(map->m_fileName.str());
}

void GameInfo::setMapCRC(UnsignedInt mapCRC)
{
	m_mapCRC = mapCRC;
	if (GameSlot *own = TheMapCache ? getSlot(getLocalSlotNum()) : nullptr)
		own->setMapAvailability(isMapHere(m_mapName, m_mapCRC, nullptr));
}

void GameInfo::setMapSize(UnsignedInt mapSize)
{
	m_mapSize = mapSize;
	if (GameSlot *own = TheMapCache ? getSlot(getLocalSlotNum()) : nullptr)
		own->setMapAvailability(isMapHere(m_mapName, m_mapCRC, &m_mapSize));
}

Bool GameInfo::isColorTaken(Int colorIdx, Int slotToIgnore) const
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (i != slotToIgnore && m_slot[i] && m_slot[i]->getColor() == colorIdx)
			return true;
	return false;
}

Bool GameInfo::isStartPositionTaken(Int positionIdx, Int slotToIgnore) const
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (i != slotToIgnore && m_slot[i] && m_slot[i]->getStartPos() == positionIdx)
			return true;
	return false;
}

void GameInfo::resetAccepted()
{
	if (m_slot[0])
		m_slot[0]->setAccept();
	for (Int i = 1; i < MAX_SLOTS; ++i)
		if (m_slot[i])
			m_slot[i]->unAccept();
}

void GameInfo::resetStartSpots()
{
	for (GameSlot *seat : m_slot)
		if (seat)
			seat->setStartPos(-1);
}

// Opens as many empty seats as the map still has room for. Nobody is sent away.
void GameInfo::adjustSlotsForMap()
{
	const MapMetaData *map = TheMapCache->findMap(m_mapName);
	if (!map)
		return;
	Int taken = getNumPlayers();
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (!m_slot[i] || m_slot[i]->isOccupied())
			continue;
		GameSlot seat;
		seat.setState(taken < map->m_numPlayers ? SLOT_OPEN : SLOT_CLOSED);
		taken += seat.isOpen();
		setSlot(i, seat);
	}
}

void GameInfo::closeOpenSlots()
{
	GameSlot closed;
	closed.setState(SLOT_CLOSED);
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (m_slot[i] && !m_slot[i]->isOccupied())
			setSlot(i, closed);
}

Bool GameInfo::isSkirmish()
{
	const Int here = getLocalSlotNum();
	Bool enemies = false;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (i == here)
			continue;
		if (m_slot[i]->isHuman() || (m_slot[i]->isAI() && mayKnow(m_slot[i]))) // allies are no opponents
			return false;
		enemies = enemies || m_slot[i]->isAI();
	}
	return enemies;
}

Bool GameInfo::isMultiPlayer()
{
	const Int here = getLocalSlotNum();
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (i != here && m_slot[i]->isHuman())
			return true;
	return false;
}

Bool GameInfo::isSandbox()
{
	const Int here = getLocalSlotNum();
	const Int team = here < 0 ? -1 : m_slot[here]->getTeamNumber();
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (i != here && m_slot[i]->isOccupied() && (m_slot[i]->getTeamNumber() < 0 || m_slot[i]->getTeamNumber() != team))
			return false;
	return true;
}

// ---- against computers. Chance picks from the seed, so a game that is started again begins with the same choices.

void SkirmishGameInfo::restoreOriginalSetup()
{
	for (GameSlot *seat : m_slot)
	{
		if (!seat->hasSavedOriginalSetup())
			continue;
		seat->setColor(seat->getOriginalColor());
		seat->setStartPos(seat->getOriginalStartPos());
		seat->setPlayerTemplate(seat->getOriginalPlayerTemplate());
	}
}

void SkirmishGameInfo::crc(Xfer *xfer) {}
void SkirmishGameInfo::loadPostProcess() {}

// The order and the sizes are the format of every saved skirmish.
void SkirmishGameInfo::xfer(Xfer *xfer)
{
#if RTS_GENERALS
	const XferVersion newest = 2;
#else
	const XferVersion newest = 4;
#endif
	XferVersion version = newest;
	xfer->xferVersion(&version, newest);
	const Bool loading = xfer->getXferMode() == XFER_LOAD;

	Int unused = 0; // who had ordered the game in advance
	xfer->xferInt(&unused);
	xfer->xferInt(&m_crcInterval);
	xfer->xferBool(&m_inGame);
	xfer->xferBool(&m_inProgress);
	xfer->xferBool(&m_surrendered);
	xfer->xferInt(&m_gameID);

	Int seats = MAX_SLOTS;
	xfer->xferInt(&seats);
	for (GameSlot *seat : m_slot)
	{
		Int state = seat->getState();
		UnicodeString name = seat->getName();
		Bool accepted = seat->isAccepted(), muted = seat->isMuted();
		Int color = seat->getColor(), place = seat->getStartPos(), army = seat->getPlayerTemplate(), team = seat->getTeamNumber();
		Int firstColor = seat->getOriginalColor(), firstPlace = seat->getOriginalStartPos(), firstArmy = seat->getOriginalPlayerTemplate();
		xfer->xferInt(&state);
		if (version >= 2)
			xfer->xferUnicodeString(&name);
		xfer->xferBool(&accepted);
		xfer->xferBool(&muted);
		seat->mute(muted);
		for (Int *value : { &color, &place, &army, &team, &firstColor, &firstPlace, &firstArmy })
			xfer->xferInt(value);
		if (!loading)
			continue;
		seat->setState((SlotState)state, name);
		if (accepted)
			seat->setAccept();
		seat->setPlayerTemplate(firstArmy);
		seat->setStartPos(firstPlace);
		seat->setColor(firstColor);
		seat->saveOriginalSetup();
		seat->setTeamNumber(team);
		seat->setColor(color);
		seat->setStartPos(place);
		seat->setPlayerTemplate(army);
	}

	xfer->xferUnsignedInt(&m_localIP);
	xfer->xferMapName(&m_mapName);
	xfer->xferUnsignedInt(&m_mapCRC);
	xfer->xferUnsignedInt(&m_mapSize);
	xfer->xferInt(&m_mapMask);
	xfer->xferInt(&m_seed);
	if (version >= 3)
	{
		xfer->xferUnsignedShort(&m_superweaponRestriction);
		Bool gone;
		if (version == 3)
			xfer->xferBool(&gone);
		xfer->xferSnapshot(&m_startingCash);
	}
	else if (loading)
	{
		m_superweaponRestriction = 0;
		m_startingCash = TheGlobalData->m_defaultStartingCash;
	}
}

// ---- in the lobby

LANGameSlot::LANGameSlot() : m_lastHeard(0) {}

LANPlayer *LANGameSlot::getUser()
{
	if (!isHuman())
		return nullptr;
	m_user.setIP(getIP());
	m_user.setLastHeard(getLastHeard());
	m_user.setName(getName());
	m_user.setNext(nullptr);
	return &m_user;
}

Bool LANGameSlot::isUser(LANPlayer *user) { return user && isPlayer(user->getIP()); }
Bool LANGameSlot::isUser(UnicodeString userName) { return isPlayer(userName); }

Bool LANGameSlot::isLocalPlayer() const
{
	if (!isHuman() || !TheLAN)
		return false;
	// A computer with several connections: the host may know it by another of its addresses.
	return TheLAN->GetLocalIP() == getIP()
		|| (!TheLAN->GetMyName().isEmpty() && TheLAN->GetMyName().compare(getName()) == 0 && LANInterfaceDevice::isLocalHostAddress(getIP()));
}

LANGameInfo::LANGameInfo() : m_next(nullptr), m_lastHeard(0), m_isDirectConnect(false)
{
	static UnsignedInt count = 0;
	m_age = ++count;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		setSlotPointer(i, &m_LANSlot[i]);
	setLocalIP(TheLAN->GetLocalIP());
}

LANGameSlot *LANGameInfo::getLANSlot(Int slotNum) { return slotNum >= 0 && slotNum < MAX_SLOTS ? &m_LANSlot[slotNum] : nullptr; }
const LANGameSlot *LANGameInfo::getConstLANSlot(Int slotNum) const { return slotNum >= 0 && slotNum < MAX_SLOTS ? &m_LANSlot[slotNum] : nullptr; }
void LANGameInfo::setMap(AsciiString mapName) { GameInfo::setMap(mapName); }
void LANGameInfo::setSeed(Int seed) { GameInfo::setSeed(seed); }
Bool LANGameInfo::amIHost() const { return m_inGame && m_LANSlot[0].isLocalPlayer(); }

void LANGameInfo::setSlot(Int slotNum, LANGameSlot slotInfo)
{
	LANGameSlot *seat = getLANSlot(slotNum);
	if (!seat)
		return;
	*seat = slotInfo;
	if (slotNum == 0)
	{
		seat->setAccept();
		seat->setMapAvailability(true);
	}
}

Int LANGameInfo::getLocalSlotNum() const
{
	for (Int i = 0; m_inGame && i < MAX_SLOTS; ++i)
		if (m_LANSlot[i].isLocalPlayer())
			return i;
	return -1;
}

Int LANGameInfo::getSlotNum(UnicodeString userName)
{
	for (Int i = 0; m_inGame && i < MAX_SLOTS; ++i)
		if (m_LANSlot[i].isUser(userName))
			return i;
	return -1;
}

void LANGameInfo::resetAccepted()
{
	if (TheLAN)
	{
		TheLAN->ResetGameStartTimer();
		if (TheLAN->GetMyGame() == this && TheLAN->AmIHost())
			LANEnableStartButton(true);
	}
	for (LANGameSlot &seat : m_LANSlot)
		seat.unAccept();
}
