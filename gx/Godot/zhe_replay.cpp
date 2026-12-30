// SPDX-License-Identifier: GPL-3.0-or-later
#include "zhe_replay.h"
#include "../Core/GameEngine/Include/Common/ReplaceFile.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <zlib.h>

namespace
{
const char MAGIC[] = "CWREPLAY";
enum { START = 19, VERSION = 2 };
const size_t SHAPES = 16384; // kinds of orders in one file; every size of a selection is one, so some thousands are possible
const size_t MOST = 64u << 20; // of the version 1 file; 17 minutes with six players are 0.3 MB
// 1 the start of the version 1 file as it is; 2 kinds of orders (type and arguments), then one column for each of: 3 kind,
// 4 steps since the last order, 5 player, 6 checksums, 7 numbers of objects, 8 whole numbers, 9-12 the bytes of reals,
// 13-24 the bytes of places, 25 pixels, 26 other arguments; 27 what follows the last whole order; 28 not used;
// 29 statistics as JSON; 30 the end, CRC-32 of the version 1 file, not packed.
// Any number of times before the end: 40 what a player saw, the seat (1 byte) and a file of zhe_view.h as it is, not packed: both sizes are its own.
enum Tag { TAG_HEAD = 1, TAG_SHAPES, TAG_SHAPE, TAG_FRAME, TAG_WHO, TAG_CHECK, TAG_ID, TAG_NUMBER, TAG_REAL, TAG_PLACE = TAG_REAL + 4, TAG_PIXEL = TAG_PLACE + 12, TAG_OTHER, TAG_REST, TAG_RAW, TAG_STATISTICS, TAG_END, TAGS, TAG_VIEW = 40 };

enum { INTEGER, REAL, BOOLEAN, OBJECT, DRAWABLE, TEAM, LOCATION, PIXEL, REGION, TIMESTAMP, WIDECHAR, KINDS }; // as GameMessageArgumentDataType
const int SIZE[KINDS] = {4, 4, 1, 4, 4, 4, 12, 8, 16, 4, 2};
enum { LOGIC_CRC = 1095 }; // its argument is a checksum: nothing to gain from the one before

uint32_t get32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
void put32(ZheBytes &o, uint32_t v) { for (int i = 0; i < 4; ++i) o.push_back((uint8_t)(v >> 8 * i)); }

// Where the orders begin in a version 1 file, 0 when it is none that we know or one of its texts is longer than the
// recorder reads (1023 characters; the game writes far shorter ones).
size_t headSize(const ZheBytes &b)
{
	if (b.size() < 40 || (memcmp(b.data(), "GENREP", 6) && memcmp(b.data(), "GX60Z4", 6))) return 0;
	size_t p = 28;
	bool longer = false;
	const auto wide = [&] { const size_t from = p; while (p + 2 <= b.size() && (b[p] || b[p + 1])) p += 2; longer = longer || p - from > 1023 * 2; p += 2; };
	const auto narrow = [&] { const size_t from = p; while (p < b.size() && b[p]) ++p; longer = longer || p - from > 1023; ++p; };
	wide(); p += 16; wide(); wide(); p += 12; narrow(); narrow(); p += 16;
	return !longer && p <= b.size() ? p : 0;
}

struct Columns
{
	ZheBytes part[TAGS];
	std::map<std::pair<int, int>, int32_t> last; // numbers are written as the difference to the last one of their kind
	int32_t &before(int kind, int type, int index) { return kind == OBJECT || kind == DRAWABLE ? last[{-1, kind}] : last[{type, std::min(index, 3)}]; }
};
Tag columnOf(int kind, int type) { return type == LOGIC_CRC ? TAG_CHECK : kind == OBJECT || kind == DRAWABLE ? TAG_ID : TAG_NUMBER; }
}

void zhePut(ZheBytes &out, uint64_t v) { while (v > 127) { out.push_back((uint8_t)(v | 128)); v >>= 7; } out.push_back((uint8_t)v); }
void zhePutSigned(ZheBytes &out, int64_t v) { zhePut(out, (uint64_t)v << 1 ^ (uint64_t)(v >> 63)); }

bool zheDeflate(const ZheBytes &in, ZheBytes &out, bool gzip)
{
	z_stream z = {};
	if (deflateInit2(&z, 9, Z_DEFLATED, gzip ? 31 : -15, 9, Z_DEFAULT_STRATEGY) != Z_OK) return false;
	out.resize(deflateBound(&z, (uLong)in.size()) + 64);
	z.next_in = (Bytef *)in.data(); z.avail_in = (uInt)in.size(); z.next_out = out.data(); z.avail_out = (uInt)out.size();
	const int r = deflate(&z, Z_FINISH);
	out.resize(z.total_out); deflateEnd(&z);
	return r == Z_STREAM_END;
}

bool zheInflate(const uint8_t *in, size_t size, size_t most, ZheBytes &out, bool gzip)
{
	out.clear();
	z_stream z = {};
	if (inflateInit2(&z, gzip ? 31 : -15) != Z_OK) return false;
	z.next_in = (Bytef *)in; z.avail_in = (uInt)size;
	int r = Z_OK;
	while (r == Z_OK)
	{
		const size_t had = out.size(), more = std::min<size_t>(most + 1 - had, std::max<size_t>(4096, had)); // grows only as far as there is really data
		if (!more) break;
		out.resize(had + more); z.next_out = out.data() + had; z.avail_out = (uInt)more;
		r = inflate(&z, Z_NO_FLUSH);
		out.resize(had + more - z.avail_out);
		if (r == Z_OK && z.avail_out) break; // the data ends too early
	}
	inflateEnd(&z);
	return r == Z_STREAM_END && out.size() <= most;
}

bool zheReadFile(const std::string &name, size_t most, ZheBytes &out)
{
	out.clear();
	FILE *f = fopen(name.c_str(), "rb");
	if (!f) return false;
	uint8_t part[16384];
	for (size_t n; out.size() <= most && (n = fread(part, 1, sizeof part, f)) > 0;) out.insert(out.end(), part, part + n);
	const bool good = !ferror(f) && out.size() <= most;
	fclose(f);
	return good;
}

bool zheWriteFile(const std::string &name, const ZheBytes &data)
{
	const std::string other = name + ".new";
	FILE *f = fopen(other.c_str(), "wb");
	if (!f) return false;
	bool good = fwrite(data.data(), 1, data.size(), f) == data.size();
	good = fclose(f) == 0 && good;
	if (good) return replaceFile(other, name);
	remove(other.c_str());
	return false;
}

bool zheIsReplay2(const uint8_t *data, size_t size) { return size >= 8 && !memcmp(data, MAGIC, 8); }

bool zhePackReplay(const ZheBytes &v1, const ZheReplayInfo &info, ZheBytes &v2)
{
	v2.clear();
	const size_t head = headSize(v1);
	if (!head || v1.size() > MOST) return false;
	Columns c; std::map<std::string, uint32_t> shapes; uint32_t frame = 0;
	c.part[TAG_HEAD].assign(v1.begin(), v1.begin() + head);
	size_t p = head;
	while (p + 13 <= v1.size())
	{
		// A shape is the kind of order with the kinds of its arguments; there are few of them.
		const int kinds = v1[p + 12]; const size_t shapeEnd = p + 13 + kinds * 2;
		if (shapeEnd > v1.size()) break;
		size_t end = shapeEnd; bool known = true;
		for (int i = 0; i < kinds; ++i) { const int kind = v1[p + 13 + i * 2]; if (kind >= KINDS) { known = false; break; } end += (size_t)SIZE[kind] * v1[p + 14 + i * 2]; }
		const uint32_t now = get32(&v1[p]);
		if (!known || end > v1.size() || now < frame || shapes.size() >= SHAPES) break; // from here on it is kept as it is
		std::string shape(v1.begin() + p + 4, v1.begin() + p + 8); shape.append(v1.begin() + p + 12, v1.begin() + shapeEnd);
		const auto found = shapes.emplace(shape, (uint32_t)shapes.size());
		if (found.second) c.part[TAG_SHAPES].insert(c.part[TAG_SHAPES].end(), shape.begin(), shape.end());
		zhePut(c.part[TAG_SHAPE], found.first->second); zhePut(c.part[TAG_FRAME], now - frame); zhePutSigned(c.part[TAG_WHO], (int32_t)get32(&v1[p + 8]));
		frame = now;
		const int type = (int)get32(&v1[p + 4]); const uint8_t *a = &v1[0] + shapeEnd; int index = 0;
		for (int i = 0; i < kinds; ++i)
		{
			const int kind = v1[p + 13 + i * 2];
			for (int n = v1[p + 14 + i * 2]; n > 0; --n, ++index, a += SIZE[kind])
				switch (kind)
				{
					case INTEGER: case OBJECT: case DRAWABLE: case TEAM: case TIMESTAMP:
					{
						const Tag t = columnOf(kind, type);
						if (t == TAG_CHECK) { c.part[t].insert(c.part[t].end(), a, a + 4); break; }
						int32_t &before = c.before(kind, type, index); const int32_t v = (int32_t)get32(a);
						zhePutSigned(c.part[t], (int64_t)v - before); before = v; break;
					}
					case REAL: for (int k = 0; k < 4; ++k) c.part[TAG_REAL + k].push_back(a[k]); break; // equal bytes of all numbers together pack best
					case LOCATION: for (int k = 0; k < 12; ++k) c.part[TAG_PLACE + k].push_back(a[k]); break;
					case PIXEL: case REGION: for (int k = 0; k < SIZE[kind]; k += 4) zhePutSigned(c.part[TAG_PIXEL], (int32_t)get32(a + k)); break;
					default: c.part[TAG_OTHER].insert(c.part[TAG_OTHER].end(), a, a + SIZE[kind]); break;
				}
		}
		p = end;
	}
	c.part[TAG_REST].assign(v1.begin() + p, v1.end());
	c.part[TAG_STATISTICS].assign(info.statistics.begin(), info.statistics.end());

	const std::string program = info.program.substr(0, 32);
	v2.insert(v2.end(), MAGIC, MAGIC + 8); v2.push_back(VERSION); v2.push_back(0);
	v2.push_back((uint8_t)info.rules); v2.push_back((uint8_t)(info.rules >> 8)); put32(v2, info.map);
	v2.push_back((uint8_t)info.rate); v2.push_back((uint8_t)(info.rate >> 8));
	v2.push_back((uint8_t)program.size()); v2.insert(v2.end(), program.begin(), program.end());
	for (int t = 1; t < TAG_END; ++t)
	{
		if (c.part[t].empty()) continue;
		ZheBytes packed;
		if (!zheDeflate(c.part[t], packed, false)) return false;
		v2.push_back((uint8_t)t); zhePut(v2, c.part[t].size()); zhePut(v2, packed.size()); v2.insert(v2.end(), packed.begin(), packed.end());
	}
	v2.push_back(TAG_END); zhePut(v2, 4); zhePut(v2, 4); put32(v2, (uint32_t)crc32(crc32(0, nullptr, 0), v1.data(), (uInt)v1.size()));

	ZheBytes back; ZheReplayInfo same; std::string error; // a replay that cannot be read back is worse than a large one
	if (zheUnpackReplay(v2, back, same, error) && back == v1) return true;
	v2.clear(); return false;
}

namespace
{
struct Block { const uint8_t *data = nullptr; size_t size = 0, full = 0; };
bool blocksOf(const ZheBytes &v2, ZheReplayInfo &info, Block (&blocks)[TAGS], std::string &error, std::vector<Block> *views = nullptr)
{
	info = ZheReplayInfo();
	if (!zheIsReplay2(v2.data(), v2.size()) || v2.size() < START) { error = "this is not a replay of Coldwake"; return false; }
	if (v2[8] != VERSION) { error = "this replay was written by a newer version of Coldwake"; return false; }
	info.rules = (uint16_t)(v2[10] | v2[11] << 8); info.map = get32(&v2[12]); info.rate = (uint16_t)(v2[16] | v2[17] << 8);
	error = "this replay is damaged";
	if (v2[18] > 32 || v2.size() < (size_t)START + v2[18] || (info.rate != 30 && info.rate != 60)) return false;
	info.program.assign(v2.begin() + START, v2.begin() + START + v2[18]);
	ZheReader r(&v2[0] + START + v2[18], v2.size() - START - v2[18]);
	size_t all = 0;
	while (true)
	{
		const uint8_t tag = r.byte(); const uint64_t full = r.number(), size = r.number();
		if (r.bad || full > MOST || size > (uint64_t)(r.end - r.at) || (all += (size_t)full) > MOST) return false;
		const uint8_t *data = r.bytes((size_t)size);
		if (tag && tag < TAGS) { if (blocks[tag].data) return false; blocks[tag] = {data, (size_t)size, (size_t)full}; } // others are from a later version and may be left out
		if (tag == TAG_VIEW && views) views->push_back({data, (size_t)size, (size_t)full});
		if (tag == TAG_END) return size == 4;
	}
}
bool textOf(const Block &b, std::string &out)
{
	ZheBytes all;
	if (!b.data) return true;
	if (!zheInflate(b.data, b.size, b.full, all, false) || all.size() != b.full) return false;
	out.assign(all.begin(), all.end()); return true;
}
}

bool zheReplayInfo(const ZheBytes &v2, ZheReplayInfo &info, std::string &error)
{
	Block blocks[TAGS];
	if (!blocksOf(v2, info, blocks, error) || !textOf(blocks[TAG_STATISTICS], info.statistics)) return false;
	error.clear(); return true;
}

bool zheUnpackReplay(const ZheBytes &v2, ZheBytes &v1, ZheReplayInfo &info, std::string &error)
{
	v1.clear();
	Block blocks[TAGS];
	if (!blocksOf(v2, info, blocks, error) || !textOf(blocks[TAG_STATISTICS], info.statistics)) return false;
	Columns c;
	for (int t = 1; t < TAG_STATISTICS; ++t)
		if (blocks[t].data && (!zheInflate(blocks[t].data, blocks[t].size, blocks[t].full, c.part[t], false) || c.part[t].size() != blocks[t].full)) return false;
	struct Shape { uint32_t type; std::vector<uint8_t> kinds; };
	std::vector<Shape> shapes;
	for (ZheReader r(c.part[TAG_SHAPES].data(), c.part[TAG_SHAPES].size()); r.at != r.end;)
	{
		const uint8_t *type = r.bytes(4); const size_t n = r.byte(); const uint8_t *kinds = r.bytes(n * 2);
		if (r.bad || shapes.size() >= SHAPES) return false;
		for (size_t i = 0; i < n; ++i) if (kinds[i * 2] >= KINDS) return false;
		shapes.push_back({get32(type), std::vector<uint8_t>(kinds, kinds + n * 2)});
	}
	std::vector<ZheReader> r; for (const ZheBytes &b : c.part) r.emplace_back(b.data(), b.size());
	v1 = c.part[TAG_HEAD];
	if (v1.empty() || headSize(v1) != v1.size()) { v1.clear(); return false; }
	uint32_t frame = 0;
	while (r[TAG_SHAPE].at != r[TAG_SHAPE].end)
	{
		const uint64_t s = r[TAG_SHAPE].number();
		if (s >= shapes.size() || v1.size() > MOST) return false;
		const Shape &shape = shapes[(size_t)s];
		frame += (uint32_t)r[TAG_FRAME].number();
		put32(v1, frame); put32(v1, shape.type); put32(v1, (uint32_t)r[TAG_WHO].signedNumber());
		v1.push_back((uint8_t)(shape.kinds.size() / 2)); v1.insert(v1.end(), shape.kinds.begin(), shape.kinds.end());
		int index = 0;
		for (size_t i = 0; i < shape.kinds.size(); i += 2)
			for (int n = shape.kinds[i + 1]; n > 0; --n, ++index)
			{
				const int kind = shape.kinds[i];
				switch (kind)
				{
					case INTEGER: case OBJECT: case DRAWABLE: case TEAM: case TIMESTAMP:
					{
						const Tag t = columnOf(kind, (int)shape.type);
						if (t == TAG_CHECK) { const uint8_t *b = r[t].bytes(4); if (!b) return false; v1.insert(v1.end(), b, b + 4); break; }
						int32_t &before = c.before(kind, (int)shape.type, index);
						before = (int32_t)(uint32_t)((uint64_t)(int64_t)before + (uint64_t)r[t].signedNumber()); put32(v1, (uint32_t)before); break;
					}
					case REAL: for (int k = 0; k < 4; ++k) v1.push_back(r[TAG_REAL + k].byte()); break;
					case LOCATION: for (int k = 0; k < 12; ++k) v1.push_back(r[TAG_PLACE + k].byte()); break;
					case PIXEL: case REGION: for (int k = 0; k < SIZE[kind]; k += 4) put32(v1, (uint32_t)r[TAG_PIXEL].signedNumber()); break;
					default: { const uint8_t *b = r[TAG_OTHER].bytes(SIZE[kind]); if (!b) return false; v1.insert(v1.end(), b, b + SIZE[kind]); break; }
				}
			}
		for (const ZheReader &one : r) if (one.bad) return false;
	}
	v1.insert(v1.end(), c.part[TAG_REST].begin(), c.part[TAG_REST].end());
	if (v1.size() > MOST || get32(blocks[TAG_END].data) != (uint32_t)crc32(crc32(0, nullptr, 0), v1.data(), (uInt)v1.size())) { v1.clear(); return false; }
	error.clear(); return true;
}

std::vector<ZheReplayView> zheReplayViews(const ZheBytes &v2)
{
	Block blocks[TAGS]; std::vector<Block> found; ZheReplayInfo info; std::string error; std::vector<ZheReplayView> views;
	if (!blocksOf(v2, info, blocks, error, &found)) return views;
	bool there[ZHE_VIEW_SEATS] = {};
	for (const Block &b : found)
	{
		if (b.size < 2 || b.size != b.full || b.size - 1 > ZHE_VIEW_MOST || b.data[0] >= ZHE_VIEW_SEATS || there[b.data[0]]) continue;
		there[b.data[0]] = true;
		views.push_back({b.data[0], ZheBytes(b.data + 1, b.data + b.size)});
	}
	return views;
}

bool zheSetReplayViews(const ZheBytes &v2, const std::vector<ZheReplayView> &views, ZheBytes &out)
{
	out.clear();
	Block blocks[TAGS]; ZheReplayInfo info; std::string error;
	if (!blocksOf(v2, info, blocks, error)) return false;
	ZheReader r(&v2[0] + START + v2[18], v2.size() - START - v2[18]);
	out.assign(v2.begin(), v2.begin() + START + v2[18]);
	size_t all = 0;
	while (true)
	{
		const uint8_t *from = r.at; const uint8_t tag = r.byte(); const size_t full = (size_t)r.number(); r.bytes((size_t)r.number());
		if (tag == TAG_VIEW) continue;
		all += full;
		if (tag != TAG_END) { out.insert(out.end(), from, r.at); continue; }
		bool there[ZHE_VIEW_SEATS] = {};
		for (const ZheReplayView &v : views)
		{
			const size_t size = v.data.size() + 1;
			if (v.seat < 0 || v.seat >= ZHE_VIEW_SEATS || there[v.seat] || v.data.empty() || v.data.size() > ZHE_VIEW_MOST || all + size > MOST) continue;
			there[v.seat] = true; all += size;
			out.push_back(TAG_VIEW); zhePut(out, size); zhePut(out, size); out.push_back((uint8_t)v.seat); out.insert(out.end(), v.data.begin(), v.data.end());
		}
		out.insert(out.end(), from, r.at);
		return true;
	}
}
