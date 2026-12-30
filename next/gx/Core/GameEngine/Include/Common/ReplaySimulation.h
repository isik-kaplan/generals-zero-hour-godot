// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class ReplaySimulation ///< playing replays one after another went with the old program (match_test does it now); the score screen still asks
{
public:
	static void stop() {}
	static UnsignedInt getCurrentReplayIndex() { return 0; }
	static UnsignedInt getReplayCount() { return 0; }
};
