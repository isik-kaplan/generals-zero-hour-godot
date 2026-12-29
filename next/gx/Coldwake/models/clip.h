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
// Coldwake: an animation. Replaces EA's HRawAnimClass and HCompressedAnimClass.
// A bone can have five tracks: moves along x, y and z, turns, and whether it is seen. A track that never changes is stored once,
// and tracks of an animation with the same content share it.
#pragma once

#include "models/models.h"
#include "WW3D2/hanim.h"
#include <string>
#include <vector>

namespace models
{
class Clip : public HAnimClass
{
public:
	virtual ~Clip() override;
	bool load(const Piece &file); // no: the file is broken, or its skeleton is missing

	virtual const char *Get_Name() const override { return m_name.c_str(); }
	virtual int Get_Num_Frames() override { return m_frames; }
	virtual float Get_Frame_Rate() override { return m_rate; }
	virtual int Get_Num_Pivots() const override { return m_bones; }
	virtual void Get_Translation(Vector3 &move, int bone, float frame) const override;
	virtual void Get_Orientation(Quaternion &turn, int bone, float frame) const override;
	virtual void Get_Transform(Matrix3D &both, int bone, float frame) const override;
	virtual bool Get_Visibility(int bone, float frame) override { return visible(bone, frame); }
	bool visible(int bone, float frame) const;

	HAnimClass *old() const { return m_old; } // EA's animation, for ZHE_OLD and ZHE_COMPARE

private:
	// RAW: a value for each frame from first to last, else nothing happens. CODED: values with the frame where they begin. DELTA: small steps in the
	// file, unpacked to a value for each frame; no file of the game has it, but players' own models can.
	enum Kind : unsigned char { RAW, CODED, DELTA };
	enum { X, Y, Z, TURN, SEEN, TRACKS };
	enum : uint32 { NOTHING = 0xffffffff, STILL = 0x80000000 };
	struct Track { uint32 at = NOTHING; uint16 first = 0, last = 0; };
	const Track &track(int bone, int which) const { return m_tracks[bone * TRACKS + which]; }
	const float *value(const Track &t, int length, int frame) const // of RAW and DELTA
	{
		if (frame < t.first || frame > t.last) return nullptr;
		return t.at & STILL ? m_data + (t.at & ~STILL) : m_data + t.at + (size_t)(frame - t.first) * length;
	}
	uint32 word(size_t at) const { uint32 w; memcpy(&w, m_data + at, 4); return w; }
	const float *coded(const Track &t, int length, float frame, const float *&next, float &ratio) const;
	void split(float frame, int &before, int &after, float &ratio) const;
	float along(const Track &t, float frame) const; // CODED and DELTA
	Quaternion turned(const Track &t, float frame) const;

	struct Reading;
	bool read(const Piece &file);
	bool readTrack(const Piece &from, Reading &r);
	void sameAs(HAnimClass &old);

	std::string m_name;
	int m_frames = 0, m_bones = 0;
	float m_rate = 0;
	Kind m_kind = RAW;
	Track *m_tracks = nullptr; // one block of memory with m_data
	float *m_data = nullptr;
	HAnimClass *m_old = nullptr;
};
}
