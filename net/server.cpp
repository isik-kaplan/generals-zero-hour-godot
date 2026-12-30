// SPDX-License-Identifier: GPL-3.0-or-later
// The server for matches over the internet. usage: server [UDP port, 8089 by default] [public key of the website whose tickets count, 64 hex digits]
#include "lockdown.h"
#include "room.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

int main(int argc, char **argv)
{
	const int port = argc > 1 ? atoi(argv[1]) : 8089;
	lockstep::RoomServer server;
	uint8_t key[32];
	if (argc > 2 && *argv[2])
	{
		if (!lockstep::readKey(argv[2], key)) { fprintf(stderr, "the key must be 64 hex digits in small letters\n"); return 1; }
		server.tickets(key);
	}
	if (port < 1 || port > 65535 || !server.open((uint16_t)port)) { fprintf(stderr, "cannot open UDP port %d\n", port); return 1; }
	printf("listening on UDP port %d\n", port); fflush(stdout);
	const char *locked = lockdown();
	printf("%s\n", locked); fflush(stdout);
#ifdef __linux__
	if (std::string(locked) != kLocked) return 1; // better no server than an open one
#endif
	for (std::string last;;)
	{
		std::this_thread::sleep_for(std::chrono::seconds(10));
		const std::string now = server.status();
		if (now != last) { puts(now.c_str()); fflush(stdout); last = now; }
	}
}
