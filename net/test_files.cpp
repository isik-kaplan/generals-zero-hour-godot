// SPDX-License-Identifier: GPL-3.0-or-later
// A guest fetches a file from a host on this computer, polling 30 times a second, with lost packets.
#include "match_host.h"
#include "../gx/Godot/zhe_link.h"
#include <chrono>
#include <cstdio>
#include <random>
#include <thread>
int main()
{
	std::mt19937 r(7); bool ok = true;
	lockstep::MatchHost host; if (!host.open(28099)) return 1;
	uint32_t match = 0;
	for (size_t size : {size_t(1), size_t(1024), size_t(5000001)}) for (int loss : {0, 10, 30})
	{
		std::vector<uint8_t> file(size), got; for (auto &b : file) b = (uint8_t)r();
		host.add(++match, {{0x7F000001u}, {0x7F000001u}}); host.offer(match, 1, file);
		auto link = zheLobbyLink(0x7F000001u, 28099, match, 1, loss);
		const auto begin = std::chrono::steady_clock::now(); double s = 0; bool started = false;
		while (s < 60)
		{
			std::vector<ZheOrder> o; link->poll(); link->send(); while (link->nextTurn(o)) started = true;
			if (started) { static uint32_t asked = 0; if (asked != match) { asked = match; link->fetch(1, (uint32_t)size); } }
			if (started && link->fetched(1, got) == 100) break;
			std::this_thread::sleep_for(std::chrono::milliseconds(33));
			s = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
		}
		const bool same = got == file; ok &= same;
		printf("%zu bytes, %d%% lost: %.1f s %s\n", size, loss, s, same ? "ok" : "WRONG");
	}
	puts(ok ? "PASS" : "FAILED"); return !ok;
}
