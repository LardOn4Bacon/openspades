/*
 Copyright (c) 2026 OpenSpades contributors

 This file is part of OpenSpades.

 OpenSpades is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.
 */

#pragma once

namespace spades {
	// Catch SIGSEGV, SIGABRT, and SIGBUS and append a backtrace to the log.
	void InstallCrashHandler();

	// Path of SystemMessages.log once the user directory is known.
	// Safe to call before InstallCrashHandler. A null path clears it.
	void SetCrashLogPath(const char *path);
}
