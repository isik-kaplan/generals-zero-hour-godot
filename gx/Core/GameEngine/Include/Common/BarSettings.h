// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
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
	enum { LARGEST_TEXT = 2000, SIDES = 12, BUTTONS = 4 };
	enum Beside { GENERAL, PLAYER, NOTHING };
	std::map<std::string, uint32_t> colors; // 0xRRGGBB for "all" or for one of sides(); without one the general's own
	int opacity = 100, bar = 100, radar = 100; // percent
	bool radarRight = false, letters = false;
	int beside = GENERAL; // what stands right of the stars
	int order[BUTTONS] = { 0, 1, 2, 3 }; // the side buttons from the top, see buttons()

	static const char *const *sides() { static const char *const all[SIDES] = { "usa", "air", "laser", "swg", "china", "nuke", "tank", "inf", "gla", "toxin", "demo", "stealth" }; return all; }
	static uint32_t ownColor(int side) // as in bar/make.py
	{
		static const uint32_t all[SIDES] = { 0x4AA3FF, 0x78D7FF, 0xFF5660, 0xB88EFF, 0xFF5C3C, 0xC4F03C, 0xFFA032, 0xFFD650, 0x42D6BA, 0x7CFA54, 0xFF8024, 0xA8BACE };
		return all[side];
	}
	static const char *const *buttons() { static const char *const all[BUTTONS] = { "menu", "worker", "beacon", "chat" }; return all; }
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
		add("side", radarRight ? "right" : "left"); add("name", besides()[beside]); add("letters", letters ? "on" : "off");
		std::string all;
		for (int i : order) all += std::string(all.empty() ? "" : ",") + buttons()[i];
		add("buttons", all);
		for (const auto &c : colors) { snprintf(color, sizeof color, "%06x", c.second); add(c.first == "all" ? "color" : "color." + c.first, color); }
		return t;
	}

	uint32_t color(int side) const
	{
		auto it = colors.find(sides()[side]);
		if (it == colors.end()) it = colors.find("all");
		return it == colors.end() ? ownColor(side) : it->second;
	}

	// Gives the pictures of our bar (SBar<general>.dds and SBar<general>P.dds, DXT5) the chosen colour: where a picture has the
	// general's colour its shade is turned, the dark metal and the yellow stars stay.
	void paint(const std::string &file, std::vector<uint8_t> &dds) const
	{
		std::string name = file.substr(0, file.rfind('.'));
		for (char &c : name) c = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
		if (name.compare(0, 4, "sbar") != 0 || dds.size() < 128 || std::string(dds.begin() + 84, dds.begin() + 88) != "DXT5") return;
		name = name.substr(4);
		if (!name.empty() && name.back() == 'p') name.pop_back();
		int side = 0;
		while (side < SIDES && name != sides()[side]) ++side;
		if (side == SIDES || color(side) == ownColor(side)) return;
		const Shade from(ownColor(side)), to(color(side));
		std::vector<uint16_t> known(65536);
		for (uint32_t c = 0; c < 65536; ++c)
		{
			const Shade is((c >> 11) * 255 / 31 << 16 | (c >> 5 & 63) * 255 / 63 << 8 | (c & 31) * 255 / 31);
			float away = is.hue - from.hue;
			away += away > 180 ? -360 : away < -180 ? 360 : 0;
			const float share = std::min(1.0f, std::max(0.0f, (45 - (away < 0 ? -away : away)) / 15)) * std::min(1.0f, is.chroma / 0.12f);
			const uint32_t made = Shade::rgb(to.hue + away, std::min(1.0f, is.saturation * to.saturation / std::max(from.saturation, 0.01f)), std::min(1.0f, is.value * to.value / from.value));
			uint32_t out = 0;
			for (int shift : { 16, 8, 0 }) out |= (uint32_t)(is.part(shift) * (1 - share) + (made >> shift & 255) * share + 0.5f) << shift;
			known[c] = (uint16_t)(out >> 19 << 11 | (out >> 10 & 63) << 5 | (out >> 3 & 31));
		}
		for (size_t block = 128; block + 16 <= dds.size(); block += 16)
			for (size_t at : { block + 8, block + 10 })
			{
				const uint16_t c = known[dds[at] | dds[at + 1] << 8];
				dds[at] = (uint8_t)c; dds[at + 1] = (uint8_t)(c >> 8);
			}
	}

private:
	struct Shade
	{
		uint32_t whole;
		float hue = 0, saturation = 0, value, chroma;
		explicit Shade(uint32_t rgb) : whole(rgb)
		{
			const float r = part(16) / 255, g = part(8) / 255, b = part(0) / 255, most = std::max(r, std::max(g, b));
			chroma = most - std::min(r, std::min(g, b)); value = most;
			if (chroma <= 0) return;
			saturation = chroma / most;
			hue = 60 * (most == r ? (g - b) / chroma : most == g ? 2 + (b - r) / chroma : 4 + (r - g) / chroma);
			if (hue < 0) hue += 360;
		}
		float part(int shift) const { return (float)(whole >> shift & 255); }
		static uint32_t rgb(float hue, float saturation, float value)
		{
			hue += hue < 0 ? 360 : hue >= 360 ? -360 : 0;
			uint32_t out = 0;
			for (int n : { 5, 3, 1 })
			{
				float k = n + hue / 60; if (k >= 6) k -= 6;
				const float f = value - value * saturation * std::max(0.0f, std::min(1.0f, std::min(k, 4 - k)));
				out = out << 8 | (uint32_t)(f * 255 + 0.5f);
			}
			return out;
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
		else if (name == "letters") letters = v == "on";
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
