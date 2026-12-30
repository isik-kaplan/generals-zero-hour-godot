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

// Coldwake: the chains and wheels of vehicles, with the dust and dirt that they throw up. From EA's W3DTankDraw, W3DTruckDraw and W3DTankTruckDraw, which each had their own.
#pragma once

#include "Common/AudioEventRTS.h"
#include "Common/INI.h"
#include "Common/SimulationValue.h"
#include "GameClient/ParticleSys.h"
#include "WW3D2/rendobj.h"

class Drawable;
class Object;
class PhysicsBehavior;
class Thing;

namespace models
{
// What the game's files say about chains.
struct TreadSettings
{
	AsciiString debris[2];                 // left, right
	SimulationRateValue<Real> rate{0.0f};  // of the texture, for each second
	Real pivotBelow = 0.6f;                // of the vehicle's speed: slower than that they turn against each other in curves
	Real driveAbove = 0.3f;                // slower than that they stand still
	static const FieldParse *fields();
};

class Treads
{
public:
	~Treads();
	void find(RenderObjClass *model, const TreadSettings &settings); // in a new model
	void draw(const TreadSettings &settings, const Drawable *drawable, const Object *object, PhysicsBehavior *physics, Bool hidden, Bool pivots);
	void stop(); // throwing dirt

private:
	enum Side { LEFT, RIGHT, MIDDLE };
	struct Tread { RenderObjClass *mesh; Side side; RenderObjClass::Material_Override slide; };

	Tread m_treads[4];
	Int m_count = 0;
	ParticleSystemID m_debris[2] = {INVALID_PARTICLE_SYSTEM_ID, INVALID_PARTICLE_SYSTEM_ID};
	Coord3D m_direction = {1.0f, 0.0f, 0.0f}; // when they moved against each other last
};

// What the game's files say about wheels.
struct WheelSettings
{
	enum { DUST, DIRT, POWERSLIDE, EFFECTS };
	enum { FRONT, REAR, MID_FRONT, MID_REAR, MID_MID, AXLES };
	AsciiString effects[EFFECTS];
	AsciiString bones[AXLES][2]; // left, right
	Real turning = 0.0f, powerslideTurning = 0.0f;
	static const FieldParse *fields();
};

class Wheels
{
public:
	explicit Wheels(const Thing *thing);
	~Wheels() { tossEffects(); }
	void find(RenderObjClass *model, const WheelSettings &settings, Bool pairsOnly); // pairsOnly: an axle without its right wheel does not turn
	void draw(const WheelSettings &settings, RenderObjClass *model, Drawable *drawable, Object *object, PhysicsBehavior *physics);
	void makeEffects(const WheelSettings &settings, const Drawable *drawable);
	void tossEffects();
	void startEffects(Bool on);

private:
	Int m_bones[WheelSettings::AXLES][2] = {}; // 0: none
	Real m_front = 0.0f, m_rear = 0.0f;        // how far they have turned
	Bool m_sliding = FALSE;
	ParticleSystemID m_effects[WheelSettings::EFFECTS];
	AudioEventRTS m_landingSound, m_slidingSound;
};
}
