// SPDX-License-Identifier: GPL-3.0-or-later
// Three people, two in one room: lobby messages, a match through the server, a map from the host, all with loss on the match link.
#include "room.h"
#include "../gx/Godot/zhe_link.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
#include <thread>
using namespace lockstep;
static int bad = 0;
static void check(bool ok, const char *what) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++bad; }
static bool soon(const std::function<bool()> &f, int ms = 5000) { for (int i = 0; i < ms / 5; ++i) { if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return false; }
int main()
{
	const uint16_t port = (uint16_t)(20000 + std::random_device{}() % 20000);
	const std::string text = std::to_string(port);
	RoomServer server; check(server.open(port), "server opens");
	RoomClient a("127.0.0.1", text, "friends"), b("127.0.0.1", text, "friends"), c("127.0.0.1", text, "strangers");
	check(soon([&] { return a.here() && b.here() && c.here(); }), "everybody is let in");
	uint8_t buffer[2000]; uint32_t from = 0; const uint8_t hello[] = {1, 2, 3};
	a.send(kEverybody, hello, 3);
	check(soon([&] { return b.receive(from, buffer, sizeof buffer) == 3; }) && from == a.address(), "a message to everybody reaches the room");
	b.send(a.address(), hello, 2);
	check(soon([&] { return a.receive(from, buffer, sizeof buffer) == 2; }) && from == b.address(), "a message to one person arrives");
	c.send(a.address(), hello, 1);
	std::this_thread::sleep_for(std::chrono::milliseconds(200));
	check(c.receive(from, buffer, sizeof buffer) == 0 && a.receive(from, buffer, sizeof buffer) == 0, "another room hears nothing and cannot reach in");

	Bytes map(3000001); std::mt19937 rng(1); for (uint8_t &v : map) v = (uint8_t)rng();
	auto la = zheLobbyLink(a.server(), a.port(), 77, 0, 10, a.token(77, a.address())), lb = zheLobbyLink(b.server(), b.port(), 77, 2, 10, b.token(77, a.address())); // the guest may be earlier than the match
	a.startMatch(77, {a.address(), 0, b.address()});
	a.offer(77, 1, map);
	lb->fetch(1, (uint32_t)map.size());
	Bytes got; int turnsA = 0, turnsB = 0, fromB = 0, mine = 0, ordersA = 0; std::vector<ZheOrder> orders;
	const auto begin = std::chrono::steady_clock::now(); double mapAfter = 0;
	soon([&] {
		static int ms = 0; ms += 5;
		la->poll(); lb->poll();
		if (got.empty() && lb->fetched(1, got) == 100) mapAfter = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
		if (ms % 10 == 0)
		{
			if (mine < 50) { lb->submit({9, (uint8_t)mine}); ++mine; }
			for (int n = la->turnsToRun(); n-- > 0 && la->nextTurn(orders);) { ++turnsA; for (auto &o : orders) if (o.slot == 2 && o.data.size() == 2 && o.data[1] == ordersA) ++ordersA; }
			for (int n = lb->turnsToRun(); n-- > 0 && lb->nextTurn(orders);) { ++turnsB; for (auto &o : orders) fromB += o.slot == 2; }
			la->send(); lb->send();
		}
		return !got.empty() && ordersA == 50 && fromB >= 50 && turnsA > 200 && turnsB > 200;
	}, 60000);
	printf("  map after %.1f s, turns %d and %d\n", mapAfter, turnsA, turnsB);
	check(got == map, "the map arrives unharmed"); check(ordersA == 50 && fromB == 50, "all orders arrive once and in order, on both sides");
	printf("  %s\n", server.status().c_str());
	puts(bad ? "FAILED" : "ALL PASSED"); return bad != 0;
}
