// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: what the small map knows: the units on it and the events that flash. W3DRadar draws it.
#pragma once
#include <iterator>
#include "Lib/BaseType.h"
#include "Common/GameMemory.h"
#include "Common/Snapshot.h"
#include "Common/SubsystemInterface.h"
#include "GameClient/Color.h"
#include "GameClient/Display.h"

class GameWindow;
class Object;
class Player;
class TerrainLogic;

enum { RADAR_CELL_WIDTH = 128, RADAR_CELL_HEIGHT = 128 };

enum RadarEventType CPP_11(: Int) ///< these numbers stand in saved games
{
	RADAR_EVENT_INVALID = 0,
	RADAR_EVENT_CONSTRUCTION,
	RADAR_EVENT_UPGRADE,
	RADAR_EVENT_UNDER_ATTACK,
	RADAR_EVENT_INFORMATION,
	RADAR_EVENT_BEACON_PULSE,
	RADAR_EVENT_INFILTRATION, ///< hijacking, hacking, car bombs
	RADAR_EVENT_BATTLE_PLAN,
	RADAR_EVENT_STEALTH_DISCOVERED,   ///< we have found one
	RADAR_EVENT_STEALTH_NEUTRALIZED,  ///< one of ours was found
	RADAR_EVENT_FAKE, ///< not shown, only a place to jump to
	RADAR_EVENT_NUM_EVENTS
};

enum RadarPriorityType CPP_11(: Int)
{
	RADAR_PRIORITY_INVALID,
	RADAR_PRIORITY_NOT_ON_RADAR,
	RADAR_PRIORITY_STRUCTURE,
	RADAR_PRIORITY_UNIT,
	RADAR_PRIORITY_LOCAL_UNIT_ONLY, ///< seen only by its owner
	RADAR_PRIORITY_NUM_PRIORITIES
};
#ifdef DEFINE_RADAR_PRIORITY_NAMES
static const char *const RadarPriorityNames[] = {"INVALID", "NOT_ON_RADAR", "STRUCTURE", "UNIT", "LOCAL_UNIT_ONLY", nullptr};
static_assert(std::size(RadarPriorityNames) == RADAR_PRIORITY_NUM_PRIORITIES + 1);
#endif

class RadarObject : public MemoryPoolObject, public Snapshot
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RadarObject, "RadarObject")
public:
	Color getColor() const { return m_color; }
	const Object *friend_getObject() const { return m_object; }
	const RadarObject *friend_getNext() const { return m_next; }
	RadarObject *friend_getNext() { return m_next; }
	Bool isTemporarilyHidden() const;

protected:
	void crc(Xfer *) override {}
	void xfer(Xfer *xfer) override;
	void loadPostProcess() override {}

private:
	friend class Radar;
	Object *m_object = nullptr;
	RadarObject *m_next = nullptr;
	Color m_color = GameMakeColor(255, 255, 255, 255);
};

class Radar : public Snapshot, public SubsystemInterface
{
public:
	~Radar() override { deleteObjects(); }
	void init() override {}
	void reset() override;
	void update() override;
	virtual void newMap(TerrainLogic *terrain);

	Bool isRadarWindow(GameWindow *window) const { return window && window == m_radarWindow; }
	Bool radarToWorld2D(const ICoord2D *radar, Coord3D *world) const; ///< without the height
	Bool radarToWorld(const ICoord2D *radar, Coord3D *world) const;
	Bool worldToRadar(const Coord3D *world, ICoord2D *radar) const;
	Bool localPixelToRadar(const ICoord2D *pixel, ICoord2D *radar); ///< a pixel within the window. FALSE: beside the map
	Bool screenPixelToWorld(const ICoord2D *pixel, Coord3D *world);
	void findDrawPositions(Int startX, Int startY, Int width, Int height, ICoord2D *ul, ICoord2D *lr); ///< where the map lies in the window without being stretched

	static Bool isPriorityVisible(RadarPriorityType priority) { return priority != RADAR_PRIORITY_INVALID && priority != RADAR_PRIORITY_NOT_ON_RADAR; }

	void createEvent(const Coord3D *world, RadarEventType type, Real secondsToLive = 4.0f);
	void createPlayerEvent(Player *player, const Coord3D *world, RadarEventType type, Real secondsToLive = 4.0f); ///< in the player's colour
	Bool getLastEventLoc(Coord3D *eventPos) const;
	void tryUnderAttackEvent(const Object *obj); ///< at every damage. Most of them are not worth telling
	void tryInfiltrationEvent(const Object *obj);
	Bool tryEvent(RadarEventType event, const Coord3D *pos); ///< FALSE: there was one like it here just now

	Bool addObject(Object *obj);
	Bool removeObject(Object *obj);

	void hide(Int player, Bool hide) { m_radarHidden[player] = hide; }
	Bool isRadarHidden(Int player) const { return m_radarHidden[player]; }
	void forceOn(Int player, Bool force) { m_radarForceOn[player] = force; } ///< whether the player has a radar or not
	Bool isRadarForced(Int player) const { return m_radarForceOn[player]; }

	virtual void refreshTerrain(TerrainLogic *terrain) { m_queueTerrainRefreshFrame = 0; }
	virtual void refreshObjects() {}
	void queueTerrainRefresh(); ///< soon: for changes that come one after another

	virtual void draw(Int pixelX, Int pixelY, Int width, Int height) = 0;
	virtual void clearShroud() = 0;
	virtual void setShroudLevel(Int x, Int y, CellShroudStatus setting) = 0;
	virtual void beginSetShroudLevel() {} ///< around many calls of setShroudLevel
	virtual void endSetShroudLevel() {}
	virtual void notifyViewChanged() {}

protected:
	void crc(Xfer *) override {}
	void xfer(Xfer *xfer) override;
	void loadPostProcess() override;

	enum { MAX_RADAR_EVENTS = 64 };
	struct RadarEvent
	{
		RadarEventType type;
		Bool active;
		UnsignedInt createFrame, dieFrame, fadeFrame;
		RGBAColorInt color1, color2;
		Coord3D worldLoc;
		ICoord2D radarLoc;
		Bool soundPlayed;
	};

	Real getTerrainAverageZ() const { return m_terrainAverageZ; }

	RadarObject *m_objectList = nullptr, *m_localObjectList = nullptr; ///< by priority; the second: those of the player at this computer
	RadarEvent m_event[MAX_RADAR_EVENTS]{};
	GameWindow *m_radarWindow = nullptr;
	Region3D m_mapExtent{};

private:
	void deleteObjects();
	void addEvent(const Coord3D *world, RadarEventType type, Real secondsToLive, const RGBAColorInt &color1, const RGBAColorInt &color2);
	static void xferObjects(Xfer *xfer, RadarObject *&list);

	Bool m_radarHidden[MAX_PLAYER_COUNT]{}, m_radarForceOn[MAX_PLAYER_COUNT]{};
	Real m_terrainAverageZ = 0, m_xSample = 0, m_ySample = 0; ///< size of a cell in the world
	Int m_nextFreeRadarEvent = 0, m_lastRadarEvent = -1;
	UnsignedInt m_queueTerrainRefreshFrame = 0;
};

extern Radar *TheRadar;

class RadarDummy : public Radar ///< without a screen
{
public:
	void draw(Int, Int, Int, Int) override {}
	void clearShroud() override {}
	void setShroudLevel(Int, Int, CellShroudStatus) override {}
};
