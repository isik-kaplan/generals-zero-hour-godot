// SPDX-License-Identifier: GPL-3.0-or-later
// The whole game with its own menus and control bar, on a thread of its own. The program around it draws and gives input.
#pragma once
#include "zhe_api.h"
#include <functional>

struct ZheAppOptions { std::string gameDir, baseDir, userDir, oldOptions; /* the Options.ini of the player's Zero Hour, only read; may be empty */ int width = 1600, height = 900, fps = 60; int sound = 0; /* 0 none, 1 silent, 2 audible */ std::vector<std::string> args;
	std::string ownBar; // the file Coldwake.bar
	std::string server, room; /* host or host:port, and a name that friends share: matches go through that server; empty: the local network */
	struct Agreed { std::string map; int seat = 0, people = 0, computers = 0, seed = 1, loss = 0; } agreed; /* for tests: an online match without a lobby */ };
// The network of matches from the lobby (zhe_network.cpp).
class NetworkInterface;
NetworkInterface *zheCreateNetwork(int stepsPerSecond);
void zheLabStep();
void zheWatchStep(); // for tests (zhe_lab.cpp)
// Before the program ends: tells the others of an online match right away. Then true for as long as this computer still
// carries a match for others; the program should stay until then, or the match ends for them.
bool zheStillHosting();
void zheOfferReturn(); // for every picture: offers the way back into a match that was interrupted by the program's end
bool zheUseServer(const std::string &server, const std::string &room); // before the engine starts; false when the name cannot be looked up
bool zheGoOnline(bool online); // the public server for everybody, or back to the local network
// The player's account. The program around the engine signs in, gets tickets and sends reports; from any thread.
struct ZheOnline
{
	int wish = 0;                  // HostApp::AccountWish, told once
	std::string connection;        // to the server, 16 hex digits: what a ticket must be made for; empty without one
	int known = -1;                // what the server says of the ticket: RoomClient::Known
	bool playing = false;          // a match is running: do nothing else now
	// The match of a signed-in player as JSON for the website, told every few seconds, as if the program stopped now. Empty text: it does not count.
	std::string key, report;       // key: which match, empty when there is nothing new
	bool ended = false;            // it is final, and the replay is complete
	std::string replay;            // its file, with what this player saw inside
};
ZheOnline zheOnline();
void zheAccount(int state, const std::string &name, int uploads, const std::string &message); // HostApp::AccountState; uploads: see HostApp::Account; message: empty for none
void zheTicket(std::vector<uint8_t> ticket); // empty: none
void zheAccountStep(); // for every picture, on the engine's thread
bool zheStartAgreedMatch(const std::string &map, int seat, int people, int computers, int seed, int loss);

// Input may be given from any thread. Positions are in the pixels of the size above.
enum ZheInputKind { ZHE_MOUSE_MOVE, ZHE_MOUSE_BUTTON, ZHE_MOUSE_WHEEL, ZHE_KEY, ZHE_TEXT, ZHE_FOCUS, ZHE_QUIT, ZHE_SPEED, ZHE_LOBBY }; // speed: steps per second, for testing; lobby: in the main menu, as a click on ONLINE
// Button: 1 left, 2 right, 3 middle. Key: scan code of a PC keyboard, extended keys plus 128. Text: a character. Wheel: notches, up is positive.
struct ZheInput { int kind; int x = 0, y = 0, code = 0; bool down = false, twice = false; };
void zheInput(const ZheInput &input);
// The control bar's settings, see BarSettings.h; from any thread. side: 0 to 11 shows them on this general's bar in the main menu,
// -1 ends that. The settings count from then on; the caller saves them. Returns the text with everything that is not allowed taken out.
std::string zheBarText(const std::string &text);
void zheSetBar(const std::string &text, int side);
// The keys that the player changed, see KeySettings.h; from any thread, and as with the control bar the caller saves them.
std::string zheKeysText(const std::string &text);
std::string zheKeyName(int code); // empty: not a key to choose
void zheSetKeys(const std::string &text);
void zheSetKeyNames(std::vector<std::wstring> names); // what is printed on the keyboard, by scan code
// Everything that has a key or can get one, made once before the first picture.
struct ZheKeyEntry
{
	std::string name;       // in keys.cfg
	std::wstring text;      // in the game's language, may be empty
	std::string own;        // the key without a change, as in keys.cfg
	int where = 0;          // of CommandMap.ini: 1 menus, 2 matches, 4 only while watching; 0 for a command button
	bool held = false;      // it lasts as long as the key is down
	bool fixed = false;     // cannot be changed, but the key is taken
	bool power = false;     // of the row at the right that is always there
	int armies = 0;         // 1 USA, 2 China, 4 GLA
	std::vector<int> sets;  // the sets of buttons it is in: those of one set are seen together
};
const std::vector<ZheKeyEntry> &zheKeyList();
unsigned zheBarColors(); // engine's thread: changes when the bar's pictures have other colours

struct ZheUiVertex { float x, y, u, v; uint32_t argb; };
enum ZheUiBlend { ZHE_UI_ALPHA, ZHE_UI_ADD, ZHE_UI_SOLID };
// texture is a file name; pixels is the number of an image in ZheUi::images. With neither the colour alone is drawn.
struct ZheUiBatch { std::string texture; uint32_t pixels = 0; int blend = 0; bool gray = false; std::vector<ZheUiVertex> vertices; std::vector<int32_t> indices; };
struct ZheUiImage { uint32_t id; int width, height; std::vector<uint8_t> rgba; };
struct ZheCameraView { bool valid = false; float transform[12]; float left = 0, right = 0, bottom = 0, top = 0; }; // the view plane at distance 1
struct ZheAppFrame
{
	std::vector<ZheUiBatch> ui;
	std::vector<ZheUiImage> images; // new or changed since the last frame
	std::vector<uint32_t> dropped;  // images that are not needed any more
	ZheCameraView camera;
	uint32_t map = 0;               // changes when another map is loaded, 0 without one
	bool world = false;             // the 3D world is shown
	bool step = false;              // the world changed since the last frame
	float phase = 1;                // how far this picture is between the last two steps
	std::string cursor;             // file name, empty for none
	uint32_t step30 = 0;            // steps since the start of the match
	std::string screenshot;         // the player asked for one: file name
	uint32_t sounds = 0;            // started since the beginning
	float brightness = 1;           // the gamma of the options, 1 changes nothing
	bool sunShadows = true;         // the shadows of things in the sun, a choice in the options
	bool typing = false;            // a text field wants characters
	bool barPage = false;           // the player wants to change the control bar
	bool menu = false;              // the main menu is open, and no match runs
};
// Runs until the player quits. onFrame is called on this thread after every drawn frame.
bool zheRunApp(const ZheAppOptions &options, const std::function<void(ZheAppFrame &)> &onFrame, std::string &error);
