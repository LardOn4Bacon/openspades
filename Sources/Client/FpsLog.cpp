#include "FpsLog.h"

#include "FpsStats.h"
#include <Core/Debug.h>
#include <Core/Settings.h>

#include <cstdlib>

namespace spades {
	namespace client {
		// 0 is off. A positive value is the seconds between window lines.
		DEFINE_SPADES_SETTING(cg_fpsLog, "0");

		namespace {
			float LogInterval() {
				const char *env = std::getenv("OPENSPADES_FPS_LOG");
				if (env != nullptr && env[0] != '\0')
					return std::strtof(env, nullptr);
				return static_cast<float>(cg_fpsLog);
			}
		} // namespace

		void FpsLog::Frame(float dt) {
			if (!(dt > 0.f))
				return;
			float interval = LogInterval();
			if (!(interval > 0.f))
				return;
			if (!noted) {
				noted = true;
				SPLog("FPS stats logging every %.1f s", interval);
			}
			window.push_back(dt);
			session.push_back(dt);
			windowTime += dt;
			if (windowTime < interval)
				return;
			FpsStats stats;
			if (ComputeFpsStats(window.data(), window.size(), &stats))
				SPLog("%s", FormatFpsStats("window", stats).c_str());
			window.clear();
			windowTime = 0.f;
		}

		void FpsLog::LogSession() {
			if (session.empty())
				return;
			FpsStats stats;
			if (!ComputeFpsStats(session.data(), session.size(), &stats))
				return;
			SPLog("%s", FormatFpsStats("session", stats).c_str());
		}
	} // namespace client
} // namespace spades
