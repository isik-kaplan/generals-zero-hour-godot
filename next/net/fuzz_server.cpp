// SPDX-License-Identifier: GPL-3.0-or-later
// Invents packets for the server and keeps those that reach new code. Build: clang++ -std=c++17 -g -O1 -fsanitize=fuzzer,address,undefined
// Each input is a list of packets: what kind, from whom, how long, then the bytes. Secrets and tokens are filled in, because nobody finds
// 64 bits by chance, and what a real member can send matters most. The server runs as it is, only without a network.
#include "room.h"
#include "udp.h"
#include "monocypher/monocypher-ed25519.h"
#include <cstdlib>
#include <ctime>
using namespace lockstep;
static void put(uint8_t *to, uint64_t v, int n) { for (int i = 0; i < n; ++i) to[i] = (uint8_t)(v >> (8 * i)); }
static uint64_t hashOf(const std::string &s) { uint64_t h = 14695981039346656037ull; for (unsigned char c : s) h = (h ^ c) * 1099511628211ull; return h; }
constexpr uint32_t kMade = 100u << 24 | 64u << 16;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static const uint64_t key[2] = {11, 22};
	static uint8_t signs[64], website[32]; static const bool once = [] { uint8_t seed[32] = {1}; crypto_ed25519_key_pair(signs, website, seed); return true; }(); (void)once;
	RoomServer server;
	server.tickets(website);
	server.fixedKey(key[0], key[1]);
	sockaddr_in who[4]{};
	for (int i = 0; i < 4; ++i) { who[i].sin_family = AF_INET; who[i].sin_addr.s_addr = htonl(0x0A000001 + (uint32_t)i); who[i].sin_port = htons((uint16_t)(4000 + i)); }
	const auto secret = [](int i) { return 1000ull + (uint64_t)i; };
	const auto join = [&](int i) { uint8_t b[29] = {0xC5}; put(b + 1, secret(i), 8); put(b + 9, hashOf("a room for tests"), 8); put(b + 17, kMade + 1 + (uint32_t)i, 4); put(b + 21, keyedHash(key[0], key[1], secret(i), (uint64_t)who[i].sin_addr.s_addr << 16 | who[i].sin_port), 8); server.arrived(who[i], b, sizeof b); };
	for (int i = 0; i < 3; ++i) join(i);
	{ uint8_t b[25] = {0xC9}; put(b + 1, secret(0), 8); put(b + 9, 7, 4); for (int i = 0; i < 3; ++i) put(b + 13 + 4 * i, kMade + 1 + (uint32_t)i, 4); server.arrived(who[0], b, sizeof b); }
	const auto token = [&](int i) { return keyedHash(secret(i), 0x5EA7, 7, kMade + 1) | 1; };
	for (int i = 0; i < 2; ++i) { const Bytes b = helloPacket(token(i), 5, 7, (uint8_t)i, 1); server.arrived(who[i], b.data(), b.size()); }
	static const uint8_t kinds[] = {0xC1, 0xC2, 0xC3, 0xC5, 0xC7, 0xC9, 0xCB, 0, 0xCE, 0xD0, 0xD2, 0xCF};
	for (size_t at = 0; at + 4 <= size;)
	{
		const uint8_t what = data[at], from = data[at + 1] & 3; const size_t length = (data[at + 2] | data[at + 3] << 8) % 1400; at += 4;
		if (what >= 0xF0) { server.arrived(who[0], nullptr, 0); continue; } // a turn passes
		Bytes b(data + at, data + at + (length < size - at ? length : size - at)); at += b.size();
		if (b.empty()) continue;
		const uint8_t kind = kinds[(what & 7) + (what & 32 ? 8 : 0) > 11 ? 7 : (what & 7) + (what & 32 ? 8 : 0)]; if (kind) b[0] = kind;
		if (b.size() >= 9 && !(what & 8)) put(b.data() + 1, kind == 0xC1 || kind == 0xC2 || kind == 0xC3 ? token(from) : secret(from), 8);
		if (kind == 0xCB && (what & 16) && b.size() >= 23) // a part of a file as a real host sends it: right match, right length
		{
			put(b.data() + 9, 7, 4); b[13] %= 14; b[14] = 0;
			const uint32_t whole = 1 + (b[15] | b[16] << 8) % (3 * (uint32_t)kFilePart), part = b[19] % 4; put(b.data() + 15, whole, 4); put(b.data() + 19, part, 4);
			const size_t begin = (size_t)part * kFilePart; b.resize(23 + (begin < whole ? (whole - begin < kFilePart ? whole - begin : kFilePart) : 1), 0x55);
		}
		if (kind == 0xD0 && (what & 16) && b.size() >= 13) put(b.data() + 9, kMade + 1 + (b[9] & 3), 4);
		if (kind == 0xD2 && (what & 16) && b.size() >= 17) { put(b.data() + 9, 7, 4); put(b.data() + 13, kMade + 1, 4); }
		if (kind == 0xCE && (what & 16) && b.size() > 9 + 2) // signed by the website, whatever is in it: what is behind the signature is reached too
		{
			Bytes t{2}; const uint64_t expiry = (uint64_t)time(nullptr) + 100; for (int i = 56; i >= 0; i -= 8) t.push_back((uint8_t)(expiry >> i));
			t.insert(t.end(), 16, b[9] & 3); const size_t length = b[10] % 24; t.push_back((uint8_t)length); for (size_t i = 0; i < length; ++i) t.push_back(11 + i < b.size() ? b[11 + i] : 'a');
			const char purpose[] = "coldwake match ticket"; Bytes m(purpose, purpose + sizeof purpose); m.insert(m.end(), t.begin(), t.end()); const uint64_t connection = keyedHash(secret(from), 0x71C4E7, 0, 0); for (int i = 56; i >= 0; i -= 8) m.push_back((uint8_t)(connection >> i));
			uint8_t s[64]; crypto_ed25519_sign(s, signs, m.data(), m.size()); t.insert(t.end(), s, s + 64); b.resize(9); b.insert(b.end(), t.begin(), t.end());
		}
		// An exact copy on the heap, so that a single byte read too far is noticed.
		uint8_t *exact = (uint8_t *)malloc(b.size()); memcpy(exact, b.data(), b.size()); server.arrived(who[from], exact, b.size()); free(exact);
	}
	server.status();
	return 0;
}
