// SPDX-License-Identifier: GPL-3.0-or-later
// From here on the program may only move packets on the socket it has, wait, use memory and write to its log. If a fault ever let
// somebody run code of their own in it, the first try to start a program, open a file or make a connection ends the program.
#pragma once
constexpr const char *kLocked = "locked: no programs, no files, no new connections";
#ifdef __linux__
#include <cstddef>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>

inline const char *lockdown()
{
#if defined(__x86_64__)
	const unsigned arch = AUDIT_ARCH_X86_64;
#elif defined(__aarch64__)
	const unsigned arch = AUDIT_ARCH_AARCH64;
#else
	return "cannot lock on this processor";
	const unsigned arch = 0;
#endif
	const auto load = [](size_t at) { return sock_filter BPF_STMT(BPF_LD | BPF_W | BPF_ABS, (unsigned)at); };
	const auto end = [](unsigned what) { return sock_filter BPF_STMT(BPF_RET | BPF_K, what); };
	std::vector<sock_filter> f{load(offsetof(seccomp_data, arch)), BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, arch, 1, 0), end(SECCOMP_RET_KILL_PROCESS), load(offsetof(seccomp_data, nr))};
	for (int allowed : {
		__NR_recvfrom, __NR_sendto, __NR_pselect6, __NR_clock_gettime, __NR_clock_nanosleep, __NR_nanosleep, __NR_restart_syscall, __NR_futex, __NR_sched_yield,
		__NR_munmap, __NR_mremap, __NR_brk, __NR_madvise, __NR_rt_sigreturn, __NR_rt_sigprocmask, __NR_exit, __NR_exit_group, __NR_getpid, __NR_gettid, __NR_tgkill,
		__NR_rseq, __NR_set_robust_list, // a thread that was started before the lock may only get to run after it
#ifdef __NR_select
		__NR_select,
#endif
	}) { f.push_back(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (unsigned)allowed, 0, 1)); f.push_back(end(SECCOMP_RET_ALLOW)); }
	// New memory, but none that code can run in.
	for (int memory : {__NR_mmap, __NR_mprotect})
	{
		f.push_back(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (unsigned)memory, 0, 4));
		f.push_back(load(offsetof(seccomp_data, args) + 2 * 8));
		f.push_back(BPF_JUMP(BPF_JMP | BPF_JSET | BPF_K, PROT_EXEC, 0, 1));
		f.push_back(end(SECCOMP_RET_KILL_PROCESS));
		f.push_back(end(SECCOMP_RET_ALLOW));
	}
	// The log only.
	for (int write : {__NR_write, __NR_writev})
	{
		f.push_back(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (unsigned)write, 0, 5));
		f.push_back(load(offsetof(seccomp_data, args)));
		f.push_back(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, 1, 1, 0));
		f.push_back(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, 2, 0, 1));
		f.push_back(end(SECCOMP_RET_ALLOW));
		f.push_back(end(SECCOMP_RET_KILL_PROCESS));
	}
	f.push_back(end(SECCOMP_RET_KILL_PROCESS));
	sock_fprog program{(unsigned short)f.size(), f.data()};
	if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0)) return "cannot lock: no_new_privs";
	if (syscall(__NR_seccomp, SECCOMP_SET_MODE_FILTER, SECCOMP_FILTER_FLAG_TSYNC, &program)) return "cannot lock: seccomp"; // for all threads
	return kLocked;
}
#else
inline const char *lockdown() { return "not locked: only on Linux"; }
#endif
