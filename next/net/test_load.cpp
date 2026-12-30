// SPDX-License-Identifier: GPL-3.0-or-later
// How much a server works with many matches. usage: test_load [matches, 500] [seconds, 12] [players in each, 2] [port, 18089]. Not on Windows.
#include "match_host.h"
#include "udp.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sys/resource.h>
#include <sys/wait.h>
#include <thread>
using namespace lockstep;
static uint64_t tokenOf(int match, int seat) { return keyedHash(1, 2, match, seat) | 1; }
static double used(int who) { rusage u; getrusage(who, &u); return u.ru_utime.tv_sec + u.ru_stime.tv_sec + (u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1e6; }
int main(int argc, char **argv)
{
	const auto arg = [&](int i, int otherwise) { return argc > i ? atoi(argv[i]) : otherwise; };
	const int matches = arg(1, 500), seconds = arg(2, 12), each = arg(3, 2), port = arg(4, 18089);
	const pid_t server = fork();
	if (!server)
	{
		MatchHost host;
		for (int m = 0; m < matches; ++m) { std::vector<MatchHost::Seat> s; for (int i = 0; i < each; ++i) s.push_back({0x7F000001, tokenOf(m, i)}); host.add(m, s, 7); }
		if (!host.open((uint16_t)port)) { puts("cannot open the port"); _exit(1); }
		std::this_thread::sleep_for(std::chrono::seconds(3)); const double before = used(RUSAGE_SELF); const int64_t began = microseconds();
		std::this_thread::sleep_for(std::chrono::seconds(seconds - 4));
		rusage u; getrusage(RUSAGE_SELF, &u);
		printf("server: %.1f%% of one core, %ld MB, %d people\n", (used(RUSAGE_SELF) - before) / ((microseconds() - began) / 1e6) * 100, u.ru_maxrss / (1024 *
#ifdef __APPLE__
			1024
#else
			1
#endif
			), host.people());
		fflush(stdout); std::this_thread::sleep_for(std::chrono::seconds(3)); _exit(0);
	}
	Udp udp; sockaddr_in to{}; if (!udp.open(0) || !Udp::resolve("127.0.0.1", std::to_string(port).c_str(), to)) return 1;
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	std::vector<Client> all; std::map<uint64_t, int> who; std::vector<bool> heard(matches * each);
	for (int m = 0; m < matches; ++m) for (int i = 0; i < each; ++i) { who[tokenOf(m, i)] = (int)all.size(); all.emplace_back(tokenOf(m, i)); }
	const int64_t began = microseconds(), end = began + (int64_t)seconds * 1000000; int64_t round = 0; long in = 0, out = 0, bytesIn = 0, bytesOut = 0; uint8_t buffer[2048]; sockaddr_in from; int size; Turn t;
	const auto read = [&] { while ((size = udp.receive(from, buffer, sizeof buffer)) > 0) { ++in; bytesIn += size; uint64_t token = 0; for (int i = 8; i; --i) token = token << 8 | buffer[i]; const auto w = who.find(token); if (w != who.end()) { heard[w->second] = true; all[w->second].receive(buffer, size, microseconds()); } } };
	for (int64_t now; (now = microseconds()) < end; ++round)
	{
		for (size_t k = 0; k < all.size(); ++k) // spread over the turn, as real players are
		{
			const int64_t at = began + round * kTurnUs + (int64_t)k * kTurnUs / (int64_t)all.size();
			while ((now = microseconds()) < at) { read(); if (at - now > 1500) udp.wait(1); }
			if (k % 16 == 0) read();
			Client &c = all[k];
			if (!heard[k]) // like the game: nothing but greetings until the server answers
			{
				const Bytes h = helloPacket(tokenOf((int)k / each, (int)k % each), 1, (uint32_t)k / each, (uint8_t)(k % each), 7); if (round % 6 == 0) udp.send(to, h.data(), h.size());
				continue;
			}
			for (int n = c.turnsToRun(now); n > 0 && c.nextTurn(t); --n) if (c.executed() % 30 == 0) c.reportChecksum(c.executed() - 1, c.executed());
			if (heard[k] && (round + k) % 10 == 0) c.submit(Bytes(30, (uint8_t)k)); // three orders a second
			const Bytes b = c.packet(now); udp.send(to, b.data(), b.size()); ++out; bytesOut += (long)b.size();
		}
	}
	uint32_t least = ~0u, starved = 0; for (Client &c : all) { least = (std::min)(least, c.executed()); starved += c.starvedTicks() > 20; }
	const double s = (microseconds() - began) / 1e6;
	printf("%d matches of %d: a second %.0f packets and %.2f MB to the server, %.0f and %.2f MB from it; slowest player ran %u of %.0f turns, %u waited more than 0.1 s\n", matches, each, out / s, bytesOut / s / 1e6, in / s, bytesIn / s / 1e6, least, s * 1e6 / kTurnUs, starved);
	waitpid(server, nullptr, 0);
}
