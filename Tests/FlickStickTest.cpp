#include "Gui/FlickStick.h"

#include <cmath>
#include <cstdio>

using spades::gui::FlickStick;
using spades::gui::FlickStickStep;
using spades::gui::FlickWarpEaseOut;
using spades::gui::FlickWrapPi;

static int failures = 0;

static void Expect(bool ok, const char *what) {
	if (ok)
		return;
	std::fprintf(stderr, "FAIL %s\n", what);
	++failures;
}

static bool Near(float got, float want, float eps = 1e-4f) {
	return std::fabs(got - want) <= eps;
}

int main() {
	const float pi = 3.14159265358979323846f;
	Expect(Near(FlickWarpEaseOut(0.f), 0.f) && Near(FlickWarpEaseOut(1.f), 1.f),
	       "ease out keeps the endpoints");
	Expect(Near(FlickWarpEaseOut(0.5f), 0.75f), "ease out is ahead of linear at halfway");
	Expect(Near(FlickWrapPi(pi + 0.2f), -pi + 0.2f), "wrap takes the short way around");

	FlickStick stick;
	// Inside the 0.9 threshold: no turn.
	float quiet = FlickStickStep(stick, 0.2f, 0.2f, 0.1f, 0.1f, 0.9f);
	Expect(quiet == 0.f, "a stick inside the threshold does not turn");

	// Full right, and the frame is long enough to finish the flick.
	// Atan2(-1, 0) is -pi/2. That is the article's sign for a stick to the right.
	stick = FlickStick{};
	float right = FlickStickStep(stick, 1.f, 0.f, 0.1f, 0.1f, 0.9f);
	Expect(Near(right, -pi * 0.5f), "a right flick is a negative right angle");

	// Same pose next frame: the flick is finished and the stick did not rotate.
	float held = FlickStickStep(stick, 1.f, 0.f, 0.016f, 0.1f, 0.9f);
	Expect(Near(held, 0.f), "holding the stick still does not keep turning");

	// Rotate from right to forward. The short angle is +pi/2, above the smooth threshold,
	// so it is applied this frame.
	float turned = FlickStickStep(stick, 0.f, 1.f, 0.016f, 0.1f, 0.9f);
	Expect(Near(turned, pi * 0.5f), "rotating the stick turns by the change in angle");

	// Halfway through a right flick. Ease-out has covered 0.75 of the angle, not 0.5.
	stick = FlickStick{};
	float half = FlickStickStep(stick, 1.f, 0.f, 0.05f, 0.1f, 0.9f);
	Expect(Near(half, -pi * 0.5f * 0.75f), "flick time eases out");
	float rest = FlickStickStep(stick, 1.f, 0.f, 0.05f, 0.1f, 0.9f);
	Expect(Near(half + rest, -pi * 0.5f), "the rest of the flick finishes the angle");

	// A zero flick time applies the whole angle on the starting frame.
	stick = FlickStick{};
	float instant = FlickStickStep(stick, 0.f, -1.f, 0.016f, 0.f, 0.9f);
	Expect(Near(std::fabs(instant), pi), "a zero flick time is an instant half turn");

	if (failures) {
		std::fprintf(stderr, "%d flick stick checks failed\n", failures);
		return 1;
	}
	std::printf("flick stick checks passed\n");
	return 0;
}
