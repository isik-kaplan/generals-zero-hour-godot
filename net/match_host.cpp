// SPDX-License-Identifier: GPL-3.0-or-later
#include "match_host.h"
#include "udp.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <list>
#include <map>
#include <mutex>
#include <thread>
#include <unordered_map>
#ifdef _WIN32
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#elif defined(__APPLE__)
#include <pthread/qos.h>
#endif

namespace lockstep
{
namespace
{
using Clock = std::chrono::steady_clock;
constexpr uint8_t kHello = 0xC2, kAsk = 0xC3, kPart = 0xC4, kRefused = 0x52;
void put(Bytes &b, uint64_t v, int n) { for (int i = 0; i < n; ++i) b.push_back((uint8_t)(v >> (8 * i))); }
uint64_t get(const uint8_t *&p, int n) { uint64_t v = 0; for (int i = 0; i < n; ++i) v |= (uint64_t)*p++ << (8 * i); return v; }
uint64_t tokenOf(const uint8_t *data) { const uint8_t *p = data + 1; return get(p, 8); } // of a packet that the relay has accepted
const auto kGone = std::chrono::seconds(getenv("ZHE_GONE") ? atoi(getenv("ZHE_GONE")) : 120); // nobody waits meanwhile, so a lost player gets time to come back, even to start the program again
constexpr auto kNeverCame = std::chrono::seconds(120); // loading can take long on a slow computer
constexpr size_t kMaxTurns = 30 * 60 * 60 * 8;         // eight hours

constexpr size_t kMaxFiles = 12, kMaxFileBytes = 24 << 20; // of one match
constexpr size_t kHistory = 320 << 20;                   // of all matches together; with the maps of room.cpp (256 MB) it must fit into the memory of compose.yml
constexpr double kFileRate = 8e6;                       // bytes a second for one player

struct Place { uint32_t address; bool person, here = false, left = false; sockaddr_in at{}; Clock::time_point heard; double fileBytes = 1e6; };
struct Match
{
	Match(uint32_t id, const std::vector<uint64_t> &tokens) : id(id), relay(tokens) {}
	void leaves(size_t seat) { places[seat].left = true; relay.setOut((int)seat); }
	uint32_t id;
	uint64_t owner = 0;
	Relay relay;
	uint32_t build = 0;
	std::vector<Place> places;
	bool reported = false;
	std::map<uint16_t, Bytes> files;
};

// Windows rounds waiting times up to 15 ms, in a minimised program even when it was told not to; everybody would feel that.
// And this thread needs very little time but needs it at once, also while the game keeps the processor busy.
void beOnTime()
{
#ifdef _WIN32
	timeBeginPeriod(1);
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
	PROCESS_POWER_THROTTLING_STATE state{};
	state.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
	state.ControlMask = 0x1 | 0x4; // execution speed, ignore timer resolution: both off
	SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &state, sizeof state);
#elif defined(__APPLE__)
	pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
}
} // namespace

int64_t microseconds() { return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count(); }

uint64_t keyedHash(uint64_t k0, uint64_t k1, uint64_t a, uint64_t b)
{
	uint64_t v0 = k0 ^ 0x736f6d6570736575ull, v1 = k1 ^ 0x646f72616e646f6dull, v2 = k0 ^ 0x6c7967656e657261ull, v3 = k1 ^ 0x7465646279746573ull;
	const auto turn = [](uint64_t x, int n) { return x << n | x >> (64 - n); };
	const auto round = [&] {
		v0 += v1; v1 = turn(v1, 13) ^ v0; v0 = turn(v0, 32); v2 += v3; v3 = turn(v3, 16) ^ v2;
		v0 += v3; v3 = turn(v3, 21) ^ v0; v2 += v1; v1 = turn(v1, 17) ^ v2; v2 = turn(v2, 32);
	};
	for (uint64_t m : {a, b, (uint64_t)16 << 56}) { v3 ^= m; round(); round(); v0 ^= m; }
	v2 ^= 0xff; round(); round(); round(); round();
	return v0 ^ v1 ^ v2 ^ v3;
}

Bytes helloPacket(uint64_t token, uint64_t session, uint32_t match, uint8_t seat, uint32_t build)
{
	Bytes b{kHello};
	put(b, token, 8); put(b, session, 8); put(b, match, 4); b.push_back(seat); put(b, build, 4);
	return b;
}

bool refused(const uint8_t *data, size_t size, uint64_t token)
{
	const uint8_t *p = data + 1;
	return size == 9 && data[0] == kRefused && get(p, 8) == token;
}

Bytes askPacket(uint64_t token, uint16_t file, const std::vector<uint32_t> &parts)
{
	Bytes b{kAsk};
	put(b, token, 8); put(b, file, 2);
	for (uint32_t p : parts) put(b, p, 4);
	return b;
}

bool readPart(const uint8_t *data, size_t size, uint64_t token, uint16_t &file, uint32_t &part, const uint8_t *&content, size_t &length)
{
	if (size < 16 || data[0] != kPart) return false;
	const uint8_t *p = data + 1;
	if (get(p, 8) != token) return false;
	file = (uint16_t)get(p, 2); part = (uint32_t)get(p, 4);
	content = p; length = size - 15;
	return true;
}

struct MatchHost::Impl
{
	Udp udp;
	bool opened = false;
	std::atomic<bool> stop{false};
	std::recursive_mutex lock;
	std::function<void(const sockaddr_in &, const uint8_t *, size_t)> others;
	std::function<bool(uint64_t, uint32_t)> proven;
	bool mayComeFrom(const Place &p, uint64_t token, const sockaddr_in &from) const { return !proven || p.at.sin_addr.s_addr == from.sin_addr.s_addr || proven(token, ntohl(from.sin_addr.s_addr)); }
	std::list<Match> matches;
	std::unordered_map<uint64_t, Match *> byToken; // of every seat that somebody may use
	std::thread thread;
	Match *matchOf(uint64_t token) const { const auto f = byToken.find(token); return f == byToken.end() ? nullptr : f->second; }
	void forget(const Match &m) { for (auto it = byToken.begin(); it != byToken.end();) if (it->second == &m) it = byToken.erase(it); else ++it; }

	void receive(const sockaddr_in &from, const uint8_t *data, size_t size)
	{
		if (size == 26 && data[0] == kHello)
		{
			const uint8_t *q = data + 1;
			const uint64_t token = get(q, 8), session = get(q, 8); const uint32_t id = (uint32_t)get(q, 4); const size_t seat = get(q, 1); const uint32_t build = (uint32_t)get(q, 4);
			const uint32_t address = ntohl(from.sin_addr.s_addr);
			for (Match &m : matches)
			{
				if (m.id != id || seat >= m.places.size() || (m.owner && m.relay.seatOf(token) != (int)seat)) continue;
				Place &p = m.places[seat];
				if (!mayComeFrom(p, token, from)) return;
				if (!p.person || (p.address && address != p.address && address >> 24 != 127)) return;
				if (m.build && build != m.build && m.relay.mayBegin((int)seat, token))
				{
					// Without this answer the program would wait for turns for ever.
					Bytes no{kRefused}; put(no, token, 8); udp.send(from, no.data(), no.size());
					if (!p.here && !p.left) { m.leaves(seat); m.relay.announce({kOtherBuild, (uint8_t)seat}); m.relay.announce({kSeatLeft, (uint8_t)seat}); }
					return;
				}
				if (p.left) return;
				const bool news = m.relay.sessionOf((int)seat) != session;
				if (m.relay.begin((int)seat, token, session, microseconds()) && news) { byToken[token] = &m; m.build = build; p.here = true; p.at = from; p.heard = Clock::now(); }
				return;
			}
			return;
		}
		if (size >= 15 && size <= 11 + 4 * 64 && data[0] == kAsk)
		{
			const uint8_t *p = data + 1;
			const uint64_t token = get(p, 8); const uint16_t file = (uint16_t)get(p, 2);
			if (Match *const found = matchOf(token))
			{
				Match &m = *found;
				const int seat = m.relay.seatOf(token);
				if (seat < 0) return;
				const auto f = m.files.find(file);
				if (f == m.files.end() || m.places[seat].at.sin_addr.s_addr != from.sin_addr.s_addr) return;
				while (p + 4 <= data + size && m.places[seat].fileBytes > 0)
				{
					const uint32_t part = (uint32_t)get(p, 4); const size_t at = (size_t)part * kFilePart;
					if (at >= f->second.size()) continue;
					Bytes b{kPart};
					put(b, token, 8); put(b, file, 2); put(b, part, 4);
					b.insert(b.end(), f->second.begin() + at, f->second.begin() + (std::min)(at + kFilePart, f->second.size()));
					udp.send(from, b.data(), b.size());
					m.places[seat].fileBytes -= (double)b.size();
				}
				return;
			}
			return;
		}
		if (Match *const found = size >= 9 ? matchOf(tokenOf(data)) : nullptr)
		{
			Match &m = *found; bool fresh = false;
			const int seat = m.relay.receive(data, size, microseconds(), &fresh);
			if (seat < 0) { if (others) others(from, data, size); return; }
			// Following the latest address lets a player change network in the middle of a match. A copy of an older packet,
			// sent by somebody else, does not count.
			if (fresh && m.places[seat].here && mayComeFrom(m.places[seat], tokenOf(data), from)) { m.places[seat].at = from; m.places[seat].heard = Clock::now(); }
			return;
		}
		if (others) others(from, data, size);
	}

	void tick()
	{
		const auto now = Clock::now();
		for (auto it = matches.begin(); it != matches.end();)
		{
			Match &m = *it;
			bool anybody = false;
			for (size_t i = 0; i < m.places.size(); ++i)
			{
				Place &p = m.places[i];
				if (!p.person) continue;
				const bool silent = now - p.heard > (p.here ? kGone : kNeverCame);
				if (silent && !p.left) { m.leaves(i); m.relay.announce({kSeatLeft, (uint8_t)i}); }
				if (!silent) anybody = true;
				p.fileBytes = (std::min)(p.fileBytes + kFileRate * kTurnUs / 1e6, 1e6);
			}
			for (int odd; (odd = m.relay.stranger()) >= 0;) if (!m.places[odd].left) { m.leaves(odd); m.relay.announce({kDesync, (uint8_t)odd}); }
			if (!m.reported && m.relay.desyncTurn() >= 0) { m.reported = true; m.relay.announce({kDesync, kEverySeat}); }
			if (m.relay.turnCount() % 30 == 0)
			{
				const size_t limit = (std::min)(kHistory / matches.size(), size_t(64) << 20);
				const int slowest = m.relay.trim(limit);
				if (slowest >= 0) { m.leaves(slowest); m.relay.announce({kSeatLeft, (uint8_t)slowest}); }
			}
			if (!anybody || m.relay.turnCount() > kMaxTurns) { forget(m); it = matches.erase(it); continue; }
			m.relay.closeTurn();
			++it;
		}
	}

	void sendAll()
	{
		const auto now = Clock::now(); const int64_t us = microseconds();
		for (Match &m : matches) for (size_t i = 0; i < m.places.size(); ++i)
			if (m.places[i].here && now - m.places[i].heard < kGone && m.relay.due((int)i, us)) for (const Bytes &b : m.relay.packetsFor((int)i, us)) udp.send(m.places[i].at, b.data(), b.size());
	}

	void run()
	{
		const auto step = std::chrono::microseconds(kTurnUs);
		auto next = Clock::now();
		uint8_t buffer[2048]; sockaddr_in from; int size; bool busy;
		beOnTime();
		while (!stop)
		{
			{
				std::lock_guard<std::recursive_mutex> hold(lock);
				// However much arrives, the turns are closed on time.
				for (int n = 0; (size = udp.receive(from, buffer, sizeof buffer)) >= 0 && (++n % 64 || Clock::now() < next);) if (size > 0) receive(from, buffer, (size_t)size);
				const auto now = Clock::now();
				if (now >= next)
				{
					tick();
					next += step;
					if (now > next + step * 10) next = now; // the machine was asleep: do not rush through the missed turns
				}
				sendAll();
				busy = !matches.empty();
			}
			const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(next - Clock::now()).count();
			udp.wait((int)(std::min)((std::max)((long long)left, 1ll), busy ? 5ll : 33ll));
		}
	}
};

MatchHost::MatchHost() : m(new Impl) {}
MatchHost::~MatchHost() { close(); }
void MatchHost::close() { m->stop = true; if (m->thread.joinable()) m->thread.join(); }
void MatchHost::others(std::function<void(const sockaddr_in &, const uint8_t *, size_t)> handler) { m->others = std::move(handler); }
void MatchHost::send(const sockaddr_in &to, const Bytes &data) { m->udp.send(to, data.data(), data.size()); }
void MatchHost::arrived(const sockaddr_in &from, const uint8_t *data, size_t size)
{
	std::lock_guard<std::recursive_mutex> hold(m->lock);
	if (size) m->receive(from, data, size); else { m->tick(); m->sendAll(); }
}
void MatchHost::locked(const std::function<void()> &work) { std::lock_guard<std::recursive_mutex> hold(m->lock); work(); }
void MatchHost::proven(std::function<bool(uint64_t, uint32_t)> asks) { m->proven = std::move(asks); }
bool MatchHost::has(uint32_t id, uint64_t owner) { std::lock_guard<std::recursive_mutex> hold(m->lock); for (const Match &x : m->matches) if (x.id == id && x.owner == owner) return true; return false; }

bool MatchHost::open(uint16_t port)
{
	if (m->opened) return true;
	if (!m->udp.open(port)) return false;
	m->opened = true;
	m->thread = std::thread([this] { m->run(); });
	return true;
}

void MatchHost::leave(uint32_t id, int seat)
{
	std::lock_guard<std::recursive_mutex> hold(m->lock);
	for (Match &match : m->matches)
	{
		if (match.id != id || seat < 0 || seat >= (int)match.places.size() || match.places[seat].left) continue;
		match.leaves(seat);
		match.relay.announce({kSeatLeft, (uint8_t)seat});
	}
}

int MatchHost::people()
{
	std::lock_guard<std::recursive_mutex> hold(m->lock);
	const auto now = Clock::now();
	int n = 0;
	for (const Match &match : m->matches) for (const Place &p : match.places) if (p.here && !p.left && now - p.heard < std::chrono::seconds(5)) ++n;
	return n;
}

void MatchHost::offer(uint32_t id, uint16_t file, Bytes data, uint64_t owner)
{
	std::lock_guard<std::recursive_mutex> hold(m->lock);
	for (Match &match : m->matches)
	{
		if (match.id != id || match.owner != owner) continue;
		size_t all = data.size(); for (const auto &f : match.files) if (f.first != file) all += f.second.size();
		if (all <= kMaxFileBytes && (match.files.count(file) || match.files.size() < kMaxFiles)) match.files[file] = std::move(data);
		return;
	}
}

void MatchHost::add(uint32_t id, const std::vector<Seat> &seats, uint32_t build, uint64_t owner)
{
	std::lock_guard<std::recursive_mutex> hold(m->lock);
	m->matches.remove_if([&](const Match &old) { const bool same = old.id == id && old.owner == owner; if (same) m->forget(old); return same; });
	std::vector<uint64_t> tokens; for (const Seat &s : seats) tokens.push_back(s.token);
	m->matches.emplace_front(id, tokens); for (const uint64_t token : tokens) if (token) m->byToken[token] = &m->matches.front(); m->matches.front().build = build; m->matches.front().owner = owner;
	for (const Seat &s : seats) { Place p; p.address = s.token ? 0 : s.address; p.person = s.address != 0; p.heard = Clock::now(); m->matches.front().places.push_back(p); }
}
} // namespace lockstep
