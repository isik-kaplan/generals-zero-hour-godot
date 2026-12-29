// SPDX-License-Identifier: GPL-3.0-or-later
// Test player. usage: testclient <host> <port> <token hex> <turns> [loss percent]. Prints the hash of everything it ran.
#include "lockstep.h"
#include "udp.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
using Clock = std::chrono::steady_clock;
static int64_t micro() { return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count(); }

int main(int argc, char **argv)
{
	sockaddr_in relay{}; Udp udp;
	if (argc < 5 || !udp.open(0) || !Udp::resolve(argv[1], argv[2], relay)) { fprintf(stderr, "bad arguments\n"); return 2; }
	const uint64_t token = strtoull(argv[3], nullptr, 16); const uint32_t turns = (uint32_t)atoi(argv[4]); const unsigned loss = argc > 5 ? atoi(argv[5]) : 0;
	lockstep::Client client(token); std::mt19937 rng((unsigned)token); uint32_t hash = 2166136261u; int orders = 0, mine = 0;
	const auto begin = Clock::now(); auto next = begin; uint8_t buffer[2048]; uint32_t linger = 0;
	std::vector<Clock::time_point> sent; double delay = 0, worst = 0;
	while (linger < 60)
	{
		if (Clock::now() - begin > std::chrono::milliseconds((turns + 600) * lockstep::kTurnMs)) { printf("TIMEOUT at turn %u\n", client.executed()); return 1; }
		sockaddr_in from; int size;
		while ((size = udp.receive(from, buffer, sizeof buffer)) > 0) if (rng() % 100 >= loss) client.receive(buffer, (size_t)size, micro());
		if (Clock::now() < next) { udp.wait(1); continue; }
		next += std::chrono::milliseconds(lockstep::kTurnMs);
		if (client.executed() > 0 && client.executed() + 60 < turns && rng() % 5 == 0 && client.submit({(uint8_t)orders, (uint8_t)rng(), 7})) { ++orders; sent.push_back(Clock::now()); }
		lockstep::Turn t;
		for (int n = client.turnsToRun(micro()); n > 0 && client.executed() < turns && client.nextTurn(t); --n)
		{
			for (const auto &c : t)
			{
				hash = (hash ^ c.player) * 16777619u; for (uint8_t v : c.data) hash = (hash ^ v) * 16777619u;
				if (mine < orders && c.data.size() == 3 && c.data[0] == (uint8_t)mine) { double ms = std::chrono::duration<double, std::milli>(Clock::now() - sent[mine]).count(); if (ms < 5000 && argc > 6) { delay += ms; worst = ms > worst ? ms : worst; } ++mine; }
			}
			hash = (hash ^ 77) * 16777619u; client.reportChecksum(client.executed() - 1, hash);
		}
		if (client.executed() >= turns) ++linger; // keep confirming for two seconds
		if (rng() % 100 >= loss) { const lockstep::Bytes b = client.packet(micro()); udp.send(relay, b.data(), b.size()); }
	}
	printf("hash %08x turns %u orders %d waited %u\n", hash, client.executed(), orders, client.starvedTicks());
	return 0;
}
