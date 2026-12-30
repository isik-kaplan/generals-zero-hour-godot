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

// One sound event: which of its files is played, how loud, from where, and what comes after it.

#include "PreRTS.h"
#include "sound/sound.h"

#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioRandomValue.h"
#include "Common/AudioSettings.h"
#include "Common/FileSystem.h"
#include "Common/Player.h"
#include "Common/Registry.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"

#include <string>
#include <unordered_map>

static AsciiString folderOf(AudioType type, bool ofLanguage)
{
	const AudioSettings &s = *TheAudio->getAudioSettings();
	AsciiString path = s.m_audioRoot;
	path.concat("\\");
	path.concat(type == AT_Music ? s.m_musicFolder : type == AT_Streaming ? s.m_streamingFolder : s.m_soundsFolder);
	path.concat("\\");
	if (ofLanguage)
	{
		path.concat(GetRegistryLanguage());
		path.concat("\\");
	}
	return path;
}

// The file in the player's language if there is one, else the general one.
static AsciiString pathOf(AudioType type, const AsciiString &name, bool addExtension)
{
	AsciiString file = name;
	if (addExtension && type != AT_Music)
	{
		file.concat(".");
		file.concat(TheAudio->getAudioSettings()->m_soundsExtension);
	}
	AsciiString path = folderOf(type, true);
	path.concat(getFileName(file.str()));
	// Asked for every sound, and by a train in every step: the disk is asked only once for each name, as EA's FileSystem did.
	static std::unordered_map<std::string, bool> known;
	const auto [at, isNew] = known.try_emplace(path.str(), false);
	if (isNew) at->second = TheFileSystem->doesFileExist(path.str()) != FALSE;
	if (at->second) return path;
	path = folderOf(type, false);
	path.concat(file);
	return path;
}

// Sounds that scripts start look at the random numbers of the game, without using them up, so that they are the same for everybody. All others
// have random numbers of their own. The order in which they are drawn is part of the comparison with the old code.
static Int choose(size_t count, bool sameForAll)
{
	const Int last = (Int)count - 1;
	return sameForAll ? GameLogicRandomValueUnchanged(0, last) : GameAudioRandomValue(0, last);
}

void AudioEventRTS::generateFilename()
{
	if (sound::old) { oldGenerateFilename(); return; }
	if (!m_eventInfo) return;
	const AudioEventInfo &info = *m_eventInfo;
	if (info.m_soundType != AT_SoundEffect)
	{
		m_filenameToLoad = pathOf(info.m_soundType, info.m_filename, false);
		return;
	}
	const Int count = (Int)info.m_sounds.size();
	if (count == 0) { m_filenameToLoad.clear(); return; }
	Int which;
	if (info.m_control & AC_RANDOM)
	{
		which = choose(count, m_isLogicalAudio);
		if (which == m_playingAudioIndex && count > 2) which = (which + 1) % count; // not the same one twice
		m_playingAudioIndex = which;
	}
	else which = ++m_playingAudioIndex % count;
	m_filenameToLoad = pathOf(info.m_soundType, info.m_sounds[which], true);
	m_delay = GameAudioRandomValueReal(info.m_delayMin, info.m_delayMax); // a new pause before every repetition
}

void AudioEventRTS::generatePlayInfo()
{
	if (sound::old) { oldGeneratePlayInfo(); return; }
	const AudioEventInfo &info = *m_eventInfo;
	m_pitchShift = GameAudioRandomValueReal(info.m_pitchShiftMin, info.m_pitchShiftMax);
	m_volumeShift = GameAudioRandomValueReal(1.0f + info.m_volumeShift, 1.0f);
	m_loopCount = info.m_loopCount;
	m_portionToPlayNext = info.m_attackSounds.empty() ? PP_Sound : PP_Attack;
	if (!info.m_attackSounds.empty()) m_attackName = pathOf(info.m_soundType, info.m_attackSounds[choose(info.m_attackSounds.size(), m_isLogicalAudio)], true);
	if (!info.m_decaySounds.empty()) m_decayName = pathOf(info.m_soundType, info.m_decaySounds[choose(info.m_decaySounds.size(), m_isLogicalAudio)], true);
	m_isLogicalAudio = FALSE;
}

// EA's "ALL" was meant to play every file of a sound one after the other, but never did: the decay or the end follows after the first.
void AudioEventRTS::advanceNextPlayPortion()
{
	if (sound::old) { oldAdvanceNextPlayPortion(); return; }
	if (m_portionToPlayNext == PP_Attack) m_portionToPlayNext = PP_Sound;
	else if (m_portionToPlayNext == PP_Sound && !m_decayName.isEmpty()) m_portionToPlayNext = PP_Decay;
	else m_portionToPlayNext = PP_Done;
}

// 0 means for ever, -1 that nothing is left.
void AudioEventRTS::decreaseLoopCount()
{
	if (m_loopCount == 1) m_loopCount = -1;
	else if (m_loopCount > 1) --m_loopCount;
}

const AudioEventInfo *AudioEventRTS::getAudioEventInfo() const
{
	if (m_eventInfo && !(m_eventInfo->m_audioName == m_eventName)) m_eventInfo = nullptr; // it was given another name since
	return m_eventInfo;
}

Real AudioEventRTS::getVolume() const
{
	return m_volume != -1.0f ? m_volume : m_eventInfo ? m_eventInfo->m_volume : 0.5f;
}

Bool AudioEventRTS::isCurrentlyPlaying() const
{
	return TheAudio->isCurrentlyPlaying(m_playingHandle);
}

Bool AudioEventRTS::isPositionalAudio() const
{
	if (sound::old) return oldIsPositionalAudio();
	if (m_eventInfo && !(m_eventInfo->m_type & ST_WORLD)) return FALSE;
	return m_ownerType == OT_Positional || (m_ownerType != OT_INVALID && m_objectID != INVALID_ID);
}

static const Object *objectOf(OwnerType type, ObjectID object, DrawableID drawable)
{
	if (type == OT_Object) return TheGameLogic->findObjectByID(object);
	const Drawable *seen = type == OT_Drawable ? TheGameClient->findDrawableByID(drawable) : nullptr;
	return seen ? seen->getObject() : nullptr;
}

// Follows its owner. When that is gone the sound stays where it was last.
const Coord3D *AudioEventRTS::getCurrentPosition()
{
	if (sound::old) return oldGetCurrentPosition();
	if (m_ownerType == OT_INVALID) return nullptr;
	if (m_ownerType == OT_Object || m_ownerType == OT_Drawable)
	{
		const Object *object = m_ownerType == OT_Object ? TheGameLogic->findObjectByID(m_objectID) : nullptr;
		const Drawable *drawable = m_ownerType == OT_Drawable ? TheGameClient->findDrawableByID(m_drawableID) : nullptr;
		if (object) m_positionOfAudio = *object->getPosition();
		else if (drawable) m_positionOfAudio = *drawable->getPosition();
		else m_ownerType = OT_Dead;
	}
	return &m_positionOfAudio;
}

Int AudioEventRTS::getPlayerIndex() const
{
	if (sound::old) return oldGetPlayerIndex();
	const Object *object = objectOf(m_ownerType, m_objectID, m_drawableID);
	return object ? object->getControllingPlayer()->getPlayerIndex() : m_playerIndex;
}
