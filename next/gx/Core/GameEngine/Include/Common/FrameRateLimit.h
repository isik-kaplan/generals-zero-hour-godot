// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Common/GameCommon.h"

class FrameRateLimit ///< waits between pictures
{
public:
	FrameRateLimit() { reset(); }
	Real wait(UnsignedInt maxFps); ///< until the next picture is due. Returns the seconds since the last one
	void reset();                  ///< counts from now, after something that took long

private:
	Int64 m_start; ///< when the last picture was due, in nanoseconds
};

enum FpsValueChange { FpsValueChange_Increase, FpsValueChange_Decrease };

/// The steps for the limit of pictures. The mouse is looked at once for each picture, so a low limit makes it feel slow; the speed of the game does not depend on it.
struct RenderFpsPreset
{
	enum : UnsignedInt { UncappedFpsValue = 1000000 };
	static UnsignedInt changeFpsValue(UnsignedInt value, FpsValueChange change);
};

struct LogicTimeScaleFpsPreset ///< the steps for the speed of the game
{
	enum : UnsignedInt { MinFpsValue = 5, StepFpsValue = 5 };
	static UnsignedInt changeFpsValue(UnsignedInt value, FpsValueChange change);
};
