// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

// Packs with pictures for the command buttons that have a key's letter painted in a corner: a small black box with a white letter.
// Such a letter cannot be moved, and it is wrong as soon as a key is another one. They are known by their pictures, not by their name.
struct PaintedLetters
{
	struct Icon { int x0, y0, x1, y1, width; }; // in a picture of this width
	typedef std::map<std::string, std::vector<Icon>> Icons; // by the picture's name in small letters without its ending

	// The size and the colours of a picture, .tga or .dds. False: it is of another kind or damaged.
	struct Picture
	{
		int width = 0, height = 0;
		std::vector<uint8_t> rgb;
		const uint8_t *at(int x, int y) const { return &rgb[((size_t)y * width + x) * 3]; }

		bool read(const std::string &file)
		{
			const uint8_t *d = (const uint8_t *)file.data();
			return file.size() > 128 && (memcmp(d, "DDS ", 4) == 0 ? dds(d, file.size()) : tga(d, file.size()));
		}

	private:
		bool start(int w, int h)
		{
			if (w < 64 || h < 64 || w > 4096 || h > 4096) return false;
			width = w; height = h; rgb.assign((size_t)w * h * 3, 0);
			return true;
		}
		bool tga(const uint8_t *d, size_t size)
		{
			const int kind = d[2], bytes = d[16] / 8;
			if (d[1] || (kind != 2 && kind != 10) || (bytes != 3 && bytes != 4) || !start(d[12] | d[13] << 8, d[14] | d[15] << 8)) return false;
			size_t in = 18 + (size_t)d[0], out = 0;
			const size_t all = (size_t)width * height;
			while (out < all)
			{
				size_t count = all;
				bool same = false;
				if (kind == 10)
				{
					if (in >= size) return false;
					same = d[in] & 128; count = (d[in++] & 127) + 1;
				}
				for (size_t i = 0; i < count && out < all; ++i, ++out)
				{
					if (in + bytes > size) return false;
					const size_t row = d[17] & 32 ? out / width : height - 1 - out / width;
					uint8_t *p = &rgb[(row * width + out % width) * 3];
					p[0] = d[in + 2]; p[1] = d[in + 1]; p[2] = d[in];
					if (!same || i + 1 == count) in += bytes;
				}
			}
			return true;
		}
		bool dds(const uint8_t *d, size_t size)
		{
			const bool one = memcmp(d + 84, "DXT1", 4) == 0;
			if ((!one && memcmp(d + 84, "DXT3", 4) && memcmp(d + 84, "DXT5", 4)) || !start(d[16] | d[17] << 8, d[12] | d[13] << 8)) return false;
			const size_t step = one ? 8 : 16, across = (width + 3) / 4, down = (height + 3) / 4;
			if (size < 128 + across * down * step) return false;
			for (size_t b = 0; b < across * down; ++b)
			{
				const uint8_t *p = d + 128 + b * step + (one ? 0 : 8);
				int c[4][3];
				for (int i = 0; i < 2; ++i)
				{
					const int v = p[i * 2] | p[i * 2 + 1] << 8;
					c[i][0] = (v >> 11) * 255 / 31; c[i][1] = (v >> 5 & 63) * 255 / 63; c[i][2] = (v & 31) * 255 / 31;
				}
				for (int i = 0; i < 3; ++i) { c[2][i] = (c[0][i] * 2 + c[1][i]) / 3; c[3][i] = (c[0][i] + c[1][i] * 2) / 3; }
				for (int i = 0; i < 16; ++i)
				{
					const int x = (int)(b % across) * 4 + i % 4, y = (int)(b / across) * 4 + i / 4;
					if (x < width && y < height) for (int k = 0; k < 3; ++k) rgb[((size_t)y * width + x) * 3 + k] = (uint8_t)c[p[4 + i / 4] >> i % 4 * 2 & 3][k];
				}
			}
			return true;
		}
	};

	// The pictures named in a file of Data\INI\MappedImages that may be on a button: about as high as wide.
	static void list(const std::string &ini, Icons &icons)
	{
		std::string texture;
		int width = 0;
		for (size_t from = 0, end; from < ini.size(); from = end + 1)
		{
			end = std::min(ini.find('\n', from), ini.size());
			std::string line = ini.substr(from, end - from);
			for (char &c : line) c = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
			line = line.substr(0, line.find(';'));
			const size_t equals = line.find('=');
			const auto after = [&](const char *word) { const size_t at = line.find(word); return at == std::string::npos ? -1 : atoi(line.c_str() + at + strlen(word)); };
			if (line.find("texturewidth") != std::string::npos && equals != std::string::npos) width = atoi(line.c_str() + equals + 1);
			else if (line.find("textureheight") != std::string::npos) continue;
			else if (line.find("texture") != std::string::npos && equals != std::string::npos)
			{
				const size_t start = line.find_first_not_of(" \t", equals + 1);
				texture = start == std::string::npos ? "" : line.substr(start, line.find_last_not_of(" \t\r") + 1 - start);
				texture = texture.substr(0, texture.rfind('.'));
			}
			else if (line.find("coords") != std::string::npos)
			{
				const Icon i = { after("left:"), after("top:"), after("right:"), after("bottom:"), width };
				const int w = i.x1 - i.x0, h = i.y1 - i.y0;
				if (!texture.empty() && i.x0 >= 0 && i.y0 >= 0 && h >= 30 && w >= h && w * 2 <= h * 3 && width >= w) icons[texture].push_back(i);
			}
		}
	}

	// How many of these icons have a box with a letter in each corner (top left, top right, bottom left, bottom right); returns how many there are.
	static int count(const Picture &p, const std::vector<Icon> &icons, int (&corners)[4])
	{
		int all = 0;
		for (const Icon &i : icons)
		{
			const float scale = (float)p.width / i.width, w = (i.x1 - i.x0) * scale, h = (i.y1 - i.y0) * scale;
			if (i.x1 * scale > p.width || i.y1 * scale > p.height) continue;
			++all;
			for (int corner = 0; corner < 4; ++corner)
			{
				int black = 0, white = 0;
				static const int ACROSS = 14, DOWN = 20;
				for (int k = 0; k < ACROSS * DOWN; ++k) // the box: from 1/60 to 1/6 of the width, from 1/50 to 3/10 of the height
				{
					const float x = 0.017f + (k % ACROSS + 0.5f) / ACROSS * 0.15f, y = 0.02f + (k / ACROSS + 0.5f) / DOWN * 0.27f;
					const uint8_t *c = p.at((int)(i.x0 * scale + (corner & 1 ? 1 - x : x) * w), (int)(i.y0 * scale + (corner & 2 ? 1 - y : y) * h));
					const int most = std::max(c[0], std::max(c[1], c[2])), least = std::min(c[0], std::min(c[1], c[2]));
					if (most < 48) ++black; else if (most > 190 && most - least < 40) ++white;
				}
				if (black * 5 >= ACROSS * DOWN && white * 12 >= ACROSS * DOWN && (black + white) * 5 >= ACROSS * DOWN * 3) ++corners[corner];
			}
		}
		return all;
	}

	// The pictures of a pack, by their name as in Icons. Painted when a third of its icons have a letter in the same corner.
	static bool painted(const Icons &icons, const std::vector<std::pair<std::string, std::function<std::string()>>> &pictures)
	{
		int corners[4] = {}, all = 0;
		for (const auto &p : pictures)
		{
			const auto its = icons.find(p.first);
			Picture picture;
			if (its != icons.end() && picture.read(p.second())) all += count(picture, its->second, corners);
		}
		return all >= 6 && *std::max_element(corners, corners + 4) * 3 >= all;
	}
};
