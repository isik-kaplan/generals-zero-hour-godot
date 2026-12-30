// SPDX-License-Identifier: GPL-3.0-or-later
// What a hostile player, or a stranger, can do to a match and to the server. Build with address and undefined-behaviour checks, and with monocypher.
#include "room.h"
#include "udp.h"
#include "monocypher/monocypher-ed25519.h"
#include "../gx/Godot/zhe_link.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
#include <thread>
using namespace lockstep;
static int bad = 0;
static void check(bool ok, const char *what) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++bad; }
static std::mt19937 rng(5);
static void put(Bytes &b, uint64_t v, int n) { for (int i = 0; i < n; ++i) b.push_back((uint8_t)(v >> (8 * i))); }
static Bytes damage(Bytes b, size_t keep) // keep: this many bytes at the front stay as they are
{
	if (b.size() > keep) for (int k = 1 + rng() % 6; k--;) { uint8_t &x = b[keep + rng() % (b.size() - keep)]; x = rng() % 3 ? (uint8_t)rng() : rng() % 2 ? 0xFF : 0; }
	if (rng() % 4 == 0) b.resize(keep + rng() % (b.size() - keep + 1));
	if (rng() % 8 == 0) for (int k = rng() % 40; k--;) b.push_back((uint8_t)rng());
	return b;
}

static uint8_t secretKey[64], publicKey[32], otherKey[64];
static void keys() { uint8_t seed[32], other[32]; for (int i = 0; i < 32; ++i) { seed[i] = (uint8_t)i; other[i] = 7; } crypto_ed25519_key_pair(secretKey, publicKey, seed); uint8_t unused[32]; crypto_ed25519_key_pair(otherKey, unused, other); }
static Bytes makeTicket(const std::string &name, uint8_t id, uint64_t connection, int64_t expiry, const uint8_t *key = secretKey, uint8_t version = 2)
{
	Bytes t{version}; for (int i = 56; i >= 0; i -= 8) t.push_back((uint8_t)((uint64_t)expiry >> i)); t.insert(t.end(), 16, id); t.push_back((uint8_t)name.size()); t.insert(t.end(), name.begin(), name.end());
	const char purpose[] = "coldwake match ticket"; Bytes m(purpose, purpose + sizeof purpose); m.insert(m.end(), t.begin(), t.end()); for (int i = 56; i >= 0; i -= 8) m.push_back((uint8_t)(connection >> i));
	uint8_t s[64]; crypto_ed25519_sign(s, key, m.data(), m.size()); t.insert(t.end(), s, s + 64); return t;
}

static void inTheMatch()
{
	puts("damaged packets with the right token, into a running match");
	Relay relay({11, 22, 33}); Client c[3] = {Client(11), Client(22), Client(33)}; int64_t now = 0;
	for (int i = 0; i < 3; ++i) relay.begin(i, 11 * (i + 1), 1, 0);
	int sent = 0, ran = 0, wrongOwner = 0, applied = 0; std::vector<int> last(3, -1); Turn t; uint32_t before = 0;
	for (int turn = 0; turn < 20000; ++turn)
	{
		now += kTurnUs;
		for (int i = 0; i < 3; ++i)
		{
			if (i == 1 && turn % 5 == 0 && c[1].submit({'g', (uint8_t)sent, (uint8_t)(sent >> 8)})) ++sent;
			if (i == 0 && turn % 3 == 0) c[0].submit(Bytes(rng() % 100, 'h'));
			const Bytes b = c[i].packet(now);
			if (i == 0) for (int k = 0; k < 10; ++k) { const Bytes d = damage(b, 9); applied += relay.receive(d.data(), d.size(), now) == 0; }
			else relay.receive(b.data(), b.size(), now);
			for (const Bytes &d : relay.packetsFor(i, now))
			{
				if (i == 2) for (int k = 0; k < 4; ++k) { const Bytes x = damage(d, 9); Client copy = c[2]; copy.receive(x.data(), x.size(), now); } // also the way back
				c[i].receive(d.data(), d.size(), now);
			}
			while (c[i].nextTurn(t)) for (const Command &x : t) if (i == 1 && x.data.size() == 3 && x.data[0] == 'g') { if (x.player == 1 && x.data[1] == (uint8_t)ran && x.data[2] == (uint8_t)(ran >> 8)) ++ran; else ++wrongOwner; }
		}
		relay.closeTurn(); before = c[1].executed();
	}
	printf("    %d of 200000 damaged packets were readable; the good player ran %u turns and %d of %d orders\n", applied, before, ran, sent);
	check(applied > 100, "some damaged packets were taken for real ones, or this tests nothing"); check(before > 19990 && ran >= sent - 2, "the good player's match goes on"); check(!wrongOwner, "nobody's order is given in the name of another");
	check(relay.historyBytes() < 3000000, "the history stays small");

	puts("checksums");
	{
		Relay r({1, 2, 3}); Client p[3] = {Client(1), Client(2), Client(3)}; for (int i = 0; i < 3; ++i) r.begin(i, i + 1, 1, 0);
		for (int k = 0; k < 600; ++k) { r.closeTurn(); if (k % 50 == 49) for (int i = 0; i < 3; ++i) { p[i].reportChecksum(k, k * 7 + (i == 2 && k > 300)); const Bytes b = p[i].packet(k); r.receive(b.data(), b.size(), k); } }
		check(r.stranger() == 2 && r.desyncTurn() < 0, "of three, the one who differs is named, the match goes on");
		int more = 0; for (int s; (s = r.stranger()) >= 0;) more |= s != 2; check(!more, "and nobody else is");
		Relay q({1, 2}); q.begin(0, 1, 1, 0); q.begin(1, 2, 1, 0);
		for (int k = 0; k < 100; ++k) q.closeTurn();
		for (int i = 0; i < 2; ++i) { p[i].reportChecksum(90, i); const Bytes b = p[i].packet(1); q.receive(b.data(), b.size(), 1); }
		check(q.desyncTurn() == 90 && q.stranger() < 0, "of two, nobody can tell who is right");
		Relay w({1, 2, 3}); for (int i = 0; i < 3; ++i) w.begin(i, i + 1, 1, 0);
		for (int k = 0; k < 100; ++k) w.closeTurn();
		for (int i = 0; i < 2; ++i) { p[i].reportChecksum(90, i); const Bytes b = p[i].packet(1); w.receive(b.data(), b.size(), 1); }
		for (int k = 0; k < 400; ++k) w.closeTurn();
		const bool waits = w.desyncTurn() < 0 && w.stranger() < 0; { p[2].reportChecksum(90, 1); const Bytes b = p[2].packet(1); w.receive(b.data(), b.size(), 1); }
		check(waits && w.stranger() == 0 && w.desyncTurn() < 0, "one against one waits for the slow third, who decides");
	}
	puts("old packets again, and a player who starts again");
	{
		Relay r({0, 0}); check(r.begin(0, 77, 100, 0) && !r.begin(0, 78, 200, 0), "a taken seat stays taken");
		Client a(77, 100); a.submit({1}); const Bytes first = a.packet(0); bool fresh = false; r.receive(first.data(), first.size(), 0, &fresh); const bool one = fresh;
		const Bytes second = a.packet(1); r.receive(second.data(), second.size(), 1, &fresh); r.receive(first.data(), first.size(), 2, &fresh);
		check(one && !fresh, "a copy of an older packet is noticed"); for (int i = 0; i < 100; ++i) r.closeTurn();
		check(!r.begin(0, 77, 101, 3) || r.sessionOf(0) == 101, "sessions only go up"); check(r.begin(0, 77, 5000, 4) && r.acknowledged(0) == 0 && !r.begin(0, 77, 100, 5), "a new session gets everything from the start, an old greeting does nothing");
		check(r.receive(second.data(), second.size(), 6) < 0, "packets of the old session are refused");
	}
	puts("a flood of large orders for ten minutes");
	{
		Relay r({1, 2}); Client f(1), n(2); r.begin(0, 1, 1, 0); r.begin(1, 2, 1, 0); int64_t at = 0;
		for (int k = 0; k < 18000; ++k)
		{
			at += kTurnUs; while (f.submit(Bytes(880, 9))) {}
			for (int i = 0; i < 2; ++i) { Client &c = i ? n : f; const Bytes b = c.packet(at); r.receive(b.data(), b.size(), at); for (const Bytes &d : r.packetsFor(i, at)) c.receive(d.data(), d.size(), at); while (c.nextTurn(t)) {} }
			r.closeTurn();
		}
		printf("    history %.1f MB\n", r.historyBytes() / 1e6); check(r.historyBytes() < 4500000, "limited to 6 KB a second"); const int who = r.trim(1 << 20); check(who < 0 && r.historyBytes() < 1 << 20, "what everybody has seen can be dropped");
	}
	puts("a match of 60 minutes for somebody who comes back: 80 ms there and back, 5% loss");
	{
		Relay r({1, 2}); Client a(1); r.begin(0, 1, 1, 0); r.begin(1, 2, 1, 0); int64_t at = 0;
		for (int k = 0; k < 108000; ++k) { at += kTurnUs; if (k % 4 == 0) a.submit(Bytes(20 + rng() % 40, 1)); const Bytes b = a.packet(at); r.receive(b.data(), b.size(), at); for (const Bytes &d : r.packetsFor(0, at)) a.receive(d.data(), d.size(), at); while (a.nextTurn(t)) {} r.closeTurn(); }
		Client b(2, 9); r.begin(1, 2, 9, at); struct Fly { int64_t at; bool up; Bytes d; }; std::deque<Fly> air; const int64_t begin = at; int64_t tick = at, close = at; size_t bytes = 0;
		while (b.buffered() + 5 < r.turnCount() && at - begin < 120000000)
		{
			at += 1000;
			while (!air.empty() && air.front().at <= at) { const Fly f = air.front(); air.pop_front(); if (f.up) r.receive(f.d.data(), f.d.size(), at); else b.receive(f.d.data(), f.d.size(), at); }
			if (at >= tick) { tick += kTurnUs; const Bytes p = b.packet(at); if (rng() % 20) air.push_back({at + 40000, true, p}); }
			if (at >= close) { close += kTurnUs; r.closeTurn(); }
			if (r.due(1, at)) for (Bytes &p : r.packetsFor(1, at)) { bytes += p.size(); if (rng() % 20) air.push_back({at + 40000, false, std::move(p)}); }
		}
		printf("    %.1f MB of history, all of it there after %.1f s, %.1f MB sent\n", r.historyBytes() / 1e6, (at - begin) / 1e6, bytes / 1e6); check(at - begin < 20000000, "the history arrives in less than 20 s");
	}
}

static void onTheServer()
{
	puts("the server, with real sockets, while two friends play");
	const uint16_t port = (uint16_t)(20000 + std::random_device{}() % 20000); const std::string text = std::to_string(port);
	RoomServer server; server.tickets(publicKey); if (!server.open(port)) { check(false, "server opens"); return; }
	RoomClient a("127.0.0.1", text, "friends"), b("127.0.0.1", text, "friends"), evil("127.0.0.1", text, "friends");
	const auto soon = [](const std::function<bool()> &f, int ms) { for (int i = 0; i < ms / 5; ++i) { if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return false; };
	check(soon([&] { return a.here() && b.here() && evil.here(); }, 5000), "everybody is let in");
	a.startMatch(501, {a.address(), b.address()});
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	// Somebody who knows the number of the match and shares the address, but not the secret, is faster than the friend.
	auto thief = zheLobbyLink(b.server(), b.port(), 501, 1, 0);
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	auto la = zheLobbyLink(a.server(), a.port(), 501, 0, 0, a.token(501, a.address())), lb = zheLobbyLink(b.server(), b.port(), 501, 1, 0, b.token(501, a.address()));

	std::atomic<bool> stop{false}; std::atomic<long> packets{0}, answers{0}, answered{0};
	std::thread attack([&] {
		Udp s; s.open(0); sockaddr_in to{}, from; Udp::resolve("127.0.0.1", text.c_str(), to); std::mt19937 r(9); uint8_t in[2048];
		// First gets in properly, to be allowed to say more.
		const uint64_t secret = 0x1234567890ull; uint64_t proof = 0; const auto join = [&] { Bytes j{0xC5}; put(j, secret, 8); uint64_t h = 14695981039346656037ull; for (unsigned char c : std::string("friends")) h = (h ^ c) * 1099511628211ull; put(j, h, 8); put(j, 100u << 24 | 64u << 16 | 77, 4); put(j, proof, 8); return j; };
		{ const Bytes j = join(); s.send(to, j.data(), j.size()); s.wait(500); const int n = s.receive(from, in, sizeof in); if (n == 17 && in[0] == 0xCD) memcpy(&proof, in + 9, 8); }
		{ const Bytes j = join(); s.send(to, j.data(), j.size()); s.wait(500); const int n = s.receive(from, in, sizeof in); if (n == 9 && in[0] == 0xC6) answers = 1; }
		while (!stop)
		{
			for (int k = 0; k < 50; ++k)
			{
				Bytes p; const int kind = r() % 13;
				if (kind < 2) { p.resize(r() % 1400); for (uint8_t &x : p) x = (uint8_t)r(); if (!p.empty()) p[0] = 0xC1 + r() % 20; }
				else if (kind == 2) p = {};
				else if (kind == 3) p = Bytes(1999 + r() % 3000, 0xC1);
				else if (kind == 4) { p = helloPacket(r(), r(), 501, (uint8_t)(r() % 9)); }
				else if (kind == 5) { p = {0xC7}; put(p, secret, 8); put(p, r() % 3 ? 0xFFFFFFFFu : a.address(), 4); p.resize(p.size() + r() % 1200, 0xEE); }
				else if (kind == 6) { p = {0xC9}; put(p, secret, 8); put(p, r() % 4 ? 600 + r() % 50 : 501, 4); for (int i = r() % 10; i--;) put(p, r() % 2 ? 100u << 24 | 64u << 16 | 77 : 0, 4); }
				else if (kind == 7) { p = {0xCB}; put(p, secret, 8); put(p, 600 + r() % 50, 4); put(p, r() % 20, 2); put(p, r() % 3 ? 16 << 20 : r(), 4); put(p, r() % 3 ? r() % 20000 : r(), 4); p.resize(p.size() + (r() % 2 ? 1024 : r() % 1100), 3); }
				else if (kind == 8) { p = join(); p.resize(1 + r() % 40, 1); }
				else if (kind == 9) { p = {(uint8_t)(0xCE + r() % 6)}; put(p, secret, 8); p.resize(p.size() + r() % 160, (uint8_t)r()); }
				else if (kind == 10) { p = {0xD0}; put(p, secret, 8); put(p, r() % 2 ? a.address() : r(), 4); }
				else if (kind == 11) { p = {0xD2}; put(p, secret, 8); put(p, 501, 4); put(p, a.address(), 4); }
				else { p = askPacket(r(), 1, std::vector<uint32_t>(64, r())); }
				s.send(to, p.data(), p.size()); ++packets;
			}
			while (s.receive(from, in, sizeof in) >= 0) ++answered;
			std::this_thread::sleep_for(std::chrono::microseconds(500));
		}
	});
	int turnsA = 0, turnsB = 0, orders = 0, mine = 0, foreign = 0, thieves = 0; std::vector<ZheOrder> o; const auto begin = std::chrono::steady_clock::now(); auto last = begin; double gap = 0;
	while (std::chrono::steady_clock::now() - begin < std::chrono::seconds(20))
	{
		la->poll(); lb->poll();
		if (mine < 200 && rng() % 8 == 0) la->submit({7, (uint8_t)mine++});
		for (int n = la->turnsToRun(); n-- > 0 && la->nextTurn(o);) ++turnsA;
		for (int n = lb->turnsToRun(); n-- > 0 && lb->nextTurn(o);)
		{
			const auto now = std::chrono::steady_clock::now(); if (turnsB++) gap = std::max(gap, std::chrono::duration<double, std::milli>(now - last).count()); last = now;
			for (auto &x : o) { if (x.slot == 0 && x.data.size() == 2 && x.data[1] == (uint8_t)orders) ++orders; else if (x.slot != kRelayPlayer) ++foreign; }
		}
		while (thief->nextTurn(o)) ++thieves;
		std::this_thread::sleep_for(std::chrono::milliseconds(3));
	}
	stop = true; attack.join();
	printf("    %ld hostile packets in 20 s, %ld answers; turns %d and %d, longest gap %.0f ms, orders %d of %d\n", packets.load(), answered.load(), turnsA, turnsB, gap, orders, mine); printf("    %s\n", server.status().c_str());
	check(answers == 1 && packets > 100000, "the attacker was really in the room and busy");
	check(turnsA > 570 && turnsB > 570, "the match runs at full speed"); check(gap < 400, "without a long stop"); check(orders >= mine - 3 && mine > 100, "all orders arrive"); check(!foreign, "nobody else gives orders");
	check(thieves == 0, "a stranger does not get the friend's seat, even when faster");

	puts("somebody whose address is not proven");
	{
		Udp s; s.open(0); sockaddr_in to{}, from; Udp::resolve("127.0.0.1", text.c_str(), to); uint8_t in[2048]; size_t got = 0, gave = 0;
		for (int i = 0; i < 100; ++i) { Bytes j{0xC5}; put(j, 5000 + i, 8); put(j, 1, 8); put(j, 100u << 24 | 64u << 16 | (900 + i), 4); put(j, 0, 8); s.send(to, j.data(), j.size()); gave += j.size(); }
		std::this_thread::sleep_for(std::chrono::milliseconds(300)); int n; while ((n = s.receive(from, in, sizeof in)) >= 0) got += n;
		const std::string now = server.status(); printf("    %s; sent %zu bytes, got %zu\n", now.c_str(), gave, got); check(got <= gave && got > 0 && atoi(now.c_str()) < 10, "gets less than was sent, and nobody is let in");
	}
}

// Works on the server as if packets came from any address, which a real attacker can fake.
static void guests()
{
	puts("a hostile guest of an open server");
	RoomServer server; server.fixedKey(1, 2);
	const auto from = [](uint32_t ip, uint16_t port) { sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(ip); a.sin_port = htons(port); return a; };
	const uint32_t made = 100u << 24 | 64u << 16;
	const auto join = [&](uint64_t secret, uint32_t address, const sockaddr_in &at) { Bytes j{0xC5}; put(j, secret, 8); put(j, 1, 8); put(j, address, 4); put(j, keyedHash(1, 2, secret, (uint64_t)at.sin_addr.s_addr << 16 | at.sin_port), 8); server.arrived(at, j.data(), j.size()); };
	const auto start = [&](uint64_t secret, uint32_t match, const std::vector<uint32_t> &people, const sockaddr_in &at) { Bytes b{0xC9}; put(b, secret, 8); put(b, match, 4); for (uint32_t p : people) put(b, p, 4); server.arrived(at, b.data(), b.size()); };
	const auto matches = [&] { const std::string s = server.status(); return atoi(s.c_str() + s.find(", ") + 2); };
	const auto playing = [&] { const std::string s = server.status(); return atoi(s.c_str() + s.rfind(", ") + 2); };
	const auto token = [&](uint64_t secret, uint32_t match, uint32_t host) { return keyedHash(secret, 0x5EA7, match, host) | 1; };
	const sockaddr_in host = from(0x0A000001, 1000), guest = from(0x0A000002, 1000), evil = from(0x0A000003, 1000), victim = from(0x0A000009, 1000);
	join(11, made + 1, host); join(12, made + 2, guest); join(13, made + 3, evil); check(atoi(server.status().c_str()) == 3, "three are in the lobby");

	start(13, 77, {made + 3, made + 2}, evil); start(11, 77, {made + 1, made + 2}, host);
	{ const Bytes a = helloPacket(token(11, 77, made + 1), 5, 77, 0, 1), b = helloPacket(token(12, 77, made + 1), 5, 77, 1, 1); server.arrived(host, a.data(), a.size()); server.arrived(guest, b.data(), b.size()); }
	check(matches() == 2 && playing() == 2, "a number that somebody else has taken first does not stop a match, both get their seats");

	// The turns would be sent to an address that never asked for them.
	{ const Bytes h = helloPacket(token(13, 77, made + 3), 5, 77, 0, 1); server.arrived(victim, h.data(), h.size()); check(playing() == 2, "a greeting from an address that is not the guest's own is not accepted"); server.arrived(evil, h.data(), h.size()); check(playing() == 3, "from the own one it is"); }

	// Parts of one file that do not agree about its length: the address checks see a write behind its memory. A server that is still well takes the right part.
	const auto give = [&](uint32_t whole, uint32_t part, size_t length) { Bytes b{0xCB}; put(b, 13, 8); put(b, 77, 4); put(b, 1, 2); put(b, whole, 4); put(b, part, 4); b.resize(b.size() + length, 0x55); server.arrived(evil, b.data(), b.size()); };
	give(1025, 0, 1024); for (uint32_t whole : {1u, 1024u, 2048u, 3000u, 16u << 20}) for (uint32_t part : {0u, 1u, 2u, 16383u}) for (size_t length : {1u, 952u, 1024u}) give(whole, part, length);
	give(1025, 1, 1); check(matches() == 2, "a file whose parts give different lengths does no harm");

	int most = 0; for (uint32_t i = 0; i < 100; ++i) { start(13, 1000 + i, {made + 3}, evil); most = matches(); }
	check(most <= 9, "one home cannot take all matches"); start(12, 5000, {made + 2}, guest); check(matches() == most + 1, "others still can");
	for (uint32_t i = 0; i < 100; ++i) join(100 + i, made + 100 + i, evil);
	check(atoi(server.status().c_str()) <= 18, "nor fill the lobby");
}

static void startedAgain()
{
	puts("a program that is started again greets first");
	const uint16_t port = (uint16_t)(20000 + std::random_device{}() % 20000); Udp s; if (!s.open(port)) { check(false, "port opens"); return; } sockaddr_in from{}; uint8_t in[2048];
	auto link = zheLobbyLink(0x7F000001, port, 9, 0, 0, 77); link->submit({1, 2, 3});
	int hellos = 0, others = 0; uint64_t session = 0;
	const auto listen = [&](int ms) { hellos = others = 0; const int64_t end = microseconds() + ms * 1000; while (microseconds() < end) { link->poll(); s.wait(5); for (int n; (n = s.receive(from, in, sizeof in)) >= 0;) if (n == 26 && in[0] == 0xC2) { ++hellos; memcpy(&session, in + 9, 8); } else ++others; } };
	listen(300); check(hellos > 3 && !others, "only greetings before the relay answers");
	const auto answer = [&](uint64_t number) { Relay r({77}); r.begin(0, 77, number, 0); for (int i = 0; i < 5; ++i) r.closeTurn(); for (const Bytes &b : r.packetsFor(0, 0)) s.send(from, b.data(), b.size()); };
	answer(session - 100000000); listen(300); check(hellos > 3 && !others && !link->buffered(), "a late packet for the program before is no answer");
	answer(session); listen(300); check(others > 3 && link->buffered() == 5, "the right answer is");
	// Why: such a packet used to shut the player out.
	Relay r({77}); r.begin(0, 77, 100, 0); Client again(77, 5000); const Bytes b = again.packet(0); r.receive(b.data(), b.size(), 0); check(!r.begin(0, 77, 5000, 1), "(the relay does refuse a greeting that comes after a packet)");
}

static void otherBuild()
{
	puts("different builds in one match");
	const uint16_t port = (uint16_t)(20000 + std::random_device{}() % 20000); MatchHost host; if (!host.open(port)) { check(false, "port opens"); return; }
	host.add(5, {{0x7F000001}, {0x7F000001}, {0x7F000001}}, 100);
	auto same = zheLobbyLink(0x7F000001, port, 5, 0, 0, 0, 100), other = zheLobbyLink(0x7F000001, port, 5, 1, 0, 0, 101), third = zheLobbyLink(0x7F000001, port, 5, 2, 0, 0, 100);
	std::vector<ZheOrder> o; int told = 0, left = 0, turns = 0;
	const auto play = [&](int ms) { const int64_t end = microseconds() + ms * 1000; while (microseconds() < end) { for (auto *l : {&same, &other, &third}) (*l)->poll(); while (same->nextTurn(o)) { ++turns; for (auto &x : o) if (x.slot == kRelayPlayer && x.data.size() == 2 && x.data[1] == 1) { told += x.data[0] == kOtherBuild; left += x.data[0] == kSeatLeft; } } std::this_thread::sleep_for(std::chrono::milliseconds(5)); } };
	play(1000);
	check(same->answer() == ZheLink::ACCEPTED && third->answer() == ZheLink::ACCEPTED && turns > 20, "equal builds play");
	check(other->answer() == ZheLink::REFUSED && !other->buffered(), "another build is refused and told so"); check(told == 1 && left == 1, "the others are told once, and do not wait");
	auto spy = zheLobbyLink(0x7F000001, port, 5, 2, 0, 0, 101); play(300);
	check(spy->answer() == ZheLink::NONE && told == 1 && third->answer() == ZheLink::ACCEPTED, "a stranger's other build does not remove a player who is there");
}

static void tickets()
{
	puts("tickets, read alone");
	{
		// RFC 8032, 7.1, tests 1 and 2: the library is the right one and built right
		const auto hex = [](const char *h) { Bytes b; for (; *h; h += 2) { unsigned v; sscanf(h, "%2x", &v); b.push_back((uint8_t)v); } return b; };
		const Bytes k1 = hex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a"), s1 = hex("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
		const Bytes k2 = hex("3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c"), s2 = hex("92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"); const uint8_t m2 = 0x72;
		check(!crypto_ed25519_check(s1.data(), k1.data(), nullptr, 0) && !crypto_ed25519_check(s2.data(), k2.data(), &m2, 1) && crypto_ed25519_check(s2.data(), k1.data(), &m2, 1), "the signatures of RFC 8032");
	}
	static constexpr int64_t now = 1800000000; Person p; const auto good = [&](const Bytes &t, uint64_t connection = 99, int64_t at = 1800000000) { uint8_t *exact = (uint8_t *)malloc(t.size() ? t.size() : 1); if (!t.empty()) memcpy(exact, t.data(), t.size()); const bool ok = readTicket(exact, t.size(), connection, publicKey, at, p); free(exact); return ok; };
	const Bytes t = makeTicket("ann", 5, 99, now + 300); check(good(t) && p.name == "ann" && p.id[0] == 5 && p.id[15] == 5 && t.size() == kMinTicket, "a right one counts");
	check(good(makeTicket("abcdefghij0123456_-Z", 5, 99, now + 300)) && p.name.size() == 20, "also with the longest name");
	int through = 0; for (size_t bit = 0; bit < t.size() * 8; ++bit) { Bytes x = t; x[bit / 8] ^= (uint8_t)(1 << bit % 8); through += good(x); } check(!through, "one changed bit at any place: refused");
	for (size_t n = 0; n < 200; ++n) { Bytes x = t; x.resize(n); through += n != t.size() && good(x); } check(!through, "too short, too long: refused");
	check(!good(t, 98), "made for another connection: refused"); check(!good(t, 99, now + 300) && !good(t, 99, now + 100000) && good(t, 99, now + 299), "expired: refused"); check(!good(makeTicket("ann", 5, 99, now + 100000)) && !good(makeTicket("ann", 5, 99, -1)), "valid for too long: refused");
	check(!good(makeTicket("ann", 5, 99, now + 300, otherKey)), "signed by somebody else: refused"); check(!good(makeTicket("ann", 5, 99, now + 300, secretKey, 1)), "another version: refused");
	for (const std::string &name : {std::string("a\nb"), std::string("a b"), std::string("ann\0", 4), std::string("ab"), std::string("abcdefghij0123456_-Zx"), std::string("\xc3\xa4nn")}) through += good(makeTicket(name, 5, 99, now + 300)); check(!through, "names with other characters or lengths, though signed: refused");
	for (int i = 0; i < 200000; ++i) { const Bytes x = damage(t, 0); through += x != t && good(x); } check(!through, "200000 damaged ones: refused");
	uint8_t k[32]; const std::string h(64, 'a'); check(readKey(h.c_str(), k) && k[31] == 0xAA && !readKey((h + "a").c_str(), k) && !readKey("", k) && !readKey((h.substr(1) + "g").c_str(), k), "the key's own form");

	puts("tickets, on a server with real sockets");
	const uint16_t port = (uint16_t)(20000 + std::random_device{}() % 20000); const std::string text = std::to_string(port); const int64_t real = time(nullptr);
	RoomServer server; server.tickets(publicKey); if (!server.open(port)) { check(false, "server opens"); return; }
	RoomClient a("127.0.0.1", text, "r"), b("127.0.0.1", text, "r"), thief("127.0.0.1", text, "r"), guest("127.0.0.1", text, "r"), elsewhere("127.0.0.1", text, "another");
	const auto soon = [](const std::function<bool()> &f, int ms = 8000) { for (int i = 0; i < ms / 5; ++i) { if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return false; };
	check(soon([&] { return a.here() && b.here() && thief.here() && guest.here() && elsewhere.here(); }), "five are here");
	const Bytes ofA = makeTicket("ann", 1, a.connection(), real + 300);
	a.ticket(ofA); b.ticket(makeTicket("bob", 2, b.connection(), real + 300)); thief.ticket(ofA);
	check(soon([&] { return a.known() == RoomClient::SIGNED_IN && b.known() == RoomClient::SIGNED_IN && thief.known() == RoomClient::REFUSED; }), "two are signed in, somebody else with the first one's ticket is not"); check(guest.known() == RoomClient::NO_ANSWER, "and the guest is a guest");
	check(soon([&] { return b.who(a.address(), p) && p.name == "ann" && p.id[0] == 1; }), "others are told who somebody is"); Person q; soon([&] { return b.who(thief.address(), q) || elsewhere.who(a.address(), q); }, 3000); check(q.name.empty(), "not of the thief, and not in another room");
	thief.ticket(makeTicket("eve", 3, thief.connection(), real - 1)); check(soon([&] { return thief.known() == RoomClient::REFUSED; }), "an expired one is refused");
	thief.ticket(makeTicket("eve", 3, thief.connection(), real + 300, otherKey)); check(soon([&] { return thief.known() == RoomClient::REFUSED; }), "a forged one is refused");

	a.startMatch(9, {a.address(), 0, b.address(), guest.address()}); RoomClient::Seats sa, sb, sg, none;
	check(soon([&] { return a.seats(9, a.address(), sa) && b.seats(9, a.address(), sb) && guest.seats(9, a.address(), sg); }), "the players of a match are told who sits where");
	check(sa.people.size() == 4 && sa.people[0].name == "ann" && sa.people[1].name.empty() && sa.people[2].name == "bob" && sa.people[2].id[3] == 2 && sa.people[3].name.empty(), "rightly"); check(!memcmp(sa.key, sb.key, 16) && !memcmp(sa.key, sg.key, 16), "with the same number for all"); check(!soon([&] { return thief.seats(9, a.address(), none); }, 2500), "nobody else is told");
	a.startMatch(10, {a.address(), b.address()}); RoomClient::Seats next; check(soon([&] { return b.seats(10, a.address(), next); }) && memcmp(next.key, sa.key, 16), "the next match has another number");

	{ RoomClient again("127.0.0.1", text, "r"); again.ticket(makeTicket("ann", 1, again.connection(), real + 300)); check(soon([&] { return again.known() == RoomClient::SIGNED_IN; }) && soon([&] { return server.status().find("(2 signed in)") != std::string::npos; }, 1000), "the same player again takes the place"); }
	b.ticket({}); check(soon([&] { return server.status().find("(1 signed in)") != std::string::npos; }, 3000), "signing out makes a guest");
	RoomServer old; const uint16_t p2 = (uint16_t)(port + 1); if (!old.open(p2)) return; RoomClient c("127.0.0.1", std::to_string(p2), "r"); c.ticket(makeTicket("ann", 1, c.connection(), real + 300)); check(soon([&] { return c.known() == RoomClient::GUEST; }), "a server without the website's key has guests only");

	puts("a flood of forged tickets");
	RoomServer busy; busy.tickets(publicKey); busy.fixedKey(1, 2); sockaddr_in at{}; at.sin_family = AF_INET; at.sin_port = htons(1000);
	for (uint32_t i = 0; i < 1600; ++i) { at.sin_addr.s_addr = htonl(0x0A000000 + i / 16); Bytes j{0xC5}; put(j, 100 + i, 8); put(j, 1, 8); put(j, (100u << 24 | 64u << 16) + 1 + i % 1000, 4); put(j, keyedHash(1, 2, 100 + i, (uint64_t)at.sin_addr.s_addr << 16 | at.sin_port), 8); busy.arrived(at, j.data(), j.size()); }
	Bytes forged = makeTicket("eve", 3, 5, real + 300, otherKey), packet{0xCE}; put(packet, 0, 8); packet.insert(packet.end(), forged.begin(), forged.end()); const int64_t begin = microseconds(); int sent = 0;
	for (; microseconds() - begin < 3000000; ++sent) { const uint32_t i = (uint32_t)sent % 200; at.sin_addr.s_addr = htonl(0x0A000000 + i / 16); for (int k = 0; k < 8; ++k) packet[1 + k] = (uint8_t)((uint64_t)(100 + i) >> (8 * k)); busy.arrived(at, packet.data(), packet.size()); }
	printf("    %d packets in 3 s\n", sent); check(sent > 20000, "are mostly thrown away unread"); check(busy.status().find("(0 signed in)") != std::string::npos, "and nobody gets in");
}

int main(int argc, char **) { keys(); tickets(); if (argc > 1) { puts(bad ? "FAILED" : "ALL PASSED"); return bad != 0; } inTheMatch(); guests(); startedAgain(); otherBuild(); onTheServer(); puts(bad ? "FAILED" : "ALL PASSED"); return bad != 0; }
