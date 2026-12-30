/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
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

// Coldwake: a font of one size. Derived from EA's render2dsentence.cpp and its GeneralsX version.
#include "flat/font.h"
#include "PlatformPaths.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#include "WWLib/win.h"
#else
#include <ft2build.h>
#include FT_FREETYPE_H
#ifdef SAGE_USE_FONTCONFIG
#include <fontconfig/fontconfig.h>
#endif
#endif

namespace flat
{
static uint8 ink(uint8 covered) { return covered ? (covered & 0xF0) | 0x0F : 0; }

// ---- Windows

#ifdef _WIN32
struct Font::Face
{
	HDC dc = nullptr;
	HFONT font = nullptr;
	HBITMAP bitmap = nullptr;
	uint8 *bits = nullptr;
	int width = 0;

	~Face()
	{
		if (dc) DeleteDC(dc); // lets go of the other two
		if (bitmap) DeleteObject(bitmap);
		if (font) DeleteObject(font);
	}

	bool has(unsigned letter) const
	{
		const WCHAR c = (WCHAR)letter;
		WORD index = 0;
		return dc && GetGlyphIndicesW(dc, &c, 1, &index, GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR && index != 0xFFFF;
	}

	void select(const char *name, int size, int narrow, bool bold)
	{
		HFONT made = CreateFontA(-size, narrow, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, VARIABLE_PITCH, name);
		if (!made) return;
		SelectObject(dc, made);
		if (font) DeleteObject(font);
		font = made;
	}
};

static bool brandFont(const char *name)
{
	for (const char *part : {"fa-brands", "Font Awesome 6 Brands", "FontAwesome6Brands", "Font Awesome Brands", "FontAwesomeBrands"}) if (strstr(name, part)) return true;
	return false;
}

bool Font::open(const char *name, int size, bool bold)
{
	m_name = name; m_size = size; m_bold = bold;
	const bool own = !strcmp(name, "Generals"), brand = brandFont(name); // the game's own font is a narrow Arial
	const int pixels = MulDiv(size, 96, 72);
	if (brand)
	{
		static bool s_known = false;
		const wchar_t *files[] = {L"fa-brands-400.ttf", L"fa-brands-400", L"FontAwesome6Brands-Regular.ttf", L"FontAwesome6Brands-Regular", L"Font Awesome 6 Brands"};
		wchar_t path[MAX_PATH * 2] = {};
		if (!s_known && Platform::FindLocalFontFileW(files, 5, path, ARRAY_SIZE(path))) s_known = AddFontResourceExW(path, FR_PRIVATE, nullptr) > 0;
	}
	m_overlap = std::clamp(pixels / 8, 0, 4);

	Face &f = *(m_face = std::make_unique<Face>());
	f.dc = CreateCompatibleDC(nullptr);
	if (!f.dc) return false;
	const int narrow = own ? (int)(pixels * 0.40f) : 0;
	f.select(own ? "Arial" : brand ? "Font Awesome 6 Brands Regular" : name, pixels, narrow, bold);
	if (brand && !f.has(0xF17A)) f.select("Font Awesome 6 Brands", pixels, narrow, bold);
	if (!f.font) return false;

	TEXTMETRICA metric = {};
	GetTextMetricsA(f.dc, &metric);
	m_overhang = own ? 0 : metric.tmOverhang;
	// A font can say anything about its size. Letters that it lacks come from other fonts and can be wider than its own.
	const int most = size * 4 + 8;
	m_height = std::clamp((int)metric.tmHeight, 1, most);
	f.width = std::clamp((int)metric.tmMaxCharWidth + std::max(0, (int)metric.tmOverhang) + m_overlap + 1, size * 2, most);

	BITMAPINFO info = {};
	info.bmiHeader.biSize = sizeof info.bmiHeader;
	info.bmiHeader.biWidth = f.width;
	info.bmiHeader.biHeight = -m_height; // the top row first
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 24;
	f.bitmap = CreateDIBSection(f.dc, &info, DIB_RGB_COLORS, (void **)&f.bits, nullptr, 0);
	if (!f.bitmap) return false;
	SelectObject(f.dc, f.bitmap);
	SetBkColor(f.dc, RGB(0, 0, 0));
	SetTextColor(f.dc, RGB(255, 255, 255));
	return true;
}

static int drawLetter(HDC dc, const uint8 *bits, int width, int height, int overlap, unsigned letter, std::vector<uint8> &out)
{
	const WCHAR c = (WCHAR)letter;
	const int from = c == 'W' ? 1 : 0; // it would lose its left edge
	const RECT all = {0, 0, width, height};
	ExtTextOutW(dc, from, 0, ETO_OPAQUE, &all, &c, 1, nullptr);
	SIZE size = {};
	GetTextExtentPoint32W(dc, &c, 1, &size);
	const int columns = std::clamp((int)size.cx + overlap + from, 0, width), rows = std::clamp((int)size.cy, 0, height), pitch = (width * 3 + 3) & ~3;
	const size_t start = out.size();
	out.resize(start + (size_t)columns * height);
	uint8 *to = out.data() + start;
	for (int row = 0; row < rows; ++row) for (int column = 0; column < columns; ++column) *to++ = ink(bits[row * pitch + column * 3]);
	return columns;
}

#else

// ---- Mac and Linux

struct Font::Face
{
	FT_Face face = nullptr;
	int ascent = 0;

	~Face() { if (face) FT_Done_Face(face); }
	bool has(unsigned letter) const { return face && FT_Get_Char_Index(face, letter) != 0; }
};

static bool among(const std::string &name, std::initializer_list<const char *> all)
{
	return std::any_of(all.begin(), all.end(), [&](const char *one) { return name == one; });
}

static bool localFile(const std::vector<const char *> &names, std::string &path)
{
	char found[1024];
	if (!Platform::FindLocalFontFile(names.data(), (int)names.size(), found, sizeof found)) return false;
	path = found;
	return true;
}

// The file of a font: one of ours, else the computer's, else ours that looks most like it. "Arial Unicode MS" must not become plain Arial.
static std::string fileOf(const char *name, bool bold)
{
	std::string plain, path;
	for (const char *c = name; *c; ++c) if (!strchr(" -_", *c)) plain += (char)tolower((unsigned char)*c);
	if (plain == "generals") plain = "arial";
	bold = bold || strstr(name, "Bold") || strstr(name, "bold");

	const bool sans = among(plain, {"arial", "arialbold", "generalsbold", "liberationsans", "liberationsansbold"});
	const bool serif = among(plain, {"times", "timesbold", "timesnewroman", "timesnewromanbold", "liberationserif", "liberationserifbold"});
	const bool even = among(plain, {"courier", "courierbold", "couriernew", "couriernewbold", "liberationmono", "liberationmonobold"});
	const bool brand = among(plain, {"fontawesome6brands", "fontawesome6brands.ttf", "fontawesome6brandsregular", "fontawesome6brandsregular.ttf", "fontawesomebrands", "fontawesomebrands.ttf",
		"fabrands400", "fabrands400.ttf", "fabrands", "fabrands.ttf"});

	const std::string boldName = plain + "bold";
	std::vector<const char *> names;
	if (bold && plain.find("bold") == std::string::npos) names.push_back(boldName.c_str());
	names.push_back(plain.c_str());
	const auto family = [&](const char *heavy, const char *heavyLower, std::initializer_list<const char *> normal)
	{
		if (bold) names.insert(names.end(), {heavy, heavyLower});
		names.insert(names.end(), normal);
	};
	if (sans) family("LiberationSans-Bold", "liberationsans-bold", {"LiberationSans-Regular", "liberationsans-regular", "LiberationSans"});
	else if (serif) family("LiberationSerif-Bold", "liberationserif-bold", {"LiberationSerif-Regular", "liberationserif-regular", "LiberationSerif"});
	else if (even) family("LiberationMono-Bold", "liberationmono-bold", {"LiberationMono-Regular", "liberationmono-regular", "LiberationMono"});
	else if (brand) names.insert(names.end(), {"fa-brands-400", "fa-brands-400.ttf", "FontAwesome6Brands-Regular", "Font Awesome 6 Brands", "Font Awesome 6 Brands Regular"});
	if (localFile(names, path)) return path;

#ifdef SAGE_USE_FONTCONFIG
	if (FcConfig *config = FcInitLoadConfigAndFonts())
	{
		if (FcPattern *wanted = FcNameParse((const FcChar8 *)name))
		{
			FcConfigSubstitute(config, wanted, FcMatchPattern);
			FcDefaultSubstitute(wanted);
			FcResult result = FcResultNoMatch;
			if (FcPattern *match = FcFontMatch(config, wanted, &result))
			{
				FcChar8 *found = nullptr, *file = nullptr;
				bool fits = result == FcResultMatch;
				if (fits && brand) // it always finds something
				{
					fits = FcPatternGetString(match, FC_FAMILY, 0, &found) == FcResultMatch && found &&
						(strstr((const char *)found, "Font Awesome") || strstr((const char *)found, "FontAwesome") || strstr((const char *)found, "Brands"));
				}
				if (fits && FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch && file && Platform::IsFileReadable((const char *)file)) path = (const char *)file;
				FcPatternDestroy(match);
			}
			FcPatternDestroy(wanted);
		}
		FcConfigDestroy(config);
	}
	if (!path.empty()) return path;
#endif
	if (sans || serif || even)
	{
		if (bold) localFile({"arialbold.ttf", "arial.ttf", "LiberationSans-Bold.ttf", "LiberationSans-Regular.ttf"}, path);
		else localFile({"arial.ttf", "LiberationSans-Regular.ttf"}, path);
	}
	if (path.empty()) fprintf(stderr, "FONT nothing looks like %s\n", name);
	return path;
}

bool Font::open(const char *name, int size, bool bold)
{
	m_name = name; m_size = size; m_bold = bold;
	static FT_Library s_library;
	if (!s_library && FT_Init_FreeType(&s_library)) { s_library = nullptr; return false; }
	const std::string path = fileOf(name, bold);
	Face &f = *(m_face = std::make_unique<Face>());
	if (path.empty() || FT_New_Face(s_library, path.c_str(), 0, &f.face)) return false;
	if (FT_Set_Pixel_Sizes(f.face, 0, FT_MulDiv(size, 96, 72)) || !FT_IS_SCALABLE(f.face)) return false;
	const FT_Fixed scale = f.face->size->metrics.y_scale;
	f.ascent = (int)(FT_MulFix(f.face->ascender, scale) >> 6);
	m_height = std::clamp(f.ascent + (int)(-FT_MulFix(f.face->descender, scale) >> 6), 1, size * 4 + 8);
	return true;
}

static int drawLetter(FT_Face face, int ascent, int height, unsigned letter, std::vector<uint8> &out)
{
	if (FT_Load_Glyph(face, FT_Get_Char_Index(face, letter), FT_LOAD_DEFAULT) || FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL)) return 0;
	const FT_GlyphSlot g = face->glyph;
	const FT_Bitmap &b = g->bitmap;
	// The bitmap can be wider than the step to the next letter. Marks that go over the letter before begin left of 0.
	const int columns = std::max({(int)(g->advance.x >> 6), (int)b.width + g->bitmap_left, 0}) + (letter == 'W' ? 1 : 0);
	const int left = std::max(g->bitmap_left, 0), skipped = std::max(-g->bitmap_left, 0), top = std::max(ascent - g->bitmap_top, 0);
	const size_t start = out.size();
	out.resize(start + (size_t)columns * height);
	for (int row = 0; row < (int)b.rows && top + row < height; ++row)
		for (int column = skipped; column < (int)b.width && column - skipped < columns - left; ++column)
			out[start + (size_t)(top + row) * columns + left + column - skipped] = ink(b.buffer[row * b.pitch + column]);
	return columns;
}
#endif

// ---- all

Font::Font() {}
Font::~Font() {}

bool Font::is(const char *name, int size, bool bold) const { return size == m_size && bold == m_bold && !stricmp(name, m_name.c_str()); }
bool Font::has(unsigned letter) const { return m_face && m_face->has(letter); }

void Font::forget()
{
	for (Letter &l : m_latin) l = Letter();
	m_rest.clear();
	m_ink = {};
}

Font::Found Font::find(unsigned letter)
{
	letter &= 0xFFFF;
	Font *f = this;
	for (int hop = 0; hop < 4; ++hop) // two fonts can name each other
	{
		Font *other = letter >= 0xE000 && letter <= 0xF8FF && f->brands ? f->brands : letter >= 256 ? f->others : nullptr;
		if (!other || other == f) break;
		f = other;
	}
	Letter &l = letter < 256 ? f->m_latin[letter] : f->m_rest[letter];
	if (l.width < 0)
	{
		l.at = (int)f->m_ink.size();
#ifdef _WIN32
		l.width = drawLetter(f->m_face->dc, f->m_face->bits, f->m_face->width, f->m_height, f->m_overlap, letter, f->m_ink);
#else
		l.width = drawLetter(f->m_face->face, f->m_face->ascent, f->m_height, letter, f->m_ink);
#endif
	}
	return {f, &l};
}

int Font::advance(unsigned letter)
{
	const Found f = find(letter);
	return f.letter->width ? f.letter->width - f.font->m_overlap - f.font->m_overhang : 0;
}

void Font::draw(unsigned letter, uint8 *to, int pitch)
{
	const Found f = find(letter);
	const uint8 *from = f.font->m_ink.data() + f.letter->at;
	const int width = f.letter->width, shared = std::min(width, f.font->m_overlap);
	for (int row = std::min(m_height, f.font->m_height); row > 0; --row, to += pitch, from += width)
	{
		for (int column = 0; column < shared; ++column) to[column] |= from[column];
		memcpy(to + shared, from + shared, width - shared);
	}
}
}
