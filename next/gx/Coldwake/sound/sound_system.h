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

// Coldwake: the sound system behind TheAudio, see sound.h.
#pragma once

#include "Common/AudioAffect.h"
#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/AudioSettings.h"
#include "Common/GameAudio.h"
#include "Common/MiscAudio.h"
#include "sound/sound.h"
#include "sound/sound_device.h"

#include <list>
#include <memory>
#include <unordered_map>
#include <vector>

namespace sound
{
typedef RefCountPtr<DynamicAudioEventRTS> Event;

class System : public AudioManager
{
public:
	explicit System(bool silent);
	~System() override;

	void init() override;
	void reset() override;
	void update() override;

	// starting and stopping
	AudioHandle addAudioEvent(const AudioEventRTS *event) override;
	void removeAudioEvent(AudioHandle handle) override;
	void removeAudioEvent(AsciiString name) override;
	void killAudioEventImmediately(AudioHandle handle) override;
	void friend_forcePlayAudioEventRTS(const AudioEventRTS *event) override;
	void stopAudio(AudioAffect which) override;
	void pauseAudio(AudioAffect which) override;
	void resumeAudio(AudioAffect which) override;
	Bool isCurrentlyPlaying(AudioHandle handle) override;

	// music
	void addTrackName(const AsciiString &name) override { m_tracks.push_back(name); }
	AsciiString nextMusicTrack() override { return changeTrack(1); }
	AsciiString prevMusicTrack() override { return changeTrack(-1); }
	Bool isMusicPlaying() const override;
	Bool hasMusicTrackCompleted(const AsciiString &name, Int times) const override;
	Bool isMusicAlreadyLoaded() const override;

	// volumes
	Bool isOn(AudioAffect which) const override { return m_levels[first(which)].on; }
	void setOn(Bool on, AudioAffect which) override;
	void setVolume(Real volume, AudioAffect which) override;
	Real getVolume(AudioAffect which) override { return m_levels[first(which)].now; }
	void setAudioEventEnabled(AsciiString name, Bool enable) override { setAudioEventVolumeOverride(name, enable ? -1.0f : 0.0f); }
	void setAudioEventVolumeOverride(AsciiString name, Real volume) override;
	void removeDisabledEvents() override;
	const Coord3D *getListenerPosition() const override { return &m_ear; }

	// the list of all sounds
	void getInfoForAudioEvent(const AudioEventRTS *event) const override;
	Bool isValidAudioEvent(const AudioEventRTS *event) const override;
	AudioEventInfo *newAudioEventInfo(AsciiString name) override;
	void addAudioEventInfo(AudioEventInfo *info) override;
	AudioEventInfo *findAudioEventInfo(AsciiString name) const override;
	void findAllAudioEventsOfType(AudioType type, std::vector<AudioEventInfo *> &found) override;
	Real getAudioLengthMS(const AudioEventRTS *event) override;
	const AudioEventRTS *getValidSilentAudioEvent() const override { return &m_nothing; }

	// settings
	const AudioSettings *getAudioSettings() const override { return &m_settings; }
	AudioSettings *friend_getAudioSettings() override { return &m_settings; }
	const MiscAudio *getMiscAudio() const override { return &m_misc; }
	MiscAudio *friend_getMiscAudio() override { return &m_misc; }
	const FieldParse *getFieldParseTable() const override;
	UnsignedInt translateSpeakerTypeToUnsignedInt(const AsciiString &name) override;
	AsciiString translateUnsignedIntToSpeakerType(UnsignedInt type) override;

	// films
	void *getHandleForBink() override { return m_device.movie(); }
	void releaseHandleForBink() override { m_device.movieEnds(); }
	GeneralsX::Audio::IAudioStream *getVideoAudioStream() override { return m_device.movie(); }

private:
	struct Playing
	{
		Event event;
		std::unique_ptr<Voice> voice;
		Kind kind;
		AsciiString file;     // that the voice plays now
		bool ending = false;  // goes at the next round
		bool paused = false;
		Int faded = 0;        // for how many rounds
	};
	typedef std::list<Playing> Voices; // in the order in which they began. The order decides which of several gives way
	struct Request
	{
		Event event;                     // to play it,
		AudioHandle stop = AHSV_Error;   // or to stop this one
		UnsignedInt since = 0;
		bool checkAgain = false;         // it had to wait: may it still start?
		bool repeats = false;            // the next round of a sound that already plays
	};
	struct Level { Real chosen = 0.0f, script = 1.0f, now = 0.0f; Bool on = TRUE; }; // by the player, by the mission, and both together

	// sound_rules.cpp
	static int first(AudioAffect which);
	static Kind kindOf(const AudioEventRTS &event);
	AudioHandle decide(const AudioEventRTS &event);
	bool isSwitchedOn(const AudioEventInfo &info) const;
	bool concernsMe(const AudioEventRTS &event) const;
	Event prepare(const AudioEventRTS &event, AudioHandle handle) const;
	void overrideVolume(AudioEventRTS &event) const;
	bool mayStart(AudioEventRTS &event) const;
	bool isHeard(AudioEventRTS &event) const;
	bool tooMany(AudioEventRTS &event) const;
	bool hasFreeVoice(Kind kind) const;
	bool findLesser(AudioEventRTS &event) const;
	void moveEar();
	void change(Level &level, Real now);

	// sound_playing.cpp
	void ask(Request request);
	bool isDue(Request &request);
	void doRequests();
	void doPlaying();
	void doFading();
	void begin(const Event &event);
	void stop(AudioHandle handle);
	void stopMusic(bool fade);
	bool goesOn(Playing &p);
	bool repeat(Playing &p);
	bool playPart(Playing &p);
	void place(Playing &p);
	Real loudness(const Playing &p) const;
	void logBegin(const char *how, Playing &p) const;
	void over(AudioEventRTS &event);
	Voices::iterator drop(Voices &from, Voices::iterator it);
	template <class T> void dropAll(T which);
	AsciiString changeTrack(Int by);

	const bool m_silent;
	Device m_device;
	Voices m_playing, m_fading;
	std::list<Request> m_requests;
	Level m_levels[KINDS];
	bool m_levelsChanged = false;
	bool m_speechHasPriority = false; // a speech that nothing may interrupt
	AudioHandle m_nextHandle = AHSV_FirstHandle;
	Coord3D m_ear, m_looksTo;
	std::vector<std::pair<AsciiString, Real>> m_overrides; // volumes that missions gave to single sounds
	std::vector<AsciiString> m_tracks;
	std::unordered_map<AsciiString, AudioEventInfo *, rts::hash<AsciiString>, rts::equal_to<AsciiString>> m_infos;
	AudioSettings m_settings;
	MiscAudio m_misc;
	AudioEventRTS m_nothing;
};

template <class T> void System::dropAll(T which)
{
	for (auto it = m_playing.begin(); it != m_playing.end();)
		if (which(*it)) it = drop(m_playing, it); else ++it;
}
}
