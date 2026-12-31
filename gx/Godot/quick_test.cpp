// SPDX-License-Identifier: GPL-3.0-or-later
// Plays the search for quick matches with made-up players over a bad network, without the game.
// usage: quick_test [cases] [first seed]     then damaged and random messages
#include "zhe_quick.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>
#include <set>

using Bytes = QuickPairing::Bytes;
static uint64_t g_seed;
#define CHECK(x) do { if (!(x)) { printf("FAILED seed %llu line %d: %s\n", (unsigned long long)g_seed, __LINE__, #x); std::exit(1); } } while (0)

struct Packet { uint32_t from, to; Bytes data; };
struct ServerMatch { QuickMatch match; };
struct Player
{
	uint32_t address = 0; QuickWish wish; std::unique_ptr<QuickPairing> pairing;
	bool alive = true, making = false, played = false; int64_t offlineUntil = 0, startAt = 0, cancelAt = -1, nextMake = 0, nextAsk = 0; bool known = false; uint32_t asked = 0; QuickMatch make;
};
struct Totals { long cases = 0, played = 0, alone = 0, aloneWithoutFault = 0, searching = 0, cancelled = 0, dropped = 0; int64_t slowest = 0; } g_total;

static void one(uint64_t seed)
{
	g_seed = seed; std::mt19937_64 rng(seed);
	const auto chance = [&](double p) { return std::uniform_real_distribution<>(0, 1)(rng) < p; };
	const int count = 2 + (int)(rng() % 11);
	const double loss = (int[]){0, 0, 5, 20, 40}[rng() % 5] / 100.0, twice = chance(.5) ? .1 : 0; const int late = (int[]){20, 100, 400, 1500}[rng() % 4];
	std::map<std::pair<uint32_t, uint32_t>, int64_t> deaf; // who does not hear whom, until when
	const bool faults = chance(.6), otherMaps = chance(.4), otherBuilds = chance(.2);
	std::vector<Player> all(count); std::multimap<int64_t, Packet> wire; std::map<uint32_t, ServerMatch> server; int64_t now = 0;
	const auto online = [&](const Player &p) { return p.alive && now >= p.offlineUntil; };
	const auto find = [&](uint32_t a) -> Player * { for (auto &p : all) if (p.address == a) return &p; return nullptr; };
	for (int i = 0; i < count; ++i)
	{
		Player &p = all[i]; p.address = 0x64400001 + i; p.startAt = chance(.4) ? 0 : (int64_t)(rng() % 20000);
		p.wish.build = otherBuilds && chance(.3) ? 2 : 1; p.wish.version = 7; p.wish.army = (int)(rng() % 13) - 1; p.wish.rate = chance(.2) ? 60 : 30; p.wish.name = u"Same";
		for (uint32_t m = 1; m <= 30; ++m) if (!otherMaps || chance(.08)) p.wish.maps.push_back(m * 977);
		if (chance(.15)) p.cancelAt = p.startAt + (int64_t)(rng() % 15000);
		QuickPairing::World w;
		w.send = [&, i](uint32_t to, const Bytes &data) {
			CHECK(data.size() <= 1150);
			if (!online(all[i])) return;
			for (auto &q : all) if (q.address != all[i].address && (to == 0xFFFFFFFF || to == q.address) && !(deaf.count({all[i].address, q.address}) && now < deaf[{all[i].address, q.address}]))
				for (int n = chance(twice) ? 2 : 1; n > 0; --n) if (!chance(loss)) wire.emplace(now + 10 + (int64_t)(rng() % late), Packet{all[i].address, q.address, data});
		};
		w.random = [&] { return rng(); }; w.armyExists = [](int a) { return a >= -1 && a < 15; };
		w.make = [&, i](const QuickMatch &m) { all[i].making = true; all[i].make = m; all[i].nextMake = now; };
		w.made = [&, i](const QuickMatch &m) { // as RoomClient::seats: asks once a second
			Player &q = all[i];
			if (q.asked != m.number) { q.asked = m.number; q.known = false; q.nextAsk = now; }
			if (!q.known && now >= q.nextAsk) { q.nextAsk = now + 1000; const auto s = server.find(m.number); if (online(q) && s != server.end() && !chance(loss) && !chance(loss)) q.known = s->second.match.players[0].address == q.address || s->second.match.players[1].address == q.address; }
			return q.known;
		};
		p.pairing = std::make_unique<QuickPairing>(std::move(w));
	}
	if (faults) for (auto &p : all) if (chance(.25)) { if (chance(.5)) p.cancelAt = -2 - (int64_t)(rng() % 30000); }
	std::map<int, int64_t> breaks; if (faults) for (int i = 0; i < count; ++i) if (chance(.3)) breaks[i] = (int64_t)(rng() % 40000);
	std::map<int, int> kind; for (auto &b : breaks) kind[b.first] = (int)(rng() % 3); // 0: gone for good, 1: short, 2: long
	std::set<int> broken;
	if (chance(.3)) for (int i = 0; i < count; ++i) for (int k = 0; k < count; ++k) if (chance(.3)) deaf[{all[i].address, all[k].address}] = (int64_t)(rng() % 40000);
	const int64_t quiet = 60000, end = quiet + 200000;
	for (; now < end; now += 33)
	{
		for (auto it = wire.begin(); it != wire.end() && it->first <= now; it = wire.erase(it))
			if (Player *q = find(it->second.to)) if (online(*q)) q->pairing->receive(it->second.from, it->second.data.data(), it->second.data.size(), now);
		for (int i = 0; i < count; ++i)
		{
			Player &p = all[i];
			if (breaks.count(i) && now >= breaks[i] && !broken.count(i)) { broken.insert(i); if (kind[i] == 0) p.alive = false; else p.offlineUntil = now + (kind[i] == 1 ? 3000 : 8000 + (int64_t)(rng() % 30000)); }
			if (!p.alive) continue;
			if (p.pairing->state() == QuickPairing::IDLE && !p.played && now >= p.startAt && p.cancelAt != -9) p.pairing->search(p.address, p.wish, now);
			const int64_t stop = p.cancelAt <= -2 && p.cancelAt != -9 ? -2 - p.cancelAt : p.cancelAt;
			if (p.cancelAt != -9 && p.cancelAt != -1 && now >= stop && p.pairing->state() != QuickPairing::IDLE) { const auto s = p.pairing->state(); if (p.pairing->cancel()) { ++g_total.cancelled; p.cancelAt = -9; } else { CHECK(s >= QuickPairing::FINAL); p.cancelAt = -1; } }
			p.pairing->step(now);
			if (p.making && now >= p.nextMake && online(p))
			{
				p.nextMake = now + 150; const Player *g = find(p.make.players[1].address);
				if (!chance(loss) && g && g->alive && now >= g->offlineUntil - 0) { server[p.make.number] = {p.make}; if (!chance(loss)) p.making = false; }
			}
			if (p.pairing->state() == QuickPairing::PLAY && !p.played)
			{
				p.played = true; ++g_total.played; const QuickMatch &m = p.pairing->match();
				if (now - p.startAt > g_total.slowest) g_total.slowest = now - p.startAt;
				CHECK(server.count(m.number)); const QuickMatch &s = server[m.number].match;
				CHECK(m.map == s.map && m.rate == s.rate && m.players[0].address != m.players[1].address);
				for (int k = 0; k < 2; ++k)
				{
					CHECK(m.players[k].address == s.players[k].address && m.players[k].army == s.players[k].army && m.players[k].name == s.players[k].name);
					const Player *q = find(m.players[k].address); CHECK(q && q->wish.build == p.wish.build && q->wish.army == m.players[k].army && q->wish.rate >= m.rate);
					CHECK(std::count(q->wish.maps.begin(), q->wish.maps.end(), m.map) == 1);
				}
			}
		}
	}
	// everybody who is still there: in one complete match, or free to search on
	++g_total.cases; std::vector<Player *> open;
	for (int i = 0; i < count; ++i)
	{
		Player &p = all[i]; if (!p.alive) { ++g_total.dropped; continue; }
		if (!p.played) { CHECK(p.pairing->state() == QuickPairing::SEARCHING || p.pairing->state() == QuickPairing::IDLE || p.pairing->state() == QuickPairing::COUNTING); if (p.pairing->state() == QuickPairing::SEARCHING) { ++g_total.searching; open.push_back(&p); } continue; }
		const QuickMatch &m = p.pairing->match(); Player *q = find(m.players[m.players[0].address == p.address].address);
		const bool both = q->played && q->pairing->match().number == m.number;
		if (!both) { ++g_total.alone; const int j = (int)(q - all.data()); if (!broken.count(i) && !broken.count(j)) { ++g_total.aloneWithoutFault; printf("alone without a fault: seed %llu loss %.2f\n", (unsigned long long)seed, loss); } }
	}
	for (auto &s : server) { int in = 0; for (auto &p : all) in += p.played && p.pairing->match().number == s.first; if (!in) for (int k = 0; k < 2; ++k) { const int j = (int)(find(s.second.match.players[k].address) - all.data()); if (!broken.count(j) && loss == 0) CHECK(broken.size()); } }
	if (loss == 0) for (size_t a = 0; a < open.size(); ++a) for (size_t b = a + 1; b < open.size(); ++b) // nobody waits beside somebody who fits
	{
		bool fits = open[a]->wish.build == open[b]->wish.build, map = false; for (uint32_t m : open[a]->wish.maps) map = map || std::count(open[b]->wish.maps.begin(), open[b]->wish.maps.end(), m);
		CHECK(!(fits && map));
	}
}

static void damaged(uint64_t seed, int rounds)
{
	g_seed = seed; std::mt19937_64 rng(seed); int64_t now = 0;
	std::vector<Bytes> seen; std::vector<std::unique_ptr<QuickPairing>> two;
	for (int i = 0; i < 2; ++i)
	{
		QuickPairing::World w; w.send = [&](uint32_t, const Bytes &b) { if (seen.size() < 500) seen.push_back(b); else seen[rng() % 500] = b; }; w.random = [&] { return rng(); };
		w.armyExists = [](int a) { return a >= -1 && a < 15; }; w.make = [](const QuickMatch &) {}; w.made = [](const QuickMatch &) { return false; };
		two.push_back(std::make_unique<QuickPairing>(std::move(w)));
	}
	for (int n = 0; n < rounds; ++n)
	{
		now += rng() % 60;
		for (int i = 0; i < 2; ++i)
		{
			if (two[i]->state() == QuickPairing::IDLE) { QuickWish w; w.build = w.version = 1; w.name = u"Me"; w.maps = {1, 2, 3}; two[i]->search(1 + i, w, now); }
			Bytes b = seen.empty() ? Bytes() : seen[rng() % seen.size()];
			switch (rng() % 5)
			{
			case 0: b.resize(rng() % 1200); for (auto &c : b) c = (uint8_t)rng(); break;
			case 1: b.resize(rng() % (b.size() + 1)); break;
			case 2: for (int k = 1 + (int)(rng() % 6); k > 0 && !b.empty(); --k) b[rng() % b.size()] = (uint8_t)rng(); break;
			case 3: for (int k = 1 + (int)(rng() % 6); k > 0 && b.size() > 9; --k) b[9 + rng() % (b.size() - 9)] = (uint8_t)rng(); break;
			default: break;
			}
			const std::unique_ptr<uint8_t[]> exact(new uint8_t[b.size()]); std::copy(b.begin(), b.end(), exact.get()); // so that a read past the end is noticed
			two[i]->receive(rng() % 4 ? (uint32_t)(2 - i) : (uint32_t)rng(), exact.get(), b.size(), now); two[i]->step(now);
			CHECK(two[i]->looking() <= 1 + (int)QuickPairing::kMaxPeople);
			if (rng() % 3000 == 0) two[i]->cancel();
		}
	}
}

int main(int argc, char **argv)
{
	const int cases = argc > 1 ? atoi(argv[1]) : 2000; const uint64_t first = argc > 2 ? strtoull(argv[2], nullptr, 10) : 1;
	for (int i = 0; i < cases; ++i) one(first + i);
	for (int i = 0; i < 20; ++i) damaged(first + i, 100000);
	printf("%ld cases: %ld players in matches (slowest %.0f s), %ld cancelled, %ld programs closed, %ld still searching; %ld began alone, %ld of them without a lost connection. 4 million damaged messages.\n",
		g_total.cases, g_total.played, g_total.slowest / 1000.0, g_total.cancelled, g_total.dropped, g_total.searching, g_total.alone, g_total.aloneWithoutFault);
	return g_total.aloneWithoutFault != 0;
}
