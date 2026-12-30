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

// Coldwake: EA's W3DRadar, shortened: the ground takes each cell's colour once instead of nine times.
#include "Common/AudioEventRTS.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/Color.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Line2D.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/View.h"
#include "GameClient/Water.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/Common/W3DRadar.h"
#include <algorithm>
#include <vector>

namespace
{
enum { W = RADAR_CELL_WIDTH, H = RADAR_CELL_HEIGHT, DOTS_EVERY = 6 }; // frames

void line(ICoord2D from, ICoord2D to, IRegion2D inside, Color first, Color second)
{
	ICoord2D a, b;
	if (ClipLine2D(&from, &to, &a, &b, &inside)) TheDisplay->drawLine(a.x, a.y, b.x, b.y, 1.0f, first, second);
}

Bool isShown(const RadarObject *dot, const Player *viewer)
{
	const Object *obj = dot->friend_getObject();
	if (dot->isTemporarilyHidden() || obj->getShroudedStatus(viewer->getPlayerIndex()) > OBJECTSHROUD_PARTIAL_CLEAR) return FALSE;
	// some only their owner sees, and whoever watches or has lost
	if (obj->getRadarPriority() == RADAR_PRIORITY_LOCAL_UNIT_ONLY && obj->getControllingPlayer() != viewer && viewer->isPlayerActive()) return FALSE;
	return TheControlBar->getCurrentlyViewedPlayerRelationship(obj->getTeam()) != ENEMIES || !obj->testStatus(OBJECT_STATUS_STEALTHED)
		|| obj->testStatus(OBJECT_STATUS_DETECTED) || obj->testStatus(OBJECT_STATUS_DISGUISED);
}
}

W3DRadar::W3DRadar() {}

W3DRadar::~W3DRadar()
{
	for (Layer *layer : {&m_ground, &m_dots, &m_fog})
	{
		if (layer->picture) layer->picture->Release_Ref();
		deleteInstance(layer->image);
	}
}

void W3DRadar::init()
{
	Radar::init();
	for (Layer *layer : {&m_ground, &m_dots, &m_fog})
	{
		layer->picture = NEW_REF(TextureClass, (W, H, layer == &m_ground ? TextureClass::XRGB : TextureClass::ARGB));
		layer->image = newInstance(Image);
		Region2D upright;
		upright.lo.x = 0.0f; upright.lo.y = 1.0f; upright.hi.x = 1.0f; upright.hi.y = 0.0f;
		ICoord2D size;
		size.x = W; size.y = H;
		layer->image->setStatus(IMAGE_STATUS_RAW_TEXTURE);
		layer->image->setRawTextureData(layer->picture);
		layer->image->setUV(&upright);
		layer->image->setTextureWidth(W);
		layer->image->setTextureHeight(H);
		layer->image->setImageSize(&size);
	}
}

void W3DRadar::reset()
{
	Radar::reset();
	m_ground.picture->clear();
	m_dots.picture->clear();
	clearShroud();
	m_dotsFrame = 0xffffffffu;
}

void W3DRadar::update()
{
	Radar::update();
	if (!m_dots.picture || !TheGameClient || !rts::localPlayerHasRadar()) return;
	const UnsignedInt now = TheGameClient->getFrame();
	if (m_dotsFrame == 0xffffffffu || (now != m_dotsFrame && now % DOTS_EVERY == 0)) refreshObjects();
}

void W3DRadar::newMap(TerrainLogic *terrain)
{
	Radar::newMap(terrain);
	if (!terrain) return;
	paintGround(terrain);
	m_dotsFrame = 0xffffffffu;
}

void W3DRadar::refreshTerrain(TerrainLogic *terrain)
{
	Radar::refreshTerrain(terrain);
	paintGround(terrain);
}

void W3DRadar::refreshObjects()
{
	if (!m_dots.picture) return;
	paintDots();
	m_dotsFrame = TheGameClient ? TheGameClient->getFrame() : 0u;
}

void W3DRadar::clearShroud()
{
	if (TheGlobalData->m_shroudOn && m_fog.picture) m_fog.picture->clear(); // nothing is dark, as the rules may never clear it
}

void W3DRadar::setShroudLevel(Int cellX, Int cellY, CellShroudStatus setting)
{
	if (!TheGlobalData->m_shroudOn || !m_fog.picture) return;
	const Real cell = ThePartitionManager->getCellSize(); // from the game's own grid
	Coord3D world;
	ICoord2D lo, hi;
	world.set(cellX * cell, cellY * cell, 0);
	worldToRadar(&world, &lo);
	world.set((cellX + 1) * cell, (cellY + 1) * cell, 0);
	worldToRadar(&world, &hi);
	const Color color = GameMakeColor(0, 0, 0, setting == CELLSHROUD_SHROUDED ? 255 : setting == CELLSHROUD_FOGGED ? 127 : 0);
	for (Int y = lo.y; y <= hi.y; ++y)
		for (Int x = lo.x; x <= hi.x; ++x) m_fog.picture->set(x, y, color);
	if (!m_manyCells) m_fog.picture->changed();
}

ICoord2D W3DRadar::cellOf(const Coord3D &world) const
{
	ICoord2D cell;
	cell.x = world.x / (m_mapExtent.width() / static_cast<float>(W));
	cell.y = world.y / (m_mapExtent.height() / static_cast<float>(H));
	return cell;
}

ICoord2D W3DRadar::pixelOf(const ICoord2D &cell, const Place &place)
{
	ICoord2D pixel;
	pixel.x = (cell.x * place.size.x / static_cast<float>(W)) + place.at.x;
	pixel.y = ((static_cast<float>(H) - 1 - cell.y) * place.size.y / static_cast<float>(H)) + place.at.y;
	return pixel;
}

RGBColor W3DRadar::shaded(RGBColor color, Real height, Real hiZ, Real midZ, Real loZ) const
{
	if (hiZ == midZ) hiZ = midZ + 0.1f; // flat maps
	if (midZ == loZ) loZ = midZ - 0.1f;
	if (hiZ == loZ) hiZ = loZ + 0.2f;
	const Bool above = height >= midZ;
	const Real t = above ? (height - midZ) / (hiZ - midZ) : (midZ - height) / (midZ - loZ);
	const Real most = above ? 0.95f : 0.60f, towards = above ? 1.0f : 0.0f;
	for (Real *c : {&color.red, &color.green, &color.blue})
	{
		const Real target = *c + (towards - *c) * most;
		*c = *c + (target - *c) * t;
		*c = *c < 0.0f ? 0.0f : *c > 1.0f ? 1.0f : *c;
	}
	return color;
}

// Each point is the average of a cell and its neighbours, in water only of those that are under water too.
void W3DRadar::paintGround(TerrainLogic *terrain)
{
	m_viewMoved = TRUE;
	struct Cell { RGBColor land; Real surface, bottom; Bool wet; };
	std::vector<Cell> cells(W * H);
	Coord3D world;
	ICoord2D at;
	for (at.y = 0; at.y < H; ++at.y)
		for (at.x = 0; at.x < W; ++at.x)
		{
			Cell &c = cells[at.y * W + at.x];
			radarToWorld(&at, &world);
			c.surface = c.bottom = 0.0f;
			c.wet = terrain->isUnderwater(world.x, world.y, &c.surface, &c.bottom);
			TheTerrainVisual->getTerrainColorAt(world.x, world.y, &c.land);
			c.land = shaded(c.land, world.z, getTerrainAverageZ(), m_mapExtent.hi.z, m_mapExtent.lo.z);
		}

	RGBColor water;
	water.red = TheWaterTransparency->m_radarColor.red;
	water.green = TheWaterTransparency->m_radarColor.green;
	water.blue = TheWaterTransparency->m_radarColor.blue;
	for (at.y = 0; at.y < H; ++at.y)
		for (at.x = 0; at.x < W; ++at.x)
		{
			const Cell &here = cells[at.y * W + at.x];
			radarToWorld2D(&at, &world);
			Bridge *bridge = TheTerrainLogic->findBridgeAt(&world);
			Object *built = bridge ? TheGameLogic->findObjectByID(bridge->peekBridgeInfo()->bridgeObjectID) : nullptr;
			RGBColor deck;
			if (built && built->getBodyModule()->getDamageState() != BODY_RUBBLE)
			{
				TerrainRoadType *kind = TheTerrainRoads->findBridge(bridge->getBridgeTemplateName());
				if (kind) deck = kind->getRadarColor();
				else deck.setFromInt(0xffffffff);
				const BridgeInfo &info = *bridge->peekBridgeInfo();
				deck = shaded(deck, (info.fromLeft.z + info.fromRight.z + info.toLeft.z + info.toRight.z) / 4.0f, getTerrainAverageZ(), m_mapExtent.hi.z, m_mapExtent.lo.z);
			}
			else built = nullptr;

			RGBColor sum;
			sum.red = sum.green = sum.blue = 0.0f;
			Int samples = 0;
			for (Int y = std::max(at.y - 1, 0); y <= std::min<Int>(at.y + 1, H - 1); ++y)
				for (Int x = std::max(at.x - 1, 0); x <= std::min<Int>(at.x + 1, W - 1); ++x)
				{
					const Cell &c = cells[y * W + x];
					if (!built && here.wet && !c.wet) continue;
					const RGBColor add = built ? deck : here.wet ? shaded(water, c.bottom, here.surface, here.surface, m_mapExtent.lo.z) : c.land;
					sum.red += add.red;
					sum.green += add.green;
					sum.blue += add.blue;
					++samples;
				}
			if (!samples) samples = 1;
			sum.red = sum.red / (Real)samples;
			sum.green = sum.green / (Real)samples;
			sum.blue = sum.blue / (Real)samples;
			m_ground.picture->set(at.x, at.y, GameMakeColor(sum.red * 255, sum.green * 255, sum.blue * 255, 255));
		}
	m_ground.picture->changed();
}

void W3DRadar::paintDots()
{
	m_dots.picture->clear();
	const Player *viewer = rts::getObservedOrLocalPlayer();
	for (const RadarObject *list : {m_objectList, m_localObjectList})
		for (const RadarObject *dot = list; dot; dot = dot->friend_getNext())
		{
			if (!isShown(dot, viewer)) continue;
			const Object *obj = dot->friend_getObject();
			Color color = dot->getColor();
			if (obj->testStatus(OBJECT_STATUS_STEALTHED)) // twinkles
			{
				const Real least = 32, phase = INT_TO_REAL(TheGameLogic->getFrame() % LOGICFRAMES_PER_SECOND) / (LOGICFRAMES_PER_SECOND / 2.0f);
				UnsignedByte r, g, b, a;
				GameGetColorComponents(color, &r, &g, &b, &a);
				a = REAL_TO_UNSIGNEDBYTE(((phase > 0.0f ? phase - 1.0f : phase) * (255.0f - least)) + least);
				color = GameMakeColor(r, g, b, a);
			}
			const ICoord2D cell = cellOf(*obj->getPosition());
			for (Int y = 0; y < 2; ++y)
				for (Int x = 0; x < 2; ++x) m_dots.picture->set(cell.x + x, cell.y + y, color);
		}
	m_dots.picture->changed();
}

void W3DRadar::drawHeroes(const Place &place)
{
	static const Image *image = TheMappedImageCollection->findImageByName("HeroReticle");
	if (!image) return;
	const Player *viewer = rts::getObservedOrLocalPlayer();
	const Int width = image->getImageWidth(), height = image->getImageHeight();
	for (const RadarObject *dot = m_localObjectList; dot; dot = dot->friend_getNext())
	{
		if (!dot->friend_getObject()->isHero() || !isShown(dot, viewer)) continue;
		ICoord2D at = pixelOf(cellOf(*dot->friend_getObject()->getPosition()), place);
		at.x -= (width / 2) - 1;
		at.y -= height / 2;
		TheDisplay->drawImage(image, at.x, at.y, at.x + width, at.y + height);
	}
}

// A triangle that turns while it shrinks, then stays small and fades.
void W3DRadar::drawEvent(const Place &place, const RadarEvent &event)
{
	const Bool beacon = event.type == RADAR_EVENT_BEACON_PULSE;
	const Real shrinking = static_cast<float>(LOGICFRAMES_PER_SECOND) * 1.5;
	const UnsignedInt now = TheGameLogic->getFrame(), age = now - event.createFrame;
	const Int size = std::max(REAL_TO_INT((place.size.x / (beacon ? 10.0f : 2.0f)) * (1.0f - age / shrinking)), 6);
	const Real turned = (beacon ? -(2.0f * PI) : 2.0f * PI) * (age / shrinking);

	ICoord2D corner[3];
	const Real start[3] = {0.0f, 2.0f * PI / 3.0f, -2.0f * PI / 3.0f};
	for (Int i = 0; i < 3; ++i)
	{
		const Real angle = start[i] - turned;
		corner[i].x = REAL_TO_INT((DOUBLE_TO_REAL(Cos(angle)) * size) + event.radarLoc.x);
		corner[i].y = REAL_TO_INT((DOUBLE_TO_REAL(Sin(angle)) * size) + event.radarLoc.y);
		corner[i] = pixelOf(corner[i], place);
	}

	Color colors[2];
	for (Int i = 0; i < 2; ++i)
	{
		const RGBAColorInt &c = i ? event.color2 : event.color1;
		UnsignedByte a = c.alpha;
		if (now > event.fadeFrame) a = REAL_TO_UNSIGNEDBYTE((Real)a * (1.0f - (Real)(now - event.fadeFrame) / (Real)(event.dieFrame - event.fadeFrame)));
		colors[i] = GameMakeColor(c.red, c.green, c.blue, a);
	}

	IRegion2D inside;
	inside.lo = place.at;
	inside.hi.x = place.at.x + place.size.x;
	inside.hi.y = place.at.y + place.size.y;
	for (Int i = 0; i < 3; ++i) line(corner[i], corner[(i + 1) % 3], inside, colors[0], colors[1]);
}

// The part of the map that the camera sees; its corners from upper left clockwise.
void W3DRadar::drawView(const Place &place)
{
	if (m_viewMoved)
	{
		m_viewMoved = FALSE;
		Coord3D world[4];
		if (TheTacticalView->getScreenCornerWorldPointsAtZ(&world[0], &world[1], &world[2], &world[3], getTerrainAverageZ()) != PlaneClass::NO_INTERSECTION)
			for (Int i = 1; i < 4; ++i)
			{
				const ICoord2D here = cellOf(world[i]), before = cellOf(world[i - 1]);
				m_corners[i].x = here.x - before.x;
				m_corners[i].y = here.y - before.y;
			}
	}

	ICoord2D origin;
	Coord3D world;
	TheTacticalView->getOrigin(&origin.x, &origin.y);
	if (TheTacticalView->screenToWorldAtZ(&origin, &world, getTerrainAverageZ()) == PlaneClass::NO_INTERSECTION) return;

	IRegion2D window; // all of it, not only where the map is
	ICoord2D size;
	m_radarWindow->winGetSize(&size.x, &size.y);
	m_radarWindow->winGetScreenPosition(&window.lo.x, &window.lo.y);
	window.hi.x = window.lo.x + size.x;
	window.hi.y = window.lo.y + size.y;

	ICoord2D cell = cellOf(world), corner[4];
	for (Int i = 0; i < 4; ++i)
	{
		cell.x += m_corners[i].x;
		cell.y += m_corners[i].y;
		corner[i] = pixelOf(cell, place);
	}
	const Color top = GameMakeColor(225, 225, 0, 255), bottom = GameMakeColor(158, 158, 0, 255);
	const Color colors[5] = {top, top, bottom, bottom, top};
	for (Int i = 0; i < 4; ++i) line(corner[i], corner[(i + 1) % 4], window, colors[i], colors[i + 1]);
}

// The map keeps its shape; what it leaves free above and below or beside it is black.
void W3DRadar::draw(Int x, Int y, Int width, Int height)
{
	if (!rts::localPlayerHasRadar()) return;
	ICoord2D ul, lr;
	findDrawPositions(x, y, width, height, &ul, &lr);
	Place place;
	place.at = ul;
	place.size.x = lr.x - ul.x;
	place.size.y = lr.y - ul.y;

	const Color black = GameMakeColor(0, 0, 0, 255), grey = GameMakeColor(50, 50, 50, 255);
	if (m_mapExtent.width() / width >= m_mapExtent.height() / height)
	{
		TheDisplay->drawFillRect(x, y, width, ul.y - y - 1, black);
		TheDisplay->drawFillRect(x, lr.y + 1, width, y + height - lr.y - 1, black);
		TheDisplay->drawLine(x, ul.y, x + width, ul.y, 1, grey);
		TheDisplay->drawLine(x, lr.y + 1, x + width, lr.y + 1, 1, grey);
	}
	else
	{
		TheDisplay->drawFillRect(x, y, ul.x - x - 1, height, black);
		TheDisplay->drawFillRect(lr.x + 1, y, width - (lr.x - x) - 1, height, black);
		TheDisplay->drawLine(ul.x, y, ul.x, y + height, 1, grey);
		TheDisplay->drawLine(lr.x + 1, y, lr.x + 1, y + height, 1, grey);
	}

	if (m_dotsFrame == 0xffffffffu) refreshObjects(); // drawn before the first update
	TheDisplay->drawImage(m_ground.image, ul.x, ul.y, lr.x, lr.y);
	TheDisplay->drawImage(m_dots.image, ul.x, ul.y, lr.x, lr.y);
	if (TheGlobalData->m_shroudOn) TheDisplay->drawImage(m_fog.image, ul.x, ul.y, lr.x, lr.y);
	drawHeroes(place);
	for (RadarEvent &event : m_event)
	{
		if (!event.active || event.type == RADAR_EVENT_FAKE) continue;
		if (!event.soundPlayed && event.type != RADAR_EVENT_BEACON_PULSE)
		{
			static AudioEventRTS sound("RadarEvent");
			TheAudio->addAudioEvent(&sound);
		}
		event.soundPlayed = TRUE;
		drawEvent(place, event);
	}
	drawView(place);
}
