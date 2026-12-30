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
#include "models/material.h"
#include "WW3D2/ww3d.h"
#include "WWLib/INI.h"
#include "WWLib/RANDOM.h"
#include "WWLib/XSTRAW.h"
#include "WWMath/wwmath.h"

namespace models
{
static Random4Class s_random;

static float randomAngle()
{
	const float angle = 2 * WWMATH_PI * s_random.Get_Float();
	s_random.Get_Float(); s_random.Get_Float(); // EA also took a middle here, which nothing draws
	return angle;
}

std::unique_ptr<Motion> Motion::make(Kind kind, const std::string &settings)
{
	if (kind == NONE || kind == SILHOUETTE || kind > GRID_WORLD_REFLECTION) return nullptr;
	INIClass ini;
	std::string text = "[Args]\n" + settings;
	if (!settings.empty()) { BufferStraw straw((void *)text.c_str(), (int)text.size() + 1); ini.Load(straw); }
	const auto number = [&ini](const char *name, float otherwise) { return ini.Get_Float("Args", name, otherwise); };
	const auto pair = [&number](const char *u, const char *v, float otherwise) { return Vector2(number(u, otherwise), number(v, otherwise)); };

	std::unique_ptr<Motion> m(new Motion);
	m->m_kind = kind;
	if (kind != GRID && kind != EDGE) m->m_scale = pair("UScale", "VScale", 1.0f);
	switch (kind)
	{
		case LINEAR: case SCREEN: case BUMP:
			m->m_speed = pair("UPerSec", "VPerSec", 0.0f) * -0.001f;
			m->m_start = pair("UOffset", "VOffset", 0.0f);
			m->m_clamp = ini.Get_Bool("Args", "ClampFix", false);
			break;
		case GRID:
		{
			const float rate = number("FPS", 1.0f);
			m->m_gridBits = ini.Get_Int("Args", "Log2Width", 1);
			m->m_frames = ini.Get_Int("Args", "Last", 0);
			const unsigned width = 1 << m->m_gridBits;
			if (m->m_frames == 0) m->m_frames = width * width;
			m->m_first = (unsigned)ini.Get_Int("Args", "Offset", 0) % m->m_frames;
			m->m_direction = rate == 0.0f ? 0 : rate < 0.0f ? -1 : 1;
			if (rate != 0.0f) m->m_frameTime = (unsigned)(1000.0f / fabs(rate));
			if (m->m_frameTime == 0) m->m_frameTime = 1; // EA divided by zero above 1000 pictures a second
			break;
		}
		case ROTATE: m->m_rate = 2 * WWMATH_PI * number("Speed", 0.1f) / 1000.0f; break;
		case SINE:
			m->m_waves[0].Set(number("UAmp", 1.0f), number("UFreq", 1.0f), number("UPhase", 0.0f));
			m->m_waves[1].Set(number("VAmp", 1.0f), number("VFreq", 1.0f), number("VPhase", 0.0f));
			break;
		case STEP:
			m->m_speed = pair("UStep", "VStep", 0.0f);
			m->m_rate = number("SPS", 0.0f) / 1000.0f;
			m->m_clamp = ini.Get_Bool("Args", "ClampFix", false);
			break;
		case ZIGZAG:
			m->m_speed.Set(number("UPerSec", 0.0f) / 1000.0f, number("VPerSec", 0.0f) / 1000.0f);
			m->m_rate = fabsf(number("Period", 0.0f) * 1000.0f);
			break;
		case RANDOM: m->m_rate = number("FPS", 0.0f) / 1000.0f; break;
		default: break;
	}
	m->begin();
	return m;
}

std::unique_ptr<Motion> Motion::copy() const
{
	std::unique_ptr<Motion> m(new Motion(*this));
	m->begin();
	return m;
}

void Motion::begin()
{
	m_time = WW3D::Get_Sync_Time();
	m_offset = m_start;
	m_angle = m_kind == RANDOM ? randomAngle() : 0.0f;
	m_rest = 0.0f; m_wait = 0;
	m_frame = m_direction < 0 ? m_frames - 1 - m_first : m_first;
}

void Motion::put(const Vector2 &offset)
{
	m_time = WW3D::Get_Sync_Time();
	m_offset = offset;
}

// A texture that repeats needs only the fraction, one that does not repeat stops at its edge.
void Motion::keepNear(Vector2 &offset) const
{
	if (!m_clamp) { offset.X = offset.X - WWMath::Floorf(offset.X); offset.Y = offset.Y - WWMath::Floorf(offset.Y); }
	else { offset.X = WWMath::Clamp(offset.X, -m_scale.X, m_scale.X); offset.Y = WWMath::Clamp(offset.Y, -m_scale.Y, m_scale.Y); }
}

Motion::Place Motion::now()
{
	const unsigned time = WW3D::Get_Sync_Time(), passed = time - m_time;
	m_time = time;
	Place at = {m_scale, Vector2(0.0f, 0.0f)};
	switch (m_kind)
	{
		case LINEAR: case SCREEN: case BUMP:
			m_offset.X = m_offset.X + m_speed.X * (float)passed;
			m_offset.Y = m_offset.Y + m_speed.Y * (float)passed;
			keepNear(m_offset);
			at.offset = m_offset;
			break;
		case GRID:
		{
			m_wait += passed;
			const int frame = (int)(((int)m_frame + (int)(m_wait / m_frameTime) * m_direction) % m_frames);
			m_frame = frame < 0 ? m_frames + frame : (unsigned)frame;
			m_wait %= m_frameTime;
			const unsigned mask = (1u << m_gridBits) - 1;
			const float cell = 1.0f / (float)(1 << m_gridBits);
			at.offset.Set((m_frame & mask) * cell, ((m_frame >> m_gridBits) & mask) * cell);
			break;
		}
		case ROTATE:
			m_angle += m_rate * passed;
			m_angle = fmodf(m_angle, 2 * WWMATH_PI);
			if (m_angle < 0.0f) m_angle += 2 * WWMATH_PI;
			at.scale *= cosf(m_angle); // the drawing side knows no turned textures
			break;
		case SINE:
			m_angle += passed * (float)(2 * WWMATH_PI / 1000.0f);
			for (int i = 0; i < 2; ++i) at.offset[i] = m_waves[i].X * sin(m_waves[i].Y * m_angle + m_waves[i].Z * WWMATH_PI);
			break;
		case STEP:
		{
			m_rest += passed;
			const int steps = (int)(m_rate * m_rest);
			if (steps != 0) { m_offset += m_speed * steps; m_rest -= steps / m_rate; }
			keepNear(m_offset);
			at.offset = m_offset;
			break;
		}
		case ZIGZAG:
			m_rest += passed;
			if (m_rate > 0.0f)
			{
				m_rest -= (int)(m_rest / m_rate) * m_rate;
				at.offset = m_speed * (m_rest > 0.5f * m_rate ? m_rate - m_rest : m_rest);
			}
			break;
		case RANDOM:
			m_rest += passed;
			if (m_rate != 0.0f)
				if (const int pictures = (int)(m_rest * m_rate)) { m_angle = randomAngle(); m_rest -= pictures / m_rate; }
			at.scale *= cosf(m_angle);
			break;
		case EDGE: at.scale.Set(0.0f, 0.0f); break;
		default: break;
	}
	return at;
}

Material::Material(const Material &from) : RefCountClass(from), ambient(from.ambient), diffuse(from.diffuse), emissive(from.emissive), opacity(from.opacity),
	lit(from.lit), ambientFromMesh(from.ambientFromMesh), diffuseFromMesh(from.diffuseFromMesh)
{
	for (int i = 0; i < 2; ++i) if (from.motion[i]) motion[i] = from.motion[i]->copy();
}
}
