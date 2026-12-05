/*
 Copyright (c) 2026 OpenSpades contributors

 This file is part of OpenSpades.

 OpenSpades is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.
 */

#include "CrashHandler.h"

#include <csignal>
#include <cstring>
#include <signal.h>

#if defined(__unix__) || defined(__APPLE__)
#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>
#define OPENSPADES_HAS_CRASH_HANDLER 1
#endif

namespace spades {
#ifdef OPENSPADES_HAS_CRASH_HANDLER
	static char crashLogPath[768];

	static void WriteAll(int fd, const char *data, size_t length) {
		while (length > 0) {
			ssize_t wrote = write(fd, data, length);
			if (wrote < 0)
				return;
			data += wrote;
			length -= static_cast<size_t>(wrote);
		}
	}

	static void WriteName(int fd, int sig) {
		const char *name = "signal";
		if (sig == SIGSEGV)
			name = "SIGSEGV";
		else if (sig == SIGABRT)
			name = "SIGABRT";
		else if (sig == SIGBUS)
			name = "SIGBUS";
		WriteAll(fd, "\n[!] Fatal signal ", 18);
		WriteAll(fd, name, strlen(name));
		WriteAll(fd, "\n", 1);
	}

	static void HandleCrash(int sig) {
		// Name the signal before backtrace(). backtrace() can fault again.
		WriteName(STDERR_FILENO, sig);
		int logFd = -1;
		if (crashLogPath[0] != '\0') {
			logFd = open(crashLogPath, O_WRONLY | O_CREAT | O_APPEND, 0644);
			if (logFd >= 0)
				WriteName(logFd, sig);
		}
		void *frames[64];
		int count = backtrace(frames, 64);
		auto writeFrames = [](int fd, void **stack, int n) {
			char line[64];
			for (int i = 0; i < n; i++) {
				unsigned long value = reinterpret_cast<unsigned long>(stack[i]);
				line[0] = '0';
				line[1] = 'x';
				for (int nibble = 0; nibble < 16; nibble++) {
					unsigned digit = (value >> ((15 - nibble) * 4)) & 0xfu;
					line[2 + nibble] = static_cast<char>(digit < 10 ? '0' + digit : 'a' + digit - 10);
				}
				line[18] = '\n';
				WriteAll(fd, line, 19);
			}
		};
		writeFrames(STDERR_FILENO, frames, count);
		if (logFd >= 0) {
			writeFrames(logFd, frames, count);
			fsync(logFd);
		}
		if (count > 0)
			backtrace_symbols_fd(frames, count, STDERR_FILENO);
		if (logFd >= 0) {
			if (count > 0)
				backtrace_symbols_fd(frames, count, logFd);
			fsync(logFd);
			close(logFd);
		}
		signal(sig, SIG_DFL);
		raise(sig);
	}

	void InstallCrashHandler() {
		struct sigaction action;
		memset(&action, 0, sizeof(action));
		action.sa_handler = HandleCrash;
		sigemptyset(&action.sa_mask);
		sigaction(SIGSEGV, &action, nullptr);
		sigaction(SIGABRT, &action, nullptr);
		sigaction(SIGBUS, &action, nullptr);
	}

	void SetCrashLogPath(const char *path) {
		crashLogPath[0] = '\0';
		if (path == nullptr || path[0] == '\0')
			return;
		size_t i = 0;
		for (; path[i] != '\0' && i + 1 < sizeof(crashLogPath); i++)
			crashLogPath[i] = path[i];
		crashLogPath[i] = '\0';
	}
#else
	void InstallCrashHandler() {}
	void SetCrashLogPath(const char *) {}
#endif
}
