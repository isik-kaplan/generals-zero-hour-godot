// SPDX-License-Identifier: GPL-3.0-or-later
// Relay for one match. usage: relay <port> <players>. Prints one secret token per player, then runs until everybody has left.
// shortcut: one process per match, and tokens go out through stdout. The lobby service will start matches and hand out tokens.
#include "lockstep.h"
#include "udp.h"
#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <random>
using Clock = std::chrono::steady_clock;
static int64_t micro() { return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count(); }

int main(int argc, char **argv)
{
	const int port = argc > 1 ? atoi(argv[1]) : 0, players = argc > 2 ? atoi(argv[2]) : 0;
	if (port < 1 || port > 65535 || players < 1 || players > 8) { fprintf(stderr, "usage: relay <port> <players 1-8>\n"); return 2; }
	Udp udp;
	if (!udp.open((uint16_t)port)) { fprintf(stderr, "cannot open UDP port %d\n", port); return 1; }

	std::random_device random; // reads the system's secure generator on all three platforms
	std::vector<uint64_t> tokens;
	for (int i = 0; i < players; ++i) { tokens.push_back(((uint64_t)random() << 32) | random()); printf("player %d token %016" PRIx64 "\n", i, tokens.back()); }
	fflush(stdout);

	struct Seat { bool joined = false; sockaddr_in address{}; Clock::time_point heard; };
	std::vector<Seat> seats(players);
	lockstep::Relay relay(tokens); for (int i = 0; i < players; ++i) relay.begin(i, tokens[i], 1, micro());
	const auto created = Clock::now();
	const auto tick = std::chrono::microseconds(lockstep::kTurnUs);
	auto next = created;
	bool started = false, reported = false;
	uint8_t buffer[2048];
	for (;;)
	{
		sockaddr_in from;
		int size;
		while ((size = udp.receive(from, buffer, sizeof buffer)) > 0)
		{
			const int id = relay.receive(buffer, (size_t)size, micro());
			if (id < 0) continue;
			// Following the latest address lets a player change network in the middle of a match.
			seats[id].address = from; seats[id].heard = Clock::now();
			if (!seats[id].joined) { seats[id].joined = true; printf("player %d joined\n", id); fflush(stdout); }
		}
		const auto now = Clock::now();
		int joined = 0, present = 0;
		for (const Seat &s : seats) { joined += s.joined; present += s.joined && now - s.heard < std::chrono::minutes(2); }
		if (!started && joined == players) { started = true; next = now; printf("started\n"); fflush(stdout); }
		if (started ? present == 0 : now - created > std::chrono::minutes(5)) { printf("finished after %u turns\n", relay.turnCount()); return 0; }
		if (now >= next)
		{
			if (started) relay.closeTurn();
			for (int i = 0; i < players; ++i)
				if (seats[i].joined && relay.due(i, micro())) for (const lockstep::Bytes &b : relay.packetsFor(i, micro())) udp.send(seats[i].address, b.data(), b.size());
			next += tick;
			if (now > next + tick * 10) next = now; // the machine was asleep: do not rush through the missed turns
		}
		const int odd = relay.stranger(); if (odd >= 0) { printf("DESYNC of player %d\n", odd); fflush(stdout); }
		if (!reported && relay.desyncTurn() >= 0) { reported = true; printf("DESYNC at turn %lld\n", (long long)relay.desyncTurn()); fflush(stdout); }
		const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(next - Clock::now()).count();
		udp.wait(left < 1 ? 1 : (int)left);
	}
}
