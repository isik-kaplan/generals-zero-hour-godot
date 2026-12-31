/*
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// What a web page may do with a replay that plays in the browser: pause, speed, jump forward, choose a player's view, move the camera
// and read what the picture does not say. Orders cannot be given from here; the recorder drops any order that is not from the file.

#if defined(__EMSCRIPTEN__) && defined(RTS_ZEROHOUR)

#include "Common/FramePacer.h"
#include "Common/AudioAffect.h"
#include "Common/AudioSettings.h"
#include "Common/GameAudio.h"
#include "Common/HostApp.h"
#include "Common/GameUtility.h"
#include "Common/MessageStream.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Recorder.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"

#include "GraphicsDriver/GraphicsDriver.h"
#include "zhe_replay.h"
#include "zhe_view.h"

#include <emscripten.h>
#include <algorithm>
#include <string>
#include <unistd.h>
#include <vector>
#include <wasm_simd128.h>

static double s_speed = 1.0;
static double s_owed = 0.0;		// steps beyond the normal speed that are still to run
static double s_last = 0.0;
static UnsignedInt s_skippedSounds = 0;
static UnsignedInt s_target = 0;	// step to jump to, 0 when none

static Bool ready() { return TheGameLogic && TheGameLogic->isInReplayGame() && !TheGameLogic->isLoadingMap() && TheRecorder->isPlaybackMode(); }

// Money earned in each 10 seconds of the match, counted as zhe_stats.cpp does. It lies in the engine's memory, so going back restores it.
static std::vector<UnsignedInt> s_earned[MAX_PLAYER_COUNT];
static const Int SLICE = 10;

static void moneyEarned(int player, unsigned amount)
{
	if (player < 0 || player >= MAX_PLAYER_COUNT || !ready() || TheGameLogic->getFrame() <= 1)
		return;
	const size_t slice = TheGameLogic->getFrame() / (SLICE * LOGICFRAMES_PER_SECOND);
	if (s_earned[player].size() <= slice)
		s_earned[player].resize(slice + 1);
	s_earned[player][slice] += amount;
}

/// Money a minute, over the last minute of finished slices; at the start over as much time as there was.
static UnsignedInt income(Int player)
{
	const size_t done = TheGameLogic->getFrame() / (SLICE * LOGICFRAMES_PER_SECOND), over = std::min<size_t>(done, 60 / SLICE);
	uint64_t sum = 0;
	for (size_t i = done - over; i < done && i < s_earned[player].size(); ++i)
		sum += s_earned[player][i];
	return over ? (UnsignedInt)(sum * 60 / (over * SLICE)) : 0;
}

static std::string s_statistics, s_track;
static std::vector<ZheReplayView> s_ownViews;
static UnsignedInt s_defeated[MAX_PLAYER_COUNT]; // step in which a player was defeated, 0 while it plays; going back restores it

static bool readReplay(const char *file, std::vector<unsigned char> &orders, unsigned &rules)
{
	ZheBytes packed;
	ZheReplayInfo info;
	std::string error = "cannot be read";
	const bool good = zheReadFile(file, 64u << 20, packed) && zheUnpackReplay(packed, orders, info, error);
	if (!good)
		fprintf(stderr, "REPLAY %s\n", error.c_str());
	rules = info.rules;
	s_statistics = good ? info.statistics : "";
	s_ownViews = good ? zheReplayViews(packed) : std::vector<ZheReplayView>();
	return good;
}

/// What the recorder wrote down about the match (zhe_stats.h, zheStatistics), "" if nothing. It comes from the file, so from a stranger.
extern "C" EMSCRIPTEN_KEEPALIVE const char *ViewerStatistics() { return s_statistics.c_str(); }

static void stepDone()
{
	for (Int i = 0; ready() && i < ThePlayerList->getPlayerCount(); ++i)
		if (!s_defeated[i] && ThePlayerList->getNthPlayer(i)->isPlayerDead())
			s_defeated[i] = TheGameLogic->getFrame();
}

/// Music is off at the start: every piece is over 4 MB to load. The match asks for its pieces all the same, and the last one starts when music is switched on.
extern "C" EMSCRIPTEN_KEEPALIVE void ViewerMusic(Int on)
{
	if (!ready() || (on != 0) == (TheAudio->isOn(AudioAffect_Music) != FALSE))
		return;
	TheAudio->setOn(on != 0, AudioAffect_Music);
	if (!on)
		TheAudio->stopAudio(AudioAffect_Music);
	else
	{
		// The scripts of a match only ask for music when somebody plays it here; for a spectator it is a piece of the army that is watched, another one every five minutes.
		std::string name = s_track;
		const Player *player = TheControlBar->getObservedPlayer();
		for (Int i = 0; !player && i < ThePlayerList->getPlayerCount(); ++i)
			if (ThePlayerList->getSlotIndex(i) >= 0 && ThePlayerList->getNthPlayer(i)->isPlayableSide())
				player = ThePlayerList->getNthPlayer(i);
		if (name.empty() && player)
		{
			const AsciiString side = player->getPlayerTemplate()->getBaseSide();
			char s[32];
			snprintf(s, sizeof s, "Game_%s_%02u", side == "USA" ? "USA" : side == "China" ? "CHI" : "GLA", 1 + TheGameLogic->getFrame() / (300 * LOGICFRAMES_PER_SECOND) % 8);
			name = s;
		}
		AudioEventRTS track(name.c_str());
		TheAudio->addAudioEvent(&track);
	}
}

/// The options' volumes of the running match, also for sounds that play already. 1 is as loud as the game's own setting; at 0 sounds go on unheard, so that engines and fires are there again afterwards.
extern "C" EMSCRIPTEN_KEEPALIVE void ViewerVolume(double music, double effects)
{
	if (!TheAudio)
		return;
	const AudioSettings *own = TheAudio->getAudioSettings();
	const auto set = [](double volume, Real full, AudioAffect which) { TheAudio->setVolume(static_cast<Real>(volume) * full, static_cast<AudioAffect>(which | AudioAffect_SystemSetting)); };
	set(music, own->m_preferredMusicVolume, AudioAffect_Music);
	set(effects, own->m_preferredSoundVolume, AudioAffect_Sound);
	set(effects, own->m_preferred3DSoundVolume, AudioAffect_Sound3D);
	set(effects, own->m_preferredSpeechVolume, AudioAffect_Speech);
}

/// One step of the match as GameEngine::update does it between two pictures.
static void step()
{
	TheParticleSystemManager->UPDATE();
	TheMessageStream->propagateMessages();
	TheGameLogic->preUpdate();
	TheGameLogic->UPDATE();
	TheGameClient->step();
}

static volatile int s_filesHere = -1;

/// The page has all files that the engine reads before this step of the loading bar (-1: not even those before the bar).
extern "C" EMSCRIPTEN_KEEPALIVE void ViewerFilesHere(int progress) { s_filesHere = progress; }

/// The engine loads the map while its files still arrive, and waits at a step of the bar only for what comes next.
extern "C" void ViewerWaitForFiles(int progress)
{
	while (s_filesHere <= progress)
		emscripten_sleep(5);
}

/// Called before each picture. Returns TRUE while a jump runs: then nothing is drawn.
Bool ReplayViewerFrame()
{
	if (!TheHostApp.readReplay) // the first picture, before the replay is opened
	{
		TheHostApp.readReplay = readReplay;
		TheHostApp.replayOpened = [](const char *) { zheViewsForget(); for (const ZheReplayView &v : s_ownViews) zheViewAdd(v.data, v.seat); s_ownViews.clear(); };
		TheHostApp.viewStarts = zheViewStarts;
		TheHostApp.replayRefused = [](const char *why) { fprintf(stderr, "GENERALSX_REFUSED %s\n", why); };
		TheHostApp.moneyEarned = moneyEarned;
		TheHostApp.stepDone = stepDone;
		TheHostApp.musicOff = [](const char *track) { s_track = track; };
		TheAudio->setOn(FALSE, AudioAffect_Music);
		fprintf(stderr, "GENERALSX_LOAD waits\n");
		ViewerWaitForFiles(-1);
		TheHostApp.frameDrawn = zheViewPointer;
	}
	const double now = emscripten_get_now();
	const double passed = now - s_last;
	s_last = now;
	if (!ready())
		return FALSE;
	// The match stops one step before its end: afterwards there would only be the menu.
	const UnsignedInt last = TheRecorder->getPlaybackFrameCount();
	if (last > 1)
	{
		if (s_target >= last)
			s_target = last - 1;
		if (TheGameLogic->getFrame() + 1 >= last && !TheGameLogic->isGamePaused())
			TheGameLogic->setGamePaused(TRUE, FALSE, FALSE);
	}
	if (s_target > TheGameLogic->getFrame())
	{
		if (TheGameLogic->isGamePaused())
			TheGameLogic->setGamePaused(FALSE);
		while (ready() && TheGameLogic->getFrame() < s_target && emscripten_get_now() - now < 100.0)
			step();
		s_skippedSounds += TheAudio->skipAudioRequests(); // or all sounds of the jump would start at its end
		if (ready() && TheGameLogic->getFrame() < s_target)
			return TRUE;
	}
	s_target = 0;
	if (s_speed > 1.0 && !TheGameLogic->isGamePaused())
	{
		s_owed += std::min(passed, 100.0) / 1000.0 * LOGICFRAMES_PER_SECOND * (s_speed - 1.0);
		// A slow computer drops steps it cannot make instead of freezing the picture.
		for (; s_owed >= 1.0 && ready() && (last < 2 || TheGameLogic->getFrame() + 1 < last) && emscripten_get_now() - now < 25.0; s_owed -= 1.0)
			step();
		if (s_owed > 1.0)
			s_owed = 0.0;
	}
	return FALSE;
}

extern "C" EMSCRIPTEN_KEEPALIVE Int ViewerPause(Int paused)
{
	if (!ready())
		return FALSE;
	TheGameLogic->setGamePaused(paused != 0, FALSE, FALSE);
	return TRUE;
}

extern "C" EMSCRIPTEN_KEEPALIVE Int ViewerSpeed(double speed)
{
	if (!ready() || !(speed > 0.0))
		return FALSE;
	s_speed = std::min(speed, 16.0);
	s_owed = 0.0;
	TheFramePacer->setFramesPerSecondLimit(1000); // the browser sets the pace of the pictures; the engine must not tie the steps to them
	TheFramePacer->configureGameLogicRate(REAL_TO_INT(LOGICFRAMES_PER_SECOND * std::min(s_speed, 1.0)));
	TheFramePacer->enableLogicTimeScale(TRUE);
	return TRUE;
}

/// Forward only: a jump back is made by the page, from a kept state or from the start.
extern "C" EMSCRIPTEN_KEEPALIVE Int ViewerForwardTo(Int frame)
{
	if (!ready() || frame <= (Int)TheGameLogic->getFrame())
		return FALSE;
	s_target = frame;
	return TRUE;
}

/// Room for a file that the page hands over.
extern "C" EMSCRIPTEN_KEEPALIVE uint8_t *ViewerRoom(Int size)
{
	static ZheBytes room;
	room.assign(size > 0 ? size : 1, 0);
	return room.data();
}

/// One player's camera and mouse, as recorded on that player's computer (zhe_view.h). Call it when the replay plays; returns FALSE for a damaged file.
extern "C" EMSCRIPTEN_KEEPALIVE Int ViewerAddView(const uint8_t *data, Int size)
{
	return ready() && zheViewAdd(ZheBytes(data, data + size));
}

/// The camera follows the player who is being watched, where there is a recording of it.
extern "C" EMSCRIPTEN_KEEPALIVE void ViewerFollow(Int on) { zheViewFollow(on != 0); }

/// The camera goes to this player's base, or to the first thing that is left.
extern "C" EMSCRIPTEN_KEEPALIVE Int ViewerBase(Int index)
{
	if (!ready() || index < 0 || index >= ThePlayerList->getPlayerCount())
		return FALSE;
	Player *player = ThePlayerList->getNthPlayer(index);
	const Object *base = player->findNaturalCommandCenter();
	if (!base)
		player->iterateObjects([](Object *o, void *found) { if (!*(const Object **)found && o->isSelectable()) *(const Object **)found = o; }, &base);
	if (!base)
		return FALSE;
	TheTacticalView->lookAt(base->getPosition());
	return TRUE;
}

/// The match as this player sees it, with the fog of war; -1 shows everything.
extern "C" EMSCRIPTEN_KEEPALIVE Int ViewerPlayer(Int index)
{
	if (!ready() || index >= ThePlayerList->getPlayerCount())
		return FALSE;
	rts::changeObservedPlayer(index < 0 ? nullptr : ThePlayerList->getNthPlayer(index));
	return TRUE;
}

extern "C" EMSCRIPTEN_KEEPALIVE Int ViewerLookAt(float x, float y)
{
	if (!ready())
		return FALSE;
	const Coord3D position = { x, y, 0.0f };
	TheTacticalView->lookAt(&position);
	return TRUE;
}

static void text(std::string &out, const UnicodeString &value)
{
	char c[8];
	out += '"';
	for (const WideChar *p = value.str(); *p; ++p)
	{
		if (*p >= 32 && *p < 127 && *p != '"' && *p != '\\')
			out += (char)*p;
		else
		{
			snprintf(c, sizeof c, "\\u%04x", (unsigned)*p & 0xffff);
			out += c;
		}
	}
	out += '"';
}

static void object(std::string &out, const Object *o)
{
	char s[96];
	out += "{\"name\":";
	text(out, o->getTemplate()->getDisplayName());
	const BodyModuleInterface *body = o->getBodyModule();
	snprintf(s, sizeof s, ",\"owner\":%d,\"level\":%d,\"health\":%.0f,\"full\":%.0f", o->getControllingPlayer() ? o->getControllingPlayer()->getPlayerIndex() : -1,
		(int)o->getVeterancyLevel(), body ? body->getHealth() : 0.0f, body ? body->getMaxHealth() : 0.0f);
	out += s;
	if (const ContainModuleInterface *contain = o->getContain())
	{
		if (const ContainedItemsList *items = contain->getContainedItemsList())
		{
			snprintf(s, sizeof s, ",\"room\":%d,\"inside\":[", contain->getContainMax());
			out += s;
			Bool first = TRUE;
			for (const Object *inside : *items)
			{
				if (!first)
					out += ',';
				first = FALSE;
				object(out, inside);
			}
			out += ']';
		}
	}
	out += '}';
}

// Kept states, for going back. The page keeps copies of the engine's memory between two pictures; here only the changed pages are found:
// each 4096 bytes get a 64 bit fingerprint. The table is outside what is kept, or it would change what it describes.
static const size_t PAGE = 4096;
static struct alignas(4096)
{
	uint64_t prints[(size_t(2) << 30) / PAGE];
	uint32_t stamps[1 + 2 * GeneralsX::Graphics::GPU_STAMPS]; // what lies on the graphics card stays too when the memory goes back
} s_outside;
static uint64_t *const s_prints = s_outside.prints;
uint32_t *const GeneralsX::Graphics::g_gpuStamps = s_outside.stamps;

extern "C" EMSCRIPTEN_KEEPALIVE uint64_t *ViewerPrints() { return s_prints; }
extern "C" EMSCRIPTEN_KEEPALIVE Int ViewerPrintsSize() { return sizeof s_outside; }

static uint64_t fingerprint(const uint8_t *from)
{
	v128_t a = wasm_i64x2_const(0x9E3779B185EBCA87LL, 0x4CF5AD432745937FLL), b = wasm_i64x2_const(0x52DCE72938495AB7LL, 0x165667B19E3779F9LL);
	const v128_t m = wasm_i64x2_const(0x2545F4914F6CDD1DLL, 0x27D4EB2F165667C5LL);
	for (size_t i = 0; i < PAGE; i += 32)
	{
		// Every step can be undone, so one changed value always changes the result.
		a = wasm_i64x2_mul(wasm_v128_xor(a, wasm_v128_load(from + i)), m);
		a = wasm_v128_xor(a, wasm_u64x2_shr(a, 29));
		b = wasm_i64x2_mul(wasm_v128_xor(b, wasm_v128_load(from + i + 16)), m);
		b = wasm_v128_xor(b, wasm_u64x2_shr(b, 29));
	}
	a = wasm_i64x2_mul(wasm_i64x2_add(a, wasm_i64x2_shuffle(b, b, 1, 0)), m);
	return wasm_i64x2_extract_lane(a, 0) * 3 + wasm_i64x2_extract_lane(a, 1);
}

/// The fingerprint of a page that holds nothing but zeros, which is never copied.
extern "C" EMSCRIPTEN_KEEPALIVE uint64_t *ViewerEmptyPrint()
{
	alignas(16) static const uint8_t empty[PAGE] = {};
	static uint64_t print;
	print = fingerprint(empty);
	return &print;
}

/// Fingerprints of all memory in use; returns the number of pages.
extern "C" EMSCRIPTEN_KEEPALIVE Int ViewerPrintMemory()
{
	const size_t pages = (reinterpret_cast<size_t>(sbrk(0)) + PAGE - 1) / PAGE;
	const size_t own = reinterpret_cast<size_t>(s_prints) / PAGE, ownEnd = own + sizeof s_outside / PAGE;
	for (size_t p = 0; p < pages; ++p)
	{
		if (p >= own && p < ownEnd)
			continue;
		s_prints[p] = fingerprint(reinterpret_cast<const uint8_t *>(p * PAGE));
	}
	return (Int)pages;
}

/// Everything the page shows beside the picture, as JSON.
extern "C" EMSCRIPTEN_KEEPALIVE const char *ViewerState()
{
	static std::string out;
	char s[256];
	if (!ready())
		return "{\"ready\":false}";
	const Coord3D &look = TheTacticalView->getPosition();
	const Player *observed = TheControlBar->getObservedPlayer();
	snprintf(s, sizeof s, "{\"ready\":true,\"frame\":%u,\"frames\":%u,\"rate\":%d,\"paused\":%d,\"jump\":%u,\"skippedSounds\":%u,\"mismatch\":%d,\"view\":%d,\"camera\":[%.0f,%.0f],\"players\":[",
		TheGameLogic->getFrame(), TheRecorder->getPlaybackFrameCount(), (int)LOGICFRAMES_PER_SECOND, TheGameLogic->isGamePaused() ? 1 : 0, s_target, s_skippedSounds,
		TheRecorder->sawCRCMismatch() ? 1 : 0, observed ? observed->getPlayerIndex() : -1, look.x, look.y);
	out = s;
	Bool first = TRUE;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p->getPlayerTemplate() || !p->getPlayerTemplate()->isPlayableSide() || p->isPlayerObserver())
			continue;
		if (!first)
			out += ',';
		first = FALSE;
		snprintf(s, sizeof s, "{\"id\":%d,\"seat\":%d,\"own\":%d,\"color\":%u,\"dead\":%d,\"defeated\":%u,\"money\":%u,\"income\":%u,\"rank\":%d,\"power\":[%d,%d],\"name\":", i, ThePlayerList->getSlotIndex(i), zheViewOf(ThePlayerList->getSlotIndex(i)) ? 1 : 0, (unsigned)p->getPlayerColor() & 0xffffff,
			p->isPlayerDead() ? 1 : 0, s_defeated[i], p->getMoney()->countMoney(), income(i), p->getRankLevel(), p->getEnergy()->getProduction(), p->getEnergy()->getConsumption());
		out += s;
		text(out, p->getPlayerDisplayName());
		out += ",\"side\":";
		text(out, p->getPlayerTemplate()->getDisplayName());
		out += '}';
	}
	out += "],\"selected\":[";
	first = TRUE;
	for (const Drawable *d : *TheInGameUI->getAllSelectedDrawables())
	{
		if (!d->getObject())
			continue;
		if (!first)
			out += ',';
		first = FALSE;
		object(out, d->getObject());
	}
	out += "]}";
	return out.c_str();
}

#endif
