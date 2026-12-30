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

// May a sound start, and for whom? Volumes, settings and the list of all sounds.

#include "PreRTS.h"
#include "sound/sound_system.h"

#include "Common/FileSystem.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/HostApp.h"
#include "Common/INI.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "GameClient/ControlBar.h"
#include "GameClient/View.h"
#include "GameLogic/FPUControl.h"
#include "GameLogic/PartitionManager.h"
#include "WWMath/wwmath.h"
#include <algorithm>
#include <string>

AudioManager *TheAudio = nullptr;

namespace sound
{
AudioManager *create(bool silent)
{
	const char *asked = getenv("GENERALSX_AUDIO_DRIVER");
	const AsciiString driver = asked && *asked ? AsciiString(asked) : TheGlobalData ? OptionPreferences().getAudioDriver() : AsciiString();
	if (log::playing()) silent = false;
	return new System(silent || (TheGlobalData && !TheGlobalData->m_audioOn) || !driver.compareNoCase("null") || !driver.compareNoCase("none"));
}

System::System(bool silent) : m_silent(silent)
{
	m_ear.zero();
	m_looksTo.set(0.0f, 1.0f, 0.0f);
}

System::~System()
{
	m_requests.clear();
	m_playing.clear();
	m_fading.clear();
	m_device.close();
	for (auto &i : m_infos) deleteInstance(i.second);
	TheAudio = nullptr;
}

void System::init()
{
	ScopedFPUGuard guard;
	INI ini;
	ini.loadFileDirectory("Data\\INI\\AudioSettings", INI_LOAD_OVERWRITE, nullptr);
	for (const char *what : {"Music", "SoundEffects", "Speech", "Voice"})
		for (const char *folder : {"Data\\INI\\Default\\", "Data\\INI\\"})
			ini.loadFileDirectory(AsciiString((std::string(folder) + what).c_str()), INI_LOAD_OVERWRITE, nullptr);
	ini.loadFileDirectory("Data\\INI\\MiscAudio", INI_LOAD_OVERWRITE, nullptr); // last: it names the others

	const Real chosen[KINDS] = {m_settings.m_preferredMusicVolume, m_settings.m_preferredSoundVolume, m_settings.m_preferred3DSoundVolume, m_settings.m_preferredSpeechVolume};
	for (int i = 0; i < KINDS; ++i) m_levels[i].now = m_levels[i].chosen = chosen[i];
	if (!m_silent && !m_device.open(!log::playing() && TheHostApp.sound != HostApp::SILENT)) fprintf(stderr, "AUDIO: no sound device could be opened\n");
}

// A new match, or back to the menu. What was asked for but has not begun stays, as in the old code.
void System::reset()
{
	ScopedFPUGuard guard;
	m_overrides.clear();
	for (Level &l : m_levels) { l.script = 1.0f; l.now = l.chosen; }
	m_speechHasPriority = false;
	dropAll([](const Playing &) { return true; });
	while (!m_fading.empty()) drop(m_fading, m_fading.begin());
}

// --- may it start? ---

Kind System::kindOf(const AudioEventRTS &event)
{
	switch (event.getAudioEventInfo()->m_soundType)
	{
	case AT_Music: return MUSIC;
	case AT_Streaming: return SPEECH;
	default: return event.isPositionalAudio() ? PLACED : FLAT;
	}
}

AudioHandle System::addAudioEvent(const AudioEventRTS *event)
{
	const AudioHandle handle = decide(*event);
	if (log::on) log::asked(*event, handle);
	return handle;
}

AudioHandle System::decide(const AudioEventRTS &asked)
{
	if (asked.getEventName().isEmpty() || asked.getEventName() == "NoSound") return AHSV_NoSound;
	getInfoForAudioEvent(&asked);
	const AudioEventInfo *info = asked.getAudioEventInfo();
	if (!info) return AHSV_Error;
	if (!isSwitchedOn(*info) || (info->m_soundType == AT_Streaming && m_speechHasPriority)) return AHSV_NoSound;
	if (!asked.getUninterruptible() && !concernsMe(asked)) return AHSV_NotForLocal;

	const Event event = prepare(asked, m_nextHandle++);
	asked.setPlayingAudioIndex(event->getPlayingAudioIndex()); // so that the next one is another
	if (event->getVolume() < m_settings.m_minVolume) return AHSV_Muted;
	if (info->m_soundType != AT_Music && !mayStart(*event.Peek())) return AHSV_NoSound;
	Request r;
	r.event = event;
	ask(std::move(r));
	return event->getPlayingHandle();
}

// A volume of zero does not count as off: the player may turn it up while the sound plays.
bool System::isSwitchedOn(const AudioEventInfo &info) const
{
	if (info.m_soundType == AT_Music) return m_levels[MUSIC].on;
	if (info.m_soundType == AT_Streaming) return m_levels[SPEECH].on;
	return m_levels[FLAT].on && m_levels[PLACED].on;
}

// Some sounds are only for the player who owns the unit, for his allies or for his enemies.
bool System::concernsMe(const AudioEventRTS &event) const
{
	const AudioEventInfo &info = *event.getAudioEventInfo();
	const UnsignedInt type = info.m_type;
	if (info.m_soundType == AT_Music || (type & ST_EVERYONE) || !(type & (ST_PLAYER | ST_ALLIES | ST_ENEMIES))) return true;
	const Player *owner = ThePlayerList->getNthPlayer(event.getPlayerIndex());
	if (!owner) return (type & ST_PLAYER) && (type & ST_UI);
	const Player *me = ThePlayerList->getLocalPlayer();
	if (!me->isPlayerActive()) me = TheControlBar->getObserverLookAtPlayer(); // out of the match, looks at somebody else or at nobody
	const Team *team = me ? me->getDefaultTeam() : nullptr;
	if (!team) return false;
	if (type & ST_PLAYER) return owner == me;
	if (type & ST_ALLIES) return owner != me && owner->getRelationship(team) == ALLIES;
	return owner->getRelationship(team) == ENEMIES;
}

// Our own copy, with the file and the small differences in pitch and volume chosen.
Event System::prepare(const AudioEventRTS &asked, AudioHandle handle) const
{
	Event event;
	event.Assign_No_Add_Ref(newInstance(DynamicAudioEventRTS)(asked));
	event->setPlayingHandle(handle);
	event->generateFilename();
	event->generatePlayInfo();
	for (const auto &o : m_overrides)
		if (o.first == event->getEventName()) { event->setVolume(o.second); break; }
	return event;
}

// If something else must make room, the event is told which.
bool System::mayStart(AudioEventRTS &event) const
{
	if (!isHeard(event)) return false;
	const AudioEventInfo &info = *event.getAudioEventInfo();
	const bool interrupts = info.m_control & AC_INTERRUPT;
	if ((info.m_type & ST_VOICE) && event.getObjectID() != INVALID_ID) // nobody says two things at once
		for (const Playing &p : m_playing)
			if (p.event->getObjectID() == event.getObjectID() && p.event->getAudioEventInfo() && (p.event->getAudioEventInfo()->m_type & ST_VOICE)) return interrupts;
	if (tooMany(event)) return false;
	return interrupts || hasFreeVoice(event.isPositionalAudio() ? PLACED : FLAT) || findLesser(event);
}

bool System::isHeard(AudioEventRTS &event) const
{
	const AudioEventInfo &info = *event.getAudioEventInfo();
	if (!event.isPositionalAudio() || (info.m_type & ST_GLOBAL) || info.m_priority == AP_CRITICAL) return true;
	const Coord3D *at = event.getCurrentPosition();
	if (!at) return true;
	Coord3D way = m_ear;
	way.sub(*at);
	if (way.length() >= info.m_maxDistance) return false;
	return !(info.m_type & ST_SHROUDED) || ThePartitionManager->getShroudStatusForPlayer(rts::getObservedOrLocalPlayer()->getPlayerIndex(), at) == CELLSHROUD_CLEAR;
}

// Is the same sound already heard as often as it may be? One that interrupts takes the place of the first that plays.
bool System::tooMany(AudioEventRTS &event) const
{
	const AudioEventInfo &info = *event.getAudioEventInfo();
	if (info.m_limit == 0 || m_silent) return false;
	const AsciiString &name = event.getEventName();
	Int playing = 0, waiting = 0;
	for (const Playing &p : m_playing)
		if (p.event->getEventName() == name && playing++ == 0) event.setHandleToKill(p.event->getPlayingHandle());
	for (const Request &r : m_requests)
		if (r.event && r.event.Peek() != &event && r.event->getEventName() == name) ++waiting;
	if (playing + waiting < info.m_limit) { event.setHandleToKill(0); return false; }
	return !(info.m_control & AC_INTERRUPT) || waiting >= info.m_limit;
}

bool System::hasFreeVoice(Kind kind) const
{
	if (m_silent) return false;
	const UnsignedInt most = kind == PLACED ? m_settings.m_sampleCount3D : m_settings.m_sampleCount2D;
	UnsignedInt used = 0;
	for (const Playing &p : m_playing) used += p.kind == kind;
	return used < most;
}

// The first less important sound, not the least important one.
bool System::findLesser(AudioEventRTS &event) const
{
	const Kind kind = event.isPositionalAudio() ? PLACED : FLAT;
	for (const Playing &p : m_playing)
	{
		const AudioEventInfo *other = p.kind == kind ? p.event->getAudioEventInfo() : nullptr;
		if (!other || other->m_priority >= event.getAudioEventInfo()->m_priority) continue;
		event.setHandleToKill(p.event->getPlayingHandle());
		return true;
	}
	return false;
}

// --- volumes ---

int System::first(AudioAffect which)
{
	for (int i = 0; i < SPEECH; ++i)
		if (which & (1 << i)) return i;
	return SPEECH;
}

void System::setOn(Bool on, AudioAffect which)
{
	for (int i = 0; i < KINDS; ++i)
		if (which & (1 << i)) m_levels[i].on = on;
}

void System::change(Level &level, Real now)
{
	if (level.now == now) return;
	level.now = now;
	m_levelsChanged = true;
}

void System::setVolume(Real volume, AudioAffect which)
{
	for (int i = 0; i < KINDS; ++i)
	{
		if (!(which & (1 << i))) continue;
		Level &l = m_levels[i];
		(which & AudioAffect_SystemSetting ? l.chosen : l.script) = volume;
		change(l, l.script * l.chosen);
	}
}

// -1: as loud as it is written in the data again, which counts from the next time on.
void System::setAudioEventVolumeOverride(AsciiString name, Real volume)
{
	if (name.isEmpty()) { m_overrides.clear(); return; }
	const bool back = volume == -1.0f;
	if (!back)
		for (Playing &p : m_playing)
			if (p.event->getEventName() == name)
			{
				p.event->setVolume(volume);
				p.voice->setVolume(loudness(p));
			}
	for (auto it = m_overrides.begin(); it != m_overrides.end(); ++it)
	{
		if (!(it->first == name)) continue;
		if (back) m_overrides.erase(it); else it->second = volume;
		return;
	}
	if (!back) m_overrides.emplace_back(name, volume);
}

// The ear is not where the camera is, nor on the ground where it looks, but in between. The closer the camera is to it, the louder the map.
void System::moveEar()
{
	const Coord3D ground = TheTacticalView->getPosition(), camera = TheTacticalView->get3DCameraPosition();
	const Real angle = TheTacticalView->getAngle(), height = m_settings.m_microphoneDesiredHeightAboveTerrain;
	Coord3D way = camera;
	way.sub(ground);
	Real part = m_settings.m_microphoneMaxPercentageBetweenGroundAndCamera;
	if (camera.z > height + ground.z && way.z > 0.0f) part = std::min(height / way.z, part);
	way.scale(part);
	m_ear = ground;
	m_ear.add(way);
	m_looksTo.set(-WWMath::Sinf(angle), WWMath::Cosf(angle), 0.0f);

	const Real most = m_settings.m_zoomSoundVolumePercentageAmount, from = m_settings.m_zoomMinDistance, to = m_settings.m_zoomMaxDistance;
	Real zoom = 1.0f - most;
	if (most > 0.0f)
	{
		Coord3D toCamera = camera;
		toCamera.sub(m_ear);
		const Real distance = toCamera.length();
		if (distance < from) zoom = 1.0f;
		else if (distance < to) zoom = 1.0f - (distance - from) / (to - from) * most;
	}
	Level &l = m_levels[PLACED];
	change(l, std::clamp(zoom * l.script * l.chosen, 0.0f, 1.0f));
	if (log::on) log::listener(m_ear);
}

// --- the list of all sounds ---

void System::getInfoForAudioEvent(const AudioEventRTS *event) const
{
	if (event && !event->getAudioEventInfo()) event->setAudioEventInfo(findAudioEventInfo(event->getEventName()));
}

Bool System::isValidAudioEvent(const AudioEventRTS *event) const
{
	if (event->getEventName().isEmpty()) return FALSE;
	getInfoForAudioEvent(event);
	return event->getAudioEventInfo() != nullptr;
}

AudioEventInfo *System::findAudioEventInfo(AsciiString name) const
{
	const auto it = m_infos.find(name);
	return it == m_infos.end() ? nullptr : it->second;
}

AudioEventInfo *System::newAudioEventInfo(AsciiString name)
{
	AudioEventInfo *&info = m_infos[name];
	if (!info) info = newInstance(AudioEventInfo);
	return info;
}

// Sounds that a map changed. They stay until the program ends, and the same map brings them again.
void System::addAudioEventInfo(AudioEventInfo *added)
{
	AudioEventInfo *&info = m_infos[added->m_audioName];
	if (info) *info = *added; else info = added;
}

void System::findAllAudioEventsOfType(AudioType type, std::vector<AudioEventInfo *> &found)
{
	for (const auto &i : m_infos)
		if (i.second->m_soundType == type) found.push_back(i.second);
}

Bool System::isMusicAlreadyLoaded() const
{
	if (m_silent) return TRUE;
	for (const auto &i : m_infos)
	{
		if (i.second->m_soundType != AT_Music) continue;
		AudioEventRTS track(i.first);
		track.setAudioEventInfo(i.second);
		track.generateFilename();
		if (TheFileSystem->doesFileExist(track.getFilename().str())) return TRUE;
	}
	return FALSE;
}

// Scripts wait this long. A sound with several files can have several lengths: the choice then is not the same on every computer (EA's rule).
Real System::getAudioLengthMS(const AudioEventRTS *asked)
{
	ScopedFPUGuard guard;
	getInfoForAudioEvent(asked);
	if (!asked->getAudioEventInfo()) return 0.0f;
	AudioEventRTS event = *asked;
	event.generateFilename();
	event.generatePlayInfo();
	return m_silent ? 0.0f : Device::milliseconds(event.getAttackFilename()) + Device::milliseconds(event.getFilename()) + Device::milliseconds(event.getDecayFilename());
}

// --- settings ---

static const char *const SPEAKERS[] = {"2 Speakers", "Headphones", "Surround Sound", "4 Speaker", "5.1 Surround", "7.1 Surround"};

UnsignedInt System::translateSpeakerTypeToUnsignedInt(const AsciiString &name)
{
	for (UnsignedInt i = 0; i < ARRAY_SIZE(SPEAKERS); ++i)
		if (name == SPEAKERS[i]) return i;
	return 0;
}

AsciiString System::translateUnsignedIntToSpeakerType(UnsignedInt type) { return SPEAKERS[type < ARRAY_SIZE(SPEAKERS) ? type : 0]; }

static void parseSpeakers(INI *ini, void *instance, void *store, const void *data)
{
	AsciiString name;
	INI::parseAsciiString(ini, instance, &name, data);
	*(UnsignedInt *)store = TheAudio->translateSpeakerTypeToUnsignedInt(name);
}

const FieldParse *System::getFieldParseTable() const
{
	#define FIELD(name, parse, member) {name, parse, nullptr, offsetof(AudioSettings, member)}
	static const FieldParse table[] = {
		FIELD("AudioRoot", INI::parseAsciiString, m_audioRoot),
		FIELD("SoundsFolder", INI::parseAsciiString, m_soundsFolder),
		FIELD("MusicFolder", INI::parseAsciiString, m_musicFolder),
		FIELD("StreamingFolder", INI::parseAsciiString, m_streamingFolder),
		FIELD("SoundsExtension", INI::parseAsciiString, m_soundsExtension),
		FIELD("UseDigital", INI::parseBool, m_useDigital),
		FIELD("UseMidi", INI::parseBool, m_useMidi),
		FIELD("OutputRate", INI::parseInt, m_outputRate),
		FIELD("OutputBits", INI::parseInt, m_outputBits),
		FIELD("OutputChannels", INI::parseInt, m_outputChannels),
		FIELD("SampleCount2D", INI::parseInt, m_sampleCount2D),
		FIELD("SampleCount3D", INI::parseInt, m_sampleCount3D),
		FIELD("StreamCount", INI::parseInt, m_streamCount),
		FIELD("Preferred3DHW1", INI::parseAsciiString, m_preferred3DProvider[0]),
		FIELD("Preferred3DHW2", INI::parseAsciiString, m_preferred3DProvider[1]),
		FIELD("Preferred3DHW3", INI::parseAsciiString, m_preferred3DProvider[2]),
		FIELD("Preferred3DHW4", INI::parseAsciiString, m_preferred3DProvider[3]),
		FIELD("Preferred3DSW", INI::parseAsciiString, m_preferred3DProvider[4]),
		FIELD("Default2DSpeakerType", parseSpeakers, m_defaultSpeakerType2D),
		FIELD("Default3DSpeakerType", parseSpeakers, m_defaultSpeakerType3D),
		FIELD("MinSampleVolume", INI::parsePercentToReal, m_minVolume),
		FIELD("Use3DSoundRangeVolumeFade", INI::parseBool, m_use3DSoundRangeVolumeFade),
		FIELD("3DSoundRangeVolumeFadeExponent", INI::parseReal, m_3DSoundRangeVolumeFadeExponent),
		FIELD("GlobalMinRange", INI::parseInt, m_globalMinRange),
		FIELD("GlobalMaxRange", INI::parseInt, m_globalMaxRange),
		FIELD("TimeBetweenDrawableSounds", INI::parseDurationUnsignedInt, m_drawableAmbientFrames),
		FIELD("TimeToFadeAudio", INI::parseDurationUnsignedInt, m_fadeAudioFrames),
		FIELD("AudioFootprintInBytes", INI::parseUnsignedInt, m_maxCacheSize),
		FIELD("Relative2DVolume", INI::parsePercentToReal, m_relative2DVolume),
		FIELD("DefaultSoundVolume", INI::parsePercentToReal, m_defaultSoundVolume),
		FIELD("Default3DSoundVolume", INI::parsePercentToReal, m_default3DSoundVolume),
		FIELD("DefaultSpeechVolume", INI::parsePercentToReal, m_defaultSpeechVolume),
		FIELD("DefaultMusicVolume", INI::parsePercentToReal, m_defaultMusicVolume),
		FIELD("DefaultMoneyTransactionVolume", INI::parsePercentToReal, m_defaultMoneyTransactionVolume),
		FIELD("MicrophoneDesiredHeightAboveTerrain", INI::parseReal, m_microphoneDesiredHeightAboveTerrain),
		FIELD("MicrophoneMaxPercentageBetweenGroundAndCamera", INI::parsePercentToReal, m_microphoneMaxPercentageBetweenGroundAndCamera),
		FIELD("ZoomMinDistance", INI::parseReal, m_zoomMinDistance),
		FIELD("ZoomMaxDistance", INI::parseReal, m_zoomMaxDistance),
		FIELD("ZoomSoundVolumePercentageAmount", INI::parsePercentToReal, m_zoomSoundVolumePercentageAmount),
		{nullptr, nullptr, nullptr, 0}
	};
	#undef FIELD
	return table;
}
}

// The data, and on top of it what the player chose in the options.
void INI::parseAudioSettingsDefinition(INI *ini)
{
	AudioSettings &s = *TheAudio->friend_getAudioSettings();
	ini->initFromINI(&s, TheAudio->getFieldParseTable());
	OptionPreferences chosen;
	s.m_preferredSoundVolume = chosen.getSoundVolume() / 100.0f;
	s.m_preferred3DSoundVolume = chosen.get3DSoundVolume() / 100.0f;
	s.m_preferredSpeechVolume = chosen.getSpeechVolume() / 100.0f;
	s.m_preferredMusicVolume = chosen.getMusicVolume() / 100.0f;
	s.m_preferredMoneyTransactionVolume = chosen.getMoneyTransactionVolume() / 100.0f;
	s.m_playAudioInBackground = chosen.getPlayAudioInBackground();
}
