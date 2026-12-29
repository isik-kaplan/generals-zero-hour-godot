// SPDX-License-Identifier: GPL-3.0-or-later
// Two players in one match through a server that runs somewhere. usage: test_remote <host> <port> <room> [seconds]
#include "room.h"
#include "../gx/Godot/zhe_link.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <thread>
using namespace lockstep;
int main(int argc, char **argv)
{
	if (argc < 4) return 2;
	const int seconds = argc > 4 ? atoi(argv[4]) : 15; const auto rest = [](int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };
	RoomClient a(argv[1], argv[2], argv[3]), b(argv[1], argv[2], argv[3]);
	for (int i = 0; i < 100 && !(a.here() && b.here()); ++i) rest(50);
	if (!a.here() || !b.here()) { puts("FAILED: no answer from the server"); return 1; }
	const uint32_t match = std::random_device{}() | 1; a.startMatch(match, {a.address(), b.address()}); rest(500);
	auto la = zheLobbyLink(a.server(), a.port(), match, 0, 0, a.token(match, a.address())), lb = zheLobbyLink(b.server(), b.port(), match, 1, 0, b.token(match, a.address()));
	std::vector<ZheOrder> o; std::vector<double> delay; std::vector<int64_t> sent; int turnsA = 0, turnsB = 0, got = 0; const int64_t begin = microseconds(); int64_t next = begin + 3000000;
	while (microseconds() - begin < seconds * 1000000ll)
	{
		la->poll(); lb->poll();
		if (microseconds() > next && microseconds() - begin < (seconds - 2) * 1000000ll) { next += 200000; la->submit({7, (uint8_t)sent.size()}); sent.push_back(microseconds()); }
		for (int n = la->turnsToRun(); n-- > 0 && la->nextTurn(o);) { ++turnsA; for (auto &x : o) if (x.slot == 0 && x.data.size() == 2 && delay.size() < sent.size()) delay.push_back((double)(microseconds() - sent[delay.size()]) / 1000); }
		for (int n = lb->turnsToRun(); n-- > 0 && lb->nextTurn(o);) { ++turnsB; for (auto &x : o) if (x.slot == 0 && x.data.size() == 2 && x.data[1] == (uint8_t)got) ++got; }
		rest(2);
	}
	std::sort(delay.begin(), delay.end());
	const bool ok = turnsA > (seconds - 3) * 28 && turnsB > (seconds - 3) * 28 && got == (int)sent.size() && got > 10;
	printf("turns %d and %d, orders %d of %zu; own order takes %.0f ms, slowest %.0f\n%s\n", turnsA, turnsB, got, sent.size(), delay.empty() ? 0 : delay[delay.size() / 2], delay.empty() ? 0 : delay.back(), ok ? "PASS" : "FAILED");
	return !ok;
}
