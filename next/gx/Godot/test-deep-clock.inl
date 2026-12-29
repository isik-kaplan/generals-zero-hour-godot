// SPDX-License-Identifier: GPL-3.0-or-later
// Part of app_test.cpp. With ZHE_SEED the main thread lives in a clock of its own: it starts at a fixed time, runs on a little with every look at it,
// and sleeping only moves it. So the same seed gives the same clicks at the same steps, and a crash comes back. Without ZHE_SEED the real functions answer.
// The program's own definitions win over the system's when it is linked; libraries such as SDL keep the real clock. Not on Windows.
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
#endif
