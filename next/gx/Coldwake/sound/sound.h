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

// Coldwake: which sound starts, when, how loud, and which one gives way. Replaces the inside of EA's AudioManager, SoundManager and
// MusicManager and of GeneralsX's MiniAudioManager, and decides exactly the same (derived from their code).
//
//   sound_events.cpp   what one sound event is made of: which file, how loud, where, which part comes next
//   sound_rules.cpp    may a sound start, and for whom; volumes, settings, the list of all sounds
//   sound_playing.cpp  what is waiting and playing now
//   sound_device.cpp   files and loudspeakers (miniaudio)
//   sound_log.cpp      the log for tests
//
// ZHE_SOUNDS=<file> writes down every sound that is asked for, starts, changes and ends; the sounds then run on a clock of their own that is the same in every run, and nobody can hear them.
// ZHE_SOUND_DRILL=<number> also asks for all kinds of sounds in a random order that the number decides.
//
// For the match only two things count: getAudioLengthMS (scripts wait that long) and that nothing here touches the random numbers of the game.
#pragma once

#include "Common/AsciiString.h"
#include "Common/GameAudio.h"
#include "Lib/BaseType.h"

class AudioEventRTS;

namespace sound
{
UnsignedInt now(); // milliseconds, for the pauses between sounds

// silent: nobody listens, for example in a program that only calculates. The rules answer, but nothing is played. So it is too when the
// player has switched the sound off, or chose the driver "null" (AudioDriver in Options.ini, or GENERALSX_AUDIO_DRIVER).
AudioManager *create(bool silent);

namespace log
{
extern const bool on;
bool playing(); // the log also wants to see the sounds play, on a device that nobody can hear
void line(const char *format, ...);
void step();                                         // before a round of the sound system: does the exercises
void listener(Coord3D &at);                          // moves the ear about, so that fights far from the camera are heard too
void asked(const AudioEventRTS &event, AudioHandle answer);
void began(const char *how, AudioEventRTS &event, const AsciiString &file, Real volume, Real x, Real y, Real z, Real nearest, Real farthest);
void ended(AudioEventRTS &event);
bool completed(const AsciiString &track, Int passes, Int wanted); // writes down when a script hears that a piece was played often enough
void state(AudioHandle handle, Real volume, Real x, Real y, Real z); // of every sound that plays, once in a round
void roundEnds(const float *mixed, size_t values);                   // and what would be heard
}
}
