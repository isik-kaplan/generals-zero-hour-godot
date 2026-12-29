// SPDX-License-Identifier: GPL-3.0-or-later
// A bad connection for tests, between one player and the relay. usage: badnet <host> <port> <spec>...
// spec: own port:loss %:delay one way ms:jitter ms:burst every s:burst ms:gone from s:gone to s    (times count from the first packet)
#include "match_host.h"
#include "udp.h"
#include <cstdio>
#include <cstdlib>
#include <list>
#include <queue>
#include <random>

struct Flying { int64_t at; uint64_t order; bool up; std::vector<uint8_t> data; bool operator<(const Flying &o) const { return at != o.at ? at > o.at : order > o.order; } };
struct Line { int port, loss, delay, jitter, every, burst, from, to; Udp near, far; sockaddr_in player{}; int64_t first = -1; std::priority_queue<Flying> air; size_t up = 0, down = 0, lost = 0; };

int main(int argc, char **argv)
{
	sockaddr_in relay{}; std::list<Line> lines; std::mt19937 rng(1); uint64_t order = 0;
	if (argc < 4 || !Udp::resolve(argv[1], argv[2], relay)) { fprintf(stderr, "see the usage line in badnet.cpp\n"); return 2; }
	for (int i = 3; i < argc; ++i)
	{
		lines.emplace_back(); Line &l = lines.back();
		if (sscanf(argv[i], "%d:%d:%d:%d:%d:%d:%d:%d", &l.port, &l.loss, &l.delay, &l.jitter, &l.every, &l.burst, &l.from, &l.to) != 8 || !l.near.open((uint16_t)l.port) || !l.far.open(0)) { fprintf(stderr, "cannot use %s\n", argv[i]); return 2; }
	}
	puts("ready"); fflush(stdout);
	for (int64_t said = lockstep::microseconds();;)
	{
		lines.front().near.wait(1);
		const int64_t now = lockstep::microseconds();
		for (Line &l : lines)
		{
			uint8_t b[2048]; sockaddr_in from; int n;
			for (int up = 1; up >= 0; --up) while ((n = (up ? l.near : l.far).receive(from, b, sizeof b)) >= 0)
			{
				if (up) { l.player = from; if (l.first < 0) l.first = now; }
				(up ? l.up : l.down) += n + 28;
				const int64_t s = (now - l.first) / 1000000;
				if ((l.to && s >= l.from && s < l.to) || (int)(rng() % 100) < l.loss) { ++l.lost; continue; }
				int ms = l.delay + (l.jitter ? (int)(rng() % l.jitter) : 0);
				if (l.every && (now - l.first) / 1000 % (l.every * 1000) < 170) ms += l.burst;
				l.air.push({now + ms * 1000, order++, up == 1, std::vector<uint8_t>(b, b + n)});
			}
			while (!l.air.empty() && l.air.top().at <= now)
			{
				const Flying &f = l.air.top();
				if (f.up) l.far.send(relay, f.data.data(), f.data.size()); else l.near.send(l.player, f.data.data(), f.data.size());
				l.air.pop();
			}
		}
		if (now - said > 5000000)
		{
			for (Line &l : lines) if (l.first >= 0) { printf("line %d: up %.1f, down %.1f KB/s, %zu lost\n", l.port, l.up / 5e3, l.down / 5e3, l.lost); l.up = l.down = l.lost = 0; }
			fflush(stdout); said = now;
		}
	}
}
