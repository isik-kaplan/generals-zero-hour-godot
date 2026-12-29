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

// Coldwake: for the log of the sounds (ZHE_SOUNDS) the mixer has no loudspeakers and no thread. Each round of the game mixes a 60th of a second,
// so sounds end at the same step in every run, and what would be heard can be compared. Used by the old and the new code.
#pragma once

#include "MiniAudioMusicStream.h"
#include "sound/sound.h"
#include <chrono>
#include <miniaudio.h>
#include <thread>
#include <vector>

namespace sound
{
namespace mixer
{
inline void configure(ma_engine_config &config)
{
	if (!log::playing()) return;
	config.noDevice = MA_TRUE;
	config.channels = 2;
	config.sampleRate = 48000;
}

inline void roundEnds(ma_engine &engine, const std::vector<GeneralsX::Audio::Miniaudio::MiniAudioMusicStream *> &music)
{
	if (!log::playing()) return;
	float mixed[800 * 2] = {};
	// Music is read by a thread of its own: wait until it is far enough, else the mix would depend on the computer's load.
	for (auto *m : music)
		for (int i = 0; i < 2000 && !m->failed() && ma_pcm_rb_available_read(static_cast<ma_pcm_rb *>(m->source())) < 4000; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
	ma_engine_read_pcm_frames(&engine, mixed, 800, nullptr);
	log::roundEnds(mixed, 800 * 2);
}
}
}
