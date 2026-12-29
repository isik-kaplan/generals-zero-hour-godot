/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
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

#pragma once

#include <deque>

#include "WWMath/vector3.h"
#include "Common/GameType.h"


class W3DScorchInterface
{
public:
	virtual ~W3DScorchInterface() {}

	virtual void clearAllScorches() = 0;
	virtual void addScorch(Vector3 location, Real radius, Scorches type) = 0;
};

class W3DScorch : public W3DScorchInterface
{
public:
	W3DScorch(bool deduplicateScorches);

	virtual void clearAllScorches() override;
	virtual void addScorch(Vector3 location, Real radius, Scorches type) override;

	typedef struct
	{
		Vector3 location;
		Real radius;
		Int scorchType;
	} TScorch;
	const std::deque<TScorch> &getAll() const { return m_scorches; }

private:

	enum
	{
		MAX_SCORCH_MARKS = 500,
		SCORCH_MARKS_IN_TEXTURE = 9,
	};

	Bool isDuplicate(const TScorch& scorch) const;

	std::deque<TScorch> m_scorches;
	Bool m_deduplicateScorches;
};

