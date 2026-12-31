// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

// What a player changes about our control bar: the file bar.cfg, or the same as one short line to share. Entries "name=value" end
// with a new line or ";". Only numbers within limits and the words below are taken, whatever else a file holds counts for nothing.
// This is how the bar looks on this computer alone; the match never asks for it.
struct BarSettings
{
	enum { LARGEST_TEXT = 2000, SIDES = 12, BUTTONS = 4, PARTS = 4 };
	enum Beside { GENERAL, PLAYER, NOTHING };
	std::map<std::string, uint32_t> colors; // 0xRRGGBB for "all" or for one of sides(); without one the general's own
	int opacity = 100, bar = 100, radar = 100; // percent
	bool radarRight = false;
	// What is switched off is not there at all: these parts, and the side buttons in the order of buttons().
	enum { RADAR = 1, SELECTED = 2, STARS = 4, LEVEL = 8, FIRST_BUTTON = 16, ALL_BUTTONS = 15 * FIRST_BUTTON };
	int hidden = 0;
	enum Corner { NO_LETTERS, TOP_LEFT, TOP_RIGHT, BOTTOM_LEFT, BOTTOM_RIGHT, CORNERS };
	int corner = BOTTOM_LEFT; // where a button shows its key
	int background = 0; // percent of darkness behind the buttons and the selected unit
	bool clock = false; // the time of the match, at the top right of the screen
	int beside = GENERAL; // what stands right of the stars
	int order[BUTTONS] = { 0, 1, 2, 3 }; // the side buttons from the top, see buttons()

	static const char *const *sides() { static const char *const all[SIDES] = { "usa", "air", "laser", "swg", "china", "nuke", "tank", "inf", "gla", "toxin", "demo", "stealth" }; return all; }
	static uint32_t ownColor(int side) // as in bar/make.py
	{
		static const uint32_t all[SIDES] = { 0x4AA3FF, 0x78D7FF, 0xFF5660, 0xB88EFF, 0xFF5C3C, 0xC4F03C, 0xFFA032, 0xFFD650, 0x42D6BA, 0x7CFA54, 0xFF8024, 0xA8BACE };
		return all[side];
	}
	static const char *const *buttons() { static const char *const all[BUTTONS] = { "menu", "worker", "beacon", "chat" }; return all; }
	static const char *const *corners() { static const char *const all[CORNERS] = { "off", "topleft", "topright", "bottomleft", "bottomright" }; return all; }
	static const char *partName(int i) { static const char *const all[PARTS] = { "radar", "selected", "stars", "level" }; return i < PARTS ? all[i] : buttons()[i - PARTS]; }
	bool shows(int part) const { return !(hidden & part); }
	static const char *const *besides() { static const char *const all[3] = { "general", "player", "nothing" }; return all; }

	static BarSettings read(const std::string &text)
	{
		BarSettings s;
		std::string part;
		for (size_t i = 0; i <= text.size() && i <= LARGEST_TEXT; ++i)
		{
			const char c = i < text.size() ? text[i] : ';';
			if (c != ';' && c != '\n' && c != '\r') { if (c != ' ' && c != '\t') part += c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; continue; }
			const size_t equals = part.find('=');
			if (equals != std::string::npos) s.set(part.substr(0, equals), part.substr(equals + 1));
			part.clear();
		}
		return s;
	}

	// All of it, one entry after the other. What read() makes of this is the same again.
	std::string text(char end = ';') const
	{
		char color[16];
		std::string t;
		const auto add = [&](const std::string &name, const std::string &value) { t += name + "=" + value + end; };
		add("opacity", std::to_string(opacity)); add("bar", std::to_string(bar)); add("radar", std::to_string(radar));
		add("side", radarRight ? "right" : "left"); add("name", besides()[beside]);
		add("letters", corner == TOP_LEFT ? "on" : "off"); add("corner", corners()[corner]); // versions up to 0.5 know the first one and the top left
		std::string all;
		for (int i : order) all += std::string(all.empty() ? "" : ",") + buttons()[i];
		add("buttons", all);
		all.clear();
		for (int i = 0; i < PARTS + BUTTONS; ++i) if (hidden & 1 << i) all += std::string(all.empty() ? "" : ",") + partName(i);
		add("hide", all); add("background", std::to_string(background)); add("clock", clock ? "on" : "off");
		for (const auto &c : colors) { snprintf(color, sizeof color, "%06x", c.second); add(c.first == "all" ? "color" : "color." + c.first, color); }
		return t;
	}

	uint32_t color(int side) const
	{
		auto it = colors.find(sides()[side]);
		if (it == colors.end()) it = colors.find("all");
		return it == colors.end() ? ownColor(side) : it->second;
	}

	// Gives the pictures of our bar (SBar<general>.dds and SBar<general>P.dds, DXT5) the chosen colour, and SBarTrays.dds that of the
	// general in sight. What a picture has in the general's colour gets the chosen one as its mean, darker where it was darker and
	// lighter where it was lighter; so white, grey and black work as well. The dark metal stays.
	void paint(const std::string &file, std::vector<uint8_t> &dds, int shown = -1) const
	{
		std::string name = file.substr(0, file.rfind('.'));
		for (char &c : name) c = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
		if (name.compare(0, 4, "sbar") != 0 || dds.size() < 128 || std::string(dds.begin() + 84, dds.begin() + 88) != "DXT5") return;
		name = name.substr(4);
		const bool tray = name == "trays"; // silver and brass, the same for all generals of an army
		if (!name.empty() && name.back() == 'p') name.pop_back();
		int side = 0;
		while (side < SIDES && name != sides()[side]) ++side;
		if (tray) side = shown;
		if (side < 0 || side >= SIDES || color(side) == ownColor(side)) return;

		const Shade from(ownColor(side));
		std::vector<float> share(65536), value(65536);
		for (uint32_t c = 0; c < 65536; ++c)
		{
			const Shade is(wide((uint16_t)c));
			float away = is.hue - from.hue;
			away += away > 180 ? -360 : away < -180 ? 360 : 0;
			value[c] = is.value;
			share[c] = tray ? ramp(is.value, 0.26f, 0.46f)
				: ramp(45 - (away < 0 ? -away : away), 0, 15) * ramp(std::min(is.value, is.chroma / from.saturation), 0.2f, 0.44f);
		}
		// How much there is of each colour. A block's pixels lie between its two colours.
		static const float nearFirst[4] = { 1, 0, 2 / 3.0f, 1 / 3.0f };
		std::vector<float> much(65536);
		const size_t across = ((dds[16] | dds[17] << 8) + 3) / 4;
		if (!across) return;
		for (size_t b = 0; 128 + b * 16 + 16 <= dds.size(); ++b)
		{
			const size_t x = b % across * 4, y = b / across * 4;
			if (tray ? (int)(x / 128) != side / 4 : across == 256 && x >= 824 && y < 860) continue; // the large sign for a new rank would count too much
			const uint8_t *p = &dds[128 + b * 16];
			float first = 0;
			for (int i = 0; i < 16; ++i) first += nearFirst[p[12 + i / 4] >> i % 4 * 2 & 3];
			if (p[0] < 128 && p[1] < 128) continue; // hardly seen
			much[p[8] | p[9] << 8] += first; much[p[10] | p[11] << 8] += 16 - first;
		}
		float all = 0, mean = 0;
		for (uint32_t c = 0; c < 65536; ++c) { all += much[c] * share[c]; mean += much[c] * share[c] * value[c]; }
		if (all <= 0) return;
		mean = std::min(0.95f, std::max(0.05f, mean / all));
		const auto made = [&](float base, float v) { return v < mean ? base * std::pow(v / mean, 0.5f) : base + (1 - base) * 0.2f * (v - mean) / (1 - mean); };
		float base[3];
		for (int i = 0; i < 3; ++i)
		{
			const float want = (color(side) >> (16 - i * 8) & 255) / 255.0f;
			base[i] = want;
			for (int round = 0; round < 6; ++round)
			{
				float got = 0;
				for (uint32_t c = 0; c < 65536; ++c) if (much[c] > 0 && share[c] > 0) got += much[c] * share[c] * made(base[i], value[c]);
				base[i] = std::min(1.0f, std::max(0.0f, base[i] + want - got / all));
			}
		}
		std::vector<uint16_t> known(65536);
		for (uint32_t c = 0; c < 65536; ++c)
		{
			const uint32_t is = wide((uint16_t)c);
			int out[3];
			for (int i = 0; i < 3; ++i) out[i] = (int)((is >> (16 - i * 8) & 255) * (1 - share[c]) + made(base[i], value[c]) * 255 * share[c] + 0.5f);
			known[c] = share[c] <= 0 ? (uint16_t)c : (uint16_t)((out[0] * 31 + 127) / 255 << 11 | (out[1] * 63 + 127) / 255 << 5 | (out[2] * 31 + 127) / 255);
		}
		for (size_t block = 128; block + 16 <= dds.size(); block += 16)
			for (size_t at : { block + 8, block + 10 })
			{
				const uint16_t c = known[dds[at] | dds[at + 1] << 8];
				dds[at] = (uint8_t)c; dds[at + 1] = (uint8_t)(c >> 8);
			}
	}

private:
	static float ramp(float v, float none, float full) { return std::min(1.0f, std::max(0.0f, (v - none) / (full - none))); }
	static uint32_t wide(uint16_t c) { return (uint32_t)(c >> 11) * 255 / 31 << 16 | (uint32_t)(c >> 5 & 63) * 255 / 63 << 8 | (uint32_t)(c & 31) * 255 / 31; }
	struct Shade
	{
		float hue = 0, saturation = 0, value, chroma;
		explicit Shade(uint32_t rgb)
		{
			const float r = (rgb >> 16) / 255.0f, g = (rgb >> 8 & 255) / 255.0f, b = (rgb & 255) / 255.0f, most = std::max(r, std::max(g, b));
			chroma = most - std::min(r, std::min(g, b)); value = most;
			if (chroma <= 0) return;
			saturation = chroma / most;
			hue = 60 * (most == r ? (g - b) / chroma : most == g ? 2 + (b - r) / chroma : 4 + (r - g) / chroma);
			if (hue < 0) hue += 360;
		}
	};

	static bool number(const std::string &v, int least, int most, int &out)
	{
		if (v.empty() || v.size() > 3 || v.find_first_not_of("0123456789") != std::string::npos) return false;
		const int n = std::stoi(v);
		if (n < least || n > most) return false;
		out = n;
		return true;
	}

	// The last entry of a name counts. A value that is not allowed leaves the default.
	void set(const std::string &name, const std::string &v)
	{
		const BarSettings plain;
		if (name == "opacity") { if (!number(v, 40, 100, opacity)) opacity = plain.opacity; }
		else if (name == "bar") { if (!number(v, 80, 120, bar)) bar = plain.bar; }
		else if (name == "radar") { if (!number(v, 80, 130, radar)) radar = plain.radar; }
		else if (name == "side") radarRight = v == "right";
		else if (name == "letters") corner = v == "on" ? TOP_LEFT : plain.corner; // "off" stood in every file of 0.5, nobody had to choose it
		else if (name == "corner") { corner = plain.corner; for (int i = 0; i < CORNERS; ++i) if (v == corners()[i]) corner = i; }
		else if (name == "background") { if (!number(v, 0, 90, background)) background = plain.background; }
		else if (name == "clock") clock = v == "on";
		else if (name == "hide")
		{
			hidden = 0;
			const std::string rest = "," + v + ",";
			for (int i = 0; i < PARTS + BUTTONS; ++i) if (rest.find(std::string(",") + partName(i) + ",") != std::string::npos) hidden |= 1 << i;
		}
		else if (name == "name") { beside = GENERAL; for (int i = 0; i < 3; ++i) if (v == besides()[i]) beside = i; }
		else if (name == "buttons")
		{
			int seen = 0, i = 0;
			std::string rest = v + ",";
			for (size_t comma; i < BUTTONS && (comma = rest.find(',')) != std::string::npos; ++i, rest.erase(0, comma + 1))
				for (int b = 0; b < BUTTONS; ++b) if (rest.compare(0, comma, buttons()[b]) == 0) { order[i] = b; seen |= 1 << b; }
			if (seen != 15 || !rest.empty()) std::copy(plain.order, plain.order + BUTTONS, order);
		}
		else if (name == "color" || name.compare(0, 6, "color.") == 0)
		{
			const std::string who = name == "color" ? "all" : name.substr(6);
			if (who != "all" && std::find(sides(), sides() + SIDES, who) == sides() + SIDES) return;
			colors.erase(who);
			if (v.size() == 6 && v.find_first_not_of("0123456789abcdef") == std::string::npos) colors[who] = (uint32_t)std::stoul(v, nullptr, 16);
		}
	}
};
