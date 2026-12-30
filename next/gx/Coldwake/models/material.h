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

// Coldwake: the material of a part of a model, and how its textures move. Derived from EA's vertmaterial.cpp and mapper.cpp.
#pragma once

#include "WWLib/refcount.h"
#include "WWMath/vector2.h"
#include "WWMath/vector3.h"
#include <memory>
#include <string>

namespace models
{
// Where a texture lies on a part, when that is not simply where the file says.
class Motion
{
public:
	enum Kind { // numbered as in the files
		NONE, REFLECTION, NORMAL, SCREEN, LINEAR, SILHOUETTE, SCALE, GRID, ROTATE, SINE, STEP, ZIGZAG, WORLD_NORMAL, WORLD_REFLECTION,
		GRID_NORMAL, GRID_REFLECTION, RANDOM, EDGE, BUMP, GRID_WORLD_NORMAL, GRID_WORLD_REFLECTION
	};
	struct Place { Vector2 scale, offset; };

	static std::unique_ptr<Motion> make(Kind kind, const std::string &settings); // none for a texture that lies as the file says
	std::unique_ptr<Motion> copy() const;                                         // it begins anew

	Kind kind() const { return m_kind; }
	bool slides() const { return m_kind == LINEAR || m_kind == GRID || m_kind == SINE || m_kind == STEP || m_kind == ZIGZAG; }
	Place now();                                                                  // moves on to the present
	void stop() { m_speed.Set(0.0f, 0.0f); }
	void put(const Vector2 &offset);                                              // the treads of tanks are moved by the tank

private:
	Motion() {}
	void begin();
	void keepNear(Vector2 &offset) const;

	Kind m_kind = NONE;
	bool m_clamp = false;
	Vector2 m_scale{1.0f, 1.0f}, m_start{0.0f, 0.0f}, m_speed{0.0f, 0.0f}; // speed: for each millisecond, or for each step
	Vector3 m_waves[2];                                                    // height, frequency, phase
	float m_rate = 0.0f;                                                   // steps, pictures or radians in a millisecond; how long a zigzag takes
	int m_direction = 0;
	unsigned m_gridBits = 0, m_frames = 0, m_first = 0, m_frameTime = 1;

	unsigned m_time = 0, m_frame = 0, m_wait = 0; // the present state
	Vector2 m_offset{0.0f, 0.0f};
	float m_angle = 0.0f, m_rest = 0.0f;
};

class Material : public RefCountClass
{
public:
	Material() {}
	Material(const Material &from);
	Material &operator=(const Material &) = delete;

	bool moves() const { return motion[0] || motion[1]; }

	Vector3 ambient, diffuse, emissive;
	float opacity = 1.0f;
	bool lit = false, ambientFromMesh = false, diffuseFromMesh = false; // from the mesh: its points have colors of their own
	std::unique_ptr<Motion> motion[2];                                  // of the two layers
};
}
