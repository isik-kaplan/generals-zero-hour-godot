// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "Common/FrameRateLimit.h"
#include "PlatformClock.h"
#include <algorithm>
#include <cstdlib>
#include <iterator>
#ifndef _WIN32
#include <time.h>
#endif
#if defined(__i386__) || defined(__x86_64__)
#include <immintrin.h>
#endif

namespace
{
// Not std::chrono: the tests replace these very functions by a clock of their own (Godot/test-deep-clock.inl).
Int64 now()
{
#ifdef _WIN32
	static const Int64 perSecond = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return (Int64)f.QuadPart; }();
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return t.QuadPart / perSecond * 1000000000 + t.QuadPart % perSecond * 1000000000 / perSecond;
#else
	return Platform::GetMonotonicNanoseconds();
#endif
}

void sleepFor(Int64 nanoseconds)
{
#ifdef _WIN32
	Sleep((DWORD)(nanoseconds / 1000000));
#else
	const timespec t = {(time_t)(nanoseconds / 1000000000), (long)(nanoseconds % 1000000000)};
	nanosleep(&t, nullptr);
#endif
}

void breathe() ///< while waiting without sleep
{
#if defined(_WIN32)
	YieldProcessor();
#elif defined(__i386__) || defined(__x86_64__)
	_mm_pause();
#elif defined(__aarch64__)
	__asm__ __volatile__("yield");
#endif
}

#ifdef _WIN32
const Int64 lateBy = 1000000; ///< a sleep can end this much late, so the rest is waited for awake
#else
const Int64 lateBy = 500000;
#endif
const UnsignedInt steps[] = {30, 50, 56, 60, 65, 70, 72, 75, 80, 85, 90, 100, 110, 120, 144, 240, 480, RenderFpsPreset::UncappedFpsValue};
}

void FrameRateLimit::reset() { m_start = now(); }

Real FrameRateLimit::wait(UnsignedInt maxFps)
{
#ifdef _WIN32
	// For comparing two logs of all sounds (Coldwake/sound/sound.h): every picture takes the same time. Elsewhere test-deep-clock.inl does this.
	static const bool even = getenv("ZHE_SOUNDS") != nullptr;
	if (even) return 1.0f / 60.0f;
#endif
	const Int64 previous = m_start;
	Int64 t = now();
	if (maxFps == 0 || maxFps >= RenderFpsPreset::UncappedFpsValue) { m_start = t; return (Real)((t - previous) / 1e9); }

	const Int64 picture = 1000000000 / maxFps, rest = picture - (t - previous) - lateBy;
	if (rest > 0) sleepFor(rest);
	do { breathe(); t = now(); } while (t - previous < picture);

	// The next picture is timed from the moment this one was planned for. Timed from now, every late wake-up would be lost for good:
	// 60 wanted pictures became 54, and with 60 steps a second some pictures had to show two steps. Only after a whole picture's
	// delay does it start anew. Returns the time from plan to plan, so that the sum stays the real time.
	if (t - previous < 2 * picture) { m_start = previous + picture; return (Real)(1.0 / maxFps); }
	m_start = t;
	return (Real)((t - previous) / 1e9);
}

UnsignedInt RenderFpsPreset::changeFpsValue(UnsignedInt value, FpsValueChange change)
{
	if (value < steps[0]) return change == FpsValueChange_Decrease ? steps[0] : steps[std::size(steps) - 1];
	if (change == FpsValueChange_Decrease)
	{
		const UnsignedInt *at = std::lower_bound(steps, std::end(steps), value);
		return at == steps || at == std::end(steps) ? steps[0] : at[-1];
	}
	const UnsignedInt *at = std::upper_bound(steps, std::end(steps), value);
	return at == std::end(steps) ? at[-1] : *at;
}

UnsignedInt LogicTimeScaleFpsPreset::changeFpsValue(UnsignedInt value, FpsValueChange change)
{
	if (change != FpsValueChange_Decrease) return value + StepFpsValue;
	return value < MinFpsValue + StepFpsValue ? (UnsignedInt)MinFpsValue : value - StepFpsValue;
}
