#pragma once

#include "Debug.h"

#include <chrono>
#include <cstdio>

namespace spades {
	// Logs elapsed wall time when destroyed. Used around connect, map load,
	// and the first drawn frames. The name is copied so a stack buffer can die.
	class PhaseTimer {
		char name[96];
		std::chrono::steady_clock::time_point start;
		bool enabled;

	public:
		explicit PhaseTimer(const char *label, bool enabled = true) : enabled(enabled) {
			std::snprintf(name, sizeof(name), "%s", label != nullptr ? label : "");
			start = std::chrono::steady_clock::now();
		}
		~PhaseTimer() {
			if (!enabled)
				return;
			double ms = std::chrono::duration<double, std::milli>(
			              std::chrono::steady_clock::now() - start)
			              .count();
			SPLog("Phase %s %.2f ms", name, ms);
		}
		PhaseTimer(const PhaseTimer &) = delete;
		PhaseTimer &operator=(const PhaseTimer &) = delete;
	};
} // namespace spades
