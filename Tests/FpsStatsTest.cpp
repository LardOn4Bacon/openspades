#include "Client/FpsStats.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

static int failures = 0;

static void Expect(bool ok, const char *what) {
	if (ok)
		return;
	std::fprintf(stderr, "FAIL %s\n", what);
	++failures;
}

static bool Near(double got, double want) { return std::fabs(got - want) < 0.05; }

int main() {
	std::vector<float> steady(100, 0.02f);
	spades::client::FpsStats stats;
	Expect(spades::client::ComputeFpsStats(steady.data(), steady.size(), &stats), "steady");
	Expect(Near(stats.avgFps, 50.0), "steady avg");
	Expect(Near(stats.low1Fps, 50.0), "steady 1% low");
	Expect(Near(stats.p50Ms, 20.0), "steady p50");
	Expect(Near(stats.p95Ms, 20.0), "steady p95");
	Expect(Near(stats.p99Ms, 20.0), "steady p99");
	Expect(stats.frames == 100, "steady frames");

	std::vector<float> mixed(99, 0.01f);
	mixed.push_back(0.05f);
	Expect(spades::client::ComputeFpsStats(mixed.data(), mixed.size(), &stats), "mixed");
	Expect(Near(stats.avgFps, 100.0 / 1.04), "mixed avg");
	Expect(Near(stats.low1Fps, 20.0), "mixed 1% low");
	Expect(Near(stats.p50Ms, 10.0), "mixed p50");
	Expect(Near(stats.p99Ms, 10.0), "mixed p99");

	std::string line = spades::client::FormatFpsStats("session", stats);
	Expect(line.find("FPS stats session avg ") == 0, "prefix");
	Expect(line.find("1% low ") != std::string::npos, "low label");
	Expect(line.find("frametime p50 ") != std::string::npos, "p50 label");
	Expect(line.find(" p95 ") != std::string::npos, "p95 label");
	Expect(line.find(" p99 ") != std::string::npos, "p99 label");
	Expect(line.find(" ms, frames ") != std::string::npos, "frames label");

	// 0.4 ms is below SDL_GetTicks. The stats must keep it.
	std::vector<float> subMs(100, 0.0004f);
	Expect(spades::client::ComputeFpsStats(subMs.data(), subMs.size(), &stats), "sub-ms");
	Expect(Near(stats.avgFps, 2500.0), "sub-ms avg");
	Expect(Near(stats.low1Fps, 2500.0), "sub-ms 1% low");
	Expect(Near(stats.p50Ms, 0.40), "sub-ms p50");
	Expect(Near(stats.p95Ms, 0.40), "sub-ms p95");
	Expect(Near(stats.p99Ms, 0.40), "sub-ms p99");
	std::string subLine = spades::client::FormatFpsStats("window", stats);
	Expect(subLine.find("p50 0.40 ") != std::string::npos, "sub-ms text");

	// 120 Hz is 8.333 ms. A millisecond clock can only report 8 or 9.
	std::vector<float> hz120(120, 1.f / 120.f);
	Expect(spades::client::ComputeFpsStats(hz120.data(), hz120.size(), &stats), "120hz");
	Expect(Near(stats.avgFps, 120.0), "120hz avg");
	Expect(stats.p50Ms > 8.2 && stats.p50Ms < 8.5, "120hz p50 not an integer ms");

	Expect(!spades::client::ComputeFpsStats(nullptr, 0, &stats), "empty");

	if (failures != 0) {
		std::fprintf(stderr, "%d fps stats checks failed\n", failures);
		return 1;
	}
	std::printf("FPS stats checks passed\n");
	std::printf("%s\n", line.c_str());
	return 0;
}
