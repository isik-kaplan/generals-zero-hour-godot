// SPDX-License-Identifier: GPL-3.0-or-later
// The file of a player's view. No part of the game in here; zhe_viewgame.cpp connects it.
#include "zhe_view.h"
#include "zhe_replay.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
const size_t MOST = 32u << 20, MOST_LOOKS = 1u << 20; // 29 hours at ten a second
const float TURN = 65536;
struct Whole { int64_t time = 0; int32_t v[7] = {}; uint8_t b[5] = {}; }; // x y z round up mouseX mouseY; cursor arrow buttons target page

Whole whole(const ZheLook &l)
{
	Whole w; w.time = l.time;
	const auto r = [](float f) { return (int32_t)std::lround(std::clamp(f, -1e6f, 1e6f)); };
	w.v[0] = r(l.x * 16); w.v[1] = r(l.y * 16); w.v[2] = r(l.z * 16);
	w.v[3] = r(l.round * TURN); w.v[4] = r(l.up * TURN); w.v[5] = r(l.mouseX); w.v[6] = r(l.mouseY);
	w.b[0] = l.cursor; w.b[1] = l.arrow; w.b[2] = l.buttons; w.b[3] = l.target; w.b[4] = l.page;
	return w;
}
ZheLook look(const Whole &w)
{
	ZheLook l; l.time = (uint32_t)w.time;
	l.x = w.v[0] / 16.f; l.y = w.v[1] / 16.f; l.z = w.v[2] / 16.f; l.round = w.v[3] / TURN; l.up = w.v[4] / TURN;
	l.mouseX = (float)w.v[5]; l.mouseY = (float)w.v[6]; l.cursor = w.b[0]; l.arrow = w.b[1]; l.buttons = w.b[2]; l.target = w.b[3]; l.page = w.b[4];
	return l;
}
int32_t around(int32_t d) { return (int32_t)(((int64_t)d + 98304) % 65536 + 65536) % 65536 - 32768; } // the short way round
const int FIRST[] = {0, 3, 4, 5}, COUNT[] = {3, 1, 1, 2}; // numbers of the first four bits
}

void zheViewWrite(const ZhePlayerView &view, std::vector<uint8_t> &file)
{
	ZheBytes b = {'C', 'W', 'V', 'I', 'E', 'W', 1};
	Whole before = view.looks.empty() ? Whole() : whole(view.looks[0]);
	const int64_t begin = before.time; before = Whole(); before.time = begin;
	for (const uint64_t n : {(uint64_t)view.rate, (uint64_t)view.seat, (uint64_t)view.rules, (uint64_t)view.map, (uint64_t)view.seed, (uint64_t)view.width, (uint64_t)view.height, (uint64_t)begin}) zhePut(b, n);
	bool first = true;
	for (const ZheLook &l : view.looks)
	{
		const Whole w = whole(l);
		int bits = 0;
		for (int k = 0; k < 4; ++k) for (int i = FIRST[k]; i < FIRST[k] + COUNT[k]; ++i) if (w.v[i] != before.v[i]) bits |= 1 << k;
		if (w.b[0] != before.b[0] || w.b[1] != before.b[1]) bits |= 16;
		if (w.b[2] != before.b[2] || w.b[3] != before.b[3]) bits |= 32;
		if (w.b[4] != before.b[4]) bits |= 64;
		if ((!bits && !first) || w.time < before.time) continue;
		first = false;
		zhePut(b, w.time - before.time); b.push_back((uint8_t)bits);
		for (int k = 0; k < 4; ++k) if (bits & 1 << k) for (int i = FIRST[k]; i < FIRST[k] + COUNT[k]; ++i) zhePutSigned(b, i == 3 ? around(w.v[i] - before.v[i]) : (int64_t)w.v[i] - before.v[i]);
		if (bits & 16) { b.push_back(w.b[0]); b.push_back(w.b[1]); }
		if (bits & 32) { b.push_back(w.b[2]); b.push_back(w.b[3]); }
		if (bits & 64) b.push_back(w.b[4]);
		before = w;
	}
	zheDeflate(b, file, true);
}

bool zheViewRead(const std::vector<uint8_t> &file, ZhePlayerView &view)
{
	view = ZhePlayerView();
	ZheBytes b;
	if (file.size() < 18 || !zheInflate(file.data(), file.size(), MOST, b, true) || b.size() < 14 || memcmp(b.data(), "CWVIEW\x01", 7)) return false;
	ZheReader r(b.data() + 7, b.size() - 7);
	uint64_t n[8]; for (uint64_t &v : n) v = r.number();
	if (r.bad || (n[0] != 30 && n[0] != 60) || n[1] > 7 || n[2] > 65535 || n[3] > 0xFFFFFFFFu || n[4] > 0xFFFFFFFFu || n[5] < 1 || n[5] > 32768 || n[6] < 1 || n[6] > 32768 || n[7] > 0x40000000) return false;
	view.rate = (int)n[0]; view.seat = (int)n[1]; view.rules = (uint32_t)n[2]; view.map = (uint32_t)n[3]; view.seed = (uint32_t)n[4]; view.width = (int)n[5]; view.height = (int)n[6];
	Whole w; w.time = (int64_t)n[7];
	std::vector<ZheLook> looks;
	while (r.at != r.end)
	{
		const uint64_t later = r.number(); const int bits = r.byte();
		if (r.bad || later > 0x40000000 || bits > 127 || (w.time += (int64_t)later) > 0x40000000 || looks.size() >= MOST_LOOKS) return false;
		for (int k = 0; k < 4; ++k) if (bits & 1 << k) for (int i = FIRST[k]; i < FIRST[k] + COUNT[k]; ++i)
		{
			const int64_t d = r.signedNumber();
			if (d < -40000000 || d > 40000000) return false;
			const int64_t v = w.v[i] + d, most = i < 3 ? 16000000 : i == 3 ? 2000000000 : 65536; // a million map units
			if (v < -most || v > most) return false;
			w.v[i] = (int32_t)v;
		}
		if (bits & 16) { w.b[0] = r.byte(); w.b[1] = r.byte(); }
		if (bits & 32) { w.b[2] = r.byte(); w.b[3] = r.byte(); }
		if (bits & 64) w.b[4] = r.byte();
		if (r.bad) return false;
		looks.push_back(look(w));
	}
	view.looks.swap(looks);
	return !view.looks.empty();
}

ZheLook zheViewAt(const ZhePlayerView &view, double time)
{
	if (view.looks.empty()) return ZheLook();
	const auto next = std::upper_bound(view.looks.begin(), view.looks.end(), time, [](double t, const ZheLook &l) { return t < l.time; });
	if (next == view.looks.begin()) return *next;
	ZheLook l = *(next - 1);
	if (next == view.looks.end()) return l;
	// A record comes a tenth of a second after the one before, or later: then nothing changed until shortly before it.
	const double begin = std::max((double)l.time, next->time - view.rate / 10.0 * 16);
	const float f = next->time > begin ? (float)std::clamp((time - begin) / (next->time - begin), 0.0, 1.0) : 1.f;
	const float x = next->x - l.x, y = next->y - l.y;
	if (x * x + y * y < 400 * 400) // farther in a tenth of a second is a jump, for example by a click on the minimap
	{
		l.x += x * f; l.y += y * f; l.z += (next->z - l.z) * f; l.up += (next->up - l.up) * f;
		float round = next->round - l.round; round -= std::floor(round + 0.5f); l.round += round * f;
	}
	l.mouseX += (next->mouseX - l.mouseX) * f; l.mouseY += (next->mouseY - l.mouseY) * f;
	return l;
}
