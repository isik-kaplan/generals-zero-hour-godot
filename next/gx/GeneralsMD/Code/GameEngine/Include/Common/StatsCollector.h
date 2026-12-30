// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Common/AsciiString.h"

class GameMessage;

class StatsCollector ///< -playStats: every few seconds a line about what the player does, in the folder Stats
{
public:
	void reset(); ///< begins a file
	void update();
	void writeFileEnd();
	void collectMsgStats(const GameMessage *msg);
	void incrementAttackCount() { ++m_now.attacks; }
	void incrementMoveCount() { ++m_now.moves; }
	void startScrollTime();
	void endScrollTime();

private:
	void writeLine(Int seconds);

	AsciiString m_path;
	struct { UnsignedInt builds, moves, attacks, scrolls, scrollTime; } m_now{}; ///< since the last line
	Bool m_isScrolling = FALSE;
	UnsignedInt m_scrollBegin = 0, m_timeCount = 0, m_lastUpdate = 0;
};

extern StatsCollector *TheStatsCollector;
