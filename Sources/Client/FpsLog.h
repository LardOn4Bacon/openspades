#pragma once

#include <chrono>
#include <vector>

namespace spades {
	namespace client {
		// Records frame times while cg_fpsLog (or OPENSPADES_FPS_LOG) is a
		// positive interval in seconds. The on-screen cg_stats overlay and the
		// r_debugTiming profiler do not keep this history.
		// Samples are steady_clock deltas between Frame() calls. The dt passed
		// into RunFrame comes from SDL_GetTicks and is whole milliseconds.
		class FpsLog {
			std::vector<float> window;
			std::vector<float> session;
			float windowTime = 0.f;
			bool noted = false;
			bool haveStamp = false;
			bool armed = false;
			bool playing = false;
			std::chrono::steady_clock::time_point stamp;
			std::chrono::steady_clock::time_point armTime;

		public:
			void Arm();
			void BeginPlay();
			void Frame();
			void LogSession();
		};
	} // namespace client
} // namespace spades
