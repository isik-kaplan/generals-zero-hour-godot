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

// What is waiting and playing now. One round for every picture: the requests in the order in which they came, then the sounds that play, then
// the music that fades away.

#include "PreRTS.h"
#include "sound/sound_system.h"

#include "Common/GameCommon.h"
#include "Common/HostApp.h"
#include "GameClient/VideoPlayer.h"
#include "GameLogic/FPUControl.h"
#include <algorithm>

namespace sound
{
void System::update()
{
	ScopedFPUGuard guard;
	if (log::on) log::step();
	moveEar();
	if (m_silent) return;
	m_device.listen(m_ear, m_looksTo);
	doRequests();
	doPlaying();
	doFading();
	if (log::on)
		for (Voices *list : {&m_playing, &m_fading})
			for (Playing &p : *list)
			{
				Real x, y, z;
				p.voice->place(x, y, z);
				log::state(p.event->getPlayingHandle(), p.voice->volume(), x, y, z);
			}
	m_device.roundEnds();
}

// --- requests ---

void System::ask(Request r)
{
	if (m_silent) return;
	if (getSimulationRate() == 60)
	{
		r.since = now();
		if (r.event && r.event->getDelay() > 0.0f) r.checkAgain = true;
	}
	m_requests.push_back(std::move(r));
}

// Some sounds begin with a pause.
bool System::isDue(Request &r)
{
	if (!r.event) return true;
	const Real pause = r.event->getDelay();
	if (getSimulationRate() == 60)
	{
		if (pause <= 0.0f || (Real)(now() - r.since) >= pause) { r.event->decrementDelay(pause); return true; }
	}
	else
	{
		if (pause < MSEC_PER_LOGICFRAME_REAL) return true;
		r.event->decrementDelay(MSEC_PER_LOGICFRAME_REAL);
	}
	r.checkAgain = true;
	return false;
}

void System::doRequests()
{
	for (auto it = m_requests.begin(); it != m_requests.end();)
	{
		if (!isDue(*it)) { ++it; continue; }
		if (!it->event) stop(it->stop);
		else
		{
			getInfoForAudioEvent(it->event.Peek());
			// Only sounds of the type WORLD and nothing else are looked at again. EA compared the type with the wrong list of names, but that is what is heard.
			if (it->repeats || !it->checkAgain || it->event->getAudioEventInfo()->m_type != ST_WORLD || mayStart(*it->event.Peek())) begin(it->event);
		}
		it = m_requests.erase(it);
	}
}

// --- starting ---

void System::begin(const Event &event)
{
	const AudioEventInfo *info = event->getAudioEventInfo();
	if (!info) return;
	AsciiString file = event->getFilename();
	if (info->m_soundType == AT_SoundEffect && event->getNextPlayPortion() == PP_Attack)
	{
		if (event->getAttackFilename().isEmpty()) event->setNextPlayPortion(PP_Sound);
		else file = event->getAttackFilename();
	}
	if (const AudioHandle gives = event->getHandleToKill())
		for (auto it = m_playing.begin(); it != m_playing.end(); ++it)
			if (it->event->getPlayingHandle() == gives) { drop(m_playing, it); break; }

	Playing p;
	p.event = event;
	p.kind = kindOf(*event.Peek());
	p.file = file;
	p.voice = m_device.load(file, p.kind);
	if (!p.voice) { over(*event.Peek()); return; }
	if (p.kind == SPEECH && event->getUninterruptible())
	{
		dropAll([](const Playing &o) { return o.kind == SPEECH; });
		m_speechHasPriority = true;
	}
	if (p.kind == MUSIC) p.voice->repeat();
	if (p.kind == PLACED) place(p);
	p.voice->setVolume(loudness(p));

	static const bool print = getenv("ZHE_SOUND_LOG") != nullptr;
	if (print) fprintf(stderr, "SOUND %s volume %.2f\n", file.str(), p.voice->volume());
	if (log::on) logBegin("starts", p);
	++TheHostApp.soundsStarted;
	if (p.voice->start()) m_playing.push_back(std::move(p));
	else over(*event.Peek());
}

void System::friend_forcePlayAudioEventRTS(const AudioEventRTS *asked)
{
	ScopedFPUGuard guard;
	if (m_silent) return;
	getInfoForAudioEvent(asked);
	if (asked->getAudioEventInfo() && isSwitchedOn(*asked->getAudioEventInfo())) begin(prepare(*asked, asked->getPlayingHandle()));
}

void System::place(Playing &p)
{
	const AudioEventInfo &info = *p.event->getAudioEventInfo();
	if (info.m_type & ST_GLOBAL) p.voice->setRange((Real)m_settings.m_globalMinRange, (Real)m_settings.m_globalMaxRange);
	else p.voice->setRange(info.m_minDistance, info.m_maxDistance);
	if (const Coord3D *at = p.event->getCurrentPosition()) p.voice->setPlace(*at);
}

Real System::loudness(const Playing &p) const { return m_levels[p.kind].now * (p.event->getVolume() * p.event->getVolumeShift()); }

void System::logBegin(const char *how, Playing &p) const
{
	Real x, y, z, nearest, farthest;
	p.voice->place(x, y, z);
	p.voice->range(nearest, farthest);
	log::began(how, *p.event.Peek(), p.file, p.voice->volume(), x, y, z, nearest, farthest);
}

// --- while they play ---

void System::doPlaying()
{
	for (auto it = m_playing.begin(); it != m_playing.end();)
	{
		Playing &p = *it;
		if (p.ending || p.voice->broken()) { it = drop(m_playing, it); continue; }
		if (!p.paused && !p.voice->plays()) // this part is over
		{
			if (goesOn(p)) ++it; else it = drop(m_playing, it);
			continue;
		}
		if (m_levelsChanged) p.voice->setVolume(loudness(p));
		if (p.kind == PLACED && p.event->isPositionalAudio())
			if (const Coord3D *at = p.event->getCurrentPosition()) p.voice->setPlace(*at);
		++it;
	}
	if (m_levelsChanged)
	{
		m_levelsChanged = false;
		if (TheVideoPlayer) TheVideoPlayer->setVolume(m_levels[SPEECH].now); // films do not come through here
	}
}

// A sound can have a beginning (attack), a middle that repeats, and an end (decay).
bool System::goesOn(Playing &p)
{
	AudioEventRTS &event = *p.event.Peek();
	const AudioEventInfo *info = event.getAudioEventInfo();
	if (!info) return false;
	if (p.kind != FLAT && p.kind != PLACED) return false;
	if (info->m_control & AC_LOOP)
	{
		if (event.getNextPlayPortion() == PP_Attack) { event.setNextPlayPortion(PP_Sound); return playPart(p); }
		if (event.getNextPlayPortion() == PP_Sound)
		{
			event.decreaseLoopCount();
			if (repeat(p)) return true;
		}
	}
	event.advanceNextPlayPortion();
	return event.getNextPlayPortion() != PP_Done && playPart(p);
}

bool System::repeat(Playing &p)
{
	if (!p.event->hasMoreLoops()) return false;
	p.event->generateFilename();
	if (p.event->getDelay() <= (Real)MSEC_PER_SECOND / BaseFps) return playPart(p);
	p.ending = true; // after a pause
	Request r;
	r.event = p.event;
	r.repeats = true;
	ask(std::move(r));
	return true;
}

bool System::playPart(Playing &p)
{
	const PortionToPlay part = p.event->getNextPlayPortion();
	const AsciiString file = part == PP_Attack ? p.event->getAttackFilename() : part == PP_Decay ? p.event->getDecayFilename() : p.event->getFilename();
	if (file.isEmpty()) return false;
	if (file == p.file)
	{
		p.voice->rewind();
		if (p.kind == PLACED && p.event->isPositionalAudio())
			if (const Coord3D *at = p.event->getCurrentPosition()) p.voice->setPlace(*at);
	}
	else
	{
		std::unique_ptr<Voice> voice = m_device.load(file, p.kind);
		if (!voice) return false;
		p.voice = std::move(voice);
		p.file = file;
		if (p.kind == PLACED) place(p);
	}
	p.voice->setVolume(loudness(p));
	if (log::on) logBegin("goes on", p);
	return p.voice->start();
}

void System::doFading()
{
	const Int rounds = m_settings.m_fadeAudioFrames;
	for (auto it = m_fading.begin(); it != m_fading.end();)
	{
		if (it->faded >= rounds) { it = drop(m_fading, it); continue; }
		++it->faded;
		it->voice->setVolume(loudness(*it) * (1.0f - 1.0f * it->faded / rounds));
		++it;
	}
}

// --- stopping ---

// The sound is over, or could not even begin.
void System::over(AudioEventRTS &event)
{
	const AudioEventInfo *info = event.getAudioEventInfo();
	if (info && info->m_soundType == AT_Streaming && event.getUninterruptible()) m_speechHasPriority = false;
	if (log::on) log::ended(event);
}

System::Voices::iterator System::drop(Voices &from, Voices::iterator it)
{
	over(*it->event.Peek());
	return from.erase(it);
}

// Takes effect in the next round, after what was asked for before.
void System::removeAudioEvent(AudioHandle handle)
{
	if (handle != AHSV_StopTheMusic && handle != AHSV_StopTheMusicFade && handle < AHSV_FirstHandle) return;
	Request r;
	r.stop = handle;
	ask(std::move(r));
}

void System::stop(AudioHandle handle)
{
	if (handle == AHSV_StopTheMusic || handle == AHSV_StopTheMusicFade) { stopMusic(handle == AHSV_StopTheMusicFade); return; }
	for (Playing &p : m_playing)
		if (p.event->getPlayingHandle() == handle) p.ending = true;
	m_requests.remove_if([handle](const Request &r) { return r.repeats && r.event->getPlayingHandle() == handle; });
}

void System::stopMusic(bool fade)
{
	for (auto it = m_playing.begin(); it != m_playing.end(); ++it)
	{
		if (it->kind != MUSIC) continue;
		if (fade) m_fading.splice(m_fading.end(), m_playing, it); else drop(m_playing, it);
		return;
	}
}

// Units that are loaded from a saved game call this with 0, and then the first waiting sound goes, whichever it is. So did the old code.
void System::killAudioEventImmediately(AudioHandle handle)
{
	ScopedFPUGuard guard;
	for (auto it = m_requests.begin(); it != m_requests.end(); ++it)
		if (it->event && (handle == AHSV_Error || (it->repeats && it->event->getPlayingHandle() == handle))) { m_requests.erase(it); return; }
	for (auto it = m_playing.begin(); it != m_playing.end(); ++it)
		if (it->event->getPlayingHandle() == handle) { drop(m_playing, it); return; }
}

void System::removeAudioEvent(AsciiString name)
{
	ScopedFPUGuard guard;
	dropAll([&name](const Playing &p) { return p.event->getEventName() == name; });
}

void System::removeDisabledEvents()
{
	ScopedFPUGuard guard;
	dropAll([](const Playing &p) { return p.event->getVolume() == 0.0f; });
}

void System::stopAudio(AudioAffect which)
{
	for (Playing &p : m_playing)
		if (which & (1 << p.kind)) p.ending = true;
}

// Only what plays or waits now. What starts afterwards, such as the buttons of the pause menu, is heard.
void System::pauseAudio(AudioAffect which)
{
	ScopedFPUGuard guard;
	for (Playing &p : m_playing)
		if ((which & (1 << p.kind)) && !p.paused && p.voice->plays())
		{
			p.voice->pause();
			p.paused = true;
		}
	m_requests.remove_if([which](const Request &r) { return r.event && r.event->getAudioEventInfo() && (which & (1 << kindOf(*r.event.Peek()))); });
}

void System::resumeAudio(AudioAffect which)
{
	ScopedFPUGuard guard;
	for (Playing &p : m_playing)
		if ((which & (1 << p.kind)) && p.paused)
		{
			p.voice->start();
			p.paused = false;
		}
}

// --- questions ---

// Without a device the answer is always yes, as before. It must not decide anything in the match.
Bool System::isCurrentlyPlaying(AudioHandle handle)
{
	if (m_silent) return TRUE;
	for (const Playing &p : m_playing)
		if (p.event->getPlayingHandle() == handle) return TRUE;
	for (const Request &r : m_requests)
		if (r.event && r.event->getPlayingHandle() == handle) return TRUE;
	return FALSE;
}

Bool System::isMusicPlaying() const
{
	for (const Playing &p : m_playing)
		if (p.kind == MUSIC && !p.paused && !p.ending && p.voice->plays()) return TRUE;
	return FALSE;
}

// Scripts put silence after a piece this way. It depends on what this computer plays, so in a match it may decide about music only.
Bool System::hasMusicTrackCompleted(const AsciiString &name, Int times) const
{
	for (const Playing &p : m_playing)
		if (p.kind == MUSIC && !p.ending && p.event->getEventName() == name) // also while it is paused, as in EA's player
			 return log::completed(name, p.voice->passes(), times);
	return FALSE;
}

AsciiString System::changeTrack(Int by)
{
	if (m_silent) return AsciiString();
	AsciiString name;
	for (const Playing &p : m_playing)
		if (p.kind == MUSIC) name = p.event->getEventName();
	removeAudioEvent(AHSV_StopTheMusic);
	const Int count = (Int)m_tracks.size(), at = (Int)(std::find(m_tracks.begin(), m_tracks.end(), name) - m_tracks.begin());
	if (count == 0) name.clear();
	else if (at == count) name = by > 0 ? m_tracks.front() : m_tracks.back(); // none of them was playing
	else name = m_tracks[(at + by + count) % count];
	const AudioEventRTS track(name);
	addAudioEvent(&track);
	return name;
}
}
