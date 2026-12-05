#pragma once

#include <vector>

namespace spades {
	namespace client {
		// Records frame times while cg_fpsLog (or OPENSPADES_FPS_LOG) is a
		// positive interval in seconds. The on-screen cg_stats overlay and the
		// r_debugTiming profiler do not keep this history.
		class FpsLog {
			std::vector<float> window;
			std::vector<float> session;
			float windowTime = 0.f;
			bool noted = false;

		public:
			void Frame(float dt);
			void LogSession();
		};
	} // namespace client
} // namespace spades
