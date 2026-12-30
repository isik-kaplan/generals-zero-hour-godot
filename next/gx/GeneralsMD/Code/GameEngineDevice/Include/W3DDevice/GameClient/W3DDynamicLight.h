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

// Coldwake: a light for a while: explosions, police cars, headlights. Derived from EA's W3DDynamicLight.
#pragma once

#include "WWMath/vector3.h"

class W3DDynamicLight
{
public:
	Vector3 at{0, 0, 0}, color{1, 1, 1};
	float inner = 50.0f, outer = 100.0f; // full up to the first, nothing beyond the second

	void setEnabled(bool on) { m_on = on; m_decay = m_grow = 0; }
	bool isEnabled() const { return m_on; }
	void fade(unsigned grow, unsigned decay) // in so many pictures; 0: at once, 0: stays
	{
		m_grow = m_growLeft = grow; m_decay = m_decayLeft = decay;
		m_fullColor = color; m_fullOuter = outer;
	}
	void step() // for each picture
	{
		if (!m_on || (!m_grow && !m_decay)) return;
		float part = 1.0f;
		if (m_growLeft) { --m_growLeft; part = (m_grow - m_growLeft) / (float)m_grow; }
		else if (m_decay)
		{
			if (--m_decayLeft == 0) { m_on = false; return; }
			part = m_decayLeft / (float)m_decay;
		}
		outer = part * m_fullOuter;
		if (outer < inner) outer = inner;
		color = m_fullColor * part;
	}

private:
	bool m_on = true;
	unsigned m_grow = 0, m_growLeft = 0, m_decay = 0, m_decayLeft = 0;
	Vector3 m_fullColor{0, 0, 0};
	float m_fullOuter = 0.0f;
};
