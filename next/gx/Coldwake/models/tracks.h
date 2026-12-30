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

// Coldwake: what tanks and trucks leave on the ground: strips that fade. Derived from EA's W3DTerrainTracks.
#pragma once

#include "WWMath/vector2.h"
#include "WWMath/vector3.h"
#include <deque>
#include <list>

class Drawable;
class RenderObjClass;
class TextureClass;

namespace models
{

class Track
{
public:
	void add(float x, float y); // the vehicle is here now
	void end(float x, float y); // it goes on somewhere else, for example after a time in the fog
	void jumped() { m_jumped = true; } // it was in the air
	void leave() { m_used = false; m_owner = nullptr; } // the vehicle is gone; the track stays until it has faded

private:
	friend class Tracks;
	struct Edge { Vector3 at[2]; int made; float alpha; bool odd; };
	bool place(float x, float y, Vector3 &at, Vector3 &up) const; // true: far enough from the last edge
	void put(const Vector3 &at, const Vector3 &up, float alpha);
	void restart() { m_edges.clear(); m_begun = false; m_ended = true; m_count = 0; }

	std::deque<Edge> m_edges; // the oldest first
	TextureClass *m_texture = nullptr;
	const Drawable *m_owner = nullptr;
	Vector3 m_last{0, 1, 2.25f};
	float m_width = 0.0f, m_step = 0.0f;
	int m_count = 0; // of all edges ever, the picture is turned at every other one
	bool m_begun = false, m_ended = true, m_jumped = false, m_used = false;
};

class Tracks
{
public:
	Track *begin(RenderObjClass *vehicle, const Drawable *owner, float step, const char *texture); // null: enough vehicles have one
	void update(); // before each picture
	void clear();
	void setDetail(); // the player changed it; also once at the start

	// edge(texture, two points, two places in the texture, alpha, first of its track) for all of them
	template <class F> void each(F edge) const
	{
		for (const Track &t : m_tracks) if (t.m_edges.size() > 1 && t.m_texture) for (size_t i = 0; i < t.m_edges.size(); ++i)
		{
			const Track::Edge &e = t.m_edges[i];
			const int after = (int)(t.m_edges.size() - i); // long tracks fade at their end
			const float fade = after - 1 >= m_full ? 1.0f - (float)(after - m_full) / (m_most - m_full) : 1.0f;
			const float y = e.odd ? 0.0f : 1.0f;
			const Vector2 in[2] = {Vector2(0, y), Vector2(1, y)};
			edge(t.m_texture, e.at, in, e.alpha * fade, i == 0);
		}
	}

private:
	friend class Track;
	std::list<Track> m_tracks, m_free; // the newest first; a vehicle may still know one of the free ones
	int m_most = 0, m_full = 0, m_delay = 1; // edges of a track, how many of them are not faded, milliseconds until an edge is gone
};
extern Tracks theTracks;

}
