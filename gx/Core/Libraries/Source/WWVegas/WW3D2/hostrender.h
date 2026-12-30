// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Lets another program show what the engine draws in 2D, without a graphics device. Textures and surfaces that the
// engine fills itself (text, the minimap) are then plain memory, and every 2D draw is handed to draw2D.
#include <d3d8.h>
#include <vector>

class TextureClass;
class Vector2;

struct HostDraw2D
{
	enum Blend { ALPHA, ADD, SOLID };
	TextureClass *texture; // can be null
	Blend blend;
	bool grayscale;
	int vertexCount, indexCount;
	const Vector2 *positions; // (-1,1) is the top left of the screen, (1,-1) the bottom right
	const Vector2 *uvs;
	const unsigned long *colors; // ARGB
	const unsigned short *indices;
};

struct HostRenderer
{
	bool active = false;
	int width = 640, height = 480; // of the picture
	void (*draw2D)(const HostDraw2D &draw) = nullptr;
};
extern HostRenderer TheHostRenderer;

struct HostPixels
{
	unsigned id = 0, version = 0; // version goes up with every change
	unsigned width = 0, height = 0, pitch = 0;
	D3DFORMAT format = D3DFMT_UNKNOWN;
	std::vector<unsigned char> data;
};

IDirect3DTexture8 *Host_Create_Texture(unsigned width, unsigned height, D3DFORMAT format);
IDirect3DSurface8 *Host_Create_Surface(unsigned width, unsigned height, D3DFORMAT format);
void Host_Copy_Rects(IDirect3DSurface8 *from, const RECT *rects, unsigned count, IDirect3DSurface8 *to, const POINT *points);
// The pixels of a texture that the engine made itself, or null for a texture from a file.
const HostPixels *Host_Get_Pixels(TextureClass *texture);
