// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the whole game without showing it and prints what would be shown. For testing.
// usage: app_test <game dir> <base dir> <user dir> <seconds> [steps...]
//   first, for an online match without a lobby: lan=<map>|seat|people|computers|seed|loss
//   or, for a match between two computer players that you watch: match=<map>
//   steps, in order: wait=ms click=x,y rclick=x,y key=code text=word move=x,y dump kill
//          bar=side|settings (the control bar as this general sees it in the menu, see zhe_app.h)
//          keys=name=key,name=key (the player's keys, see KeySettings.h; ends the old ones)
//          monkey=ms (random clicks, drags and hotkeys for that long)
#include "zhe_api.h"
#include <thread>
#include "zhe_app.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
#include <set>
#ifndef _WIN32
#include <unistd.h>
#endif
using Clock = std::chrono::steady_clock;

int main(int argc, char **argv)
{
	if (argc < 5) { fprintf(stderr, "see the usage line in app_test.cpp\n"); return 2; }
	ZheAppOptions o;
	o.sound = 1;
	o.gameDir = argv[1]; o.baseDir = argv[2]; o.userDir = argv[3];
	if (const char *bar = getenv("ZHE_BAR")) o.ownBar = bar;
	std::vector<std::string> steps(argv + 5, argv + argc);
	if (!steps.empty() && steps[0].rfind("lan=", 0) == 0)
	{
		const std::string v = steps[0].substr(4); const size_t bar = v.find('|');
		o.agreed.map = v.substr(0, bar);
		sscanf(v.c_str() + bar, "|%d|%d|%d|%d|%d", &o.agreed.seat, &o.agreed.people, &o.agreed.computers, &o.agreed.seed, &o.agreed.loss);
		steps.erase(steps.begin());
	}
	if (!steps.empty() && steps[0].rfind("match=", 0) == 0) // a match between computer players, as in app.gd
	{
		o.args = {"-aiMatch", steps[0].substr(6), "-aiMatchPlayers", "2"};
		steps.erase(steps.begin());
	}
	if (getenv("ZHE_SERVER")) { o.server = getenv("ZHE_SERVER"); o.room = "test"; }
	size_t next = 0; Clock::time_point due = Clock::now(), begin = due;
	Clock::time_point monkeyUntil = begin;
	bool shown = false; // the steps begin when the menu's battle is there
	bool started = false; uint32_t frames = 0, map = 0; std::string error;
	size_t batches = 0, triangles = 0;
	const bool ok = zheRunApp(o, [&](ZheAppFrame &f) {
		if (!started) { started = true; printf("first frame after %.1f s\n", std::chrono::duration<double>(Clock::now() - begin).count()); begin = due = Clock::now(); }
		++frames; batches += f.ui.size(); for (const auto &b : f.ui) triangles += b.indices.size() / 3;
		if (f.map != map) { map = f.map; printf("frame %u: map %u\n", frames, map); }
		if (Clock::now() - begin > std::chrono::seconds(atoi(argv[4])))
		{
			printf("sounds started: %u\n", f.sounds);
			printf("done: %u frames, %.0f batches and %.0f triangles each\n", frames, (double)batches / frames, (double)triangles / frames);
			fflush(stdout); _Exit(0);
		}
		if (Clock::now() < monkeyUntil && f.world)
		{
			if (frames % 4 == 0)
			{
				static std::mt19937 rng(std::random_device{}());
				static const int hotkeys[] = {16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 30, 31, 32, 33, 34, 35, 36, 37, 38, 44, 45, 46, 47, 48, 49, 50, 2, 3, 4};
				const bool bar = rng() % 3 == 0;
				const int x = rng() % o.width, y = bar ? o.height * 3 / 4 + rng() % (o.height / 4) : rng() % (o.height * 3 / 4);
				const int what = rng() % 10;
				if (what < 6) { const int b = what < 4 ? 1 : 2; zheInput({ZHE_MOUSE_MOVE, x, y}); zheInput({ZHE_MOUSE_BUTTON, x, y, b, true}); zheInput({ZHE_MOUSE_BUTTON, x, y, b, false}); }
				else if (what < 8) { zheInput({ZHE_MOUSE_MOVE, x / 2, y / 2}); zheInput({ZHE_MOUSE_BUTTON, x / 2, y / 2, 1, true}); zheInput({ZHE_MOUSE_MOVE, x, y}); zheInput({ZHE_MOUSE_BUTTON, x, y, 1, false}); }
				else { const int k = hotkeys[rng() % (sizeof hotkeys / sizeof *hotkeys)]; const bool ctrl = rng() % 4 == 0; if (ctrl) zheInput({ZHE_KEY, 0, 0, 29, true}); zheInput({ZHE_KEY, 0, 0, k, true}); zheInput({ZHE_KEY, 0, 0, k, false}); if (ctrl) zheInput({ZHE_KEY, 0, 0, 29, false}); }
			}
			return;
		}
		if (!shown && f.world) { shown = true; zheInput({ZHE_FOCUS, 0, 0, 0, true}); due = Clock::now() + std::chrono::milliseconds(1500); }
		while (shown && next < steps.size() && Clock::now() >= due)
		{
			const std::string s = steps[next++];
			const std::string name = s.substr(0, s.find('=')), value = s.find('=') == std::string::npos ? "" : s.substr(s.find('=') + 1);
			int x = 0, y = 0; sscanf(value.c_str(), "%d,%d", &x, &y);
			if (name == "wait") due = Clock::now() + std::chrono::milliseconds(x);
			else if (name == "move") zheInput({ZHE_MOUSE_MOVE, x, y});
			else if (name == "click" || name == "rclick")
				for (int i = 0; i < 3; ++i) zheInput(i == 0 ? ZheInput{ZHE_MOUSE_MOVE, x, y} : ZheInput{ZHE_MOUSE_BUTTON, x, y, name == "click" ? 1 : 2, i == 1});
			else if (name == "drag") // x,y,x2,y2 with the left button
			{
				int x2 = 0, y2 = 0; sscanf(value.c_str(), "%d,%d,%d,%d", &x, &y, &x2, &y2);
				zheInput({ZHE_MOUSE_MOVE, x, y}); zheInput({ZHE_MOUSE_BUTTON, x, y, 1, true}); zheInput({ZHE_MOUSE_MOVE, x2, y2}); zheInput({ZHE_MOUSE_BUTTON, x2, y2, 1, false});
			}
			else if (name == "key") { zheInput({ZHE_KEY, 0, 0, x, true}); zheInput({ZHE_KEY, 0, 0, x, false}); }
			else if (name == "down" || name == "up") zheInput({ZHE_KEY, 0, 0, x, name == "down"});
			else if (name == "paint") // a picture of the interface's plain and textured shapes, without the textures
			{
				std::vector<uint8_t> p(o.width * o.height * 3, 70);
				for (const auto &b : f.ui) for (size_t i = 0; i + 2 < b.indices.size(); i += 3)
				{
					const ZheUiVertex &v0 = b.vertices[b.indices[i]], &v1 = b.vertices[b.indices[i + 1]], &v2 = b.vertices[b.indices[i + 2]];
					const float area = (v1.x - v0.x) * (v2.y - v0.y) - (v2.x - v0.x) * (v1.y - v0.y);
					if (!area) continue;
					const uint32_t c = b.texture.empty() && !b.pixels ? v0.argb : 0x60808080;
					const auto in = [&](int v, int most) { return std::max(0, std::min(v, most)); };
					for (int y = in((int)std::min({v0.y, v1.y, v2.y}), o.height); y < in((int)std::max({v0.y, v1.y, v2.y}) + 1, o.height); ++y)
						for (int x = in((int)std::min({v0.x, v1.x, v2.x}), o.width); x < in((int)std::max({v0.x, v1.x, v2.x}) + 1, o.width); ++x)
						{
							const float px = x + .5f, py = y + .5f;
							const float a = ((v1.x - px) * (v2.y - py) - (v2.x - px) * (v1.y - py)) / area, d = ((v2.x - px) * (v0.y - py) - (v0.x - px) * (v2.y - py)) / area;
							if (a < 0 || d < 0 || a + d > 1) continue;
							for (int k = 0; k < 3; ++k) { uint8_t &q = p[(y * o.width + x) * 3 + k]; q = (uint8_t)(q + ((int)(c >> (16 - 8 * k) & 255) - q) * (int)(c >> 24) / 255); }
						}
				}
				if (FILE *t = fopen((value + ".ppm").c_str(), "wb")) { fprintf(t, "P6 %d %d 255\n", o.width, o.height); fwrite(p.data(), 1, p.size(), t); fclose(t); }
			}
			else if (name == "press" || name == "release") { zheInput({ZHE_MOUSE_MOVE, x, y}); zheInput({ZHE_MOUSE_BUTTON, x, y, 1, name == "press"}); }
			else if (name == "wheel") zheInput({ZHE_MOUSE_WHEEL, o.width / 2, o.height / 3, x}); // 120 is one notch
			else if (name == "quit") zheInput({ZHE_QUIT}); // as when the window is closed
			else if (name == "leave") { while (zheStillHosting()) std::this_thread::sleep_for(std::chrono::milliseconds(500)); puts("HOSTED TO THE END"); fflush(stdout); _Exit(0); } // the player closes the game
			else if (name == "kill") _Exit(0); // as if the computer lost its power
			else if (name == "match") printf("match= must be the first step\n");
			else if (name == "bar") zheSetBar(value.substr(value.find('|') + 1), atoi(value.c_str()));
			else if (name == "keys") { std::string all = value; std::replace(all.begin(), all.end(), ',', '\n'); zheSetKeys(all); }
			else if (name == "monkey") monkeyUntil = Clock::now() + std::chrono::milliseconds(x);
			else if (name == "text") for (char c : value) zheInput({ZHE_TEXT, 0, 0, c});
			else if (name == "parts") // the textures and blending of everything in sight
			{
				ZheScene scene; zheWorld(0, 0, 1e9f, scene);
				std::set<std::string> seen;
				for (const auto &i : scene.instances)
				{
					if (i.mesh < 0) continue;
					ZheMesh mesh; if (!zheMesh(i.mesh, mesh)) continue;
					for (const auto &p : mesh.surfaces) seen.insert(std::string(mesh.name) + " " + p.texture + " blend " + std::to_string(p.blend));
				}
				for (const auto &l : seen) printf("PART %s\n", l.c_str());
			}
			else if (name == "texture") // saves a texture next to the log
			{
				std::vector<uint8_t> bytes; bool dds = false;
				printf("texture %s: %d\n", value.c_str(), zheReadTexture(value, bytes, dds));
				if (FILE *t = fopen((o.userDir + value.substr(0, value.find('.')) + (dds ? ".dds" : ".tga")).c_str(), "wb")) { fwrite(bytes.data(), 1, bytes.size(), t); fclose(t); }
			}
			else if (name == "dump")
			{
				printf("frame %u: world=%d map=%u cursor=%s typing=%d images=%zu\n", frames, f.world, f.map, f.cursor.c_str(), f.typing, f.images.size());
				for (const auto &b : f.ui)
				{
					float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
					for (const auto &v : b.vertices) { x0 = std::min(x0, v.x); y0 = std::min(y0, v.y); x1 = std::max(x1, v.x); y1 = std::max(y1, v.y); }
					printf("  %-28s image %-5u blend %d gray %d triangles %-4zu %.0f,%.0f - %.0f,%.0f\n", b.texture.c_str(), b.pixels, b.blend, b.gray, b.indices.size() / 3, x0, y0, x1, y1);
				}
			}
			fflush(stdout);
		}
	}, error);
	if (!ok) printf("cannot start: %s\n", error.c_str());
	fflush(stdout);
	_Exit(ok ? 0 : 1);
}
