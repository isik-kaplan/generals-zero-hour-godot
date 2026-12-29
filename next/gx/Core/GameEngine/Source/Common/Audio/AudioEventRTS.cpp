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

// FILE: AudioEventRTS.cpp
/*---------------------------------------------------------------------------*/
/* EA Pacific                                                                */
/* Confidential Information	                                                 */
/* Copyright (C) 2001 - All Rights Reserved                                  */
/* DO NOT DISTRIBUTE                                                         */
/*---------------------------------------------------------------------------*/
/* Project:    RTS3                                                          */
/* File name:  AudioEventRTS.cpp                                             */
/* Created:    John K. McDonald, Jr., 3/21/2002                              */
/* Desc:       AudioEventRTS constructors and assignment operator, etc.      */
/* Revision History:                                                         */
/*		3/21/2002 : Initial creation                                           */
/*---------------------------------------------------------------------------*/
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"

#include "Common/AudioEventInfo.h"
#include "Common/AudioRandomValue.h"
#include "Common/AudioSettings.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/GameSounds.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/Registry.h"

#include "GameLogic/GameLogic.h"	// For getObjectByID
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"

#include "GameClient/Drawable.h"	// For getPosition
#include "GameClient/GameClient.h"	// For getDrawableByID


// Only used with ZHE_OLD=sound. The new code is in Coldwake/sound/sound_events.cpp.

//-------------------------------------------------------------------------------------------------
void AudioEventRTS::oldGenerateFilename()
{
	// A Logic Random Value is used because we may ask "How long will it take to play this sound?"
	// In that case, we need the same answer across all pcs.

	if (!m_eventInfo) {
		return;
	}

	m_filenameToLoad = generateFilenamePrefix(m_eventInfo->m_soundType, false);

	Int which = 0;

	if (m_eventInfo->m_soundType == AT_Music || m_eventInfo->m_soundType == AT_Streaming) {
		m_filenameToLoad.concat(m_eventInfo->m_filename);
		adjustForLocalization(m_filenameToLoad);
		return;
	} else {
		if (m_eventInfo->m_sounds.empty()) {
			m_filenameToLoad = AsciiString::TheEmptyString;
			return;
		}



		if (BitIsSet(m_eventInfo->m_control, AC_RANDOM))
		{
			if (m_isLogicalAudio)
			{
				which = GameLogicRandomValueUnchanged(0, m_eventInfo->m_sounds.size() - 1);
			}
			else
			{
				which = GameAudioRandomValue(0, m_eventInfo->m_sounds.size() - 1);
			}

			if (which == m_playingAudioIndex && m_eventInfo->m_sounds.size() > 2)
				which = ( which + 1 ) % m_eventInfo->m_sounds.size();

			m_playingAudioIndex = which;//caching random choice to compare next call

		}
		else
			which = (++m_playingAudioIndex) % m_eventInfo->m_sounds.size();


	}

	m_filenameToLoad.concat(m_eventInfo->m_sounds[which]);
	m_filenameToLoad.concat(generateFilenameExtension(m_eventInfo->m_soundType));
	adjustForLocalization(m_filenameToLoad);

	// Note: Also generate Delay when generating a filename, cause
	// we want delay to apply between every loop of a sound.
	m_delay = GameAudioRandomValueReal(m_eventInfo->m_delayMin, m_eventInfo->m_delayMax);
}

//-------------------------------------------------------------------------------------------------
void AudioEventRTS::oldGeneratePlayInfo()
{
	m_pitchShift = GameAudioRandomValueReal(m_eventInfo->m_pitchShiftMin, m_eventInfo->m_pitchShiftMax);
	m_volumeShift = GameAudioRandomValueReal(1.0f + m_eventInfo->m_volumeShift, 1.0f);	// volume shifts are between 0 and 1
	m_loopCount = m_eventInfo->m_loopCount;

	m_portionToPlayNext = PP_Attack;
	Int attackSize = m_eventInfo->m_attackSounds.size();
	if (attackSize > 0) {
		m_attackName = generateFilenamePrefix(m_eventInfo->m_soundType, false);
		// needs to be logic because it needs to be the same on all systems.
		Int attackToPlay;
		if (m_isLogicalAudio) {
			attackToPlay = GameLogicRandomValueUnchanged(0, attackSize - 1);
		} else {
			attackToPlay = GameAudioRandomValue(0, attackSize - 1);
		}

		m_attackName.concat(m_eventInfo->m_attackSounds[attackToPlay]);
		m_attackName.concat(generateFilenameExtension(m_eventInfo->m_soundType));
		adjustForLocalization(m_attackName);
	} else {
		m_portionToPlayNext = PP_Sound;
	}

	Int decaySize = m_eventInfo->m_decaySounds.size();
	if (decaySize > 0) {
		m_decayName = generateFilenamePrefix(m_eventInfo->m_soundType, false);
		// needs to be logic because it needs to be the same on all systems.
		Int decayToPlay;
		if (m_isLogicalAudio) {
			decayToPlay = GameLogicRandomValueUnchanged(0, decaySize - 1);
		} else {
			decayToPlay = GameAudioRandomValue(0, decaySize - 1);
		}

		m_decayName.concat(m_eventInfo->m_decaySounds[decayToPlay]);
		m_decayName.concat(generateFilenameExtension(m_eventInfo->m_soundType));
		adjustForLocalization(m_decayName);
	}

	m_isLogicalAudio = FALSE;
}

//-------------------------------------------------------------------------------------------------
void AudioEventRTS::oldAdvanceNextPlayPortion()
{
	switch (m_portionToPlayNext)
	{
		case PP_Attack:
			m_portionToPlayNext = PP_Sound;
			break;
		case PP_Sound:
			if (m_eventInfo && BitIsSet(m_eventInfo->m_control, AC_ALL))
			{
				if (m_allCount == m_eventInfo->m_sounds.size()) {
					m_portionToPlayNext = PP_Decay;
				}

				// Advance the all count so that we move to the next sound.
				++m_allCount;
			}
			if (!m_decayName.isEmpty()) {
				m_portionToPlayNext = PP_Decay;
			} else {
				m_portionToPlayNext = PP_Done;
			}
			break;
		case PP_Decay:
			m_portionToPlayNext = PP_Done;
			break;
	}
}

//-------------------------------------------------------------------------------------------------
Bool AudioEventRTS::oldIsPositionalAudio() const
{
	if( m_eventInfo )
	{
		if( !BitIsSet( m_eventInfo->m_type, ST_WORLD ) )
		{
			return FALSE;
		}
	}
	if( m_ownerType != OT_INVALID )
	{
		if( m_drawableID != INVALID_DRAWABLE_ID || m_objectID != INVALID_ID || m_ownerType == OT_Positional )
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
const Coord3D *AudioEventRTS::oldGetCurrentPosition()
{
	switch (m_ownerType)
	{
	case OT_Positional:
		return &m_positionOfAudio;

	case OT_Object:
		if (Object *obj = TheGameLogic->findObjectByID(m_objectID))
		{
			m_positionOfAudio.set( *obj->getPosition() );
		}
		else
		{
			m_ownerType = OT_Dead;
		}
		return &m_positionOfAudio;

	case OT_Drawable:
		if (Drawable *draw = TheGameClient->findDrawableByID(m_drawableID))
		{
			m_positionOfAudio.set( *draw->getPosition() );
		}
		else
		{
			m_ownerType = OT_Dead;
		}
		return &m_positionOfAudio;

	case OT_Dead:
		return &m_positionOfAudio;
	}

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
AsciiString AudioEventRTS::generateFilenamePrefix( AudioType audioTypeToPlay, Bool localized )
{
	AsciiString retStr;
	retStr = TheAudio->getAudioSettings()->m_audioRoot;
	retStr.concat("\\");
	if (audioTypeToPlay == AT_Music) {
		retStr.concat(TheAudio->getAudioSettings()->m_musicFolder);
	} else if (audioTypeToPlay == AT_Streaming) {
		retStr.concat(TheAudio->getAudioSettings()->m_streamingFolder);
	} else {
		retStr.concat(TheAudio->getAudioSettings()->m_soundsFolder);
	}
	retStr.concat("\\");

	if (localized) {
		retStr.concat(GetRegistryLanguage());
		retStr.concat("\\");
	}

	return retStr;
}

//-------------------------------------------------------------------------------------------------
AsciiString AudioEventRTS::generateFilenameExtension( AudioType audioTypeToPlay )
{
	AsciiString retStr = AsciiString::TheEmptyString;
	if (audioTypeToPlay != AT_Music) {
		retStr = ".";
		retStr.concat(TheAudio->getAudioSettings()->m_soundsExtension);
	}

	return retStr;
}

//-------------------------------------------------------------------------------------------------
void AudioEventRTS::adjustForLocalization(AsciiString &strToAdjust)
{
	const char *filename = getFileName(strToAdjust.str());

	// try the localized version first so that we're guaranteed to get it
	// even if the generic data directory holds a version of the file
	AsciiString localizedFilePath = generateFilenamePrefix(m_eventInfo->m_soundType, TRUE);
	localizedFilePath.concat(filename);

	if (TheFileSystem->doesFileExist(localizedFilePath.str())) {
		strToAdjust = localizedFilePath;
	}
	// else there was no localized version, so leave the path we received unchanged
}

//-------------------------------------------------------------------------------------------------
Int AudioEventRTS::oldGetPlayerIndex() const
{
	if (m_ownerType == OT_Object) {
		Object *obj = TheGameLogic->findObjectByID(m_objectID);
		if (obj) {
			return obj->getControllingPlayer()->getPlayerIndex();
		}
	} else if (m_ownerType == OT_Drawable) {
		Drawable *draw = TheGameClient->findDrawableByID(m_drawableID);
		if (draw) {
			Object *obj = draw->getObject();
			if (obj) {
				return obj->getControllingPlayer()->getPlayerIndex();
			}
		}
	}

	return m_playerIndex;
}

