// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"

#include "Common/HostApp.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Recorder.h"
#include "Common/Science.h"
#include "Common/ThingTemplate.h"
#include "GameClient/GameClient.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameNetwork/SimulationRules.h"
#include "zhe_api.h"
#include "zhe_replay.h"
#include "zhe_stats.h"
#include "zhe_view.h"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <set>
#ifndef ZHE_VERSION
#define ZHE_VERSION ""
#endif
const char *zheVersion() { return ZHE_VERSION; }
bool zheStartEngine(const std::string &gameDir, const std::string &baseDir, const std::string &userDir, const std::vector<std::string> &args, std::string &error);

namespace
{
enum { SEATS = 8, SLICE = 10 }; // seconds
struct Seat
{
	bool used = false;
	Int rank = 0, points = 0;
	int64_t defeated = -1; // step
	std::vector<std::pair<uint32_t, Int>> promotions;
	std::vector<std::pair<uint32_t, std::string>> powers;
	std::set<ScienceType> known;
	struct Kill { uint32_t step; int seat; std::string thing, by; int x, y; };
	std::vector<Kill> kills;
	std::set<ObjectID> victims;
	std::vector<uint32_t> earned;
};
Seat s_seats[SEATS];
uint32_t s_last = 0, s_rate = 30;
std::vector<ScienceType> s_buyable;
unsigned s_recordings = 0; std::string s_replayFile;

int seatOf(const Player *player) { return player ? ThePlayerList->getSlotIndex(player->getPlayerIndex()) : -1; }

void begin()
{
	s_rate = (uint32_t)getSimulationRate();
	s_buyable.clear();
	for (const AsciiString &name : TheScienceStore->friend_getScienceNames())
	{
		const ScienceType s = TheScienceStore->getScienceFromInternalName(name);
		if (TheScienceStore->getSciencePurchaseCost(s) > 0) s_buyable.push_back(s);
	}
	for (int i = 0; i < SEATS; ++i)
	{
		s_seats[i] = Seat();
		const Player *p = ThePlayerList->getPlayerFromSlotIndex(i);
		if (!p || !p->isPlayableSide()) continue;
		s_seats[i].used = true; s_seats[i].rank = p->getRankLevel(); s_seats[i].points = p->getSciencePurchasePoints();
		for (const ScienceType s : s_buyable) if (p->hasScience(s)) s_seats[i].known.insert(s);
	}
}

void stepDone()
{
	if (!TheGameLogic->isInGame() || TheGameLogic->isInShellGame()) return;
	const uint32_t step = TheGameLogic->getFrame();
	if (step <= 1 || step < s_last || step > s_last + 1) begin(); // a new match, or a loaded one: it counts from there
	s_last = step;
	for (int i = 0; i < SEATS; ++i)
	{
		Seat &seat = s_seats[i];
		const Player *p = seat.used ? ThePlayerList->getPlayerFromSlotIndex(i) : nullptr;
		if (!p) continue;
		if (seat.defeated < 0 && p->isPlayerDead()) seat.defeated = step;
		if (p->getRankLevel() > seat.rank) seat.promotions.push_back({step, p->getRankLevel()});
		seat.rank = p->getRankLevel();
		if (p->getSciencePurchasePoints() == seat.points) continue;
		seat.points = p->getSciencePurchasePoints();
		for (const ScienceType s : s_buyable)
			if (p->hasScience(s) && seat.known.insert(s).second) seat.powers.push_back({step, TheScienceStore->getInternalNameForScience(s).str()});
	}
}

void moneyEarned(int player, unsigned amount)
{
	const int i = TheGameLogic && TheGameLogic->isInGame() ? ThePlayerList->getSlotIndex(player) : -1;
	if (i < 0 || i >= SEATS || !s_seats[i].used) return;
	const size_t slice = TheGameLogic->getFrame() / (SLICE * s_rate);
	if (s_seats[i].earned.size() <= slice) s_seats[i].earned.resize(slice + 1);
	s_seats[i].earned[slice] += amount;
}

// Called where EA counts a destroyed thing for the score: an enemy's, by the player who gets the credit for it.
void killed(const Object *killer, const Object *victim)
{
	if (!victim->isKindOf(KINDOF_DOZER) || victim->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION)) return;
	const int by = seatOf(killer->getControllingPlayer()), of = seatOf(victim->getControllingPlayer());
	if (by < 0 || by >= SEATS || of < 0 || !s_seats[by].victims.insert(victim->getID()).second) return;
	const Coord3D *at = victim->getPosition();
	s_seats[by].kills.push_back({TheGameLogic->getFrame(), of, victim->getTemplate()->getName().str(), killer->getTemplate()->getName().str(), (int)at->x, (int)at->y});
}

uint32_t turn(uint32_t step) { return (uint32_t)((uint64_t)step * 30 / s_rate); }

std::string list(const Seat &seat)
{
	std::string s = "\"promotions\":[";
	for (size_t i = 0; i < seat.promotions.size() && i < 20; ++i) s += (i ? ",{\"turn\":" : "{\"turn\":") + std::to_string(turn(seat.promotions[i].first)) + ",\"rank\":" + std::to_string(seat.promotions[i].second) + "}";
	s += "],\"powers\":[";
	for (size_t i = 0; i < seat.powers.size() && i < 64; ++i) s += (i ? ",{\"turn\":" : "{\"turn\":") + std::to_string(turn(seat.powers[i].first)) + ",\"name\":\"" + seat.powers[i].second.substr(0, 64) + "\"}";
	return s + "],\"builders_killed\":" + std::to_string(seat.kills.size());
}

std::string sidecar(const std::string &replay, const std::string &end) { return std::filesystem::path(replay).replace_extension(end).string(); }

void replayCopied(const char *from, const char *to)
{
	std::error_code e; // only versions before 0.5.2 and the website wrote views beside a replay
	for (int i = -1; i < SEATS; ++i)
	{
		const std::string end = i < 0 ? ".view" : "." + std::to_string(i) + ".view";
		if (to) { std::filesystem::remove(sidecar(to, end), e); std::filesystem::copy_file(sidecar(from, end), sidecar(to, end), e); }
		else std::filesystem::remove(sidecar(from, end), e);
	}
}

void recordingEnded(const char *file)
{
	ZheBytes v1, v2; ZheReplayInfo info;
	ZheReplayView mine = {};
	const bool seen = zheViewEnd(mine.seat, mine.data);
	++s_recordings; s_replayFile = file;
	replayCopied(file, nullptr); // views beside an earlier replay of this name do not belong to this one
	if (!zheReadFile(file, 64u << 20, v1) || zheIsReplay2(v1.data(), v1.size())) return;
	info.rules = (uint16_t)simulationRules(); info.rate = (uint16_t)s_rate; info.program = ZHE_VERSION; info.statistics = zheStatistics();
	const MapMetaData *map = TheMapCache ? TheMapCache->findMap(TheGlobalData->m_mapName) : nullptr;
	info.map = map ? map->m_CRC : 0;
	// If anything goes wrong the file of version 1 stays, which is just as good.
	bool good = zhePackReplay(v1, info, v2);
	if (good && seen) { ZheBytes both; if (zheSetReplayViews(v2, {mine}, both)) v2.swap(both); }
	good = good && zheWriteFile(file, v2);
	printf("REPLAY written: %s, %zu bytes, %s\n", file, good ? v2.size() : v1.size(), good ? "version 2" : "version 1"); fflush(stdout);
}

bool readReplay(const char *file, std::vector<unsigned char> &orders, unsigned &rules)
{
	ZheBytes v2; ZheReplayInfo info; std::string error;
	if (!zheReadFile(file, 64u << 20, v2)) return false;
	const bool good = zheUnpackReplay(v2, orders, info, error);
	rules = info.rules;
	if (!good) { printf("REPLAY %s: %s\n", file, error.c_str()); fflush(stdout); }
	return good;
}

void replayOpened(const char *file)
{
	zheViewsForget();
	zheViewLoad(sidecar(file, ".view"));
	for (int i = 0; i < SEATS; ++i) zheViewLoad(sidecar(file, "." + std::to_string(i) + ".view")); // of the other players, from the website
	ZheBytes v2;
	if (!zheReadFile(file, 64u << 20, v2)) return;
	for (const ZheReplayView &v : zheReplayViews(v2)) { const bool good = zheViewAdd(v.data, v.seat); printf("VIEW of seat %d: %s\n", v.seat, good ? "loaded" : "cannot be used"); fflush(stdout); }
}
} // namespace

std::string zheStatistics(double minutes)
{
	const uint32_t slices = s_last / (SLICE * s_rate); // the last one is not over yet and left out
	const size_t window = (size_t)std::clamp(minutes * 60 / SLICE + 0.5, 1.0, 360.0);
	std::string s = "{\"turns\":" + std::to_string(turn(s_last)) + ",\"seats\":[";
	bool first = true;
	for (int i = 0; i < SEATS; ++i)
	{
		const Seat &seat = s_seats[i];
		if (!seat.used) continue;
		s += std::string(first ? "" : ",") + "{\"seat\":" + std::to_string(i) + "," + list(seat) + ",\"kills\":["; first = false;
		for (size_t k = 0; k < seat.kills.size() && k < 10000; ++k)
		{
			const Seat::Kill &v = seat.kills[k];
			s += (k ? ",{\"turn\":" : "{\"turn\":") + std::to_string(turn(v.step)) + ",\"seat\":" + std::to_string(v.seat) + ",\"thing\":\"" + v.thing + "\",\"by\":\"" + v.by + "\",\"x\":" + std::to_string(v.x) + ",\"y\":" + std::to_string(v.y) + "}";
		}
		std::string earned, income; uint64_t sum = 0;
		const auto at = [&](size_t k) { return k < seat.earned.size() ? seat.earned[k] : 0u; };
		for (size_t k = 0; k < slices; ++k)
		{
			sum += at(k); if (k >= window) sum -= at(k - window);
			const size_t over = std::min(k + 1, window); // at the start only as much time as there was
			earned += (k ? "," : "") + std::to_string(at(k)); income += (k ? "," : "") + std::to_string(sum * 60 / (over * SLICE));
		}
		s += "],\"defeated\":" + (seat.defeated < 0 ? std::string("null") : std::to_string(turn((uint32_t)seat.defeated)));
		s += ",\"earned\":[" + earned + "],\"income\":[" + income + "]}";
	}
	return s + "]}";
}

std::string zheReportStatistics()
{
	std::string s = "["; bool first = true;
	for (int i = 0; i < SEATS; ++i)
	{
		const Seat &seat = s_seats[i];
		if (!seat.used) continue;
		s += std::string(first ? "" : ",") + "{\"seat\":" + std::to_string(i) + "," + list(seat) + ",\"income\":["; first = false;
		for (uint32_t m = 0; m < s_last / (60 * s_rate) && m < 1440; ++m)
		{
			uint64_t sum = 0;
			for (size_t k = m * 60 / SLICE; k < (m + 1) * 60 / SLICE && k < seat.earned.size(); ++k) sum += seat.earned[k];
			s += (m ? "," : "") + std::to_string(sum);
		}
		s += "]}";
	}
	return s + "]";
}

void zheInstallReplays()
{
	if (getenv("ZHE_NO_STATS")) return; // for tests: the match must come out the same with and without
	TheHostApp.stepDone = stepDone; TheHostApp.moneyEarned = moneyEarned; TheHostApp.killed = killed;
	TheHostApp.recordingEnded = recordingEnded; TheHostApp.readReplay = readReplay; TheHostApp.replayOpened = replayOpened; TheHostApp.replayCopied = replayCopied;
}

unsigned zheLastRecording(std::string &replay) { replay = s_replayFile; return s_recordings; }

void zheStopRecording() { if (TheRecorder && TheRecorder->getMode() == RECORDERMODETYPE_RECORD) TheRecorder->reset(); }

int zhePlayReplay(const std::string &gameDir, const std::string &baseDir, const std::string &userDir, const std::string &replay, const std::string &json, double minutes, unsigned steps)
{
	std::string problem;
	if (!zheStartEngine(gameDir, baseDir, userDir, {"-headless", "-replay", replay}, problem)) { printf("cannot start: %s\n", problem.c_str()); return 1; }
	if (!TheRecorder->simulateReplay(AsciiString(replay.c_str()))) { printf("cannot open the replay\n"); return 1; }
	const auto begin = std::chrono::steady_clock::now();
	const bool goOn = getenv("ZHE_GO_ON") != nullptr; // after a difference too
	uint32_t last = 0, wrongAt = 0; std::string statistics, report;
	while (TheRecorder->isPlaybackInProgress() && (!TheRecorder->sawCRCMismatch() || goOn))
	{
		const uint32_t before = TheGameLogic->getFrame();
		TheGameClient->updateHeadless();
		TheGameLogic->UPDATE();
		if (!wrongAt && TheRecorder->sawCRCMismatch()) wrongAt = before;
		if (!TheGameLogic->isInGame() || TheGameLogic->getFrame() <= last) continue;
		last = TheGameLogic->getFrame();
		if (last % 100 == 0) printf("frame=%u crc=%08X\n", last, TheGameLogic->getCRC(CRC_RECALC));
		if (steps && last >= steps) break;
	}
	const uint32_t compared = TheRecorder->getCRCCompareCount();
	const bool same = !wrongAt && !TheRecorder->sawCRCMismatch() && compared > 0;
	printf("replay rate=%d steps=%u of %u checksums=%u %s", TheRecorder->getPlaybackSimulationRate(), last, TheRecorder->getPlaybackFrameCount(), compared, same ? "all equal" : "NOT EQUAL");
	if (!same) printf(" noticed at step %u", wrongAt);
	printf(" %.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count());
	statistics = zheStatistics(minutes); report = zheReportStatistics();
	bool written = true;
	if (!json.empty()) { const std::string all = "{\"statistics\":" + statistics + ",\"report\":" + report + "}\n"; written = zheWriteFile(json, ZheBytes(all.begin(), all.end())); }
	fflush(stdout);
	return same && written ? 0 : 1;
}
