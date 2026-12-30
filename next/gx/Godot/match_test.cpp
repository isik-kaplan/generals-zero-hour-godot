// SPDX-License-Identifier: GPL-3.0-or-later
// One player's machine in a real match, without a window. It gives random but valid orders and prints checksums.
// usage: match_test <game dir> <base dir> <user dir> <map> <humans> <ai> <my slot> <seed> <turns> [relay host] [port] [token hex] [loss %]
#include "zhe_api.h"
#include "zhe_checks.h"
#include "zhe_replay.h"
#include "zhe_stats.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <thread>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif
using Clock = std::chrono::steady_clock;

int main(int argc, char **argv)
{
	if (argc > 5 && !strcmp(argv[1], "-battle")) // -battle <game dir> <base dir> <user dir> -aiMatch <map> [-aiMatchSeed n ...], see test-unchanged.sh
	{
		std::vector<std::string> args = {"-headless"};
		args.insert(args.end(), argv + 5, argv + argc);
		zheDeepBattles();
		const int result = zheBattle(argv[2], argv[3], argv[4], args);
		zheStopRecording();
		fflush(stdout); _exit(result);
	}
	// -replay <game dir> <base dir> <user dir> <file> [json file or -] [minutes for the income's average] [steps]
	if (argc > 5 && !strcmp(argv[1], "-replay"))
	{
		const std::string json = argc > 6 && strcmp(argv[6], "-") ? argv[6] : "";
		const int result = zhePlayReplay(argv[2], argv[3], argv[4], argv[5], json, argc > 7 ? atof(argv[7]) : 1, argc > 8 ? (unsigned)atoi(argv[8]) : 0);
		fflush(stdout); _exit(result);
	}
	if (argc == 4 && !strcmp(argv[1], "-unpack")) // -unpack <replay of version 2> <new file of version 1>, for other programs
	{
		ZheBytes v1, v2; ZheReplayInfo info; std::string error = "cannot read the file";
		const bool good = zheReadFile(argv[2], 64u << 20, v2) && zheUnpackReplay(v2, v1, info, error) && zheWriteFile(argv[3], v1);
		printf("%s\n", good ? "unpacked" : error.c_str());
		return !good;
	}
	if (argc < 10) { fprintf(stderr, "see the usage line in match_test.cpp\n"); return 2; }
	ZheMatch m;
	m.gameDir = argv[1]; m.baseDir = argv[2]; m.userDir = argv[3]; m.map = argv[4];
	m.humans = atoi(argv[5]); m.computers = atoi(argv[6]); m.localSlot = atoi(argv[7]); m.seed = atoi(argv[8]);
	const uint32_t turns = (uint32_t)atoi(argv[9]);
	const bool online = argc > 12;
	if (online) { m.relayHost = argv[10]; m.relayPort = argv[11]; m.token = strtoull(argv[12], nullptr, 16); m.simulatedLoss = argc > 13 ? atoi(argv[13]) : 0; }
	char error[512];
	if (!zheStart(m, error, sizeof error)) { printf("cannot start: %s\n", error); fflush(stdout); _exit(1); }

	std::mt19937 rng(m.localSlot * 7919 + 13);
	std::vector<ZheObject> objects;
	std::vector<ZheButton> buttons;
	auto next = Clock::now();
	const auto begin = next;
	uint32_t printed = 0; int orders = 0, built = 0;
	double slowest = 0;
	int linger = 0;
	while (linger < 60)
	{
		if (online && Clock::now() - begin > std::chrono::milliseconds((uint64_t)turns * 33 + 60000)) { printf("TIMEOUT at frame %u\n", zheFrame()); break; }
		const auto t = Clock::now();
		const int ran = zheTick(turns);
		if (ran > 0) zheDeepStep();
		slowest = std::max(slowest, std::chrono::duration<double, std::milli>(Clock::now() - t).count());
		if (ran < 0) { printf("match over at frame %u\n", zheFrame()); break; }
		if (zheTurn() >= turns) { if (!online) break; ++linger; }
		else if (ran > 0 && rng() % 20 == 0)
		{
			zheObjects(objects);
			std::vector<uint32_t> mine, factories, builders; std::vector<const ZheObject *> enemies;
			for (const ZheObject &o : objects)
			{
				if (o.slot == m.localSlot) { if (o.canMove) mine.push_back(o.id); if (o.canProduce) factories.push_back(o.id); if (o.canBuild) builders.push_back(o.id); }
				else if (o.slot >= 0) enemies.push_back(&o);
			}
			const int what = rng() % 4;
			const std::vector<uint32_t> &makers = what == 1 ? builders : factories;
			if (what <= 1 && !makers.empty())
			{
				const uint32_t maker = makers[rng() % makers.size()];
				zheButtons(maker, buttons);
				std::vector<const ZheButton *> usable;
				for (const ZheButton &b : buttons) if (b.available && b.kind == (what == 1 ? ZHE_BUTTON_BUILDING : ZHE_BUTTON_UNIT)) usable.push_back(&b);
				if (!usable.empty())
				{
					const ZheButton &b = *usable[rng() % usable.size()];
					zheSelect({maker});
					if (what == 0) { zheProduce(b.thing); ++orders; ++built; }
					else for (const ZheObject &o : objects) if (o.id == maker)
					{
						const float x = o.x + (int)(rng() % 400) - 200, z = o.z + (int)(rng() % 400) - 200;
						if (zheCanPlace(maker, b.thing, x, z, 0)) { zheConstruct(b.thing, x, z, 0); ++orders; ++built; }
					}
				}
			}
			else if (!mine.empty())
			{
				std::vector<uint32_t> group;
				for (uint32_t id : mine) if (rng() % 2) group.push_back(id);
				if (group.empty()) group = mine;
				zheSelect(group);
				if (!enemies.empty() && rng() % 2) { const ZheObject &e = *enemies[rng() % enemies.size()]; if (rng() % 2) zheAttack(e.id); else zheAttackMove(e.x, e.z); }
				else { const ZheObject &o = objects[rng() % objects.size()]; zheMove(o.x, o.z); }
				++orders;
			}
		}
		if (getenv("ZHE_HOSTILE") && ran > 0 && zheTurn() + 60 < turns)
		{
			// Random bytes, and known orders with random contents: unknown objects, enemy objects, absurd places and numbers.
			static const std::vector<int> types = zheOrderTypes();
			zheObjects(objects);
			for (int k = 0; k < 3; ++k)
			{
				std::vector<uint8_t> bytes;
				const int type = k == 0 ? (int)(rng() % 3000) : types[rng() % types.size()];
				bytes.push_back((uint8_t)type); bytes.push_back((uint8_t)(type >> 8));
				const int words = rng() % 6;
				if (rng() % 2) bytes.push_back(1);
				for (int w = 0; w < words; ++w)
				{
					uint32_t v = rng();
					if (rng() % 3 == 0 && !objects.empty()) v = objects[rng() % objects.size()].id;
					else if (rng() % 3 == 0) { const float f = (float)(int)(rng() % 12000) - 3000; memcpy(&v, &f, 4); }
					else if (rng() % 3 == 0) v = rng() % 3000;
					for (int i = 0; i < 4; ++i) bytes.push_back((uint8_t)(v >> (8 * i)));
				}
				zheRawOrder(bytes);
			}
		}
		if (zheLastChecksumTurn() != printed && zheLastChecksumTurn() > 0) { printed = zheLastChecksumTurn(); printf("turn=%u crc=%08X\n", printed, zheLastChecksum()); fflush(stdout); }
		if (online)
		{
			next += std::chrono::microseconds(33333);
			std::this_thread::sleep_until(next);
		}
	}
	uint32_t received, refused; zheOrderCounts(received, refused);
	printf("orders received=%u refused=%u\n", received, refused);
	int own = 0; zheObjects(objects); for (const ZheObject &o : objects) own += o.slot == m.localSlot;
	printf("done turns=%u orders=%d built=%d own=%d waited=%u slowest=%.1fms\n", zheTurn(), orders, built, own, zheWaited(), slowest);
	zheStopRecording();
	fflush(stdout);
	_exit(0);
}
