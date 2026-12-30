// SPDX-License-Identifier: GPL-3.0-or-later
// Replay file, version 2. The orders are EA's, only the file is another: a short plain start, then packed blocks.
// Version 1 is EA's .rep. Nothing is lost: unpacking gives the version 1 file back, byte for byte.
// These files come from strangers: everything is checked against limits, and a broken file is refused, never half read.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct ZheReplayInfo
{
	uint16_t rules = 0;     // kSimulationRules of the game that recorded it
	uint32_t map = 0;       // checksum of the map
	uint16_t rate = 30;     // steps a second
	std::string program;    // version of Coldwake, up to 32 characters
	std::string statistics; // JSON, see zhe_stats.h; may be empty
};
typedef std::vector<uint8_t> ZheBytes;

bool zheIsReplay2(const uint8_t *data, size_t size);
bool zhePackReplay(const ZheBytes &v1, const ZheReplayInfo &info, ZheBytes &v2);
bool zheReplayInfo(const ZheBytes &v2, ZheReplayInfo &info, std::string &error); // without unpacking the orders
bool zheUnpackReplay(const ZheBytes &v2, ZheBytes &v1, ZheReplayInfo &info, std::string &error);

// Also used for the player's view (zhe_view.cpp).
void zhePut(ZheBytes &out, uint64_t v); // seven bits in each byte, the smallest first
void zhePutSigned(ZheBytes &out, int64_t v);
struct ZheReader
{
	const uint8_t *at, *end; bool bad = false;
	ZheReader(const uint8_t *data, size_t size) : at(data), end(data + size) {}
	uint64_t number() { uint64_t v = 0; for (int s = 0; s < 64; s += 7) { if (at == end) break; const uint8_t b = *at++; v |= (uint64_t)(b & 127) << s; if (!(b & 128)) return v; } bad = true; return 0; }
	int64_t signedNumber() { const uint64_t v = number(); return (int64_t)(v >> 1) ^ -(int64_t)(v & 1); }
	uint8_t byte() { if (at == end) { bad = true; return 0; } return *at++; }
	const uint8_t *bytes(size_t n) { if ((size_t)(end - at) < n) { bad = true; return nullptr; } const uint8_t *p = at; at += n; return p; }
};
bool zheDeflate(const ZheBytes &in, ZheBytes &out, bool gzip);
bool zheInflate(const uint8_t *in, size_t size, size_t most, ZheBytes &out, bool gzip); // false when it would become larger than most
bool zheReadFile(const std::string &name, size_t most, ZheBytes &out);
bool zheWriteFile(const std::string &name, const ZheBytes &data); // through a second file, so a full disk destroys nothing
