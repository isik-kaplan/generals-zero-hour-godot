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

#include "PreRTS.h"
#include "GameLogic/Pathfinder/PathfindCell.h"
#include "GameLogic/Pathfinder/PathfindConstants.h"
#include "GameLogic/Pathfinder/PathfindLayer.h"
#include "GameLogic/Pathfinder/PathfindZoneManager.h"
#include "GameLogic/Pathfinder/ZoneBlock.h"
#include "GameLogic/TerrainLogic.h"
#include "routes/RouteSearch.h"

#include <Utility/algorithm_adapter.h>
#include <utility>
#include <vector>

namespace
{
// Joins zones in a table where every zone points straight at the lowest zone it is connected to.
// Keeps the members of every group in a list, so a join only touches the zones that change.
class ZoneJoiner
{
public:
	ZoneJoiner(zoneStorageType *table, Int count) : m_table(table), m_next(count), m_last(count)
	{
		for (Int i = 0; i < count; ++i)
		{
			m_next[i] = 0;
			m_last[i] = static_cast<zoneStorageType>(i);
		}
	}
	void join(Int zoneA, Int zoneB)
	{
		zoneStorageType low = m_table[zoneA];
		zoneStorageType high = m_table[zoneB];
		if (low == high)
			return;
		if (low > high)
			std::swap(low, high);
		for (zoneStorageType z = high; z != 0; z = m_next[z]) // zone 0 is never used
			m_table[z] = low;
		m_next[m_last[low]] = high;
		m_last[low] = m_last[high];
	}

private:
	zoneStorageType *m_table;
	std::vector<zoneStorageType> m_next;
	std::vector<zoneStorageType> m_last;
};
} // namespace

PathfindZoneManager::PathfindZoneManager() : m_maxZone(0),
m_nextFrameToCalculateZones(0),
m_groundCliffZones(nullptr),
m_groundWaterZones(nullptr),
m_groundRubbleZones(nullptr),
m_terrainZones(nullptr),
m_crusherZones(nullptr),
m_hierarchicalZones(nullptr),
m_blockOfZoneBlocks(nullptr),
m_zoneBlocks(nullptr),
m_zonesAllocated(0)
{
	m_zoneBlockExtent.x = 0;
	m_zoneBlockExtent.y = 0;
}

PathfindZoneManager::~PathfindZoneManager()
{
	freeZones();
	freeBlocks();
}

void PathfindZoneManager::freeZones()
{
	delete [] m_groundCliffZones;
	m_groundCliffZones = nullptr;

	delete [] m_groundWaterZones;
	m_groundWaterZones = nullptr;

	delete [] m_groundRubbleZones;
	m_groundRubbleZones = nullptr;

	delete [] m_terrainZones;
	m_terrainZones = nullptr;

	delete [] m_crusherZones;
	m_crusherZones = nullptr;

	delete [] m_hierarchicalZones;
	m_hierarchicalZones = nullptr;

	m_zonesAllocated = 0;
}

void PathfindZoneManager::freeBlocks()
{
	delete [] m_blockOfZoneBlocks;
	m_blockOfZoneBlocks = nullptr;

	delete [] m_zoneBlocks;
	m_zoneBlocks = nullptr;

	m_zoneBlockExtent.x = 0;
	m_zoneBlockExtent.y = 0;
}

/* Allocate zone equivalency arrays large enough to hold m_maxZone entries.  If the arrays are already
large enough, just return. */
void PathfindZoneManager::allocateZones()
{
	if (m_zonesAllocated>m_maxZone && m_groundCliffZones!=nullptr) {
		return;
	}
	freeZones();

	if (m_zonesAllocated == 0) {
		m_zonesAllocated = INITIAL_ZONES;
	}
	while (m_zonesAllocated <= m_maxZone) {
		m_zonesAllocated *= 2;
	}
	DEBUG_LOG(("Allocating zone tables of size %d", m_zonesAllocated));
	// pool[]ify
	m_groundCliffZones = MSGNEW("PathfindZoneInfo") zoneStorageType[m_zonesAllocated];
	m_groundWaterZones = MSGNEW("PathfindZoneInfo") zoneStorageType[m_zonesAllocated];
	m_groundRubbleZones = MSGNEW("PathfindZoneInfo") zoneStorageType[m_zonesAllocated];
	m_terrainZones = MSGNEW("PathfindZoneInfo") zoneStorageType[m_zonesAllocated];
	m_crusherZones = MSGNEW("PathfindZoneInfo") zoneStorageType[m_zonesAllocated];
	m_hierarchicalZones = MSGNEW("PathfindZoneInfo") zoneStorageType[m_zonesAllocated];
}

/* Allocate zone blocks for hierarchical pathfinding.   */
void PathfindZoneManager::allocateBlocks(const IRegion2D &globalBounds)
{
	freeBlocks();

	m_zoneBlockExtent.x = (globalBounds.hi.x-globalBounds.lo.x+1+ZONE_BLOCK_SIZE-1)/ZONE_BLOCK_SIZE;
	m_zoneBlockExtent.y = (globalBounds.hi.y-globalBounds.lo.y+1+ZONE_BLOCK_SIZE-1)/ZONE_BLOCK_SIZE;

	m_blockOfZoneBlocks = MSGNEW("PathfindZoneBlocks") ZoneBlock[(m_zoneBlockExtent.x)*(m_zoneBlockExtent.y)];
	m_zoneBlocks = MSGNEW("PathfindZoneBlocks") ZoneBlockP[m_zoneBlockExtent.x];
	m_zones.setSize(m_zoneBlockExtent.x, m_zoneBlockExtent.y);
	m_passable.assign(static_cast<size_t>(m_zoneBlockExtent.x) * m_zoneBlockExtent.y, true);
	Int i;
	for (i=0; i<m_zoneBlockExtent.x; i++) {
		m_zoneBlocks[i] = &m_blockOfZoneBlocks[i*(m_zoneBlockExtent.y)];
	}
}

void PathfindZoneManager::reset()  ///< Called when the map is reset.
{
	freeZones();
	freeBlocks();
	m_zones.clear();
	m_passable.clear();
}


void PathfindZoneManager::markZonesDirty()  ///< Called when the zones need to be recalculated.
{
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
	m_nextFrameToCalculateZones = TheGameLogic->getFrame();
#else
	if (TheGameLogic->getFrame()<2) {
		m_nextFrameToCalculateZones = 2;
		return;
	}
	m_nextFrameToCalculateZones = std::min(TheGameLogic->getFrame() + ZONE_UPDATE_FREQUENCY, m_nextFrameToCalculateZones);
#endif
}

/**
 * Calculate zones.  A zone is an area of the same terrain - clear, water or cliff.
 * The utility of zones is that if current location and destination are in the same zone,
 * you can successfully pathfind.
 * If you are a multiple terrain vehicle, like amphibious transport, the lookup is a little more
 * complicated.
 */
void PathfindZoneManager::oldCalculateZones( PathfindCell **map, PathfindLayer layers[], const IRegion2D &globalBounds )
{
#ifdef DEBUG_QPF
#if defined(DEBUG_LOGGING)
	__int64 startTime64;
	static double timeToUpdate = 0.0f;
	static double averageTimeToUpdate = 0.0f;
	static Int updateSamples = 0;
	__int64 endTime64,freq64;
	QueryPerformanceFrequency((LARGE_INTEGER *)&freq64);
	QueryPerformanceCounter((LARGE_INTEGER *)&startTime64);
#endif
#endif

	m_maxZone = 1;	// we start using zone 0 as a flag.
	const Int maxZones=24000;
	zoneStorageType zoneEquivalency[maxZones];
	Int i, j;
	for (i=0; i<maxZones; i++) {
		zoneEquivalency[i] = i;
	}
	for (i=0; i<=LAYER_LAST; i++) {
		layers[i].setZone(0);
	}

	Int xCount = (globalBounds.hi.x-globalBounds.lo.x+1+ZONE_BLOCK_SIZE-1)/ZONE_BLOCK_SIZE;
	Int yCount = (globalBounds.hi.y-globalBounds.lo.y+1+ZONE_BLOCK_SIZE-1)/ZONE_BLOCK_SIZE;

	Int xBlock, yBlock;
	for (xBlock = 0; xBlock<xCount; xBlock++) {
		for (yBlock=0; yBlock<yCount; yBlock++) {
			IRegion2D bounds;
			bounds.lo.x = globalBounds.lo.x + xBlock*ZONE_BLOCK_SIZE;
			bounds.lo.y = globalBounds.lo.y + yBlock*ZONE_BLOCK_SIZE;
			bounds.hi.x = bounds.lo.x + ZONE_BLOCK_SIZE - 1; // bounds are inclusive.
			bounds.hi.y = bounds.lo.y + ZONE_BLOCK_SIZE - 1; // bounds are inclusive.
			bounds.hi.updateMin(globalBounds.hi);
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
			if (bounds.lo.x>bounds.hi.x || bounds.lo.y>bounds.hi.y) {
				DEBUG_CRASH(("Incorrect bounds calculation. Logic error, fix me. jba."));
				continue;
			}
#endif
			m_zoneBlocks[xBlock][yBlock].setInteractsWithBridge(false);
			const Int firstZoneOfBlock = m_maxZone; // zones are joined only within a block here
			for( j=bounds.lo.y; j<=bounds.hi.y; j++ )	{
				for( i=bounds.lo.x; i<=bounds.hi.x; i++ )	{
					PathfindCell *cell = &map[i][j];
					cell->setZone(0);

					if (i>bounds.lo.x) {
						if (map[i][j].getType() == map[i-1][j].getType()) {
							ZoneBlock::applyZone(map[i][j], map[i-1][j], zoneEquivalency, m_maxZone, firstZoneOfBlock);
						}
					}
					if (j>bounds.lo.y) {
						if (map[i][j].getType() == map[i][j-1].getType()) {
							ZoneBlock::applyZone(map[i][j], map[i][j - 1], zoneEquivalency, m_maxZone, firstZoneOfBlock);
						}
					}
					if (cell->getZone()==0) {
						cell->setZone(m_maxZone);
						m_maxZone++;
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
						if (m_maxZone>= maxZones) {
							DEBUG_CRASH(("Ran out of pathfind zones.  SERIOUS ERROR! jba."));
							break;
						}
#endif
					}
					if (cell->getConnectLayer() > LAYER_GROUND) {
 						m_zoneBlocks[xBlock][yBlock].setInteractsWithBridge(true);
					}

				}
			}
 		}
	}

	Int totalZones = m_maxZone;

	// Collapse the zones into a 1,2,3... sequence, removing collapsed zones.
	m_maxZone = 1;
	Int collapsedZones[maxZones];
	collapsedZones[0] = 0;
	for (i=1; i<totalZones; i++) {
		Int zone = zoneEquivalency[i];
		if (zone == i) {
			collapsedZones[i] = m_maxZone;
			++m_maxZone;
		} else {
			collapsedZones[i] = collapsedZones[zone];
		}
	}

	// Now map the zones in the map back into the collapsed zones.
	for( i=globalBounds.lo.x; i<=globalBounds.hi.x; i++ ) {
		for( j=globalBounds.lo.y; j<=globalBounds.hi.y; j++ ) {
			PathfindCell &cell = map[i][j];
			cell.setZone(collapsedZones[cell.getZone()]);
		}
	}
	
	for (i=0; i<=LAYER_LAST; i++) {
		PathfindLayer &r_thisLayer = layers[i];

		Int zone = collapsedZones[r_thisLayer.getZone()];
		if (zone == 0) {
			zone = m_maxZone;
			m_maxZone++;
		}

		r_thisLayer.setZone( zone );
		r_thisLayer.applyZone();

		if (!r_thisLayer.isUnused() && !r_thisLayer.isDestroyed()) {
			ICoord2D ndx;
			r_thisLayer.getStartCellIndex(&ndx);
			setBridge(ndx.x, ndx.y, true);
			r_thisLayer.getEndCellIndex(&ndx);
			setBridge(ndx.x, ndx.y, true);
		}
	}

	allocateZones();

	for (xBlock=0; xBlock<xCount; xBlock++) {
		for (yBlock=0; yBlock<yCount; yBlock++) {
			IRegion2D bounds;
			bounds.lo.x = globalBounds.lo.x + xBlock*ZONE_BLOCK_SIZE;
			bounds.lo.y = globalBounds.lo.y + yBlock*ZONE_BLOCK_SIZE;
			bounds.hi.x = bounds.lo.x + ZONE_BLOCK_SIZE - 1; // bounds are inclusive.
			bounds.hi.y = bounds.lo.y + ZONE_BLOCK_SIZE - 1; // bounds are inclusive.

			bounds.hi.updateMin(globalBounds.hi);
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
			if (bounds.lo.x>bounds.hi.x || bounds.lo.y>bounds.hi.y) {
				DEBUG_CRASH(("Incorrect bounds calculation. Logic error, fix me. jba."));
				continue;
			}
#endif
			m_zoneBlocks[xBlock][yBlock].blockCalculateZones(map, layers, bounds);
		}
	}

	// Determine water/ground equivalent zones, and ground/cliff equivalent zones.
	for (i=0; i<m_zonesAllocated; i++) {
		m_groundCliffZones[i] = i;
		m_groundWaterZones[i] = i;
		m_groundRubbleZones[i] = i;
		m_terrainZones[i] = i;
		m_crusherZones[i] = i;
		m_hierarchicalZones[i] = i;
	}

	ZoneJoiner hierarchicalZones(m_hierarchicalZones, m_maxZone);
	ZoneJoiner terrainZones(m_terrainZones, m_maxZone);
	ZoneJoiner crusherZones(m_crusherZones, m_maxZone);
	ZoneJoiner groundWaterZones(m_groundWaterZones, m_maxZone);
	ZoneJoiner groundRubbleZones(m_groundRubbleZones, m_maxZone);
	ZoneJoiner groundCliffZones(m_groundCliffZones, m_maxZone);

	// The order does not matter, joined zones always get their lowest number.
	for( i=globalBounds.lo.x; i<=globalBounds.hi.x; i++ ) {
		for( j=globalBounds.lo.y; j<=globalBounds.hi.y; j++ ) {
			PathfindCell &r_thisCell = map[i][j];

			if ( (r_thisCell.getConnectLayer() > LAYER_GROUND) &&
				(r_thisCell.getType() == PathfindCell::CELL_CLEAR) ) {
				PathfindLayer *layer = layers + r_thisCell.getConnectLayer();
				hierarchicalZones.join(r_thisCell.getZone(), layer->getZone());
			}

			if ( i > globalBounds.lo.x && r_thisCell.getZone() != map[i-1][j].getZone() ) {
				const PathfindCell &r_leftCell = map[i-1][j];

#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
				if (r_thisCell.getType() == r_leftCell.getType()) {
					ZoneBlock::applyZone(r_thisCell, r_leftCell, m_hierarchicalZones, m_maxZone);
				}
				if (PathfindCell::waterGround(r_thisCell, r_leftCell)) {
					ZoneBlock::applyZone(r_thisCell, r_leftCell, m_groundWaterZones, m_maxZone);
				}
				if (PathfindCell::groundRubble(r_thisCell, r_leftCell)) {
					ZoneBlock::applyZone(r_thisCell, r_leftCell, m_groundRubbleZones, m_maxZone);
				}
				if (PathfindCell::groundCliff(r_thisCell, r_leftCell)) {
					ZoneBlock::applyZone(r_thisCell, r_leftCell, m_groundCliffZones, m_maxZone);
				}
				if (PathfindCell::terrain(r_thisCell, r_leftCell)) {
					ZoneBlock::applyZone(r_thisCell, r_leftCell, m_terrainZones, m_maxZone);
				}
				if (PathfindCell::crusherGround(r_thisCell, r_leftCell)) {
					ZoneBlock::applyZone(r_thisCell, r_leftCell, m_crusherZones, m_maxZone);
				}
#else
				//if this is true, skip all the ones below
				if (r_thisCell.getType() == r_leftCell.getType())
					hierarchicalZones.join(r_thisCell.getZone(), r_leftCell.getZone());
				else {
					Bool notTerrainOrCrusher = TRUE; // if this is false, skip the if-else-ladder below

					if (PathfindCell::terrain(r_thisCell, r_leftCell)) {
						terrainZones.join(r_thisCell.getZone(), r_leftCell.getZone());
						notTerrainOrCrusher = FALSE;
					}

					if (PathfindCell::crusherGround(r_thisCell, r_leftCell)) {
						crusherZones.join(r_thisCell.getZone(), r_leftCell.getZone());
						notTerrainOrCrusher = FALSE;
					}

					if ( notTerrainOrCrusher ) {
						if (PathfindCell::waterGround(r_thisCell, r_leftCell))
							groundWaterZones.join(r_thisCell.getZone(), r_leftCell.getZone());
						else if (PathfindCell::groundRubble(r_thisCell, r_leftCell))
							groundRubbleZones.join(r_thisCell.getZone(), r_leftCell.getZone());
						else if (PathfindCell::groundCliff(r_thisCell, r_leftCell))
							groundCliffZones.join(r_thisCell.getZone(), r_leftCell.getZone());
					}

				}
#endif

			}

			if (j>globalBounds.lo.y && r_thisCell.getZone()!=map[i][j-1].getZone()) {
				const PathfindCell &r_topCell = map[i][j-1];

#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
				if (r_thisCell.getType() == r_topCell.getType()) {
					ZoneBlock::applyZone(r_thisCell, r_topCell, m_hierarchicalZones, m_maxZone);
				}
				if (PathfindCell::waterGround(r_thisCell, r_topCell)) {
					ZoneBlock::applyZone(r_thisCell, r_topCell, m_groundWaterZones, m_maxZone);
				}
				if (PathfindCell::groundRubble(r_thisCell, r_topCell)) {
					ZoneBlock::applyZone(r_thisCell, r_topCell, m_groundRubbleZones, m_maxZone);
				}
				if (PathfindCell::groundCliff(r_thisCell, r_topCell)) {
					ZoneBlock::applyZone(r_thisCell, r_topCell, m_groundCliffZones, m_maxZone);
				}
				if (PathfindCell::terrain(r_thisCell, r_topCell)) {
					ZoneBlock::applyZone(r_thisCell, r_topCell, m_terrainZones, m_maxZone);
				}
				if (PathfindCell::crusherGround(r_thisCell, r_topCell)) {
					ZoneBlock::applyZone(r_thisCell, r_topCell, m_crusherZones, m_maxZone);
				}
#else
				//if this is true, skip all the ones below
				if (r_thisCell.getType() == r_topCell.getType())
					hierarchicalZones.join(r_thisCell.getZone(), r_topCell.getZone());
				else {
					Bool notTerrainOrCrusher = TRUE; // if this is false, skip the if-else-ladder below

					if (PathfindCell::terrain(r_thisCell, r_topCell)) {
						terrainZones.join(r_thisCell.getZone(), r_topCell.getZone());
						notTerrainOrCrusher = FALSE;
					}

					if (PathfindCell::crusherGround(r_thisCell, r_topCell)) {
						crusherZones.join(r_thisCell.getZone(), r_topCell.getZone());
						notTerrainOrCrusher = FALSE;
					}

					if (notTerrainOrCrusher) {
						if (PathfindCell::waterGround(r_thisCell, r_topCell))
							groundWaterZones.join(r_thisCell.getZone(), r_topCell.getZone());
						else if (PathfindCell::groundRubble(r_thisCell, r_topCell))
							groundRubbleZones.join(r_thisCell.getZone(), r_topCell.getZone());
						else if (PathfindCell::groundCliff(r_thisCell, r_topCell))
							groundCliffZones.join(r_thisCell.getZone(), r_topCell.getZone());
					}

				}
#endif

			}

		}
	}

	//FLATTEN HIERARCHICAL ZONES
	for (i=1; i<m_maxZone; i++) {
		Int zone = m_hierarchicalZones[i];
		m_hierarchicalZones[i] = m_hierarchicalZones[zone];
	}

	//THIS BLOCK IS 20%
	ZoneBlock::flattenZones(m_groundCliffZones, m_hierarchicalZones, m_maxZone);
	ZoneBlock::flattenZones(m_groundWaterZones, m_hierarchicalZones, m_maxZone);
	ZoneBlock::flattenZones(m_groundRubbleZones, m_hierarchicalZones, m_maxZone);
	ZoneBlock::flattenZones(m_terrainZones, m_hierarchicalZones, m_maxZone);
	ZoneBlock::flattenZones(m_crusherZones, m_hierarchicalZones, m_maxZone);

#ifdef DEBUG_QPF
#if defined(DEBUG_LOGGING)
	QueryPerformanceCounter((LARGE_INTEGER *)&endTime64);
	timeToUpdate = ((double)(endTime64-startTime64) / (double)(freq64));

	if ( updateSamples < 400 ) {
		averageTimeToUpdate = ((averageTimeToUpdate * updateSamples) + timeToUpdate) / (updateSamples + 1.0f);
		updateSamples++;
		DEBUG_LOG(("computing...: %f", averageTimeToUpdate));
	}
	else if ( updateSamples == 400 ) {
		DEBUG_LOG((" =============DONE============= Average time to calculate zones: %f", averageTimeToUpdate));
		DEBUG_LOG(("                                           Percent of baseline : %f", averageTimeToUpdate/0.003335f));
		updateSamples = 777;
	}

#endif
#endif
#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI == AI_DEBUG_ZONES)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
		RGBColor color;
		memset(&color, 0, sizeof(Color));
		addIcon(nullptr, 0, 0, color);
		for( j=0; j<globalBounds.hi.y; j++ )	{
			for( i=0; i<globalBounds.hi.x; i++ )	{
				Int zone = map[i][j].getZone();
				zone = m_hierarchicalZones[zone];

				color.blue = (zone%3) * 0.5f;
				zone = zone/3;
				color.green = (zone%3) * 0.5f;
				zone = zone/3;
				color.red = (zone%3) * 0.5;
				Coord3D pos;
				pos.x = ((Real)i + 0.5f) * PATHFIND_CELL_SIZE_F;
				pos.y = ((Real)j + 0.5f) * PATHFIND_CELL_SIZE_F;
				pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, map[i][j].getLayer() ) + 0.5f;
				addIcon(&pos, PATHFIND_CELL_SIZE_F*0.8f, 500, color);
			}
		}
	}
#endif
	m_nextFrameToCalculateZones = 0xffffffff;
}

/**
 * Update zones where a structure has been added or removed.
 * This can be done by just updating the equivalency arrays, without rezoning the map..
 */
void PathfindZoneManager::oldUpdateZonesForModify(PathfindCell **map, PathfindLayer layers[], const IRegion2D &structureBounds, const IRegion2D &globalBounds )
{

#ifdef DEBUG_QPF
#if defined(DEBUG_LOGGING)
	__int64 startTime64;
	double timeToUpdate=0.0f;
	__int64 endTime64,freq64;
	QueryPerformanceFrequency((LARGE_INTEGER *)&freq64);
	QueryPerformanceCounter((LARGE_INTEGER *)&startTime64);
#endif
#endif
	IRegion2D bounds = structureBounds;
	bounds.hi.x++;
	bounds.hi.y++;
	bounds.hi.updateMin(globalBounds.hi);

	Int xBlock, yBlock;
	for (xBlock = 0; xBlock<m_zoneBlockExtent.x; xBlock++) {
		for (yBlock=0; yBlock<m_zoneBlockExtent.y; yBlock++) {
			IRegion2D blockBounds;
			blockBounds.lo.x = globalBounds.lo.x + xBlock*ZONE_BLOCK_SIZE;
			blockBounds.lo.y = globalBounds.lo.y + yBlock*ZONE_BLOCK_SIZE;
			blockBounds.hi.x = blockBounds.lo.x + ZONE_BLOCK_SIZE - 1; // blockBounds are inclusive.
			blockBounds.hi.y = blockBounds.lo.y + ZONE_BLOCK_SIZE - 1; // blockBounds are inclusive.
			blockBounds.intersectWith(bounds);
			if (blockBounds.lo.x>blockBounds.hi.x || blockBounds.lo.y>blockBounds.hi.y) {
				continue;
			}
			m_zoneBlocks[xBlock][yBlock].setInteractsWithBridge(false);
			Int i, j;
			for( j=blockBounds.lo.y; j<=blockBounds.hi.y; j++ )	{
				for( i=blockBounds.lo.x; i<=blockBounds.hi.x; i++ )	{
					PathfindCell *cell = &map[i][j];
					if (cell->getZone()!=UNINITIALIZED_ZONE) continue;

					if (i>blockBounds.lo.x) {
						if (map[i][j].getType() == map[i-1][j].getType()) {
							cell->setZone(map[i-1][j].getZone());
							if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
						}
					}
					if (j>blockBounds.lo.y) {
						if (cell->getType() == map[i][j-1].getType()) {
							cell->setZone(map[i][j-1].getZone());
							if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
						}
						if (i<blockBounds.hi.x) {
							if (PathfindCell::typesMatch(*cell, map[i+1][j-1]) &&
									PathfindCell::typesMatch(*cell, map[i+1][j])) {
								cell->setZone(map[i+1][j-1].getZone());
								if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
							}
						}
					}
				}
			}
			for( j=blockBounds.hi.y; j>=blockBounds.lo.y; j-- )	{
				for( i=blockBounds.hi.x; i>=blockBounds.lo.x; i-- )	{
					PathfindCell *cell = &map[i][j];
					if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
					if (i<blockBounds.hi.x) {
						if (map[i][j].getType() == map[i+1][j].getType()) {
							cell->setZone(map[i+1][j].getZone());
							if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
						}
					}
					if (j<blockBounds.hi.y) {
						if (cell->getType() == map[i][j+1].getType()) {
							cell->setZone(map[i][j+1].getZone());
							if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
						}
						if (i<blockBounds.hi.x) {
							if (PathfindCell::typesMatch(*cell, map[i+1][j+1]) &&
									PathfindCell::typesMatch(*cell, map[i+1][j])) {
								cell->setZone(map[i+1][j+1].getZone());
								if (cell->getZone()!=UNINITIALIZED_ZONE) continue;
							}
						}
					}
				}
			}
		}
	}
#ifdef DEBUG_QPF
#if defined(DEBUG_LOGGING)
	QueryPerformanceCounter((LARGE_INTEGER *)&endTime64);
	timeToUpdate = ((double)(endTime64-startTime64) / (double)(freq64));
#endif
#endif
#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI==AI_DEBUG_ZONES)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
		RGBColor color;
		memset(&color, 0, sizeof(Color));
		addIcon(nullptr, 0, 0, color);
		Int i, j;
		for( j=0; j<globalBounds.hi.y; j++ )	{
			for( i=0; i<globalBounds.hi.x; i++ )	{
				Int zone = map[i][j].getZone();
				//zone = m_terrainZones[zone];
				zone = m_hierarchicalZones[zone];

				color.blue = (zone%3) * 0.5f;
				zone = zone/3;
				color.green = (zone%3) * 0.5f;
				zone = zone/3;
				color.red = (zone%3) * 0.5;
				Coord3D pos;
				pos.x = ((Real)i + 0.5f) * PATHFIND_CELL_SIZE_F;
				pos.y = ((Real)j + 0.5f) * PATHFIND_CELL_SIZE_F;
				pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, map[i][j].getLayer() ) + 0.5f;
				addIcon(&pos, PATHFIND_CELL_SIZE_F*0.8f, 200, color);
			}
		}
	}
#endif

}

//
// The flags of a block, and the zones as the rest of the game asks for them.
//
Int PathfindZoneManager::blockAt(Int cellX, Int cellY) const
{
	const Int blockX = cellX/ZONE_BLOCK_SIZE;
	const Int blockY = cellY/ZONE_BLOCK_SIZE;
	return blockX<0 || blockX>=m_zoneBlockExtent.x || blockY<0 || blockY>=m_zoneBlockExtent.y ? -1 : blockX*m_zoneBlockExtent.y + blockY;
}

void PathfindZoneManager::clearPassableFlags()
{
	std::fill(m_passable.begin(), m_passable.end(), 0);
}

void PathfindZoneManager::setAllPassable()
{
	std::fill(m_passable.begin(), m_passable.end(), 1);
}

void PathfindZoneManager::setPassable(Int cellX, Int cellY, Bool passable)
{
	const Int block = blockAt(cellX, cellY);
	if (block >= 0)
		m_passable[block] = passable;
}

Bool PathfindZoneManager::isPassable(Int cellX, Int cellY) const
{
	const Int block = blockAt(cellX, cellY);
	return block >= 0 && m_passable[block];
}

Bool PathfindZoneManager::clipIsPassable(Int cellX, Int cellY) const
{
	return isPassable(cellX, cellY);
}

void PathfindZoneManager::setBridge(Int cellX, Int cellY, Bool bridge)
{
	const Int block = blockAt(cellX, cellY); // bridges can be off the playable grid
	if (block >= 0)
		m_blockOfZoneBlocks[block].setInteractsWithBridge(bridge);
}

Bool PathfindZoneManager::interactsWithBridge(Int cellX, Int cellY) const
{
	const Int block = blockAt(cellX, cellY);
	return block >= 0 && (TheRouteMode == ROUTES_OLD ? m_blockOfZoneBlocks[block].getInteractsWithBridge() : m_zones.hasBridge(block));
}

zoneStorageType PathfindZoneManager::getBlockZone(LocomotorSurfaceTypeMask acceptableSurfaces, Bool crusher, Int cellX, Int cellY, PathfindCell **map) const
{
	const Int block = blockAt(cellX, cellY);
	if (block < 0)
		return UNINITIALIZED_ZONE;
	const zoneStorageType zone = map[cellX][cellY].getZone();
	if (TheRouteMode == ROUTES_NEW)
		return m_zones.inBlock(acceptableSurfaces, crusher, zone);
	const zoneStorageType old = m_blockOfZoneBlocks[block].getEffectiveZone(acceptableSurfaces, crusher, zone);
	const zoneStorageType answer = old >= m_maxZone ? UNINITIALIZED_ZONE : old;
	if (TheRouteMode == ROUTES_COMPARED)
		stopIfRoutesDiffer("getBlockZone", answer, m_zones.inBlock(acceptableSurfaces, crusher, zone));
	return answer;
}

zoneStorageType PathfindZoneManager::getEffectiveTerrainZone(zoneStorageType zone) const
{
	if (TheRouteMode == ROUTES_NEW)
		return m_zones.terrain(zone);
	const zoneStorageType old = m_hierarchicalZones[m_terrainZones[zone]];
	if (TheRouteMode == ROUTES_COMPARED)
		stopIfRoutesDiffer("getEffectiveTerrainZone", old, m_zones.terrain(zone));
	return old;
}

zoneStorageType PathfindZoneManager::getEffectiveZone(LocomotorSurfaceTypeMask acceptableSurfaces, Bool crusher, zoneStorageType zone) const
{
	if (TheRouteMode == ROUTES_NEW)
		return m_zones.effective(acceptableSurfaces, crusher, zone);
	const zoneStorageType old = oldGetEffectiveZone(acceptableSurfaces, crusher, zone);
	if (TheRouteMode == ROUTES_COMPARED)
		stopIfRoutesDiffer("getEffectiveZone", old, m_zones.effective(acceptableSurfaces, crusher, zone));
	return old;
}

static std::vector<zoneStorageType> zonesOf(PathfindCell **map, const IRegion2D &bounds)
{
	std::vector<zoneStorageType> zones;
	for (Int x = 0; x <= bounds.hi.x; ++x)
		for (Int y = 0; y <= bounds.hi.y; ++y)
			zones.push_back(map[x][y].getZone());
	return zones;
}

static void setZones(PathfindCell **map, const IRegion2D &bounds, const std::vector<zoneStorageType> &zones)
{
	size_t i = 0;
	for (Int x = 0; x <= bounds.hi.x; ++x)
		for (Int y = 0; y <= bounds.hi.y; ++y)
			map[x][y].setZone(zones[i++]);
}

void PathfindZoneManager::calculateZones( PathfindCell **map, PathfindLayer layers[], const IRegion2D &globalBounds )
{
	if (TheRouteMode != ROUTES_NEW)
		oldCalculateZones(map, layers, globalBounds);
	if (TheRouteMode == ROUTES_OLD)
		return;
	const std::vector<zoneStorageType> old = TheRouteMode == ROUTES_COMPARED ? zonesOf(map, globalBounds) : std::vector<zoneStorageType>();
	Int oldLayerZones[LAYER_LAST + 1];
	for (Int i = 0; i <= LAYER_LAST; ++i)
		oldLayerZones[i] = layers[i].getZone();
	m_zones.calculate(map, layers, globalBounds);
	m_nextFrameToCalculateZones = 0xffffffff;
	if (TheRouteMode != ROUTES_COMPARED)
		return;

	for (Int i = 0; i <= LAYER_LAST; ++i)
		stopIfRoutesDiffer("zone of a layer", oldLayerZones[i], layers[i].getZone());
	stopIfRoutesDiffer("number of zones", m_maxZone, m_zones.count());
	compareZones(map, layers, old, zonesOf(map, globalBounds));
	for (Int zone = 0; zone < m_maxZone; ++zone)
	{
		stopIfRoutesDiffer("terrain zone", m_hierarchicalZones[m_terrainZones[zone]], m_zones.terrain(static_cast<zoneStorageType>(zone)));
		for (LocomotorSurfaceTypeMask surfaces = 0; surfaces < 32; ++surfaces)
			for (Int crusher = 0; crusher < 2; ++crusher)
				stopIfRoutesDiffer("zone table", oldGetEffectiveZone(surfaces, crusher, static_cast<zoneStorageType>(zone)), m_zones.effective(surfaces, crusher, static_cast<zoneStorageType>(zone)));
	}
	for (Int x = 0; x <= globalBounds.hi.x; ++x)
		for (Int y = 0; y <= globalBounds.hi.y; ++y)
			for (LocomotorSurfaceTypeMask surfaces = 0; surfaces < 32; ++surfaces)
				for (Int crusher = 0; crusher < 2; ++crusher)
					getBlockZone(surfaces, crusher, x, y, map);
	static Int calculations = 0;
	if (++calculations % 10 == 0)
		printf("ROUTES compared: %d calculations of zones, the last with %d zones, all the same\n", calculations, m_maxZone);
}

void PathfindZoneManager::updateZonesForModify( PathfindCell **map, PathfindLayer layers[], const IRegion2D &structureBounds, const IRegion2D &globalBounds )
{
	std::vector<zoneStorageType> before, old;
	if (TheRouteMode == ROUTES_COMPARED)
		before = zonesOf(map, globalBounds);
	if (TheRouteMode != ROUTES_NEW)
		oldUpdateZonesForModify(map, layers, structureBounds, globalBounds);
	if (TheRouteMode == ROUTES_OLD)
		return;
	if (TheRouteMode == ROUTES_COMPARED)
	{
		old = zonesOf(map, globalBounds);
		setZones(map, globalBounds, before);
	}
	IRegion2D bounds = structureBounds;
	if (bounds.hi.x < globalBounds.hi.x) ++bounds.hi.x;
	if (bounds.hi.y < globalBounds.hi.y) ++bounds.hi.y;
	m_zones.fillGaps(map, bounds, globalBounds);
	if (TheRouteMode == ROUTES_COMPARED)
		compareZones(map, layers, old, zonesOf(map, globalBounds));
}

void PathfindZoneManager::compareZones(PathfindCell **map, PathfindLayer layers[], const std::vector<zoneStorageType> &oldZones, const std::vector<zoneStorageType> &newZones) const
{
	for (size_t i = 0; i < oldZones.size(); ++i)
		stopIfRoutesDiffer("zone of a cell", oldZones[i], newZones[i]);
	for (Int block = 0; block < m_zoneBlockExtent.x * m_zoneBlockExtent.y; ++block)
		stopIfRoutesDiffer("bridge in a block", m_blockOfZoneBlocks[block].getInteractsWithBridge(), m_zones.hasBridge(block));
}

//
// Return the zone at this location.
//
zoneStorageType PathfindZoneManager::oldGetEffectiveZone( LocomotorSurfaceTypeMask acceptableSurfaces,
																										Bool crusher, zoneStorageType zone) const
{
	//DEBUG_ASSERTCRASH(zone, ("Zone not set"));
	if (zone>m_maxZone) {
		DEBUG_CRASH(("Invalid zone"));
		return (0);
	}
	if (zone>m_maxZone) {
		DEBUG_CRASH(("Invalid zone"));
		return (0);
	}
	if (acceptableSurfaces&LOCOMOTORSURFACE_AIR) return 1; // air is all zone 1.

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_GROUND) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_WATER) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_CLIFF)) {
		// Locomotors can go on ground, water & cliff, so all is zone 1.
		return 1;
	}

	if (crusher) {
		zone = m_crusherZones[zone];
	}

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_GROUND) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_CLIFF)) {
		// Locomotors can go on ground & cliff, so use the ground cliff combiner.
		zone = m_groundCliffZones[zone];
		return zone;
	}

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_GROUND) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_WATER)) {
		// Locomotors can go on ground & water, so use the ground water combiner.
		zone = m_groundWaterZones[zone];
		return zone;
	}

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_GROUND) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_RUBBLE)) {
		// Locomotors can go on ground & rubble, so use the ground rubble combiner.
		zone = m_groundRubbleZones[zone];
		return zone;
	}

	if ( (acceptableSurfaces&LOCOMOTORSURFACE_CLIFF) &&
			(acceptableSurfaces&LOCOMOTORSURFACE_WATER)) {
		// Locomotors can go on ground & cliff, so use the ground cliff combiner.
		DEBUG_CRASH(("Cliff water only locomotor sets not supported yet."));
	}
	zone = m_hierarchicalZones[zone];

	return zone;
}
