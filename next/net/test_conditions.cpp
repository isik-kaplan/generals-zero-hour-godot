// SPDX-License-Identifier: GPL-3.0-or-later
// Four, six and eight players with different troubles at once, in virtual time. Prints what each player notices: how long an
// own order takes, how often and how long the game stood still, and the traffic. Fails when the limits below are not met.
#include "lockstep.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <queue>
#include <random>
using namespace lockstep;

static int failures = 0;
static void check(bool ok, const char *what) { printf("    %s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++failures; }

struct Trouble
{
	const char *name; int delay, jitter; double loss; // delay one way, jitter on top, both in ms
	int burstEvery = 0, burstMs = 0, burstLength = 0; // from time to time everything takes burstMs longer
	double speed = 6; int slowFrom = 0, slowTo = 0; double slowSpeed = 6; // turns this PC can simulate per 33 ms, and a slow time in between (seconds)
	int goneFrom = 0, goneTo = 0; // seconds without any connection
	int frozenFrom = 0, frozenTo = 0; // seconds in which the program stands still; what arrives waits for it
	int quits = 0, restarts = 0;  // second
};
struct Flying { int64_t at; uint64_t order; int to; Bytes data; bool operator<(const Flying &o) const { return at != o.at ? at > o.at : order > o.order; } };
struct Peer
{
	Peer(uint64_t token, const Trouble &t) : c(token), t(t) {}
	Client c; Trouble t; int64_t nextTick = 0, nextPoll = 0, lastRun = 0; int due = 0; double power = 0;
	uint32_t hash = 2166136261u; std::vector<uint32_t> history; std::vector<int64_t> sent; std::vector<int> delays; int submitted = 0; bool order = true;
	std::vector<int> stalls, strangeStalls; size_t up = 0, down = 0, packetsUp = 0, packetsDown = 0; int64_t caughtUp = 0; int behindMost = 0; double reserve = 0, reserveMost = 0; int samples = 0;
};
static int part(std::vector<int> v, double p) { if (v.empty()) return 0; std::sort(v.begin(), v.end()); return v[std::min(v.size() - 1, (size_t)(p * v.size()))]; }

struct Limits { int delay, stallsPerMinute, longest; };
static void play(const char *title, const std::vector<Trouble> &troubles, int seconds, unsigned seed, const std::vector<Limits> &limits)
{
	printf("%s\n", title);
	std::mt19937 rng(seed); std::priority_queue<Flying> air; uint64_t order = 0; std::vector<uint64_t> tokens; std::vector<Peer> ps;
	for (const Trouble &t : troubles) { tokens.push_back(((uint64_t)rng() << 32 | rng()) | 1); ps.emplace_back(tokens.back(), t); }
	Relay relay(tokens); for (size_t i = 0; i < ps.size(); ++i) relay.begin((int)i, tokens[i], ps[i].c.session(), 0);
	const auto trouble = [&](const Trouble &t, int64_t now) { const int s = (int)(now / 1000000); return t.goneTo && s >= t.goneFrom && s < t.goneTo; };
	const auto send = [&](int64_t now, const Trouble &t, int to, Bytes b) {
		if (trouble(t, now) || std::uniform_real_distribution<>(0, 1)(rng) < t.loss) return;
		int ms = t.delay + (t.jitter ? (int)(rng() % t.jitter) : 0);
		if (t.burstEvery && now / 1000 % (t.burstEvery * 1000) < t.burstLength) ms += t.burstMs;
		air.push({now + ms * 1000, order++, to, std::move(b)});
	};
	int64_t nextTurn = 0; const int64_t end = (int64_t)seconds * 1000000, quiet = 15 * 1000000ll;
	for (size_t i = 0; i < ps.size(); ++i) { ps[i].nextTick = (int64_t)(rng() % kTurnUs); ps[i].nextPoll = (int64_t)(rng() % 16000); }
	for (int64_t now = 0; now < end + quiet; now += 500)
	{
		while (!air.empty() && air.top().at <= now)
		{
			Flying f = air.top(); air.pop();
			if (f.to >= 0 && ps[f.to].t.frozenTo && now >= ps[f.to].t.frozenFrom * 1000000ll && now < ps[f.to].t.frozenTo * 1000000ll) { f.at = ps[f.to].t.frozenTo * 1000000ll; air.push(std::move(f)); continue; }
			if (f.to < 0) relay.receive(f.data.data(), f.data.size(), now);
			else { Peer &p = ps[f.to]; p.c.receive(f.data.data(), f.data.size(), now); p.down += f.data.size() + 28; ++p.packetsDown; }
		}
		for (size_t i = 0; i < ps.size(); ++i)
		{
			Peer &p = ps[i];
			if (p.t.frozenTo && now >= p.t.frozenFrom * 1000000ll && now < p.t.frozenTo * 1000000ll) { p.nextPoll = p.nextTick = p.t.frozenTo * 1000000ll; continue; }
			if (now < p.nextPoll || (p.t.quits && now > p.t.quits * 1000000ll)) continue;
			p.nextPoll += 16667; // a picture
			if (p.t.restarts && now > p.t.restarts * 1000000ll && p.c.session() == 1) // the program stops, and is back 20 s later with nothing but its token
			{
				p.nextPoll = now + 20000000; p.c = Client(tokens[i], 2 + now); p.hash = 2166136261u; p.history.clear(); p.delays.clear(); p.sent.resize(p.submitted); p.due = 0; p.lastRun = 0; continue;
			}
			if (p.t.restarts && relay.sessionOf((int)i) != p.c.session() && p.c.session() > 1) relay.begin((int)i, tokens[i], p.c.session(), now);
			const auto pack = [&] { Bytes b = p.c.packet(now); p.up += b.size() + 28; ++p.packetsUp; send(now, p.t, -1, std::move(b)); };
			if (now < end && rng() % 10 == 0) // six orders a second
			{
				Bytes b{(uint8_t)p.submitted, (uint8_t)(p.submitted >> 8)}; b.resize(2 + rng() % 30 + (rng() % 20 == 0 ? 400 : 0), (uint8_t)i);
				if (p.c.submit(b)) { ++p.submitted; p.sent.push_back(now); }
			}
			p.due = std::max(p.due, std::min(p.c.turnsToRun(now), 1000));
			if (now >= p.nextTick) { p.nextTick += kTurnUs; pack(); }
			else if (p.c.wantsToSend(now)) pack();
			const int s = (int)(now / 1000000); const double speed = s >= p.t.slowFrom && s < p.t.slowTo ? p.t.slowSpeed : p.t.speed;
			p.power = std::min(p.power + speed / 2, std::max(1.0, speed));
			Turn t; bool ran = false;
			while (p.due > 0 && p.power >= 1 && p.c.nextTurn(t))
			{
				--p.due; p.power -= 1; ran = true;
				for (const Command &c : t)
				{
					p.hash = (p.hash ^ c.player) * 16777619u; for (uint8_t v : c.data) p.hash = (p.hash ^ v) * 16777619u;
					if (c.player == i) { const int id = c.data[0] | c.data[1] << 8; p.order &= p.t.restarts || id == (int)p.delays.size(); if (!p.t.restarts || (p.c.buffered() < 60 && now / 1000000 > p.t.restarts + 40)) p.delays.push_back((int)((now - p.sent[id]) / 1000)); }
				}
				p.hash = (p.hash ^ 77) * 16777619u; p.history.push_back(p.hash); if (p.history.size() % 30 == 0) p.c.reportChecksum(p.c.executed() - 1, p.hash);
			}
			if (ran)
			{
				const int still = (int)((now - p.lastRun) / 1000);
				if (p.lastRun && still > 80) p.stalls.push_back(still); // one is expected every 33 ms; the poll adds up to 17
				p.lastRun = now;
			}
			const int behind = (int)relay.turnCount() - (int)p.c.executed();
			p.behindMost = std::max(p.behindMost, behind); if (behind > 60) p.caughtUp = now;
			p.reserve += p.c.targetBuffer(); ++p.samples; p.reserveMost = std::max(p.reserveMost, p.c.targetBuffer());
		}
		if (now >= nextTurn)
		{
			nextTurn += kTurnUs; relay.closeTurn();
		}
		for (size_t i = 0; i < ps.size(); ++i) if (relay.due((int)i, now)) for (Bytes &b : relay.packetsFor((int)i, now)) { if (b.size() > kMaxPacket) check(false, "packet too large"); send(now, ps[i].t, (int)i, std::move(b)); }
	}
	bool same = true, once = true, complete = true, active = true; const Peer *longest = &ps[0];
	for (const Peer &p : ps) if (p.history.size() > longest->history.size()) longest = &p;
	for (size_t i = 0; i < ps.size(); ++i)
	{
		const Peer &p = ps[i]; const double alive = p.t.quits ? p.t.quits : seconds + 15;
		for (size_t t = 0; t < p.history.size(); ++t) same &= p.history[t] == longest->history[t];
		once &= p.order; if (!p.t.quits) { once &= p.t.restarts || (int)p.delays.size() == p.submitted; complete &= p.history.size() + 40 >= relay.turnCount(); }
		active &= p.submitted > alive;
		const int middle = part(p.delays, 0.5), worst = part(p.stalls, 1);
		printf("  %-34s order: half in %3d, 95%% in %4d ms | stood still %3zu times, longest %5d ms | reserve %.1f, most %.1f | up %.1f, down %.1f KB/s", p.t.name, middle, part(p.delays, 0.95), p.stalls.size(), worst, p.reserve / p.samples, p.reserveMost, p.up / alive / 1000, p.down / alive / 1000);
		if (p.behindMost > 60) printf(" | %d turns behind, level again at %.1f s", p.behindMost, p.caughtUp / 1e6);
		puts("");
		if (i < limits.size() && limits[i].delay) { char what[200]; snprintf(what, sizeof what, "%s: at most %d ms, %d stops a minute, longest %d ms", p.t.name, limits[i].delay, limits[i].stallsPerMinute, limits[i].longest); check(middle <= limits[i].delay && p.stalls.size() <= limits[i].stallsPerMinute * alive / 60 && worst <= limits[i].longest, what); }
	}
	check(active, "everybody gave orders"); check(same, "every turn is the same everywhere"); check(once, "every order ran once and in order"); check(complete, "everybody who stayed is level at the end"); check(relay.desyncTurn() < 0 && relay.stranger() < 0, "no false alarm");
}

int main(int argc, char **argv)
{
	const unsigned seed = argc > 1 ? (unsigned)atoi(argv[1]) : 1;
	Trouble good{"good", 5, 3, 0}, loss{"20% loss, 80 ms there and back", 40, 10, 0.2}, bursts{"Wi-Fi bursts of 150 ms", 10, 10, 0.005}, far{"far away: 250 ms, 2% loss", 125, 15, 0.02};
	bursts.burstEvery = 7; bursts.burstMs = 150; bursts.burstLength = 170;
	Trouble slow{"PC too slow for 60 s", 20, 5, 0}, gone{"no connection for 30 s", 25, 10, 0.01}, quits{"quits after 60 s", 20, 5, 0}, both{"150 ms, 10% loss, 40 ms jitter", 75, 40, 0.1};
	slow.slowFrom = 40; slow.slowTo = 100; slow.slowSpeed = 0.7; gone.goneFrom = 50; gone.goneTo = 80; quits.quits = 60;
	const Limits g{100, 1, 200}, l{260, 6, 300}, w{200, 6, 400}, f{420, 4, 300}, b{330, 6, 300}, n{};
	Trouble back{"restarts after 100 s", 40, 10, 0.05}; back.restarts = 100; back.speed = 20;
	play("four players", {good, loss, bursts, far}, 300, seed, {g, l, w, f});
	play("six players", {good, loss, bursts, far, slow, gone}, 300, seed + 1, {g, l, w, f, n, n});
	play("eight players", {good, loss, bursts, far, slow, gone, quits, both}, 300, seed + 2, {g, l, w, f, n, n, g, b});
	Trouble frozen{"program frozen for 15 s", 5, 3, 0}; frozen.frozenFrom = 60; frozen.frozenTo = 75;
	play("a player whose program starts again, one that freezes", {good, far, back, frozen}, 240, seed + 4, {g, f, l, {100, 1, 15200}});
	play("eight good players", std::vector<Trouble>(8, good), 300, seed + 3, std::vector<Limits>(8, g));
	printf(failures ? "\n%d FAILED\n" : "\nALL PASSED\n", failures); return failures != 0;
}
