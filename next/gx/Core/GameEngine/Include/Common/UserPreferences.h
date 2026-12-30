// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <map>
#include "Common/STLTypedefs.h"

class Money;
typedef std::map<AsciiString, AsciiString> PreferenceMap;

class UserPreferences : public PreferenceMap ///< a file of lines "name = value" in the player's folder
{
public:
	virtual ~UserPreferences() {}
	virtual Bool load(AsciiString fname); ///< FALSE when there is no such file yet; write makes it
	virtual Bool write();

	Bool getBool(AsciiString key, Bool otherwise) const;
	Int getInt(AsciiString key, Int otherwise) const;
	AsciiString getAsciiString(AsciiString key, AsciiString otherwise) const { const const_iterator it = find(key); return it == end() ? otherwise : it->second; }
	void setBool(AsciiString key, Bool value) { setInt(key, value); }
	void setInt(AsciiString key, Int value) { (*this)[key].format("%d", value); }
	void setAsciiString(AsciiString key, AsciiString value) { (*this)[key] = value; }

protected:
	AsciiString m_filename;
};

class LANPreferences : public UserPreferences
{
public:
	LANPreferences();
	virtual ~LANPreferences() override;

	Bool loadFromIniFile();

	UnicodeString getUserName();		// convenience function
	Int getPreferredFaction();			// convenience function
	Int getPreferredColor();				// convenience function
	AsciiString getPreferredMap();	// convenience function
	Bool usesSystemMapDir();		// convenience function
	Int getNumRemoteIPs();					// convenience function
	UnicodeString getRemoteIPEntry(Int i);	// convenience function

  Bool getSuperweaponRestricted() const;
  Money getStartingCash() const;
  void setSuperweaponRestricted( Bool superweaponRestricted);
  void setStartingCash( const Money & startingCash );
};
