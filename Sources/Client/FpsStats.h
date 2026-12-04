#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

namespace spades {
	namespace client {
		// Frame-time summary for one window or a whole connection.
		// 1% low is the rate of the slowest 1% of frames (at least one frame).
		// p50/p95/p99 are nearest-rank frame times in milliseconds.
		struct FpsStats {
			double avgFps = 0.0;
			double low1Fps = 0.0;
			double p50Ms = 0.0;
			double p95Ms = 0.0;
			double p99Ms = 0.0;
			int frames = 0;
		};

		inline bool ComputeFpsStats(const float *dt, std::size_t n, FpsStats *out) {
			if (dt == nullptr || out == nullptr || n == 0)
				return false;
			double sum = 0.0;
			for (std::size_t i = 0; i < n; ++i) {
				if (!(dt[i] > 0.f))
					return false;
				sum += static_cast<double>(dt[i]);
			}
			std::vector<float> sorted(dt, dt + n);
			std::sort(sorted.begin(), sorted.end());
			auto millisAt = [&](double fraction) {
				std::size_t rank =
				  static_cast<std::size_t>(std::ceil(fraction * static_cast<double>(n)));
				if (rank < 1)
					rank = 1;
				if (rank > n)
					rank = n;
				return static_cast<double>(sorted[rank - 1]) * 1000.0;
			};
			std::size_t worstN = (n + 99) / 100;
			if (worstN < 1)
				worstN = 1;
			double worstSum = 0.0;
			for (std::size_t i = 0; i < worstN; ++i)
				worstSum += static_cast<double>(sorted[n - 1 - i]);
			out->avgFps = static_cast<double>(n) / sum;
			out->low1Fps = static_cast<double>(worstN) / worstSum;
			out->p50Ms = millisAt(0.50);
			out->p95Ms = millisAt(0.95);
			out->p99Ms = millisAt(0.99);
			out->frames = static_cast<int>(n);
			return true;
		}

		// Stable text for SystemMessages.log and the CI format check.
		inline std::string FormatFpsStats(const char *kind, const FpsStats &stats) {
			char buf[256];
			std::snprintf(buf, sizeof(buf),
			              "FPS stats %s avg %.1f fps, 1%% low %.1f fps, frametime p50 %.2f "
			              "p95 %.2f p99 %.2f ms, frames %d",
			              kind, stats.avgFps, stats.low1Fps, stats.p50Ms, stats.p95Ms,
			              stats.p99Ms, stats.frames);
			return std::string(buf);
		}
	} // namespace client
} // namespace spades
