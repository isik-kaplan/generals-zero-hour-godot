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

// Coldwake: tracks on the ground. Derived from EA's W3DTerrainTracks.cpp.
#include "models/tracks.h"
#include "models/store.h"
#include "Common/GlobalData.h"
#include "Common/MapObject.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/ww3d.h"
#include "flat/texture.h"
#include <algorithm>

namespace models
{

Tracks theTracks;

bool Track::place(float x, float y, Vector3 &at, Vector3 &up) const
{
	Coord3D normal;
	const PathfindLayerEnum layer = m_owner ? m_owner->getObject()->getLayer() : LAYER_GROUND;
	const Real height = layer != LAYER_GROUND ? 0.25f + TheTerrainLogic->getLayerHeight(x, y, layer, &normal) : TheTerrainLogic->getGroundHeight(x, y, &normal); // a little above bridges
	at.Set(x, y, height); up.Set(normal.x, normal.y, normal.z);
	return (at - m_last).Length2() >= m_step * m_step;
}

void Track::put(const Vector3 &at, const Vector3 &up, float alpha)
{
	while ((int)m_edges.size() >= std::max(theTracks.m_most, 1)) m_edges.pop_front();
	Vector3 along = at - m_last, side;
	along.Z = 0; along.Normalize();
	Vector3::Cross_Product(along, up, &side);
	const Vector3 half = m_width * 0.5f * side;
	Edge e{{at - half, at + half}, (int)WW3D::Get_Sync_Time(), alpha, (m_count & 1) != 0};
	for (Vector3 &p : e.at) p.Z += 0.2f * MAP_XY_FACTOR; // above the ground
	m_edges.push_back(e);
	m_last = at;
	++m_count;
}

void Track::add(float x, float y)
{
	Vector3 at, up;
	const bool moved = place(x, y, at, up);
	if (!m_begun) { m_last = at; m_begun = m_jumped = m_ended = true; return; }
	m_ended = false;
	if (!moved) return;
	put(at, up, m_jumped || m_edges.size() <= 1 ? 0.0f : 1.0f); // it comes into sight slowly
	m_jumped = false;
}

void Track::end(float x, float y)
{
	if (m_ended) return;
	m_ended = true; m_begun = false;
	if (m_edges.size() == 1) return;
	Vector3 at, up;
	if (place(x, y, at, up)) put(at, up, 0.0f);
	else if (!m_edges.empty()) m_edges.back().alpha = 0.0f;
}

Track *Tracks::begin(RenderObjClass *vehicle, const Drawable *owner, float step, const char *texture)
{
	if (m_free.empty())
	{
		if ((int)m_tracks.size() >= TheGlobalData->m_maxTerrainTracks) return nullptr;
		m_free.emplace_front();
	}
	m_tracks.splice(m_tracks.begin(), m_free, m_free.begin());
	Track &t = m_tracks.front();
	t.restart();
	t.m_owner = owner; t.m_used = true; t.m_step = step;
	t.m_width = MAP_XY_FACTOR * 1.4f;
	if (const int left = vehicle->Get_Bone_Index("TREADFX01")) if (const int right = vehicle->Get_Bone_Index("TREADFX02"))
	{
		const Vector3 from = vehicle->Get_Bone_Transform(left).Get_Translation(), to = vehicle->Get_Bone_Transform(right).Get_Translation();
		t.m_width = (to - from).Length() + 4.0f; // and the width of a tread
	}
	t.m_texture = WW3DAssetManager::Get_Instance()->Get_Texture(texture);
	return &t;
}

void Tracks::update()
{
	const int now = (int)WW3D::Get_Sync_Time();
	for (auto next = m_tracks.begin(); next != m_tracks.end();)
	{
		const auto it = next++;
		Track &t = *it;
		if (!TheGlobalData->m_makeTrackMarks) t.m_begun = false;
		const auto left = [&](const Track::Edge &e) { return std::max(1.0f - (float)(now - e.made) / (float)m_delay, 0.0f); };
		while (!t.m_edges.empty() && left(t.m_edges.front()) == 0.0f) t.m_edges.pop_front();
		for (Track::Edge &e : t.m_edges) if (e.alpha > 0.0f) e.alpha = left(e);
		if (!t.m_edges.empty() || t.m_used) continue;
		REF_PTR_RELEASE(t.m_texture);
		m_free.splice(m_free.begin(), m_tracks, it);
	}
}

void Tracks::clear()
{
	for (Track &t : m_tracks) { REF_PTR_RELEASE(t.m_texture); t.restart(); t.m_owner = nullptr; }
	m_free.splice(m_free.begin(), m_tracks);
}

void Tracks::setDetail()
{
	for (Track &t : m_tracks) t.restart();
	m_most = std::min<int>(TheGlobalData->m_maxTankTrackEdges, 100);
	m_full = TheGlobalData->m_maxTankTrackOpaqueEdges;
	m_delay = TheGlobalData->m_maxTankTrackFadeDelay;
}

}
