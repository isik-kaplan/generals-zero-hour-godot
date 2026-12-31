// SPDX-License-Identifier: GPL-3.0-or-later
// What scripts are told about the camera of a match, reckoned from their own orders, in steps of the script engine. The view must not be
// asked: the player at this computer ends a camera movement with the mouse, and a program without a picture has none. The answer decides
// what scripts do, which must be the same on all computers of a match and in its replay. Asked from rules 13 on.
#pragma once
#include "GameLogic/GameLogic.h"
#include "GameNetwork/SimulationRules.h"
#include <algorithm>

class ScriptClock
{
public:
	void turn( Real milliseconds, Real hold = 0 ) { m_turn = m_now + std::max(steps(milliseconds), 1) + steps(hold); m_travel = 0; }
	void travel( Real milliseconds ) { m_travel = m_now + steps(milliseconds) + 1; m_turn = 0; }
	void zoom( Real milliseconds ) { m_zoom = m_now + std::max(steps(milliseconds), 1); }
	void pitch( Real milliseconds ) { m_pitch = m_now + std::max(steps(milliseconds), 1); }
	void zoomWithMovement() { if (moves()) m_zoom = std::max(m_turn, m_travel); }
	void pitchWithMovement() { if (moves()) m_pitch = std::max(m_turn, m_travel); }
	void jump() { m_turn = m_travel = 0; }
	void stop() { m_turn = m_travel = m_zoom = m_pitch = 0; }
	void follow( ObjectID id ) { m_follows = id; }
	void freezeTime() { m_frozen = TRUE; }

	/// Once in every update of the script engine, also while time is frozen.
	void step()
	{
		const Bool moved = moves();
		++m_now;
		if (m_follows != INVALID_ID && !TheGameLogic->findObjectByID(m_follows))
			m_follows = INVALID_ID;
		if (m_follows != INVALID_ID)
			m_travel = 0;
		if (moved && !moves())
			m_frozen = FALSE;
	}

	Bool isFinished() const { return m_now >= std::max(std::max(m_turn, m_travel), std::max(m_zoom, m_pitch)); }
	Bool isTimeFrozen() const { return m_frozen && !isFinished(); }

private:
	/// The numbers come from a map. What does not fit into an Int becomes something else on every kind of processor, so not beyond a day.
	static Int steps( Real milliseconds ) { return milliseconds > 0 ? Int(Int(std::min(milliseconds, 86400000.0f)) / MSEC_PER_LOGICFRAME_REAL) : 0; }
	Bool moves() const { return m_now < std::max(m_turn, m_travel); }

	Int m_now = 0;
	Int m_turn = 0, m_travel = 0, m_zoom = 0, m_pitch = 0; ///< the step at which it is over
	ObjectID m_follows = INVALID_ID;
	Bool m_frozen = FALSE;
};

inline ScriptClock TheScriptClock;
