// SPDX-License-Identifier: GPL-3.0-or-later
#include "hostrender.h"
#include "formconv.h"
#include "texture.h"
#include "ww3dformat.h"
#include <atomic>
#include <cstring>

HostRenderer TheHostRenderer;

namespace
{
std::atomic<unsigned> s_nextId{1};

struct HostSurface final : IDirect3DSurface8
{
	std::atomic<ULONG> refs{1};
	HostPixels pixels;

	HostSurface(unsigned width, unsigned height, D3DFORMAT format)
	{
		pixels.id = s_nextId++;
		pixels.width = width; pixels.height = height; pixels.format = format;
		pixels.pitch = width * Get_Bytes_Per_Pixel(D3DFormat_To_WW3DFormat(format));
		pixels.data.resize((size_t)pixels.pitch * height);
	}
	virtual ~HostSurface() {}

	STDMETHOD_(HRESULT, QueryInterface)(REFIID, void **) override { return E_NOINTERFACE; }
	STDMETHOD_(ULONG, AddRef)() override { return ++refs; }
	STDMETHOD_(ULONG, Release)() override { const ULONG left = --refs; if (left == 0) delete this; return left; }
	STDMETHOD(GetDevice)(IDirect3DDevice8 **) override { return D3DERR_INVALIDCALL; }
	STDMETHOD(SetPrivateData)(REFGUID, const void *, DWORD, DWORD) override { return D3DERR_INVALIDCALL; }
	STDMETHOD(GetPrivateData)(REFGUID, void *, DWORD *) override { return D3DERR_INVALIDCALL; }
	STDMETHOD(FreePrivateData)(REFGUID) override { return D3DERR_INVALIDCALL; }
	STDMETHOD(GetContainer)(REFIID, void **) override { return D3DERR_INVALIDCALL; }
	STDMETHOD(GetDesc)(D3DSURFACE_DESC *desc) override
	{
		memset(desc, 0, sizeof *desc);
		desc->Format = pixels.format; desc->Type = D3DRTYPE_SURFACE; desc->Pool = D3DPOOL_SYSTEMMEM;
		desc->Size = (UINT)pixels.data.size(); desc->Width = pixels.width; desc->Height = pixels.height;
		return D3D_OK;
	}
	STDMETHOD(LockRect)(D3DLOCKED_RECT *out, const RECT *rect, DWORD) override
	{
		out->Pitch = (INT)pixels.pitch;
		out->pBits = pixels.data.data() + (rect ? (size_t)rect->top * pixels.pitch + (size_t)rect->left * (pixels.pitch / pixels.width) : 0);
		return D3D_OK;
	}
	STDMETHOD(UnlockRect)() override { ++pixels.version; return D3D_OK; }
};

struct HostTexture final : IDirect3DTexture8
{
	std::atomic<ULONG> refs{1};
	HostSurface *surface;

	HostTexture(unsigned width, unsigned height, D3DFORMAT format) : surface(new HostSurface(width, height, format)) {}
	virtual ~HostTexture() { surface->Release(); }

	STDMETHOD_(HRESULT, QueryInterface)(REFIID, void **) override { return E_NOINTERFACE; }
	STDMETHOD_(ULONG, AddRef)() override { return ++refs; }
	STDMETHOD_(ULONG, Release)() override { const ULONG left = --refs; if (left == 0) delete this; return left; }
	STDMETHOD(GetDevice)(IDirect3DDevice8 **) override { return D3DERR_INVALIDCALL; }
	STDMETHOD(SetPrivateData)(REFGUID, const void *, DWORD, DWORD) override { return D3DERR_INVALIDCALL; }
	STDMETHOD(GetPrivateData)(REFGUID, void *, DWORD *) override { return D3DERR_INVALIDCALL; }
	STDMETHOD(FreePrivateData)(REFGUID) override { return D3DERR_INVALIDCALL; }
	STDMETHOD_(DWORD, SetPriority)(DWORD) override { return 0; }
	STDMETHOD_(DWORD, GetPriority)() override { return 0; }
	STDMETHOD_(void, PreLoad)() override {}
	STDMETHOD_(D3DRESOURCETYPE, GetType)() override { return D3DRTYPE_TEXTURE; }
	STDMETHOD_(DWORD, SetLOD)(DWORD) override { return 0; }
	STDMETHOD_(DWORD, GetLOD)() override { return 0; }
	STDMETHOD_(DWORD, GetLevelCount)() override { return 1; }
	STDMETHOD(GetLevelDesc)(UINT, D3DSURFACE_DESC *desc) override { return surface->GetDesc(desc); }
	STDMETHOD(GetSurfaceLevel)(UINT level, IDirect3DSurface8 **out) override
	{
		if (level != 0) { *out = nullptr; return D3DERR_INVALIDCALL; }
		surface->AddRef(); *out = surface;
		return D3D_OK;
	}
	STDMETHOD(LockRect)(UINT, D3DLOCKED_RECT *out, const RECT *rect, DWORD flags) override { return surface->LockRect(out, rect, flags); }
	STDMETHOD(UnlockRect)(UINT) override { return surface->UnlockRect(); }
	STDMETHOD(AddDirtyRect)(const RECT *) override { return D3D_OK; }
};
} // namespace

IDirect3DTexture8 *Host_Create_Texture(unsigned width, unsigned height, D3DFORMAT format) { return new HostTexture(width, height, format); }
IDirect3DSurface8 *Host_Create_Surface(unsigned width, unsigned height, D3DFORMAT format) { return new HostSurface(width, height, format); }

void Host_Copy_Rects(IDirect3DSurface8 *fromSurface, const RECT *rects, unsigned count, IDirect3DSurface8 *toSurface, const POINT *points)
{
	if (!fromSurface || !toSurface) return;
	const HostPixels &from = static_cast<HostSurface *>(fromSurface)->pixels;
	HostPixels &to = static_cast<HostSurface *>(toSurface)->pixels;
	if (from.format != to.format) return;
	const RECT all = {0, 0, (LONG)from.width, (LONG)from.height};
	const long size = from.pitch / from.width;
	for (unsigned i = 0; i < (rects ? count : 1u); ++i)
	{
		const RECT r = rects ? rects[i] : all;
		const long x = points ? points[i].x : r.left, y = points ? points[i].y : r.top;
		const long width = std::min<long>(r.right - r.left, (long)to.width - x), height = std::min<long>(r.bottom - r.top, (long)to.height - y);
		for (long row = 0; row < height && width > 0; ++row)
			memcpy(&to.data[(size_t)(y + row) * to.pitch + x * size], &from.data[(size_t)(r.top + row) * from.pitch + r.left * size], (size_t)(width * size));
	}
	++to.version;
}

const HostPixels *Host_Get_Pixels(TextureClass *texture)
{
	IDirect3DTexture8 *d3d = texture && TheHostRenderer.active ? texture->Peek_D3D_Texture() : nullptr;
	return d3d ? &static_cast<HostTexture *>(d3d)->surface->pixels : nullptr;
}
