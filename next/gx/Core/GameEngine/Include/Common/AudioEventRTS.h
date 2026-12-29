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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: AudioEventRTS.h ///////////////////////////////////////////////////////////////////////////////
// AudioEventRTS structure
// Author: John K. McDonald, March 2002

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameAudio.h"
#include "Common/GameMemory.h"
#include "Common/GameType.h"

// forward declarations ///////////////////////////////////////////////////////////////////////////
struct AudioEventInfo;

enum OwnerType CPP_11(: Int)
{
	OT_Positional,
	OT_Drawable,
	OT_Object,
	OT_Dead,
	OT_INVALID
};

enum PortionToPlay CPP_11(: Int)
{
	PP_Attack,
	PP_Sound,
	PP_Decay,
	PP_Done
};

enum AudioPriority CPP_11(: Int);

// One sound that somebody wants to hear: what, for whom and from where. The rules behind it are in Coldwake/sound/sound_events.cpp;
// the functions that begin with "old" are EA's (AudioEventRTS.cpp), used with ZHE_OLD=sound.
class AudioEventRTS
{
public:
	AudioEventRTS() = default;
	AudioEventRTS( const AsciiString& eventName ) : m_eventName(eventName) {}
	AudioEventRTS( const AsciiString& eventName, ObjectID ownerID ) : m_eventName(eventName) { if (ownerID) setObjectID(ownerID); }
	AudioEventRTS( const AsciiString& eventName, DrawableID drawableID ) : m_eventName(eventName) { if (drawableID) setDrawableID(drawableID); }
	AudioEventRTS( const AsciiString& eventName, const Coord3D *positionOfAudio ) : m_eventName(eventName) { setPosition(positionOfAudio); }
	AudioEventRTS( const AudioEventRTS& right ) = default;
	AudioEventRTS& operator=( const AudioEventRTS& right ) = default;
	virtual ~AudioEventRTS() {}

	const AsciiString& getEventName() const { return m_eventName; }
	void setEventName( AsciiString name ) { if (!(name == m_eventName)) m_eventInfo = nullptr; m_eventName = name; }
	const AudioEventInfo *getAudioEventInfo() const;	///< nothing until TheAudio has looked it up
	void setAudioEventInfo( const AudioEventInfo *eventInfo ) const { m_eventInfo = eventInfo; }

	// Whose sound it is. An event that belongs to an object cannot be given to a place, and so on.
	void setPosition( const Coord3D *pos ) { if (pos && mayBecome(OT_Positional)) { m_positionOfAudio = *pos; m_ownerType = OT_Positional; } }
	void setObjectID( ObjectID objID ) { if (mayBecome(OT_Object)) { m_objectID = objID; m_ownerType = OT_Object; } }
	void setDrawableID( DrawableID drawID ) { if (mayBecome(OT_Drawable)) { m_drawableID = drawID; m_ownerType = OT_Drawable; } }
	ObjectID getObjectID() const { return m_ownerType == OT_Object ? m_objectID : INVALID_ID; }
	DrawableID getDrawableID() const { return m_ownerType == OT_Drawable ? m_drawableID : INVALID_DRAWABLE_ID; }
	OwnerType getOwnerType() const { return m_ownerType; }
	Bool isDead() const { return m_ownerType == OT_Dead; }
	Bool isPositionalAudio() const;							///< heard from a place on the map
	const Coord3D *getCurrentPosition();				///< where its owner is now
	const Coord3D* getPosition() { return m_ownerType != OT_INVALID ? &m_positionOfAudio : nullptr; }	///< where it was at the last look
	Int getPlayerIndex() const;
	void setPlayerIndex( Int playerNdx ) { m_playerIndex = playerNdx; }

	// Choosing, once when it starts (generatePlayInfo) and before every repetition (generateFilename)
	void generateFilename();
	void generatePlayInfo();
	AsciiString getFilename() const { return m_filenameToLoad; }
	AsciiString getAttackFilename() const { return m_attackName; }
	AsciiString getDecayFilename() const { return m_decayName; }
	Real getPitchShift() const { return m_pitchShift; }
	Real getVolumeShift() const { return m_volumeShift; }
	Int getPlayingAudioIndex() const { return m_playingAudioIndex; }
	void setPlayingAudioIndex( Int pai ) const { m_playingAudioIndex = pai; }

	// While it plays
	Real getDelay() const { return m_delay; }
	void decrementDelay( Real timeToDecrement ) { m_delay -= timeToDecrement; }
	PortionToPlay getNextPlayPortion() const { return m_portionToPlayNext; }
	void setNextPlayPortion( PortionToPlay ptp ) { m_portionToPlayNext = ptp; }
	void advanceNextPlayPortion();
	void decreaseLoopCount();
	Bool hasMoreLoops() const { return m_loopCount >= 0; }
	AudioHandle getPlayingHandle() const { return m_playingHandle; }
	void setPlayingHandle( AudioHandle handle ) { m_playingHandle = handle; }
	AudioHandle getHandleToKill() const { return m_killThisHandle; }
	void setHandleToKill( AudioHandle handleToKill ) { m_killThisHandle = handleToKill; }	///< the sound that makes room for this one
	Bool isCurrentlyPlaying() const;

	Real getVolume() const;
	void setVolume( Real vol ) { m_volume = vol; }	///< -1: as in the data
	Bool getIsLogicalAudio() const { return m_isLogicalAudio; }
	void setIsLogicalAudio( Bool isLogicalAudio ) { m_isLogicalAudio = isLogicalAudio; }	///< from a script: everybody hears the same file
	Bool getUninterruptible() const { return m_uninterruptible; }
	void setUninterruptible( Bool uninterruptible ) { m_uninterruptible = uninterruptible; }

	// Remembered, but nothing depends on them
	void setTimeOfDay( TimeOfDay tod ) { m_timeOfDay = tod; }
	TimeOfDay getTimeOfDay() const { return m_timeOfDay; }
	void setShouldFade( Bool shouldFade ) { m_shouldFade = shouldFade; }
	Bool getShouldFade() const { return m_shouldFade; }

private:
	Bool mayBecome( OwnerType type ) const { return m_ownerType == type || m_ownerType == OT_INVALID; }

	void oldGenerateFilename();
	void oldGeneratePlayInfo();
	void oldAdvanceNextPlayPortion();
	Bool oldIsPositionalAudio() const;
	const Coord3D *oldGetCurrentPosition();
	Int oldGetPlayerIndex() const;
	AsciiString generateFilenamePrefix( AudioType audioTypeToPlay, Bool localized );
	AsciiString generateFilenameExtension( AudioType audioTypeToPlay );
	void adjustForLocalization( AsciiString &strToAdjust );

	AsciiString m_eventName;
	AsciiString m_filenameToLoad, m_attackName, m_decayName;
	mutable const AudioEventInfo *m_eventInfo = nullptr;
	AudioHandle m_playingHandle = 0, m_killThisHandle = 0;
	Coord3D m_positionOfAudio = {};
	union
	{
		ObjectID m_objectID = INVALID_ID;
		DrawableID m_drawableID;
	};
	OwnerType m_ownerType = OT_INVALID;
	Real m_volume = -1.0f, m_volumeShift = 0.0f, m_pitchShift = 1.0f;
	Real m_delay = 0.0f;								///< milliseconds before it starts
	Int m_loopCount = 1;								///< 0: for ever, -1: no more
	mutable Int m_playingAudioIndex = -1;	///< which of its files, so that the next one can be another
	Int m_allCount = 0;
	Int m_playerIndex = -1;							///< for sounds without an object
	PortionToPlay m_portionToPlayNext = PP_Attack;
	TimeOfDay m_timeOfDay = TIME_OF_DAY_AFTERNOON;
	Bool m_shouldFade = FALSE, m_isLogicalAudio = FALSE, m_uninterruptible = FALSE;
};

class DynamicAudioEventRTS : public MemoryPoolObject, public RefCountClass, public AudioEventRTS
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(DynamicAudioEventRTS, "DynamicAudioEventRTS" )
public:

	DynamicAudioEventRTS() {}
	DynamicAudioEventRTS( const AsciiString& eventName ) : AudioEventRTS(eventName) {}
	DynamicAudioEventRTS( const AsciiString& eventName, ObjectID ownerID ) : AudioEventRTS(eventName, ownerID) {}
	DynamicAudioEventRTS( const AsciiString& eventName, DrawableID drawableID ) : AudioEventRTS(eventName, drawableID) {}
	DynamicAudioEventRTS( const AsciiString& eventName, const Coord3D *positionOfAudio ) : AudioEventRTS(eventName, positionOfAudio) {}

	DynamicAudioEventRTS(const AudioEventRTS& a) : AudioEventRTS(a) {}
	DynamicAudioEventRTS& operator=( const AudioEventRTS& right )
	{
		*static_cast<AudioEventRTS*>(this) = right;
		return *this;
	}

	void Delete_This() override
	{
		deleteInstance(this);
	}
};
EMPTY_DTOR(DynamicAudioEventRTS)
