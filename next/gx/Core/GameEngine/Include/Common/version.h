// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class Version ///< what the program calls itself: in the window, in the menus and in replays
{
public:
	Version(Int major, Int minor) : m_major(major), m_minor(minor) {}

	void setShowFullVersion(Bool full) { m_full = full; }
	UnsignedInt getVersionNumber() const { return m_major << 16 | m_minor; }
	UnicodeString getUnicodeVersion() const;                  ///< of the game, in the words of its language
	UnicodeString getUnicodeBuildTime() const;                ///< without a time; replays have a place for it
	UnicodeString getUnicodeProductString() const;            ///< of the program; a mod can change it
	UnicodeString getUnicodeProductVersionHashString() const; ///< and what must be equal for two players to play together
	UnicodeString getUnicodeProjectWatermark() const;

private:
	Int m_major, m_minor;
	Bool m_full = FALSE;
};

extern Version *TheVersion;
