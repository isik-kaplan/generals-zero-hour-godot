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
// Coldwake: animations. Derived from EA's hrawanim.cpp, hcanim.cpp and motchan.cpp.
#include "models/clip.h"
#include "models/old_reader.h"
#include "models/skeleton.h"
#include "assetmgr.h"
#include "hcanim.h"
#include "hrawanim.h"
#include "w3d_file.h"
#include "WWMath/matrix3d.h"
#include "WWMath/quat.h"
#include "WWMath/wwmath.h"
#include <Utility/cmath_adapter.h>
#include <unordered_map>

namespace models
{
Clip::~Clip()
{
	free(m_tracks);
	REF_PTR_RELEASE(m_old);
}

// ---- questions. A frame between two frames gives something between them.

void Clip::split(float frame, int &before, int &after, float &ratio) const
{
	before = WWMath::Float_To_Long(frame - 0.499999f);
	after = before + 1;
	ratio = frame - (float)before;
	if (after >= m_frames) after = 0;
}

const float *Clip::coded(const Track &t, int length, float frame, const float *&next, float &ratio) const
{
	enum : uint32 { JUMPS = W3D_TIMECODED_BINARY_MOVEMENT_FLAG }; // no way in between: it is suddenly there
	const uint32 when = (uint32)frame, count = word(t.at), step = length + 1;
	const size_t begin = t.at + 1;
	uint32 low = 0, high = count; // the last one that has begun
	while (high - low > 1) { const uint32 middle = (low + high) / 2; if (when >= (word(begin + (size_t)middle * step) & ~JUMPS)) low = middle; else high = middle; }
	const size_t here = begin + (size_t)low * step;
	next = nullptr;
	if (low + 1 < count)
	{
		const uint32 then = word(here + step);
		if (!(then & JUMPS))
		{
			const float a = (float)(word(here) & ~JUMPS), b = (float)then;
			ratio = (frame - a) / (b - a);
			next = m_data + here + step + 1;
		}
	}
	return m_data + here + 1;
}

float Clip::along(const Track &t, float frame) const
{
	float ratio; const float *a, *b;
	if (m_kind == CODED) { a = coded(t, 1, frame, b, ratio); return b ? WWMath::Lerp(*a, *b, ratio) : *a; }
	const uint32 one = (uint32)frame;
	ratio = frame - one;
	a = value(t, 1, std::min<int>(one, t.last)); b = value(t, 1, std::min<int>(one + 1, t.last));
	return WWMath::Lerp(*a, *b, ratio);
}

Quaternion Clip::turned(const Track &t, float frame) const
{
	float ratio; const float *a, *b;
	if (m_kind == CODED) a = coded(t, 4, frame, b, ratio);
	else
	{
		const uint32 one = (uint32)frame;
		ratio = frame - one;
		a = value(t, 4, std::min<int>(one, t.last)); b = value(t, 4, std::min<int>(one + 1, t.last));
	}
	const Quaternion p(a[0], a[1], a[2], a[3]);
	if (!b) return p;
	Quaternion q;
	Fast_Slerp(q, p, Quaternion(b[0], b[1], b[2], b[3]), ratio);
	return q;
}

void Clip::Get_Translation(Vector3 &move, int bone, float frame) const
{
	move.Set(0, 0, 0);
	const Track *t = &track(bone, X);
	if (t[X].at == NOTHING && t[Y].at == NOTHING && t[Z].at == NOTHING) return;
	if (m_kind != RAW) { for (int i = X; i <= Z; ++i) if (t[i].at != NOTHING) move[i] = along(t[i], frame); return; }
	int before, after; float ratio;
	split(frame, before, after, ratio);
	Vector3 a(0, 0, 0), b(0, 0, 0);
	for (int i = X; i <= Z; ++i) if (t[i].at != NOTHING)
	{
		if (const float *v = value(t[i], 1, before)) a[i] = *v;
		if (const float *v = value(t[i], 1, after)) b[i] = *v;
	}
	if (ratio == 0.0f) move = a; else Vector3::Lerp(a, b, ratio, &move);
}

static Quaternion quaternion(const float *v) { return v ? Quaternion(v[0], v[1], v[2], v[3]) : Quaternion(0.0f, 0.0f, 0.0f, 1.0f); }

void Clip::Get_Orientation(Quaternion &turn, int bone, float frame) const
{
	const Track &t = track(bone, TURN);
	if (m_kind != RAW) { if (t.at == NOTHING) turn.Make_Identity(); else turn = turned(t, frame); return; }
	int before, after; float ratio;
	split(frame, before, after, ratio);
	Quaternion a(0.0f, 0.0f, 0.0f, 1.0f), b = a;
	if (t.at != NOTHING) { a = quaternion(value(t, 4, before)); b = quaternion(value(t, 4, after)); }
	if (ratio == 0.0f) turn = a; else if (ratio == 1.0f) turn = b; else Fast_Slerp(turn, a, b, ratio);
}

void Clip::Get_Transform(Matrix3D &both, int bone, float frame) const
{
	Vector3 move; Get_Translation(move, bone, frame);
	const Track &t = track(bone, TURN);
	if (m_kind != RAW)
	{
		if (t.at == NOTHING) both.Make_Identity(); else Build_Matrix3D(turned(t, frame), both);
	}
	else
	{
		int before, after; float ratio;
		split(frame, before, after, ratio);
		Quaternion q(0.0f, 0.0f, 0.0f, 1.0f), a = q, b = q;
		if (t.at != NOTHING) { a = quaternion(value(t, 4, before)); b = quaternion(value(t, 4, after)); }
		if (ratio == 0.0f) q = a; else Fast_Slerp(q, a, b, ratio);
		Build_Matrix3D(q, both);
	}
	both.Set_Translation(move);
}

bool Clip::visible(int bone, float at) const
{
	const Track &t = track(bone, SEEN);
	if (t.at == NOTHING) return true;
	const int frame = (int)at;
	if (m_kind == RAW)
	{
		if (frame < t.first || frame > t.last) return word(t.at) == 1; // what holds outside
		const int bit = frame - t.first;
		return word(t.at + 1 + bit / 32) >> bit % 32 & 1;
	}
	const uint32 count = word(t.at);
	uint32 i = 0;
	while (i + 1 < count && frame >= (int)(word(t.at + 2 + i) & ~W3D_TIMECODED_BIT_MASK)) ++i;
	return (word(t.at + 1 + i) & W3D_TIMECODED_BIT_MASK) != 0;
}

// ---- the file

struct Clip::Reading
{
	std::vector<Track> tracks;
	std::vector<uint32> data;
	std::unordered_multimap<uint64_t, std::pair<uint32, uint32>> known; // where content is that we already have
	uint32 put(const uint32 *words, uint32 count)
	{
		uint64_t hash = count;
		for (uint32 i = 0; i < count; ++i) hash = (hash ^ words[i]) * 0x9E3779B97F4A7C15ull, hash ^= hash >> 29;
		const auto same = known.equal_range(hash);
		for (auto it = same.first; it != same.second; ++it) if (it->second.second == count && sameBits(&data[it->second.first], words, count * 4)) return it->second.first;
		const uint32 at = (uint32)data.size();
		data.insert(data.end(), words, words + count);
		known.insert({hash, {at, count}});
		return at;
	}
	uint32 putValues(const std::vector<uint32> &v, uint32 length) // only one when all are the same
	{
		for (size_t i = length; i < v.size(); ++i) if (v[i] != v[i - length]) return put(v.data(), (uint32)v.size());
		return put(v.data(), length) | STILL;
	}
};

// Steps are kept as four bits, for 16 frames with one factor; each step adds to the value before.
static void unpack(const Piece &from, uint32 frames, uint32 length, float scale, std::vector<uint32> &out)
{
	enum { TENS = 16, FACTORS = 256, PACKET = 9 };
	static float factors[FACTORS];
	if (factors[0] == 0)
	{
		static const float tens[TENS] = {0.00000001f, 0.0000001f, 0.000001f, 0.00001f, 0.0001f, 0.001f, 0.01f, 0.1f, 1.0f, 10.0f, 100.0f, 1000.0f, 10000.0f, 100000.0f, 1000000.0f, 10000000.0f};
		for (int i = TENS; i < FACTORS; ++i) { float ratio = (float)(i - TENS); ratio /= (float)(FACTORS - TENS); factors[i] = 1.0f - std::sinf(DEG_TO_RAD(90.0f * ratio)); }
		std::copy(tens, tens + TENS, factors);
	}
	out.assign((size_t)frames * length, 0);
	for (uint32 v = 0; v < length; ++v)
	{
		float now = 0; from.read(now, v * 4);
		memcpy(&out[v], &now, 4);
		for (uint32 f = 1; f < frames; ++f)
		{
			const uint32 packet = length * 4 + ((f - 1) / 16 * length + v) * PACKET, step = (f - 1) % 16;
			unsigned char which = 0, two = 0; from.read(which, packet); from.read(two, packet + 1 + step / 2);
			int factor = (step & 1 ? two >> 4 : two) & 15;
			if (factor & 8) factor -= 16;
			now += (float)factor * (factors[which] * scale);
			memcpy(&out[(size_t)f * length + v], &now, 4);
		}
	}
}

bool Clip::readTrack(const Piece &p, Reading &r)
{
	static_assert(X == ANIM_CHANNEL_X && Y == ANIM_CHANNEL_Y && Z == ANIM_CHANNEL_Z, "the same numbers");
	const auto place = [&r, this](int bone, int which) { return bone < m_bones ? &r.tracks[bone * TRACKS + which] : nullptr; }; // the skeleton can have fewer bones
	const auto which = [](int type) { return type <= ANIM_CHANNEL_Z ? type : type == ANIM_CHANNEL_Q ? (int)TURN : -1; };
	const auto words = [&p](uint32 at, size_t count, std::vector<uint32> &out) { if (p.size < at || (p.size - at) / 4 < count) return false; out.resize(count); memcpy(out.data(), p.data + at, count * 4); return true; };
	std::vector<uint32> v;
	Track t;
	if (p.id == W3D_CHUNK_ANIMATION_CHANNEL)
	{
		W3dAnimChannelStruct head; if (!p.read(head)) return false;
		if (head.LastFrame < head.FirstFrame || !words(offsetof(W3dAnimChannelStruct, Data), (size_t)(head.LastFrame - head.FirstFrame + 1) * head.VectorLen, v)) return false;
		const int w = which(head.Flags);
		Track *to = w < 0 ? nullptr : place(head.Pivot, w);
		if (!to || head.VectorLen != (w == TURN ? 4 : 1)) return true;
		t.at = r.putValues(v, head.VectorLen); t.first = head.FirstFrame; t.last = head.LastFrame;
		*to = t;
	}
	else if (p.id == W3D_CHUNK_BIT_CHANNEL)
	{
		W3dBitChannelStruct head; if (!p.read(head)) return false;
		const uint32 bits = head.LastFrame - head.FirstFrame + 1, bytes = (bits + 7) / 8, from = offsetof(W3dBitChannelStruct, Data);
		if (head.LastFrame < head.FirstFrame || p.size - from < bytes) return false;
		Track *to = head.Flags == BIT_CHANNEL_VIS ? place(head.Pivot, SEEN) : nullptr;
		if (!to) return true;
		v.assign(1 + (bits + 31) / 32, 0);
		v[0] = head.DefaultVal;
		for (uint32 i = 0; i < bits; ++i) if ((unsigned char)p.data[from + i / 8] >> i % 8 & 1) v[1 + i / 32] |= 1u << i % 32;
		t.at = r.put(v.data(), (uint32)v.size()); t.first = head.FirstFrame; t.last = head.LastFrame;
		*to = t;
	}
	else if (p.id == W3D_CHUNK_COMPRESSED_ANIMATION_CHANNEL && m_kind == CODED)
	{
		W3dTimeCodedAnimChannelStruct head; if (!p.read(head)) return false;
		const int w = which(head.Flags);
		Track *to = w < 0 ? nullptr : place(head.Pivot, w);
		if (!to || head.VectorLen != (w == TURN ? 4 : 1) || !head.NumTimeCodes) return true;
		if (!words(offsetof(W3dTimeCodedAnimChannelStruct, Data), (size_t)head.NumTimeCodes * (head.VectorLen + 1), v)) return false;
		v.insert(v.begin(), head.NumTimeCodes);
		to->at = r.put(v.data(), (uint32)v.size());
	}
	else if (p.id == W3D_CHUNK_COMPRESSED_ANIMATION_CHANNEL)
	{
		W3dAdaptiveDeltaAnimChannelStruct head; if (!p.read(head)) return false;
		const int w = which(head.Flags);
		Track *to = w < 0 ? nullptr : place(head.Pivot, w);
		if (!to || head.VectorLen != (w == TURN ? 4 : 1) || !head.NumFrames || head.NumFrames > 0xffff) return true;
		Piece steps; steps.data = p.data + offsetof(W3dAdaptiveDeltaAnimChannelStruct, Data); steps.size = p.size - (uint32)offsetof(W3dAdaptiveDeltaAnimChannelStruct, Data);
		unpack(steps, head.NumFrames, head.VectorLen, head.Scale, v);
		t.at = r.putValues(v, head.VectorLen); t.last = (uint16)(head.NumFrames - 1);
		*to = t;
	}
	else if (p.id == W3D_CHUNK_COMPRESSED_BIT_CHANNEL)
	{
		W3dTimeCodedBitChannelStruct head; if (!p.read(head)) return false;
		if (!words(offsetof(W3dTimeCodedBitChannelStruct, Data), head.NumTimeCodes, v)) return false;
		Track *to = head.Flags == BIT_CHANNEL_VIS && head.NumTimeCodes ? place(head.Pivot, SEEN) : nullptr;
		if (!to) return true;
		v.insert(v.begin(), head.NumTimeCodes);
		to->at = r.put(v.data(), (uint32)v.size());
	}
	return true;
}

bool Clip::read(const Piece &file)
{
	const bool packed = file.id == W3D_CHUNK_COMPRESSED_ANIMATION;
	Pieces p = file.inside();
	W3dAnimHeaderStruct head;
	if (!p.next() || p.id != (uint32)(packed ? W3D_CHUNK_COMPRESSED_ANIMATION_HEADER : W3D_CHUNK_ANIMATION_HEADER) || !p.read(head)) return false;
	const std::string skeleton(head.HierarchyName, strnlen(head.HierarchyName, W3D_NAME_LEN));
	m_name = skeleton + "." + std::string(head.Name, strnlen(head.Name, W3D_NAME_LEN));
	const HTreeClass *bones = WW3DAssetManager::Get_Instance()->Get_HTree(skeleton.c_str());
	if (!bones) return false;
	m_bones = bones->Num_Pivots(); m_frames = head.NumFrames; m_rate = (float)head.FrameRate;
	if (packed)
	{
		W3dCompressedAnimHeaderStruct c; if (!p.read(c)) return false;
		m_rate = c.FrameRate;
		if (c.Flavor != ANIM_FLAVOR_TIMECODED && c.Flavor != ANIM_FLAVOR_ADAPTIVE_DELTA) return false;
		m_kind = c.Flavor == ANIM_FLAVOR_TIMECODED ? CODED : DELTA;
	}
	Reading r;
	r.tracks.resize((size_t)m_bones * TRACKS);
	const bool noRoot = !packed && head.Version < W3D_MAKE_VERSION(3, 0); // old files count the bones without the root
	while (p.next()) if (!readTrack(p, r)) return false;
	if (noRoot) { r.tracks.insert(r.tracks.begin(), TRACKS, Track()); r.tracks.resize((size_t)m_bones * TRACKS); }
	const size_t bytes = r.tracks.size() * sizeof(Track);
	m_tracks = (Track *)malloc(bytes + r.data.size() * 4);
	m_data = (float *)((char *)m_tracks + bytes);
	if (bytes) memcpy((void *)m_tracks, r.tracks.data(), bytes);
	if (!r.data.empty()) memcpy((void *)m_data, r.data.data(), r.data.size() * 4);
	return true;
}

bool Clip::load(const Piece &file)
{
	const bool ok = read(file);
	if (mode == OURS) return ok;
	OldReader reader(file);
	bool was;
	if (file.id == W3D_CHUNK_COMPRESSED_ANIMATION) { HCompressedAnimClass *old = NEW_REF(HCompressedAnimClass, ()); m_old = old; was = old->Load_W3D(reader.load) == HCompressedAnimClass::OK; }
	else { HRawAnimClass *old = NEW_REF(HRawAnimClass, ()); m_old = old; was = old->Load_W3D(reader.load) == HRawAnimClass::OK; }
	if (ok != was) differs("animation %s is read: %d, before %d", m_name.c_str(), ok, was);
	if (ok && mode == COMPARE) sameAs(*m_old);
	return ok;
}

void Clip::sameAs(HAnimClass &old)
{
	const char *name = m_name.c_str();
	if (strcmp(name, old.Get_Name()) || m_frames != old.Get_Num_Frames() || m_bones != old.Get_Num_Pivots() || m_rate != old.Get_Frame_Rate()) differs("animation %s: name, length, speed or bones", name);
	for (int f = 0; f < m_frames; ++f) for (float part : {0.0f, 0.3f, 0.499999f, 0.75f}) for (int b = 0; b < m_bones; ++b)
	{
		const float at = f + part;
		Vector3 v, w; Quaternion q, r; Matrix3D m, n;
		Get_Translation(v, b, at); old.Get_Translation(w, b, at);
		if (!sameBits(&v, &w, sizeof v)) differs("animation %s: where bone %d is in frame %g: %.9g %.9g %.9g, before %.9g %.9g %.9g", name, b, at, v.X, v.Y, v.Z, w.X, w.Y, w.Z);
		Get_Orientation(q, b, at); old.Get_Orientation(r, b, at);
		if (!sameBits(&q, &r, sizeof q)) differs("animation %s: how bone %d is turned in frame %g", name, b, at);
		Get_Transform(m, b, at); old.Get_Transform(n, b, at);
		if (!sameBits(&m, &n, sizeof m)) differs("animation %s: place and turn of bone %d in frame %g", name, b, at);
		if (visible(b, at) != old.Get_Visibility(b, at)) differs("animation %s: bone %d is seen in frame %g: %d", name, b, at, visible(b, at));
		++compared[FRAMES];
	}
	++compared[CLIPS];
}
}
