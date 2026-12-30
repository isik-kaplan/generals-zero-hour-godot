// SPDX-License-Identifier: GPL-3.0-or-later
// Part of app_test.cpp. With ZHE_SEED the main thread lives in a clock of its own: it starts at a fixed time, runs on a little with every look at it,
// and sleeping only moves it. So the same seed gives the same clicks at the same steps, and a crash comes back. Without ZHE_SEED the real functions answer.
// The program's own definitions win over the system's when it is linked; libraries such as SDL keep the real clock.
// On Windows the program's table of imported functions is changed instead.
#ifndef _WIN32
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <dlfcn.h>
#include <pthread.h>
#include <sys/time.h>
#include <time.h>
#ifdef __APPLE__
#include <mach/mach_time.h>
#endif

namespace deepclock
{
const int64_t START = 1700000000ll * 1000000000ll;
int64_t s_now = START; // nanoseconds
pthread_t s_main;
bool s_on = false;
__attribute__((constructor)) void begin() { s_main = pthread_self(); s_on = getenv("ZHE_SEED") != nullptr; }
bool own() { return s_on && pthread_equal(pthread_self(), s_main); }
int64_t look() { return s_now += 1000; }
// Called with every picture: how often other threads were waited for must not show in the time, which becomes the seed of battles.
void tidy() { if (s_on) s_now = (s_now / 2000000 + 1) * 2000000; }
template <class F> F *real(const char *name) { return (F *)dlsym(RTLD_NEXT, name); }
}

extern "C" int clock_gettime(clockid_t id, struct timespec *t)
{
	static const auto real = deepclock::real<int(clockid_t, struct timespec *)>("clock_gettime");
	if (!deepclock::own()) return real(id, t);
	const int64_t n = deepclock::look(); t->tv_sec = n / 1000000000; t->tv_nsec = n % 1000000000; return 0;
}
extern "C" int nanosleep(const struct timespec *t, struct timespec *left)
{
	static const auto real = deepclock::real<int(const struct timespec *, struct timespec *)>("nanosleep");
	if (!deepclock::own()) return real(t, left);
	deepclock::s_now += t->tv_sec * 1000000000ll + t->tv_nsec; return 0;
}
extern "C" time_t time(time_t *out)
{
	static const auto real = deepclock::real<time_t(time_t *)>("time");
	if (!deepclock::own()) return real(out);
	const time_t s = deepclock::look() / 1000000000; if (out) *out = s; return s;
}
#ifdef __APPLE__
extern "C" int gettimeofday(struct timeval *t, void *zone)
#else
extern "C" int gettimeofday(struct timeval *t, void *zone) noexcept
#endif
{
	static const auto real = deepclock::real<int(struct timeval *, void *)>("gettimeofday");
	if (!deepclock::own()) return real(t, zone);
	const int64_t n = deepclock::look(); t->tv_sec = n / 1000000000; t->tv_usec = n % 1000000000 / 1000; return 0;
}
#ifdef __APPLE__
extern "C" uint64_t mach_absolute_time(void)
{
	static const auto real = deepclock::real<uint64_t(void)>("mach_absolute_time");
	if (!deepclock::own()) return real();
	static mach_timebase_info_data_t b; if (!b.denom) mach_timebase_info(&b);
	return (uint64_t)((__int128)deepclock::look() * b.denom / b.numer);
}
#endif
std::chrono::steady_clock::time_point std::chrono::steady_clock::now() noexcept
{
	struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
	return time_point(std::chrono::duration_cast<duration>(std::chrono::seconds(t.tv_sec) + std::chrono::nanoseconds(t.tv_nsec)));
}
#else
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace deepclock
{
int64_t s_now = 1700000000ll * 1000000000ll; // nanoseconds
DWORD s_main;
int64_t s_perSecond;
bool own() { return GetCurrentThreadId() == s_main; }
int64_t look() { return s_now += 1000; }
// Called with every picture: how often other threads were waited for must not show in the time, which becomes the seed of battles.
void tidy() { if (s_main) s_now = (s_now / 2000000 + 1) * 2000000; }
int64_t counter() { const int64_t n = look(); return n / 1000000000 * s_perSecond + n % 1000000000 * s_perSecond / 1000000000; }
FILETIME fileTime() { const uint64_t n = (uint64_t)look() / 100 + 116444736000000000ull; return {(DWORD)n, (DWORD)(n >> 32)}; }

DWORD (WINAPI *r_timeGetTime)(); DWORD (WINAPI *r_GetTickCount)(); ULONGLONG (WINAPI *r_GetTickCount64)();
BOOL (WINAPI *r_QueryPerformanceCounter)(LARGE_INTEGER *); void (WINAPI *r_Sleep)(DWORD);
void (WINAPI *r_GetSystemTimeAsFileTime)(FILETIME *); void (WINAPI *r_GetSystemTimePreciseAsFileTime)(FILETIME *);
void (WINAPI *r_GetLocalTime)(SYSTEMTIME *); void (WINAPI *r_GetSystemTime)(SYSTEMTIME *);
int64_t (*r_query)(); int64_t (*r_ticks)(); int64_t (*r_time64)(int64_t *); void (*r_sleepFor)(unsigned long); void (*r_sleepUntil)(const _timespec64 *);

DWORD WINAPI f_timeGetTime() { return own() ? (DWORD)(look() / 1000000) : r_timeGetTime(); }
DWORD WINAPI f_GetTickCount() { return own() ? 1000 : r_GetTickCount(); } // the seed of a battle: always the same
ULONGLONG WINAPI f_GetTickCount64() { return own() ? (ULONGLONG)(look() / 1000000) : r_GetTickCount64(); }
BOOL WINAPI f_QueryPerformanceCounter(LARGE_INTEGER *c) { if (!own()) return r_QueryPerformanceCounter(c); c->QuadPart = counter(); return TRUE; }
void WINAPI f_Sleep(DWORD ms) { if (own()) s_now += ms * 1000000ll; else r_Sleep(ms); }
void WINAPI f_GetSystemTimeAsFileTime(FILETIME *t) { if (own()) *t = fileTime(); else r_GetSystemTimeAsFileTime(t); }
void WINAPI f_GetSystemTimePreciseAsFileTime(FILETIME *t) { if (own()) *t = fileTime(); else r_GetSystemTimePreciseAsFileTime(t); }
void WINAPI f_GetSystemTime(SYSTEMTIME *t) { if (!own()) return r_GetSystemTime(t); const FILETIME f = fileTime(); FileTimeToSystemTime(&f, t); }
void WINAPI f_GetLocalTime(SYSTEMTIME *t) { if (!own()) return r_GetLocalTime(t); const FILETIME f = fileTime(); FileTimeToSystemTime(&f, t); }
int64_t f_query() { return own() ? counter() : r_query(); }
int64_t f_ticks() { return own() ? look() / 100 : r_ticks(); }
int64_t f_time64(int64_t *out) { if (!own()) return r_time64(out); const int64_t s = look() / 1000000000; if (out) *out = s; return s; }
void f_sleepFor(unsigned long ms) { if (own()) s_now += ms * 1000000ll; else r_sleepFor(ms); }
void f_sleepUntil(const _timespec64 *t) { if (!own()) return r_sleepUntil(t); const int64_t n = t->tv_sec * 1000000000ll + t->tv_nsec; if (n > s_now) s_now = n; }

struct Begin
{
	Begin()
	{
		if (!getenv("ZHE_SEED")) return;
		s_main = GetCurrentThreadId();
		LARGE_INTEGER f; QueryPerformanceFrequency(&f); s_perSecond = f.QuadPart;
		const struct { const char *name; void *ours; void **real; } all[] = {
#define ZHE_CLOCK(name) {#name, (void *)f_##name, (void **)&r_##name}
			ZHE_CLOCK(timeGetTime), ZHE_CLOCK(GetTickCount), ZHE_CLOCK(GetTickCount64), ZHE_CLOCK(QueryPerformanceCounter), ZHE_CLOCK(Sleep), ZHE_CLOCK(GetSystemTimeAsFileTime),
			ZHE_CLOCK(GetSystemTimePreciseAsFileTime), ZHE_CLOCK(GetLocalTime), ZHE_CLOCK(GetSystemTime),
#undef ZHE_CLOCK
			{"_Query_perf_counter", (void *)f_query, (void **)&r_query}, {"_Xtime_get_ticks", (void *)f_ticks, (void **)&r_ticks}, {"_time64", (void *)f_time64, (void **)&r_time64},
			{"_Thrd_sleep_for", (void *)f_sleepFor, (void **)&r_sleepFor}, {"_Thrd_sleep", (void *)f_sleepUntil, (void **)&r_sleepUntil}};
		unsigned char *base = (unsigned char *)GetModuleHandleA(nullptr);
		const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(base + ((const IMAGE_DOS_HEADER *)base)->e_lfanew);
		const IMAGE_IMPORT_DESCRIPTOR *d = (const IMAGE_IMPORT_DESCRIPTOR *)(base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
		for (; d->Name; ++d)
		{
			const IMAGE_THUNK_DATA *name = (const IMAGE_THUNK_DATA *)(base + d->OriginalFirstThunk);
			IMAGE_THUNK_DATA *to = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
			for (; name->u1.AddressOfData; ++name, ++to)
			{
				if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal)) continue;
				const char *is = (const char *)((const IMAGE_IMPORT_BY_NAME *)(base + name->u1.AddressOfData))->Name;
				for (const auto &one : all)
				{
					if (strcmp(is, one.name) != 0) continue;
					DWORD old; VirtualProtect(&to->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
					*one.real = (void *)to->u1.Function; to->u1.Function = (ULONGLONG)one.ours;
					VirtualProtect(&to->u1.Function, sizeof(void *), old, &old);
				}
			}
		}
	}
} s_begin;
}
#endif
