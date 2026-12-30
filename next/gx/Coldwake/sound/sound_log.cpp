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

// The log of all sounds, for comparing two versions of the code. See sound.h.

#include "PreRTS.h"
#include "sound/sound.h"

#include "Common/AudioAffect.h"
#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/AudioSettings.h"
#include "Common/HostApp.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

#include <algorithm>
#include <cstdarg>
#include <map>
#include <vector>

#ifdef _WIN32
#include <mmsystem.h>
#endif

namespace sound
{
namespace log
{
static FILE *const s_file = getenv("ZHE_SOUNDS") ? fopen(getenv("ZHE_SOUNDS"), "w") : nullptr;
const bool on = s_file != nullptr;
static UnsignedInt s_round = 0;
static uint64_t s_hash = 1469598103934665603ull;
static UnsignedInt s_begun = 0, s_ended = 0, s_states = 0, s_asked = 0;
struct Seen { Real volume, x, y, z; UnsignedInt round; };
static std::map<AudioHandle, Seen> s_seen; // what was last written about a sound that plays

bool playing() { return on && TheHostApp.runsUi; }

static void mix(const void *data, size_t size)
{
	for (size_t i = 0; i < size; ++i) s_hash = (s_hash ^ ((const unsigned char *)data)[i]) * 1099511628211ull;
}

void line(const char *format, ...)
{
	if (!on) return;
	fprintf(s_file, "%u/%u ", s_round, TheGameLogic ? TheGameLogic->getFrame() : 0);
	va_list values;
	va_start(values, format);
	vfprintf(s_file, format, values);
	va_end(values);
	fputc('\n', s_file);
}

void asked(const AudioEventRTS &event, AudioHandle answer)
{
	++s_asked;
	if (answer != AHSV_NoSound || !event.getEventName().isEmpty()) line("asked %s -> %u", event.getEventName().str(), answer);
}

void began(const char *how, AudioEventRTS &event, const AsciiString &file, Real volume, Real x, Real y, Real z, Real nearest, Real farthest)
{
	++s_begun;
	const AudioHandle handle = event.getPlayingHandle();
	s_seen[handle] = {volume, x, y, z, s_round};
	line("%s %u %s %s volume %.9g at %.9g %.9g %.9g range %g %g pitch %.9g pause %.9g instead of %u", how, handle, event.getEventName().str(), file.str(), volume, x, y, z,
		nearest, farthest, event.getPitchShift(), event.getDelay(), event.getHandleToKill());
}

void ended(AudioEventRTS &event)
{
	++s_ended;
	s_seen.erase(event.getPlayingHandle());
	line("ends %u %s", event.getPlayingHandle(), event.getEventName().str());
}

bool completed(const AsciiString &track, Int passes, Int wanted)
{
	if (on && passes >= wanted) line("completed %s %d times, a script waited for %d", track.str(), passes, wanted);
	return passes >= wanted;
}

// Every value goes into the hash; a line of its own when the volume changed, and for places at most twice a second.
void state(AudioHandle handle, Real volume, Real x, Real y, Real z)
{
	const Real values[] = {volume, x, y, z};
	mix(&handle, sizeof handle); mix(values, sizeof values);
	++s_states;
	Seen &seen = s_seen[handle];
	const bool moved = seen.x != x || seen.y != y || seen.z != z;
	if (seen.volume == volume && !(moved && s_round - seen.round >= 30)) return;
	seen = {volume, x, y, z, s_round};
	line("changes %u volume %.9g at %.9g %.9g %.9g", handle, volume, x, y, z);
}

void roundEnds(const float *mixed, size_t values)
{
	mix(mixed, values * sizeof *mixed);
	if (s_round % 60) return;
	float loudest = 0.0f;
	for (size_t i = 0; i < values; ++i) loudest = std::max(loudest, fabsf(mixed[i]));
	line("sum %016llx loudest %.4f, so far %u asked, %u begun, %u ended, %u looked at", (unsigned long long)s_hash, loudest, s_asked, s_begun, s_ended, s_states);
	fflush(s_file);
}

void listener(Coord3D &at) // visits a unit for five seconds, then the next one
{
	if (!TheGameLogic || !TheGameLogic->isInGame()) { mix(&at, sizeof at); return; }
	static const bool stay = getenv("ZHE_SOUND_STAY") != nullptr;
	const UnsignedInt visit = s_round / 300;
	if (!stay && visit % 3 != 0) // every third visit is to where the player looks
	{
		static UnsignedInt last = 0;
		static Coord3D place = {};
		if (visit != last)
		{
			last = visit;
			std::vector<const Object *> all;
			for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				if (o->isKindOf(KINDOF_INFANTRY) || o->isKindOf(KINDOF_VEHICLE)) all.push_back(o);
			place = at;
			if (!all.empty()) place = *all[visit * 7919u % all.size()]->getPosition();
		}
		at = place;
	}
	mix(&at, sizeof at);
}

// --- the exercises ---

static uint32_t s_random = 0;
static uint32_t draw(uint32_t below) { s_random = s_random * 1664525u + 1013904223u; return (s_random >> 8) % below; }

static void exercise()
{
	static std::vector<AudioEventInfo *> sounds, speech, music;
	static std::vector<const AudioEventInfo *> interrupting, pausing;
	static AudioEventRTS recent[48];
	if (sounds.empty())
	{
		TheAudio->findAllAudioEventsOfType(AT_SoundEffect, sounds);
		TheAudio->findAllAudioEventsOfType(AT_Streaming, speech);
		TheAudio->findAllAudioEventsOfType(AT_Music, music);
		for (auto *list : {&sounds, &speech, &music})
			std::sort(list->begin(), list->end(), [](const AudioEventInfo *a, const AudioEventInfo *b) { return a->m_audioName.compare(b->m_audioName) < 0; });
		// In the game's data no sound that repeats after a pause has the type WORLD alone, for which there is a rule of its own: make some.
		for (AudioEventInfo *i : sounds)
			if ((i->m_control & AC_LOOP) && i->m_delayMax > 40.0f) { pausing.push_back(i); if (pausing.size() % 2) i->m_type = ST_WORLD; }
		line("exercises with %zu sounds, %zu speeches, %zu pieces of music", sounds.size(), speech.size(), music.size());
	}
	static const AudioAffect kinds[] = {AudioAffect_Music, AudioAffect_Sound, AudioAffect_Sound3D, AudioAffect_Speech, AudioAffect_All, (AudioAffect)(AudioAffect_All & ~AudioAffect_Music)};
	AudioEventRTS &one = recent[draw(48)];
	const uint32_t what = draw(1000);
	if (what < 450) // a new sound; often one of the last few again, so that limits count
	{
		static uint32_t next = 0;
		const uint32_t k = draw(20);
		const std::vector<AudioEventInfo *> &from = k == 0 && !music.empty() ? music : k < 3 && !speech.empty() ? speech : sounds;
		if (from.empty()) return;
		if (interrupting.empty()) for (const AudioEventInfo *i : sounds) if (i->m_control & AC_INTERRUPT) interrupting.push_back(i);
		const AudioEventInfo &info = draw(6) == 0 && !pausing.empty() ? *pausing[draw(pausing.size())] : draw(5) == 0 && !interrupting.empty() ? *interrupting[draw(interrupting.size())] : *from[draw(3) ? next++ % from.size() : draw(8) * 97 % from.size()];
		std::vector<const Object *> nearby;
		if (TheGameLogic->isInGame())
			for (const Object *o = TheGameLogic->getFirstObject(); o && nearby.size() < 400; o = o->getNextObject()) nearby.push_back(o);
		const uint32_t owner = draw(4);
		AudioEventRTS event(info.m_audioName);
		if (owner == 1 && !nearby.empty()) event.setObjectID(nearby[draw(nearby.size())]->getID());
		else if (owner == 2 && !nearby.empty() && nearby[nearby.size() / 2]->getDrawable()) event.setDrawableID(nearby[nearby.size() / 2]->getDrawable()->getID());
		else if (owner == 3 || nearby.empty())
		{
			Coord3D at = *TheAudio->getListenerPosition();
			const Real reach = std::min(info.m_maxDistance, 3000.0f) * 1.2f;
			at.x += reach * ((Real)draw(201) - 100.0f) / 100.0f; at.y += reach * ((Real)draw(201) - 100.0f) / 140.0f;
			if (draw(4) == 0) { at = *TheAudio->getListenerPosition(); at.x += info.m_maxDistance * (0.999f + (Real)draw(21) * 0.0001f); } // at the very edge
			event.setPosition(&at);
		}
		event.setPlayerIndex(draw(3) ? ThePlayerList->getLocalPlayer()->getPlayerIndex() : (Int)draw(8));
		event.setIsLogicalAudio(draw(6) == 0);
		event.setUninterruptible(info.m_soundType == AT_Streaming && draw(8) == 0);
		if (draw(10) == 0) event.setVolume((Real)draw(120) / 100.0f);
		if (draw(12) == 0) { TheAudio->friend_forcePlayAudioEventRTS(&event); return; }
		one = event;
		for (Int times = draw(6) ? 1 : std::min(info.m_limit + 2, 9); times-- > 0;) one.setPlayingHandle(TheAudio->addAudioEvent(&one)); // now and then more than allowed
	}
	else if (what < 560) TheAudio->removeAudioEvent(one.getPlayingHandle());
	else if (what < 590) TheAudio->killAudioEventImmediately(draw(5) ? one.getPlayingHandle() : 0);
	else if (what < 680) 
	{
		line("still %u: %d, music %d", one.getPlayingHandle(), TheAudio->isCurrentlyPlaying(one.getPlayingHandle()), TheAudio->isMusicPlaying());
		for (const AudioEventInfo *i : music) for (Int times = 0; times < 3; ++times) TheAudio->hasMusicTrackCompleted(i->m_audioName, times); // writes a line for every yes
	}
	else if (what < 700) TheAudio->removeAudioEvent(draw(2) ? AHSV_StopTheMusic : AHSV_StopTheMusicFade);
	else if (what < 708) TheAudio->nextMusicTrack();
	else if (what < 716) TheAudio->prevMusicTrack();
	else if (what < 740) TheAudio->setAudioEventVolumeOverride(one.getEventName(), draw(3) ? (Real)draw(100) / 100.0f : -1.0f);
	else if (what < 745) TheAudio->setAudioEventVolumeOverride(AsciiString(), -1.0f);
	else if (what < 755) TheAudio->setAudioEventEnabled(one.getEventName(), draw(2));
	else if (what < 760) TheAudio->removeDisabledEvents();
	else if (what < 770) TheAudio->removeAudioEvent(one.getEventName());
	else if (what < 780) TheAudio->pauseAudio(kinds[draw(6)]);
	else if (what < 800) TheAudio->resumeAudio(kinds[draw(3) ? 4 : draw(6)]);
	else if (what < 803) TheAudio->stopAudio(kinds[draw(6)]);
	else if (what < 825) TheAudio->setVolume((Real)draw(101) / 100.0f, (AudioAffect)(kinds[draw(6)] | (draw(2) ? AudioAffect_SystemSetting : 0)));
	else if (what < 830) TheAudio->setOn(FALSE, kinds[draw(4)]);
	else if (what < 850) TheAudio->setOn(TRUE, AudioAffect_All);
	else if (what < 860 && one.getAudioEventInfo()) line("%s takes %.9g ms", one.getEventName().str(), TheAudio->getAudioLengthMS(&one));
	else if (what == 990 && draw(4) == 0) TheAudio->reset();
	else if (what == 991) for (int i = 0; i < 4; ++i) line("volume %d is %.9g, on %d", i, TheAudio->getVolume(kinds[i]), TheAudio->isOn(kinds[i]));
}

static void settings()
{
	const AudioSettings &s = *TheAudio->getAudioSettings();
	line("settings %s %s %s %s %s", s.m_audioRoot.str(), s.m_soundsFolder.str(), s.m_musicFolder.str(), s.m_streamingFolder.str(), s.m_soundsExtension.str());
	line("settings %d %d %d %d %d %d %d %d %u %u %d %g", s.m_useDigital, s.m_useMidi, s.m_outputRate, s.m_outputBits, s.m_outputChannels, s.m_sampleCount2D, s.m_sampleCount3D, s.m_streamCount,
		s.m_defaultSpeakerType2D, s.m_defaultSpeakerType3D, s.m_use3DSoundRangeVolumeFade, s.m_3DSoundRangeVolumeFadeExponent);
	line("settings %d %d %d %d %u %.9g %.9g", s.m_globalMinRange, s.m_globalMaxRange, (Int)s.m_drawableAmbientFrames, (Int)s.m_fadeAudioFrames, s.m_maxCacheSize, s.m_minVolume, s.m_relative2DVolume);
	line("settings %.9g %.9g %.9g %.9g %.9g", s.m_defaultSoundVolume, s.m_default3DSoundVolume, s.m_defaultSpeechVolume, s.m_defaultMusicVolume, s.m_defaultMoneyTransactionVolume);
	line("settings %.9g %.9g %.9g %.9g %.9g %d", s.m_preferredSoundVolume, s.m_preferred3DSoundVolume, s.m_preferredSpeechVolume, s.m_preferredMusicVolume, s.m_preferredMoneyTransactionVolume, s.m_playAudioInBackground);
	line("settings %.9g %.9g %.9g %.9g %.9g", s.m_microphoneDesiredHeightAboveTerrain, s.m_microphoneMaxPercentageBetweenGroundAndCamera, s.m_zoomMinDistance, s.m_zoomMaxDistance, s.m_zoomSoundVolumePercentageAmount);
	for (const AsciiString &p : s.m_preferred3DProvider) line("settings %s", p.str());
}

void step()
{
	if (s_round++ == 0) settings();
	static const char *const lengths = getenv("ZHE_SOUND_LENGTHS"); // a file with names of sounds: how long would scripts wait for them?
	if (lengths && s_round == 60)
		if (FILE *names = fopen(lengths, "r"))
		{
			char name[256];
			while (fscanf(names, "%255s", name) == 1)
			{
				const AudioEventRTS event{AsciiString(name)};
				line("%s takes %.9g ms", name, TheAudio->getAudioLengthMS(&event));
			}
			fclose(names);
		}
	static const char *const drill = getenv("ZHE_SOUND_DRILL");
	if (!drill) return;
	if (s_random == 0) s_random = atoi(drill) * 2654435761u + 1;
	if (s_round > 60) for (int i = 0; i < 2; ++i) exercise();
}
}

UnsignedInt now() { return log::on ? (UnsignedInt)((uint64_t)log::s_round * 1000 / 60) : timeGetTime(); }
}
