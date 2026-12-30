// SPDX-License-Identifier: GPL-3.0-or-later
// Part of zhe_checks.cpp. ZHE_TRACE=file writes what the interface shows and what it orders, so that two builds can be compared (agents/menus/trace.sh):
//   F picture step hash batches cursor     everything drawn in two dimensions, with the contents of written text
//   M picture step name (player) arguments every message that leaves the translators: the orders to the units and those of the program
// ZHE_TRACE_SHOW=first,last also writes the single batches of these pictures.
#include "Common/HostApp.h"
namespace
{
FILE *s_trace = nullptr;
unsigned s_tracePicture = 0;

uint64_t mix(uint64_t h, const void *data, size_t size)
{
	for (size_t i = 0; i < size; ++i) h = (h ^ ((const unsigned char *)data)[i]) * 1099511628211ull;
	return h;
}

void traceMessages()
{
	for (const GameMessage *m = TheCommandList->getFirstMessage(); m; m = m->next())
	{
		if (m->getType() == GameMessage::MSG_FRAME_TICK) continue;
		fprintf(s_trace, "M %u %u %s (%d)", s_tracePicture, TheGameLogic->getFrame(), m->getCommandAsString(), m->getPlayerIndex());
		for (Int i = 0; i < m->getArgumentCount(); ++i)
		{
			const GameMessageArgumentType &a = *m->getArgument(i);
			switch (m->getArgumentDataType(i))
			{
				case ARGUMENTDATATYPE_REAL: fprintf(s_trace, " %a", a.real); break;
				case ARGUMENTDATATYPE_BOOLEAN: fprintf(s_trace, " %s", a.boolean ? "yes" : "no"); break;
				case ARGUMENTDATATYPE_LOCATION: fprintf(s_trace, " at(%a %a %a)", a.location.x, a.location.y, a.location.z); break;
				case ARGUMENTDATATYPE_PIXEL: fprintf(s_trace, " pixel(%d %d)", a.pixel.x, a.pixel.y); break;
				case ARGUMENTDATATYPE_PIXELREGION: fprintf(s_trace, " box(%d %d %d %d)", a.pixelRegion.lo.x, a.pixelRegion.lo.y, a.pixelRegion.hi.x, a.pixelRegion.hi.y); break;
				default: fprintf(s_trace, " %d", a.integer); break;
			}
		}
		fputc('\n', s_trace);
	}
}
}

void zheTraceStart()
{
	if (!getenv("ZHE_TRACE") || !(s_trace = fopen(getenv("ZHE_TRACE"), "w"))) return;
	TheHostApp.messagesReady = traceMessages;
}

void zheTrace(const ZheAppFrame &f)
{
	if (!s_trace) return;
	TheWritableGlobalData->m_exeCRC = 0; // the options menu shows it, and every build has its own
	static std::map<uint32_t, uint64_t> pictures; // the numbers of written texts depend on their order, their contents do not
	static unsigned first = 1, last = 0;
	if (first > last && last == 0 && getenv("ZHE_TRACE_SHOW")) sscanf(getenv("ZHE_TRACE_SHOW"), "%u,%u", &first, &last);
	for (const ZheUiImage &i : f.images) pictures[i.id] = mix(1469598103934665603ull + i.width, i.rgba.data(), i.rgba.size());
	uint64_t all = 1469598103934665603ull;
	++s_tracePicture;
	for (const ZheUiBatch &b : f.ui)
	{
		uint64_t h = mix(1469598103934665603ull + b.blend * 2 + b.gray, b.texture.data(), b.texture.size());
		if (b.pixels) h = mix(h, &pictures[b.pixels], 8);
		h = mix(h, b.vertices.data(), b.vertices.size() * sizeof(b.vertices[0]));
		h = mix(h, b.indices.data(), b.indices.size() * sizeof(b.indices[0]));
		all = mix(all, &h, 8);
		if (s_tracePicture < first || s_tracePicture > last) continue;
		float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
		for (const ZheUiVertex &v : b.vertices) { x0 = std::min(x0, v.x); y0 = std::min(y0, v.y); x1 = std::max(x1, v.x); y1 = std::max(y1, v.y); }
		fprintf(s_trace, "B %s %016llX blend %d gray %d corners %zu %.1f,%.1f - %.1f,%.1f colour %08X %016llX\n", b.texture.c_str(), b.pixels ? (unsigned long long)pictures[b.pixels] : 0ull,
			b.blend, b.gray, b.vertices.size(), x0, y0, x1, y1, b.vertices.empty() ? 0 : b.vertices[0].argb, (unsigned long long)h);
	}
	fprintf(s_trace, "F %u %u %016llX %zu %s\n", s_tracePicture, f.step30, (unsigned long long)all, f.ui.size(), f.cursor.c_str());
}
