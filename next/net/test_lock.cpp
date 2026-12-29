// SPDX-License-Identifier: GPL-3.0-or-later
// After lockdown() each of these must end the program. usage: test_lock (Linux)
#include "lockdown.h"
#include <cstdio>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <thread>
int main()
{
	int bad = 0;
	const char *what[] = {"file", "program", "connection", "memory for code", "another process", "nothing forbidden"};
	for (int i = 0; i < 6; ++i)
	{
		const pid_t child = fork();
		if (!child)
		{
			std::thread([] { std::this_thread::sleep_for(std::chrono::milliseconds(50)); }).detach(); // the lock must hold for all threads
			if (lockdown() != kLocked) _exit(2);
			char *none[] = {nullptr};
			if (i == 0) open("/proc/self/status", O_RDONLY);
			if (i == 1) execv("/bin/true", none);
			if (i == 2) socket(AF_INET, SOCK_STREAM, 0);
			if (i == 3) mmap(nullptr, 4096, PROT_READ | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
			if (i == 4) syscall(SYS_clone, SIGCHLD, 0, 0, 0, 0);
			free(malloc(50 << 20)); std::this_thread::sleep_for(std::chrono::milliseconds(100));
			_exit(0);
		}
		int status = 0; waitpid(child, &status, 0);
		const bool killed = WIFSIGNALED(status) && WTERMSIG(status) == SIGSYS, right = i == 5 ? WIFEXITED(status) && !WEXITSTATUS(status) : killed;
		printf("%s: %s\n", what[i], right ? (killed ? "ended the program" : "goes on") : "WRONG"); bad += !right;
	}
	puts(bad ? "FAILED" : "PASS"); return bad;
}
