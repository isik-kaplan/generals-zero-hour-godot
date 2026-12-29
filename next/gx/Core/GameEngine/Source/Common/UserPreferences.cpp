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

///////////////////////////////////////////////////////////////////////////////////////
// FILE: UserPreferences.cpp
// Author: Matthew D. Campbell, April 2002
// Description: Saving/Loading of user preferences
///////////////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------------------
// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

//-----------------------------------------------------------------------------
// USER INCLUDES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "Common/UserPreferences.h"
#include "Common/FileSystem.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "Common/Registry.h"
#include "Common/QuotedPrintable.h"
#include "Common/MultiplayerSettings.h"
#include "GameClient/MapUtil.h"
#include "GameClient/ChallengeGenerals.h"
#include "GameNetwork/GameInfo.h"

#if !defined(_MSC_VER) || (_MSC_VER >= 1914)
#include <filesystem>
#endif


//-----------------------------------------------------------------------------
// DEFINES ////////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// PRIVATE TYPES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// PRIVATE DATA ///////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// PUBLIC DATA ////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// PRIVATE PROTOTYPES /////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

static AsciiString intAsStr(Int val)
{
	AsciiString ret;
	ret.format("%d", val);
	return ret;
}

static AsciiString boolAsStr(Bool val)
{
	AsciiString ret;
	ret.format("%d", val);
	return ret;
}

static AsciiString realAsStr(Real val)
{
	AsciiString ret;
	ret.format("%g", val);
	return ret;
}

//-----------------------------------------------------------------------------
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------


//-----------------------------------------------------------------------------
// UserPreferences Class
//-----------------------------------------------------------------------------

UserPreferences::UserPreferences()
{
}

UserPreferences::~UserPreferences()
{
}

#define LINE_LEN 2048
Bool UserPreferences::load(AsciiString fname)
{
//	if (strstr(fname.str(), "\\"))
//		throw INI_INVALID_DATA;	// must be a leaf name

	AsciiString normalizedFname = fname;
#ifndef _WIN32
	// Normalize backslashes to forward slashes on POSIX
	if (!fname.isEmpty())
	{
		std::string s = fname.str();
		for (char &c : s)
		{
			if (c == '\\') c = '/';
		}
		normalizedFname = s.c_str();
	}
#endif

	m_filename = TheGlobalData->getPath_UserData();
	if (!m_filename.endsWith("/") && !m_filename.endsWith("\\") && !normalizedFname.startsWith("/") && !normalizedFname.startsWith("\\"))
	{
		m_filename.concat('/');
	}
	m_filename.concat(normalizedFname);

	FILE *fp = fopen(m_filename.str(), "r");
	if (fp)
	{
		char buf[LINE_LEN];
		while( fgets( buf, LINE_LEN, fp ) != nullptr )
		{
			AsciiString line = buf;
			line.trim();

			AsciiString key, val;
			line.nextToken(&key, "=");
			val = line.str() + 1;

			key.trim();
			val.trim();

			if (key.isEmpty() || val.isEmpty())
				continue;

			(*this)[key] = val;
		}
		fclose(fp);
		return true;
	}
	return false;
}

Bool UserPreferences::write()
{
	if (m_filename.isEmpty())
		return false;

#if !defined(_MSC_VER) || (_MSC_VER >= 1914)
	// GeneralsX @feature fbraz3 03/09/2026 Ensure parent directory exists before writing preferences
	std::filesystem::path filePath(m_filename.str());
	std::filesystem::path parentDir = filePath.parent_path();
	if (!parentDir.empty())
	{
		std::error_code ec;
		std::filesystem::create_directories(parentDir, ec);
	}
#endif

#if !defined(_MSC_VER) || (_MSC_VER >= 1914)
	// GeneralsX @bugfix khiziresmars 20/12/2026 Write to a temporary file and rename it over the old one, so a crash, kill or full
	// disk during the write can no longer leave a truncated Options.ini (which silently reset resolution,
	// keys and other settings), and report write errors instead of always returning true.
	AsciiString tempFilename = m_filename;
	tempFilename.concat(".tmp");
	FILE *fp = fopen(tempFilename.str(), "w");
	if (!fp)
		return false;

	Bool ok = true;
	for (PreferenceMap::const_iterator it = begin(); it != end(); ++it)
	{
		if (fprintf(fp, "%s = %s\n", it->first.str(), it->second.str()) < 0)
			ok = false;
	}
	if (fflush(fp) != 0)
		ok = false;
	if (fclose(fp) != 0)
		ok = false;

	std::error_code renameError;
	if (ok)
		std::filesystem::rename(std::filesystem::path(tempFilename.str()), filePath, renameError);
	if (!ok || renameError)
	{
		std::error_code removeError;
		std::filesystem::remove(std::filesystem::path(tempFilename.str()), removeError);
		return false;
	}
	return true;
#else
	FILE *fp = fopen(m_filename.str(), "w");
	if (fp)
	{
		PreferenceMap::const_iterator it = begin();
		while (it != end())
		{
			fprintf(fp, "%s = %s\n", it->first.str(), it->second.str());
			++it;
		}
		fclose(fp);
		return true;
	}
	return false;
#endif
}

Bool UserPreferences::getBool(AsciiString key, Bool defaultValue) const
{
	AsciiString val = getAsciiString(key, AsciiString::TheEmptyString);
	if (val.isEmpty())
	{
		return defaultValue;
	}

	val.toLower();
	return (val == "1" || val == "t" || val == "true" || val == "y" || val == "yes" || val == "ok");
}

Real UserPreferences::getReal(AsciiString key, Real defaultValue) const
{
	AsciiString val = getAsciiString(key, AsciiString::TheEmptyString);
	if (val.isEmpty())
	{
		return defaultValue;
	}

	return (Real)atof(val.str());
}

Int UserPreferences::getInt(AsciiString key, Int defaultValue) const
{
	AsciiString val = getAsciiString(key, AsciiString::TheEmptyString);
	if (val.isEmpty())
	{
		return defaultValue;
	}

	return atoi(val.str());
}

AsciiString UserPreferences::getAsciiString(AsciiString key, AsciiString defaultValue) const
{
	UserPreferences::const_iterator it = find(key);
	if (it == end())
	{
		return defaultValue;
	}

	return it->second;
}

void UserPreferences::setBool(AsciiString key, Bool val)
{
	(*this)[key] = boolAsStr(val);
}

void UserPreferences::setReal(AsciiString key, Real val)
{
	(*this)[key] = realAsStr(val);
}

void UserPreferences::setInt(AsciiString key, Int val)
{
	(*this)[key] = intAsStr(val);
}

void UserPreferences::setAsciiString(AsciiString key, AsciiString val)
{
	(*this)[key] = val;
}
