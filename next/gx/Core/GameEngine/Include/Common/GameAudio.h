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

//----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//----------------------------------------------------------------------------
//
// Project:    RTS 3
//
// File name:  Common/GameAudio.h
//
// Created:    5/01/01
//
//----------------------------------------------------------------------------

#pragma once

// Includes
#include "Lib/BaseType.h"
#include "Common/STLTypedefs.h"
#include "Common/SubsystemInterface.h"


// Forward Declarations

class AsciiString;
class AudioEventRTS;
class Drawable;
class Object;


enum AudioAffect CPP_11(: Int);
enum AudioType CPP_11(: Int);

struct AudioEventInfo;
struct AudioSettings;
struct MiscAudio;
struct FieldParse;

namespace GeneralsX
{
namespace Audio
{
class IAudioStream;
}
}

typedef UnsignedInt AudioHandle;


// The sounds of the game. The new code is in Coldwake/sound; with ZHE_OLD=sound it is EA's (OldAudioManager.h).
//
// To make a sound, copy or build an AudioEventRTS and give it to addAudioEvent. Whether it is heard is decided here: by distance, by the fog,
// by whose unit it is, by how many sounds play already. The answer is a handle with which the sound can be stopped, or a small number
// (AudioHandleSpecialValues) that says why nothing will be heard. The rules of the match must not depend on any of this.
class AudioManager : public SubsystemInterface
{
public:
	// Starting and stopping
	virtual AudioHandle addAudioEvent( const AudioEventRTS *eventToAdd ) = 0;
	virtual void removeAudioEvent( AudioHandle audioEvent ) = 0;							///< stops it at the next update, or the music (AHSV_StopTheMusic...)
	virtual void removeAudioEvent( AsciiString eventToRemove ) = 0;						///< all of this name, at once
	virtual void killAudioEventImmediately( AudioHandle audioEvent ) = 0;
	virtual void friend_forcePlayAudioEventRTS( const AudioEventRTS* eventToPlay ) = 0;	///< at once and without asking, for the loading screens
	virtual void stopAudio( AudioAffect which ) = 0;
	virtual void pauseAudio( AudioAffect which ) = 0;
	virtual void resumeAudio( AudioAffect which ) = 0;
	virtual void pauseAmbient( Bool ) {}															///< scripts can ask for it, but GeneralsX never did anything
	virtual Bool isCurrentlyPlaying( AudioHandle handle ) = 0;								///< differs from computer to computer

	// Music
	virtual void addTrackName( const AsciiString& trackName ) = 0;							///< while the data is read
	virtual AsciiString nextMusicTrack() = 0;
	virtual AsciiString prevMusicTrack() = 0;
	virtual Bool isMusicPlaying() const = 0;
	virtual Bool hasMusicTrackCompleted( const AsciiString& trackName, Int numberOfTimes ) const = 0;
	virtual Bool isMusicAlreadyLoaded() const = 0;														///< is there any music file?

	// Volumes from 0 to 1. With AudioAffect_SystemSetting they are the player's, else the mission's; both are multiplied.
	virtual Bool isOn( AudioAffect whichToGet ) const = 0;
	virtual void setOn( Bool turnOn, AudioAffect whichToAffect ) = 0;
	virtual void setVolume( Real volume, AudioAffect whichToAffect ) = 0;
	virtual Real getVolume( AudioAffect whichToGet ) = 0;
	virtual void setAudioEventEnabled( AsciiString eventToAffect, Bool enable ) = 0;
	virtual void setAudioEventVolumeOverride( AsciiString eventToAffect, Real newVolume ) = 0;	///< -1: as in the data. No name: all as in the data
	virtual void removeDisabledEvents() = 0;																	///< stops those with volume 0
	virtual const Coord3D *getListenerPosition() const = 0;

	// All sounds of the game's data
	virtual void getInfoForAudioEvent( const AudioEventRTS *eventToFindAndFill ) const = 0;
	virtual Bool isValidAudioEvent( const AudioEventRTS *eventToCheck ) const = 0;
	virtual AudioEventInfo *newAudioEventInfo( AsciiString newEventName ) = 0;
	virtual void addAudioEventInfo( AudioEventInfo * newEventInfo ) = 0;				///< belongs to TheAudio from then on
	virtual AudioEventInfo *findAudioEventInfo( AsciiString eventName ) const = 0;
	virtual void findAllAudioEventsOfType( AudioType audioType, std::vector<AudioEventInfo*>& allEvents ) = 0;
	virtual Real getAudioLengthMS( const AudioEventRTS *event ) = 0;						///< scripts wait this long, so it matters in the match
	virtual const AudioEventRTS *getValidSilentAudioEvent() const = 0;

	// Settings
	virtual const AudioSettings *getAudioSettings() const = 0;
	virtual AudioSettings *friend_getAudioSettings() = 0;
	virtual const MiscAudio *getMiscAudio() const = 0;
	virtual MiscAudio *friend_getMiscAudio() = 0;
	virtual const FieldParse *getFieldParseTable() const = 0;
	virtual UnsignedInt translateSpeakerTypeToUnsignedInt( const AsciiString& speakerType ) = 0;
	virtual AsciiString translateUnsignedIntToSpeakerType( UnsignedInt speakerType ) = 0;

	// The sound of films
	virtual void *getHandleForBink() = 0;
	virtual void releaseHandleForBink() = 0;
	virtual GeneralsX::Audio::IAudioStream *getVideoAudioStream() = 0;
};

extern AudioManager *TheAudio;
