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

// Coldwake: the chains and wheels of vehicles.
#include "models/wheels.h"
#include "Common/GameAudio.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "WWMath/wwmath.h"
#include "WW3D2/ww3d.h"
#include "models/material.h"
#include "models/mesh_model.h"
#include <algorithm>

namespace models
{
static ParticleSystem *effect(ParticleSystemID id) { return TheParticleSystemManager->findParticleSystem(id); }

static void toss(ParticleSystemID &id)
{
	if (ParticleSystem *system = effect(id))
	{
		system->attachToObject(nullptr);
		system->destroy();
	}
	id = INVALID_PARTICLE_SYSTEM_ID;
}

static void run(ParticleSystemID id, Bool on)
{
	ParticleSystem *system = effect(id);
	if (!system) return;
	if (on) system->start();
	else system->stop();
}

static ParticleSystem *make(const AsciiString &name)
{
	ParticleSystem *system = TheParticleSystemManager->createParticleSystem(TheParticleSystemManager->findTemplate(name));
	if (system) system->setSaveable(FALSE); // it is made again after loading
	return system;
}

const FieldParse *TreadSettings::fields()
{
	static const FieldParse table[] =
	{
		{ "TreadDebrisLeft", INI::parseAsciiString, nullptr, offsetof(TreadSettings, debris[0]) },
		{ "TreadDebrisRight", INI::parseAsciiString, nullptr, offsetof(TreadSettings, debris[1]) },
		{ "TreadAnimationRate", INI::parseVelocityReal, nullptr, offsetof(TreadSettings, rate) },
		{ "TreadPivotSpeedFraction", INI::parseReal, nullptr, offsetof(TreadSettings, pivotBelow) },
		{ "TreadDriveSpeedFraction", INI::parseReal, nullptr, offsetof(TreadSettings, driveAbove) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	return table;
}

Treads::~Treads()
{
	for (ParticleSystemID &id : m_debris) toss(id);
	while (m_count) m_treads[--m_count].mesh->Release_Ref();
}

void Treads::stop()
{
	for (ParticleSystemID id : m_debris) run(id, FALSE);
}

// Meshes named TREADS... whose texture moves; from now on it moves with the vehicle.
void Treads::find(RenderObjClass *model, const TreadSettings &settings)
{
	while (m_count) m_treads[--m_count].mesh->Release_Ref();
	if (!model || settings.rate == 0.0f) return;
	for (Int i = 0; i < model->Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *mesh = model->Get_Sub_Object(i);
		if (!mesh) continue;
		const char *name = mesh->Class_ID() == RenderObjClass::CLASSID_MESH && mesh->Get_Name() ? strchr(mesh->Get_Name(), '.') : nullptr;
		MaterialInfoClass *materials = name && _strnicmp(name + 1, "TREADS", 6) == 0 ? mesh->Get_Material_Info() : nullptr;
		for (Int j = 0; materials && j < materials->Vertex_Material_Count() && m_count < (Int)ARRAY_SIZE(m_treads); ++j)
		{
			Motion *motion = materials->Peek_Vertex_Material(j)->motion[0].get();
			if (!motion || motion->kind() != Motion::LINEAR) continue;
			motion->stop();
			Tread &tread = m_treads[m_count++];
			const int side = tolower((unsigned char)name[7]);
			tread.side = side == 'l' ? LEFT : side == 'r' ? RIGHT : MIDDLE;
			tread.slide.customUVOffset = Vector2(0, 0);
			tread.mesh = mesh;
			mesh->Add_Ref();
			mesh->Set_User_Data(&tread.slide);
		}
		if (materials) materials->Release_Ref();
		mesh->Release_Ref();
	}
}

void Treads::draw(const TreadSettings &settings, const Drawable *drawable, const Object *object, PhysicsBehavior *physics, Bool hidden, Bool pivots)
{
	const Coord3D *velocity = physics->getVelocity();
	Real speed = velocity->x * velocity->x + velocity->y * velocity->y; // over the ground
	const Bool throws = speed > 0.00001f && !hidden;
	speed = (Real)sqrt(speed) / logicRateFromBaseRate(1.0f); // the numbers below are meant for 30 steps a second
	Coord3D strength;
	strength.x = strength.y = std::min(0.5f * speed + 0.1f, 1.0f);
	strength.z = std::min(speed + 0.1f, 1.0f);
	for (Int i = 0; i < 2; ++i)
	{
		// only made now: when a game is loaded, the particles come after the vehicles
		if (m_debris[i] == INVALID_PARTICLE_SYSTEM_ID)
			if (ParticleSystem *system = make(settings.debris[i]))
			{
				system->attachToDrawable(drawable);
				m_debris[i] = system->getSystemID();
			}
		run(m_debris[i], throws);
		if (ParticleSystem *system = effect(m_debris[i]))
		{
			system->setVelocityMultiplier(&strength);
			system->setBurstCountMultiplier(strength.z);
		}
	}

	const AIUpdateInterface *ai = object->getAIUpdateInterface();
	if (!m_count || !ai) return;
	const Real fast = physics->getVelocityMagnitude() / const_cast<AIUpdateInterface *>(ai)->getCurLocomotorSpeed();
	const PhysicsTurningType turn = physics->getTurning();
	const Real rate = settings.rate * WW3D::Get_Sync_Steps();
	Real left, right;
	if (pivots && turn != TURN_NONE && fast < settings.pivotBelow)
	{
		Coord3D direction;
		object->getUnitDirectionVector2D(direction);
		const Bool turned = fabs(1.0f - (direction.x * m_direction.x + direction.y * m_direction.y)) > 0.00001f;
		m_direction = direction;
		if (!turned) return;
		left = turn == TURN_NEGATIVE ? -rate : rate;
		right = -left;
	}
	else if (physics->isMotive() && fast >= settings.driveAbove) left = right = -rate; // the same for all speeds: anything else looks odd when it slides sideways
	else return;
	for (Int i = 0; i < m_count; ++i)
	{
		Tread &tread = m_treads[i];
		const Real at = left != right && tread.side == MIDDLE ? 0.0f : tread.slide.customUVOffset.X + (tread.side == RIGHT ? right : left);
		tread.slide.customUVOffset.Set(at - WWMath::Floorf(at), 0);
	}
}

const FieldParse *WheelSettings::fields()
{
	static const FieldParse table[] =
	{
		{ "Dust", INI::parseAsciiString, nullptr, offsetof(WheelSettings, effects[DUST]) },
		{ "DirtSpray", INI::parseAsciiString, nullptr, offsetof(WheelSettings, effects[DIRT]) },
		{ "PowerslideSpray", INI::parseAsciiString, nullptr, offsetof(WheelSettings, effects[POWERSLIDE]) },
		{ "LeftFrontTireBone", INI::parseAsciiString, nullptr, offsetof(WheelSettings, bones[FRONT][0]) },
		{ "RightFrontTireBone", INI::parseAsciiString, nullptr, offsetof(WheelSettings, bones[FRONT][1]) },
		{ "LeftRearTireBone", INI::parseAsciiString, nullptr, offsetof(WheelSettings, bones[REAR][0]) },
		{ "RightRearTireBone", INI::parseAsciiString, nullptr, offsetof(WheelSettings, bones[REAR][1]) },
		{ "MidLeftFrontTireBone", INI::parseAsciiString, nullptr, offsetof(WheelSettings, bones[MID_FRONT][0]) },
		{ "MidRightFrontTireBone", INI::parseAsciiString, nullptr, offsetof(WheelSettings, bones[MID_FRONT][1]) },
		{ "MidLeftRearTireBone", INI::parseAsciiString, nullptr, offsetof(WheelSettings, bones[MID_REAR][0]) },
		{ "MidRightRearTireBone", INI::parseAsciiString, nullptr, offsetof(WheelSettings, bones[MID_REAR][1]) },
		{ "MidLeftMidTireBone", INI::parseAsciiString, nullptr, offsetof(WheelSettings, bones[MID_MID][0]) },
		{ "MidRightMidTireBone", INI::parseAsciiString, nullptr, offsetof(WheelSettings, bones[MID_MID][1]) },
		{ "TireRotationMultiplier", INI::parseReal, nullptr, offsetof(WheelSettings, turning) },
		{ "PowerslideRotationAddition", INI::parseReal, nullptr, offsetof(WheelSettings, powerslideTurning) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	return table;
}

Wheels::Wheels(const Thing *thing)
{
	std::fill(std::begin(m_effects), std::end(m_effects), INVALID_PARTICLE_SYSTEM_ID);
	if (const AudioEventRTS *sound = thing->getTemplate()->getPerUnitSound("TruckLandingSound")) m_landingSound = *sound;
	if (const AudioEventRTS *sound = thing->getTemplate()->getPerUnitSound("TruckPowerslideSound")) m_slidingSound = *sound;
}

void Wheels::find(RenderObjClass *model, const WheelSettings &settings, Bool pairsOnly)
{
	for (Int axle = 0; axle < WheelSettings::AXLES; ++axle)
	{
		const AsciiString *names = settings.bones[axle];
		Int *bones = m_bones[axle];
		const Bool pair = pairsOnly || axle >= WheelSettings::MID_FRONT;
		bones[0] = model && !names[0].isEmpty() ? model->Get_Bone_Index(names[0].str()) : 0;
		bones[1] = model && !(pair ? names[0] : names[1]).isEmpty() ? model->Get_Bone_Index(names[1].str()) : 0;
		if (pair && !bones[1]) bones[0] = 0;
	}
}

void Wheels::makeEffects(const WheelSettings &settings, const Drawable *drawable)
{
	if (drawable->isDrawableEffectivelyHidden()) return;
	for (Int i = 0; i < WheelSettings::EFFECTS; ++i)
	{
		if (m_effects[i] != INVALID_PARTICLE_SYSTEM_ID) continue;
		ParticleSystem *system = make(settings.effects[i]);
		if (!system) continue;
		system->attachToObject(drawable->getObject());
		m_effects[i] = system->getSystemID();
	}
}

void Wheels::tossEffects()
{
	for (ParticleSystemID &id : m_effects) toss(id);
}

void Wheels::startEffects(Bool on)
{
	run(m_effects[WheelSettings::DUST], on);
	run(m_effects[WheelSettings::DIRT], on);
	if (!on) run(m_effects[WheelSettings::POWERSLIDE], FALSE);
}

void Wheels::draw(const WheelSettings &settings, RenderObjClass *model, Drawable *drawable, Object *object, PhysicsBehavior *physics)
{
	Real speed = physics->getVelocityMagnitude();
	const TWheelInfo *info = drawable->getWheelInfo(); // not every vehicle has it
	if (m_bones[WheelSettings::FRONT][0] || m_bones[WheelSettings::REAR][0])
	{
		Real sliding = logicRateFromBaseRate(settings.powerslideTurning) * m_sliding;
		const AIUpdateInterface *ai = object->getAI();
		const Locomotor *moves = ai ? ai->getCurLocomotor() : nullptr;
		if (moves && moves->isMovingBackwards())
		{
			speed = -speed;
			sliding = -sliding;
		}
		m_front = WWMath::Normalize_Angle(m_front + settings.turning * speed * WW3D::Get_Sync_Steps());
		m_rear = WWMath::Normalize_Angle(m_rear + settings.turning * (speed + sliding) * WW3D::Get_Sync_Steps());
		for (Int axle = 0; info && axle < WheelSettings::AXLES; ++axle)
		{
			if (!m_bones[axle][0]) continue;
			const Bool steers = axle == WheelSettings::FRONT || axle == WheelSettings::MID_FRONT;
			for (Int side = 0; side < 2; ++side)
			{
				Matrix3D turned(1);
				if (steers)
				{
					turned.Adjust_Z_Translation(side ? info->m_frontRightHeightOffset : info->m_frontLeftHeightOffset);
					turned.Rotate_Z(info->m_wheelAngle);
					turned.Rotate_Y(m_front);
				}
				else
				{
					turned.Rotate_Y(m_rear);
					turned.Adjust_Z_Translation(side ? info->m_rearRightHeightOffset : info->m_rearLeftHeightOffset);
				}
				model->Capture_Bone(m_bones[axle][side]);
				model->Control_Bone(m_bones[axle][side], turned);
			}
		}
	}

	const Real perStep = logicRateFromBaseRate(1.0f);
	speed /= perStep; // the numbers below are meant for 30 steps a second
	const Bool slidBefore = m_sliding;
	m_sliding = FALSE;
	makeEffects(settings, drawable); // also if it was hidden until now
	const Bool drives = physics->isMotive() && !object->isSignificantlyAboveTerrain();
	startEffects(drives);
	if (drives)
	{
		if (ParticleSystem *dust = effect(m_effects[WheelSettings::DUST]))
		{
			const Real most = 2.0f;
			if (info && info->m_framesAirborne > 3)
			{
				dust->setSizeMultiplier(std::min<Real>(1 + info->m_framesAirborne / 16, 2.0f) * most);
				dust->trigger();
				m_landingSound.setObjectID(object->getID());
				TheAudio->addAudioEvent(&m_landingSound);
			}
			else dust->setSizeMultiplier(std::min(speed, most));
		}
		if (effect(m_effects[WheelSettings::POWERSLIDE]))
		{
			m_sliding = physics->getTurning() != TURN_NONE;
			run(m_effects[WheelSettings::POWERSLIDE], m_sliding);
		}
		const Coord3D *velocity = physics->getVelocity();
		Coord3D gain = *physics->getAcceleration();
		gain.z = 0; // without gravity
		if (gain.length() <= 0.01f * perStep * perStep || gain.x * velocity->x + gain.y * velocity->y < 0) run(m_effects[WheelSettings::DIRT], FALSE);
	}

	if (!slidBefore && m_sliding)
	{
		m_slidingSound.setObjectID(object->getID());
		m_slidingSound.setPlayingHandle(TheAudio->addAudioEvent(&m_slidingSound));
	}
	else if (slidBefore && !m_sliding) TheAudio->removeAudioEvent(m_slidingSound.getPlayingHandle());
}
}
