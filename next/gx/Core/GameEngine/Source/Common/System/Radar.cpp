// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "Common/Radar.h"
#include <algorithm>
#include "Common/GameAudio.h"
#include "Common/GameState.h"
#include "Common/GameUtility.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Xfer.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/StealthUpdate.h"

Radar *TheRadar = nullptr;

RadarObject::~RadarObject() {}

Bool RadarObject::isTemporarilyHidden() const
{
	Drawable *draw = m_object->getDrawable();
	return !draw || draw->getStealthLook() == STEALTHLOOK_INVISIBLE || draw->isDrawableEffectivelyHidden();
}

void RadarObject::xfer(Xfer *xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	ObjectID id = m_object ? m_object->getID() : INVALID_ID;
	xfer->xferObjectID(&id);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_object = TheGameLogic->findObjectByID(id);
		if (!m_object) throw SC_INVALID_DATA;
		m_object->friend_setRadarData(this);
	}
	xfer->xferColor(&m_color);
}

void Radar::deleteObjects()
{
	for (RadarObject **list : {&m_objectList, &m_localObjectList})
		while (RadarObject *first = *list)
		{
			*list = first->m_next;
			first->m_object->friend_setRadarData(nullptr);
			deleteInstance(first);
		}
}

void Radar::reset()
{
	deleteObjects();
	std::fill(std::begin(m_event), std::end(m_event), RadarEvent{});
	m_nextFreeRadarEvent = 0;
	m_lastRadarEvent = -1;
	std::fill(std::begin(m_radarForceOn), std::end(m_radarForceOn), FALSE);
}

void Radar::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for (RadarEvent &e : m_event) if (e.createFrame && now > e.dieFrame) e.active = FALSE;
	if (m_queueTerrainRefreshFrame != 0 && now - m_queueTerrainRefreshFrame > static_cast<float>(LOGICFRAMES_PER_SECOND) * 3.0f) refreshTerrain(TheTerrainLogic);
}

void Radar::newMap(TerrainLogic *terrain)
{
	m_radarWindow = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("ControlBar.wnd:LeftHUD"));
	reset();
	terrain->getExtent(&m_mapExtent);
	m_xSample = m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH);
	m_ySample = m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT);

	Int samples = 0; // of dry land
	m_terrainAverageZ = 0;
	Coord3D at;
	at.y = 0;
	for (Int y = 0; y < RADAR_CELL_HEIGHT; y += 2, at.y += 2.0 * m_ySample)
	{
		at.x = 0;
		for (Int x = 0; x < RADAR_CELL_WIDTH; x += 2, at.x += 2.0 * m_xSample)
		{
			Real z, waterZ;
			if (!terrain->isUnderwater(at.x, at.y, &waterZ, &z)) { m_terrainAverageZ += z; ++samples; }
		}
	}
	m_terrainAverageZ /= INT_TO_REAL(std::max(samples, 1));
}

/// The colour of who seems to own it.
static Color colorOf(Object *obj)
{
	const Player *viewer = rts::getObservedOrLocalPlayer(), *owner = nullptr;
	if (const StealthUpdate *stealth = obj->isKindOf(KINDOF_DISGUISER) ? obj->getStealth() : nullptr)
		if (stealth->isDisguised() && obj->getControllingPlayer()->getRelationship(viewer->getDefaultTeam()) != ALLIES && viewer->isPlayerActive()) owner = ThePlayerList->getNthPlayer(stealth->getDisguisedPlayerIndex());
	if (obj->getContain()) owner = obj->getContain()->getApparentControllingPlayer(viewer);
	return owner ? owner->getPlayerColor() : obj->getIndicatorColor();
}

Bool Radar::addObject(Object *obj)
{
	const RadarPriorityType priority = obj->getRadarPriority();
	if (!isPriorityVisible(priority)) return FALSE;
	RadarObject *added = newInstance(RadarObject);
	added->m_object = obj;
	added->m_color = colorOf(obj);
	obj->friend_setRadarData(added);

	RadarObject **at = obj->isLocallyControlled() ? &m_localObjectList : &m_objectList; // before the first that counts as much or more
	while (*at && (*at)->m_object->getRadarPriority() < priority) at = &(*at)->m_next;
	added->m_next = *at;
	*at = added;
	return TRUE;
}

Bool Radar::removeObject(Object *obj)
{
	RadarObject *const mine = obj->friend_getRadarData();
	if (!mine) return FALSE;
	for (RadarObject **at : {&m_localObjectList, &m_objectList})
		for (; *at; at = &(*at)->m_next)
			if (*at == mine)
			{
				*at = mine->m_next;
				obj->friend_setRadarData(nullptr);
				deleteInstance(mine);
				return TRUE;
			}
	return FALSE;
}

Bool Radar::radarToWorld2D(const ICoord2D *radar, Coord3D *world) const
{
	world->x = std::clamp<Int>(radar->x, 0, RADAR_CELL_WIDTH - 1) * m_xSample;
	world->y = std::clamp<Int>(radar->y, 0, RADAR_CELL_HEIGHT - 1) * m_ySample;
	return TRUE;
}

Bool Radar::radarToWorld(const ICoord2D *radar, Coord3D *world) const
{
	radarToWorld2D(radar, world);
	world->z = TheTerrainLogic->getGroundHeight(world->x, world->y);
	return TRUE;
}

Bool Radar::worldToRadar(const Coord3D *world, ICoord2D *radar) const
{
	radar->x = std::clamp<Int>(world->x / m_xSample, 0, RADAR_CELL_WIDTH - 1);
	radar->y = std::clamp<Int>(world->y / m_ySample, 0, RADAR_CELL_HEIGHT - 1);
	return TRUE;
}

Bool Radar::localPixelToRadar(const ICoord2D *pixel, ICoord2D *radar)
{
	ICoord2D size, ul, lr;
	m_radarWindow->winGetSize(&size.x, &size.y);
	findDrawPositions(0, 0, size.x, size.y, &ul, &lr);
	if (pixel->x < ul.x || pixel->x > lr.x || pixel->y < ul.y || pixel->y > lr.y) return FALSE;
	const Int width = lr.x - ul.x, height = lr.y - ul.y;
	if (width >= height)
	{
		radar->x = (pixel->x - ul.x) * RADAR_CELL_WIDTH / width;
		radar->y = (size.y - REAL_TO_INT(((pixel->y - ul.y) / INT_TO_REAL(height)) * size.y)) * RADAR_CELL_HEIGHT / size.y;
	}
	else
	{
		radar->x = REAL_TO_INT(((pixel->x - ul.x) / INT_TO_REAL(width)) * size.x) * RADAR_CELL_WIDTH / size.x;
		radar->y = (size.y - pixel->y) * RADAR_CELL_HEIGHT / size.y;
	}
	return TRUE;
}

Bool Radar::screenPixelToWorld(const ICoord2D *pixel, Coord3D *world)
{
	if (!m_radarWindow) return FALSE;
	ICoord2D window, radar;
	m_radarWindow->winGetScreenPosition(&window.x, &window.y);
	const ICoord2D local = {pixel->x - window.x, pixel->y - window.y};
	return localPixelToRadar(&local, &radar) && radarToWorld(&radar, world);
}

void Radar::findDrawPositions(Int startX, Int startY, Int width, Int height, ICoord2D *ul, ICoord2D *lr)
{
	const Real across = m_mapExtent.width() / (width * 1.0f), down = m_mapExtent.height() / (height * 1.0f), scale = std::max(across, down);
	const Real x = m_mapExtent.width() / scale, y = m_mapExtent.height() / scale;
	if (across >= down) { ul->x = 0; ul->y = (height - y) / 2.0f; lr->x = x; lr->y = height - ul->y; }
	else { ul->x = (width - x) / 2.0f; ul->y = 0; lr->x = width - ul->x; lr->y = y; }
	ul->x += startX; lr->x += startX;
	ul->y += startY; lr->y += startY;
}

void Radar::createEvent(const Coord3D *world, RadarEventType type, Real secondsToLive)
{
	static const RGBAColorInt colors[RADAR_EVENT_NUM_EVENTS][2] = {
		{{255, 255, 255, 255}, {255, 255, 255, 255}}, // invalid
		{{128, 128, 255, 255}, {128, 255, 255, 255}}, // construction
		{{128, 0, 64, 255}, {255, 185, 220, 255}},    // upgrade
		{{255, 0, 0, 255}, {255, 128, 128, 255}},     // under attack
		{{255, 255, 0, 255}, {255, 255, 128, 255}},   // information
		{{255, 255, 0, 255}, {255, 255, 128, 255}},   // beacon
		{{0, 255, 255, 255}, {128, 255, 255, 255}},   // infiltration
		{{255, 255, 255, 255}, {255, 255, 255, 255}}, // battle plan
		{{0, 255, 0, 255}, {0, 128, 0, 255}},         // stealth discovered
		{{0, 255, 0, 255}, {0, 128, 0, 255}},         // stealth neutralized
		{{0, 0, 0, 0}, {0, 0, 0, 0}}};                // fake
	const Int i = type > RADAR_EVENT_INVALID && type < RADAR_EVENT_NUM_EVENTS ? type : RADAR_EVENT_INVALID;
	addEvent(world, type, secondsToLive, colors[i][0], colors[i][1]);
}

void Radar::createPlayerEvent(Player *player, const Coord3D *world, RadarEventType type, Real secondsToLive)
{
	if (!player) return;
	UnsignedByte r, g, b, a;
	GameGetColorComponents(player->getPlayerColor(), &r, &g, &b, &a);
	const auto dark = [](Int c) { return c - REAL_TO_INT(c * 0.75f); };
	RGBAColorInt bright{}, darker{};
	bright.red = r; bright.green = g; bright.blue = b; bright.alpha = darker.alpha = a;
	darker.red = dark(r); darker.green = dark(g); darker.blue = dark(b);
	addEvent(world, type, secondsToLive, bright, darker);
}

void Radar::addEvent(const Coord3D *world, RadarEventType type, Real secondsToLive, const RGBAColorInt &color1, const RGBAColorInt &color2)
{
	if (!world) return;
	const UnsignedInt now = TheGameLogic->getFrame();
	RadarEvent &e = m_event[m_nextFreeRadarEvent];
	e.type = type;
	e.active = TRUE;
	e.createFrame = now;
	e.dieFrame = now + static_cast<float>(LOGICFRAMES_PER_SECOND) * secondsToLive;
	e.fadeFrame = e.dieFrame - static_cast<float>(LOGICFRAMES_PER_SECOND) * 0.5f;
	e.color1 = color1;
	e.color2 = color2;
	e.worldLoc = *world;
	worldToRadar(world, &e.radarLoc);
	e.soundPlayed = FALSE;
	if (type != RADAR_EVENT_BEACON_PULSE) m_lastRadarEvent = m_nextFreeRadarEvent; // one does not want to jump to beacons
	m_nextFreeRadarEvent = (m_nextFreeRadarEvent + 1) % MAX_RADAR_EVENTS;
}

Bool Radar::getLastEventLoc(Coord3D *eventPos) const
{
	if (m_lastRadarEvent == -1) return FALSE;
	if (eventPos) *eventPos = m_event[m_lastRadarEvent].worldLoc;
	return TRUE;
}

static void warn(const char *text, AudioEventRTS sound)
{
	TheInGameUI->message(text);
	sound.setPlayerIndex(rts::getObservedOrLocalPlayer()->getPlayerIndex());
	TheAudio->addAudioEvent(&sound);
}

void Radar::tryUnderAttackEvent(const Object *obj)
{
	if (!obj || !tryEvent(RADAR_EVENT_UNDER_ATTACK, obj->getPosition())) return;
	TheControlBar->triggerRadarAttackGlow();
	const MiscAudio *sounds = TheAudio->getMiscAudio();
	if (obj->isKindOf(KINDOF_INFANTRY) || obj->isKindOf(KINDOF_VEHICLE))
	{
		if (obj->isKindOf(KINDOF_HARVESTER)) warn("RADAR:HarvesterUnderAttack", sounds->m_radarHarvesterUnderAttackSound);
		else warn("RADAR:UnitUnderAttack", sounds->m_radarStructureUnderAttackSound);
	}
	else if (obj->isKindOf(KINDOF_STRUCTURE) && obj->isKindOf(KINDOF_MP_COUNT_FOR_VICTORY))
	{
		if (obj->getControllingPlayer()->isLocalPlayer()) TheEva->setShouldPlay(EVA_BaseUnderAttack);
		else if (rts::getObservedOrLocalPlayer()->getRelationship(obj->getTeam()) == ALLIES) TheEva->setShouldPlay(EVA_AllyUnderAttack);
		warn("RADAR:StructureUnderAttack", sounds->m_radarStructureUnderAttackSound);
	}
	else warn("RADAR:UnderAttack", sounds->m_radarStructureUnderAttackSound);
}

void Radar::tryInfiltrationEvent(const Object *obj)
{
	if (!obj || obj->getControllingPlayer() != rts::getObservedOrLocalPlayer()) return;
	createEvent(obj->getPosition(), RADAR_EVENT_INFILTRATION);
	warn("RADAR:Infiltration", TheAudio->getMiscAudio()->m_radarInfiltrationSound);
}

Bool Radar::tryEvent(RadarEventType event, const Coord3D *pos)
{
	if (event <= RADAR_EVENT_INVALID || event >= RADAR_EVENT_NUM_EVENTS || !pos) return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame(), pause = LOGICFRAMES_PER_SECOND * 10;
	for (const RadarEvent &e : m_event)
		if (e.type == event && now - e.createFrame < pause && (event == RADAR_EVENT_UNDER_ATTACK || sqr(e.worldLoc.x - pos->x) + sqr(e.worldLoc.y - pos->y) <= 250.0f * 250.0f)) return FALSE;
	createEvent(pos, event);
	return TRUE;
}

void Radar::queueTerrainRefresh() { m_queueTerrainRefreshFrame = TheGameLogic->getFrame(); }

void Radar::xferObjects(Xfer *xfer, RadarObject *&list)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	UnsignedShort count = 0;
	for (const RadarObject *o = list; o; o = o->m_next) ++count;
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_SAVE)
	{
		for (RadarObject *o = list; o; o = o->m_next) xfer->xferSnapshot(o);
		return;
	}
	RadarObject **end = &list;
	for (; *end; end = &(*end)->m_next) if (!(*end)->m_object->isDestroyed()) throw SC_INVALID_DATA; // what is left of the match before may only be on its way out
	for (; count; --count, end = &(*end)->m_next) xfer->xferSnapshot(*end = newInstance(RadarObject));
}

void Radar::xfer(Xfer *xfer)
{
	XferVersion version = 2;
	xfer->xferVersion(&version, 2);
	static_assert(sizeof m_radarHidden == 16 && sizeof m_radarForceOn == 16, "the version must go up when the size changes");
	if (version <= 1) // only of the player at this computer
	{
		const Int local = ThePlayerList->getLocalPlayer()->getPlayerIndex();
		xfer->xferBool(&m_radarHidden[local]);
		xfer->xferBool(&m_radarForceOn[local]);
	}
	else
	{
		xfer->xferUser(m_radarHidden, sizeof m_radarHidden);
		xfer->xferUser(m_radarForceOn, sizeof m_radarForceOn);
	}
	xferObjects(xfer, m_localObjectList);
	xferObjects(xfer, m_objectList);

	UnsignedShort count = MAX_RADAR_EVENTS;
	xfer->xferUnsignedShort(&count);
	if (count != MAX_RADAR_EVENTS) throw SC_INVALID_DATA;
	for (RadarEvent &e : m_event)
	{
		xfer->xferUser(&e.type, sizeof e.type);
		xfer->xferBool(&e.active);
		xfer->xferUnsignedInt(&e.createFrame);
		xfer->xferUnsignedInt(&e.dieFrame);
		xfer->xferUnsignedInt(&e.fadeFrame);
		xfer->xferRGBAColorInt(&e.color1);
		xfer->xferRGBAColorInt(&e.color2);
		xfer->xferCoord3D(&e.worldLoc);
		xfer->xferICoord2D(&e.radarLoc);
		xfer->xferBool(&e.soundPlayed);
	}
	xfer->xferInt(&m_nextFreeRadarEvent);
	xfer->xferInt(&m_lastRadarEvent);
}

void Radar::loadPostProcess() { refreshTerrain(TheTerrainLogic); }
