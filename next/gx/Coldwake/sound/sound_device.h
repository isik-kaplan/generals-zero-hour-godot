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

// Coldwake: files and loudspeakers. Knows nothing of the rules. Everything here runs on the game's thread; miniaudio mixes on its own.
#pragma once

#include "Common/AsciiString.h"
#include "Lib/BaseType.h"
#include <list>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace GeneralsX { namespace Audio { class IAudioStream; } }

namespace sound
{
enum Kind { MUSIC, FLAT, PLACED, SPEECH, KINDS }; // in the order of the bits of AudioAffect. FLAT: the same in both ears, PLACED: somewhere on the map

class Voice // one file that plays
{
public:
	~Voice();
	bool start();
	void pause();
	void rewind();
	bool plays() const;
	int passes() const;  // how often a piece of music was played to its end
	bool broken() const; // a piece of music that cannot be read any further
	void setVolume(Real volume);
	void setPlace(const Coord3D &at);
	void setRange(Real nearest, Real farthest); // full volume up to the first
	void repeat();
	// as the mixer sees it, for the log
	Real volume() const;
	void place(Real &x, Real &y, Real &z) const;
	void range(Real &nearest, Real &farthest) const;

private:
	friend class Device;
	struct Parts;
	explicit Voice(class Device &device);
	class Device &m_device;
	std::unique_ptr<Parts> m;
};

class Device
{
public:
	Device();
	~Device();
	bool open(bool heard); // heard: on the real loudspeakers
	void close();
	bool isOpen() const { return m != nullptr; }
	std::unique_ptr<Voice> load(const AsciiString &file, Kind kind); // nothing if it cannot be read
	void listen(const Coord3D &at, const Coord3D &towards);
	void roundEnds();
	GeneralsX::Audio::IAudioStream *movie(); // the sound of a film
	void movieEnds();
	static Real milliseconds(const AsciiString &file); // how long it is. Scripts wait for this, so it must be the same on every computer

private:
	friend class Voice;
	struct Sample;
	struct Parts;
	std::shared_ptr<const Sample> sample(const AsciiString &file);
	static std::shared_ptr<const Sample> decode(const AsciiString &file);
	std::unique_ptr<Parts> m;
};
}
