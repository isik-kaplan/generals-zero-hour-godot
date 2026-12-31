// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Common/BarSettings.h"
#include "Common/KeySettings.h"
#include <map>
#include <string>
#include <vector>

// Set by a program that runs the engine headless and does the drawing and the sound itself (the Godot version).
// The engine then keeps particles, lines, roads and scorch marks as plain data, without a graphics device.
class GameMessage;
class AudioManager;
class ParticleSystemManager;
class Mouse;
class NetworkInterface;
class Object;
class Keyboard;
struct HostApp
{
	// The lobby's messages go through a server instead of the local network: this computer's address there (0: not used),
	// to = 0xFFFFFFFF for everybody, and the size of the next message or 0.
	unsigned lobbyAddress = 0;
	void (*lobbySend)(unsigned to, const unsigned char *data, unsigned size) = nullptr;
	int (*lobbyReceive)(unsigned &from, unsigned char *data, unsigned size) = nullptr;
	bool (*goOnline)(bool online) = nullptr; // the menu's buttons: play through the public server, or in the local network. False: it cannot be reached
	// Quick match (Godot/zhe_quick.h): the host finds another player of the lobby who wants the same, and starts the match.
	enum QuickState { QUICK_OFF, QUICK_SEARCHING, QUICK_COUNTING, QUICK_FINAL, QUICK_STARTED }; // FINAL: it is too late to cancel
	struct Quick { QuickState state = QUICK_OFF; bool connected = false, rated = false, oldServer = false; int looking = 0, seconds = 0, left = 0; std::u16string opponent; }; // looking: people, seconds: since the search began, left: of the count-down, rated: both have an account, oldServer: the search has ended because the server knows no quick matches
	bool (*quickSearch)(int army, const std::vector<std::string> &maps) = nullptr; // army: -1 is random; maps: names of their files. False: not possible
	bool (*quickCancel)() = nullptr; // false: too late
	Quick (*quickStep)() = nullptr; // for every picture while the player is searching
	bool originalArchivesOnly = false; // from the archives of mods only the look is used, see isLookFile
	std::string skippedArchives; // names of archives that are not used at all, in small letters, each between two line ends
	bool (*replayOrderFits)(const GameMessage &order, int player) = nullptr; // the check of the other players' orders, for those of a replay
	std::map<std::string, std::string> borrowedOptions; // used where the player's own options name nothing; never saved
	bool draws = false;
	bool runsUi = false; // the engine's own menus, control bar, camera and minimap run; implies draws
	enum Sound { NO_SOUND, SILENT, AUDIBLE } sound = NO_SOUND; // silent: everything runs, but on a device that nobody hears
	unsigned soundsStarted = 0;
	std::string screenshot;      // file name for a picture that the player asked for
	unsigned mapVersion = 0;     // goes up when a map is loaded
	int borderFog = -1;          // how much is seen of the land beyond the map, 0 to 255, as a script sets it; -1: as of unexplored land
	unsigned terrainVersion = 0; // goes up when the ground changes, for example under a new building
	AudioManager *(*createAudio)() = nullptr;
	ParticleSystemManager *(*createParticles)() = nullptr;
	Mouse *(*createMouse)() = nullptr;
	Keyboard *(*createKeyboard)() = nullptr;
	NetworkInterface *(*createNetwork)(int stepsPerSecond) = nullptr; // for matches from the lobby
	int stepsPerSecond = 0; // of a new match, 30 or 60, unless the player's options name one; 0: the engine's own default
	void (*stepStarts)() = nullptr; // for tests that change the game: it must happen inside a step
	void (*frameDrawn)() = nullptr; // the 2D drawing of a frame is complete
	std::string ownBar; // the file with our control bar; when it is named, those in other archives are not used
	BarSettings bar;    // what the player changed about it
	int barSide = -1;   // whose bar is shown, as in BarSettings::sides(); -1: another bar
	bool barPage = false; // the player wants to change it: the menu's button was pressed
	KeySettings keys;     // the keys that the player changed
	std::vector<std::wstring> keyNames; // what is printed on this computer's keyboard, by scan code; empty where that is not known
	// The player's account at the website. Everything about it is done by the host; the lobby shows it and passes the buttons on.
	enum AccountState { GUEST, SIGNING_IN, SIGNED_IN };
	struct Account { bool there = false; AccountState state = GUEST; int uploads = 2; std::string name, message; unsigned messages = 0, people = 0; }; // there: a website to sign in at; uploads: 0 nothing, 1 replays, 2 also what the player saw; message: a line for the player, new when messages has changed; people: changes when signedInAs has news
	enum AccountWish { NO_WISH, SIGN_IN_OR_OUT, SWITCH_UPLOADS };
	Account (*account)() = nullptr;
	void (*accountWish)(AccountWish wish) = nullptr;
	bool (*signedInAs)(unsigned address, std::string &name) = nullptr; // the server's word for who is at an address of the lobby; false for guests
	// Replays (zhe_stats.cpp, zhe_view.cpp). These only look at the match, they must never change it.
	void (*stepDone)() = nullptr;
	void (*moneyEarned)(int player, unsigned amount) = nullptr;
	void (*killed)(const Object *killer, const Object *victim) = nullptr;
	void (*musicOff)(const char *track) = nullptr; // a piece of music does not start because music is off
	void (*viewStarts)() = nullptr; // before a picture is drawn: the camera may still be moved
	void (*recordingEnded)(const char *file) = nullptr; // the replay is closed
	bool (*readReplay)(const char *file, std::vector<unsigned char> &orders, unsigned &rules) = nullptr; // of version 2; false: the file is damaged
	void (*replayOpened)(const char *file) = nullptr; // it is going to be played
	void (*replayRefused)(const char *why) = nullptr; // one given at the start of the program cannot be played: "map" (not here, or another one of that name), "rules" (of another version) or "file"
	void (*replayCopied)(const char *from, const char *to) = nullptr; // to = null: it was deleted
};
extern HostApp TheHostApp;
inline bool interfaceIsOff(bool headless) { return headless && !TheHostApp.runsUi; }
