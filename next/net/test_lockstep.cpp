// SPDX-License-Identifier: GPL-3.0-or-later
// Runs whole matches over a simulated bad network, in virtual time.
#include "lockstep.h"
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <queue>
#include <random>
using namespace lockstep;

struct Net { int delay, jitter; double loss; };
struct Flying { int at; uint64_t order; int to; Bytes data; bool operator<(const Flying &o) const { return at != o.at ? at > o.at : order > o.order; } };
struct Peer
{
	Peer(uint64_t token, Net n) : c(token), net(n) {}
	Client c; Net net; int capacity = 100; // capacity: turns this PC can simulate per tick
	uint32_t hash = 2166136261u; std::vector<uint32_t> history; std::vector<int> sentAt; std::vector<int> got; long delaySum = 0; int delayMax = 0, seen = 0, submitted = 0;
};
struct Result { std::vector<Peer> peers; int64_t desync; uint32_t turns; };
static int failures = 0;
static int64_t us(int ms) { return (int64_t)ms * kTurnUs / kTurnMs; } // here a turn is 33 ms, not 33.333
static void check(bool ok, const char *what) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++failures; }

// hook(tick, peers) can change conditions while the match runs.
static Result play(std::vector<Net> nets, int ticks, unsigned seed, std::function<void(int, std::vector<Peer> &)> hook = {})
{
	std::mt19937 rng(seed); std::priority_queue<Flying> air; uint64_t order = 0; std::vector<uint64_t> tokens; std::vector<Peer> ps;
	for (size_t i = 0; i < nets.size(); ++i) { tokens.push_back(((uint64_t)rng() << 32) | rng()); ps.push_back(Peer(tokens[i], nets[i])); }
	Relay relay(tokens); for (size_t i = 0; i < tokens.size(); ++i) relay.begin((int)i, tokens[i], 1, 0);
	auto chance = [&](double p) { return std::uniform_real_distribution<>(0, 1)(rng) < p; };
	auto send = [&](int now, const Net &n, int to, Bytes b) {
		if (chance(n.loss)) return;
		for (int copies = chance(0.01) ? 2 : 1; copies--;) air.push({now + n.delay + (n.jitter ? (int)(rng() % n.jitter) : 0), order++, to, b});
	};
	const int quiet = 600; // no new orders at the end, so that everything can arrive
	for (int tick = 0; tick < ticks + quiet; ++tick)
	{
		if (hook) hook(tick, ps);
		for (int ms = tick * kTurnMs; ms < (tick + 1) * kTurnMs; ++ms)
		{
			for (size_t i = 0; i < ps.size(); ++i) if (relay.due((int)i, us(ms))) for (Bytes &b : relay.packetsFor((int)i, us(ms))) { if (b.size() > kMaxPacket) { check(false, "packet too large"); } send(ms, ps[i].net, (int)i, b); }
			while (!air.empty() && air.top().at <= ms)
			{
				Flying f = air.top(); air.pop();
				if (f.to < 0) relay.receive(f.data.data(), f.data.size(), us(ms)); else ps[f.to].c.receive(f.data.data(), f.data.size(), us(ms));
			}
			for (size_t i = 0; i < ps.size(); ++i)
			{
				if (ms % kTurnMs != (int)(i * 7 % kTurnMs)) continue; // PCs do not tick at the same moment
				Peer &p = ps[i];
				if (tick < ticks && rng() % 6 == 0)
				{
					Bytes b{(uint8_t)p.submitted, (uint8_t)(p.submitted >> 8)}; b.resize(2 + rng() % 40, (uint8_t)i);
					if (p.c.submit(b)) { ++p.submitted; p.sentAt.push_back(ms); }
				}
				Turn t;
				for (int n = std::min(p.c.turnsToRun(us(ms)), p.capacity); n-- > 0 && p.c.nextTurn(t);)
				{
					for (const Command &c : t)
					{
						p.hash = (p.hash ^ c.player) * 16777619u; for (uint8_t v : c.data) p.hash = (p.hash ^ v) * 16777619u;
						if (c.player == i) { int id = c.data[0] | c.data[1] << 8; p.got.push_back(id); int d = ms - p.sentAt[id]; p.delaySum += d; p.delayMax = std::max(p.delayMax, d); ++p.seen; }
					}
					p.hash = (p.hash ^ 77) * 16777619u; p.history.push_back(p.hash); p.c.reportChecksum(p.c.executed() - 1, p.hash);
				}
				send(ms, p.net, -1, p.c.packet(us(ms)));
			}
		}
		relay.closeTurn();
	}
	return {ps, relay.desyncTurn(), relay.turnCount()};
}

static void verify(const Result &r)
{
	bool same = true, once = true, caught = true;
	for (const Peer &p : r.peers)
	{
		for (size_t t = 0; t < std::min(p.history.size(), r.peers[0].history.size()); ++t) same &= p.history[t] == r.peers[0].history[t];
		once &= (int)p.got.size() == p.submitted; for (size_t i = 0; i < p.got.size(); ++i) once &= p.got[i] == (int)i;
		caught &= p.history.size() + 40 >= r.turns;
	}
	for (size_t i = 0; i < r.peers.size(); ++i) { const Peer &p = r.peers[i]; printf("    player %zu: order delay avg %ld ms, max %d ms, waited %u of %u ticks, reserve %.1f\n", i, p.seen ? p.delaySum / p.seen : 0, p.delayMax, p.c.starvedTicks(), r.turns, p.c.targetBuffer()); }
	check(same, "every turn has the same checksum on every PC"); check(once, "every order ran exactly once and in order"); check(caught, "everybody is up to date at the end"); check(r.desync < 0, "no false desync alarm");
}

int main()
{
	const int five = 9000; // five minutes of play
	puts("good network, 4 players"); { auto r = play({{20, 5, 0}, {20, 5, 0}, {30, 5, 0}, {15, 5, 0}}, five, 1); verify(r); for (auto &p : r.peers) check(p.c.starvedTicks() < 30, "practically no waiting"); }
	puts("bad network: 5% loss, 60-110 ms, 8 players"); verify(play(std::vector<Net>(8, Net{60, 50, 0.05}), five, 2));
	puts("awful network: 25% loss for one player"); { auto r = play({{20, 5, 0}, {20, 5, 0.001}, {80, 120, 0.25}}, five, 3); verify(r); check(r.peers[0].c.starvedTicks() < 30, "the good players are not affected"); }
	puts("one PC too slow for 60 seconds"); {
		uint32_t before = 0, after = 0; auto r = play({{20, 5, 0}, {20, 5, 0}}, five, 4, [&](int t, std::vector<Peer> &p) { p[1].capacity = (t > 2000 && t < 3800 && t % 2) ? 0 : 100; if (t > 2000 && t < 3800 && !(t % 2)) p[1].capacity = 1; if (t == 2000) before = p[0].c.starvedTicks(); if (t == 3800) { after = p[0].c.starvedTicks(); printf("    slow PC was %d turns behind\n", (int)p[0].c.executed() - (int)p[1].c.executed()); } });
		verify(r); check(after == before, "the fast PC never waited for the slow one"); }
	puts("one player offline for 20 seconds"); {
		uint32_t before = 0, after = 0; auto r = play({{20, 5, 0}, {20, 5, 0}, {20, 5, 0}}, five, 5, [&](int t, std::vector<Peer> &p) { p[2].net.loss = (t > 3000 && t < 3600) ? 1 : 0; if (t == 3000) before = p[0].c.starvedTicks(); if (t == 3600) after = p[0].c.starvedTicks(); });
		verify(r); check(after == before, "the others kept playing"); }
	puts("Wi-Fi: every 7 seconds the packets take 130 ms longer for a moment");
	{
		int dry = 0; double target = 0;
		auto r = play({{20, 5, 0}, {20, 8, 0}}, 10000, 7, [&](int t, std::vector<Peer> &p) { p[1].net.delay = t % 210 < 5 ? 150 : 20; if (t == 9999) { dry = p[1].c.starvedTicks(); target = p[1].c.targetBuffer(); } });
		verify(r); printf("    ran dry %d times, reserve %.1f turns at the end\n", dry, target); check(dry < 35, "the reserve remembers the bursts");
	}
	puts("a real desync is noticed"); { auto r = play({{20, 5, 0}, {20, 5, 0}}, 1000, 6, [](int t, std::vector<Peer> &p) { if (t == 500) p[1].hash ^= 1; }); check(r.desync > 400 && r.desync < 520, "reported at the right turn"); printf("    turn %lld\n", (long long)r.desync); }
	puts("damaged and hostile packets"); {
		std::mt19937 rng(7); Relay relay({11, 22}); relay.begin(0, 11, 1, 0); Client c(11); for (int i = 0; i < 50; ++i) { c.submit(Bytes(30, 1)); relay.closeTurn(); } Bytes good = c.packet(0), down = relay.packetsFor(0, 0)[0]; 
		for (int i = 0; i < 300000; ++i) { Bytes b = i % 2 ? good : down; for (int k = 1 + rng() % 4; k--;) b[rng() % b.size()] = (uint8_t)rng(); if (rng() % 3 == 0) b.resize(rng() % b.size()); Relay rr({11, 22}); rr.receive(b.data(), b.size(), 0); Client cc(11); cc.receive(b.data(), b.size(), 0); }
		Bytes wrong = good; wrong[1] ^= 1; check(relay.receive(wrong.data(), wrong.size(), 0) < 0, "wrong token refused"); check(relay.receive(good.data(), good.size(), 0) == 0, "valid packet accepted"); printf("    survived 300000 damaged packets\n"); }
	puts("one player floods orders"); {
		Relay relay({1, 2}); relay.begin(0, 1, 1, 0); relay.begin(1, 2, 1, 0); int64_t now = 0; Client f(1), n(2); int worst = 0, sent = 0, ran = 0, sentTurn = 0; Turn turn;
		auto exchange = [&](Client &c, int id) { Bytes b = c.packet(now); relay.receive(b.data(), b.size(), now); for (Bytes &d : relay.packetsFor(id, now)) c.receive(d.data(), d.size(), now); };
		for (int t = 0; t < 600; ++t)
		{
			while (f.submit(Bytes(400, 9))) {}
			if (ran == sent) { n.submit(Bytes(4, 5)); ++sent; sentTurn = t; }
			now += kTurnUs; exchange(f, 0); exchange(n, 1); relay.closeTurn(); exchange(f, 0); exchange(n, 1);
			while (f.nextTurn(turn)) {}
			while (n.nextTurn(turn)) for (auto &c : turn) if (c.player == 1) { ++ran; worst = std::max(worst, t - sentTurn); }
		}
		printf("    normal player: %d orders, slowest took %d extra turns\n", ran, worst); check(ran > 250 && worst <= 1, "the flood does not delay the other player"); }
	printf(failures ? "\n%d FAILED\n" : "\nALL PASSED\n", failures); return failures != 0;
}
