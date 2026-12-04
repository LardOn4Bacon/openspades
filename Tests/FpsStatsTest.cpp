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

	Expect(!spades::client::ComputeFpsStats(nullptr, 0, &stats), "empty");

	if (failures != 0) {
		std::fprintf(stderr, "%d fps stats checks failed\n", failures);
		return 1;
	}
	std::printf("FPS stats checks passed\n");
	std::printf("%s\n", line.c_str());
	return 0;
}
