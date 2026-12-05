#include "Gui/GyroAim.h"
#include "Gui/PadRole.h"

#include <cmath>
#include <cstdio>
#include <string>

using spades::gui::AimPixels;
using spades::gui::ApplyGyroDeadzone;
using spades::gui::BindingFires;
using spades::gui::GyroActive;
using spades::gui::GyroAdsHeld;
using spades::gui::GyroAimStep;
using spades::gui::GyroConfig;
using spades::gui::GyroFilter;
using spades::gui::GyroMode;
using spades::gui::GyroSample;
using spades::gui::GyroSpace;
using spades::gui::kGyroRestSeconds;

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

static GyroSample GyroAt(float x, float y, float z) {
	GyroSample s;
	s.hasGyro = true;
	s.gyro[0] = x;
	s.gyro[1] = y;
	s.gyro[2] = z;
	return s;
}

static GyroConfig AlwaysLocal() {
	GyroConfig c;
	c.mode = GyroMode::Always;
	c.space = GyroSpace::Local;
	c.sensitivity = 1.f;
	c.deadzone = 0.f;
	c.smooth = 0.f;
	return c;
}

int main() {
	GyroFilter filter;
	GyroConfig cfg = AlwaysLocal();
	// No sensor event: the payload SDL would omit. Aim is zero.
	GyroSample none;
	AimPixels still = GyroAimStep(none, cfg, filter, 0.1f, 100.f);
	Expect(still.x == 0.f && still.y == 0.f, "no gyro sample does nothing");
	Expect(!GyroActive(GyroConfig{}), "default mode is off");

	// 1 rad/s of yaw for 0.1 s at 100 px/rad is 10 px. Local yaw is SDL Y.
	filter = GyroFilter{};
	AimPixels yaw = GyroAimStep(GyroAt(0.f, 1.f, 0.f), cfg, filter, 0.1f, 100.f);
	Expect(Near(yaw.x, 10.f) && Near(yaw.y, 0.f), "local yaw scales to pixels");

	filter = GyroFilter{};
	AimPixels pitch = GyroAimStep(GyroAt(0.5f, 0.f, 0.f), cfg, filter, 0.1f, 100.f);
	Expect(Near(pitch.y, 5.f) && Near(pitch.x, 0.f), "local pitch is SDL X");

	cfg.invertYaw = true;
	filter = GyroFilter{};
	AimPixels flipped = GyroAimStep(GyroAt(0.f, 1.f, 0.f), cfg, filter, 0.1f, 100.f);
	Expect(Near(flipped.x, -10.f), "invert yaw flips the sign");
	cfg.invertYaw = false;

	cfg.deadzone = 0.05f;
	filter = GyroFilter{};
	AimPixels inside = GyroAimStep(GyroAt(0.f, 0.01f, 0.f), cfg, filter, 0.1f, 100.f);
	Expect(inside.x == 0.f && inside.y == 0.f, "deadzone swallows a small rate");

	// 0.2 rad/s with a 0.05 deadzone keeps 0.15 of the length.
	filter = GyroFilter{};
	AimPixels outside = GyroAimStep(GyroAt(0.f, 0.2f, 0.f), cfg, filter, 1.f, 1.f);
	Expect(Near(outside.x, 0.15f), "deadzone shortens a rate past the threshold");
	cfg.deadzone = 0.f;

	cfg.mode = GyroMode::Off;
	filter = GyroFilter{};
	AimPixels off = GyroAimStep(GyroAt(0.f, 1.f, 0.f), cfg, filter, 0.1f, 100.f);
	Expect(off.x == 0.f, "off mode ignores a real sample");

	cfg.mode = GyroMode::Ads;
	cfg.adsHeld = false;
	filter = GyroFilter{};
	AimPixels idle = GyroAimStep(GyroAt(0.f, 1.f, 0.f), cfg, filter, 0.1f, 100.f);
	Expect(idle.x == 0.f, "ads mode is idle until the sight is held");
	cfg.adsHeld = true;
	AimPixels aimed = GyroAimStep(GyroAt(0.f, 1.f, 0.f), cfg, filter, 0.1f, 100.f);
	Expect(Near(aimed.x, 10.f), "ads mode aims while the sight is held");

	cfg = AlwaysLocal();
	cfg.mode = GyroMode::Toggle;
	cfg.toggledOn = false;
	filter = GyroFilter{};
	Expect(GyroAimStep(GyroAt(0.f, 1.f, 0.f), cfg, filter, 0.1f, 100.f).x == 0.f,
	       "toggle starts off");
	cfg.toggledOn = true;
	Expect(Near(GyroAimStep(GyroAt(0.f, 1.f, 0.f), cfg, filter, 0.1f, 100.f).x, 10.f),
	       "toggle on passes yaw");

	cfg.mode = GyroMode::Ratchet;
	cfg.ratchetHeld = true;
	filter = GyroFilter{};
	Expect(Near(GyroAimStep(GyroAt(0.f, 1.f, 0.f), cfg, filter, 0.1f, 100.f).x, 10.f),
	       "ratchet aims while the button is held");
	cfg.ratchetHeld = false;
	Expect(GyroAimStep(GyroAt(0.f, 1.f, 0.f), cfg, filter, 0.1f, 100.f).x == 0.f,
	       "ratchet stops when the button is released");

	// Rest for the calibration window, then a step that includes that bias.
	cfg = AlwaysLocal();
	cfg.deadzone = 0.f;
	filter = GyroFilter{};
	GyroSample bias = GyroAt(0.f, 0.02f, 0.f);
	float step = 0.05f;
	int ticks = static_cast<int>(kGyroRestSeconds / step) + 1;
	for (int i = 0; i < ticks; ++i)
		GyroAimStep(bias, cfg, filter, step, 1.f);
	AimPixels corrected = GyroAimStep(GyroAt(0.f, 1.02f, 0.f), cfg, filter, 1.f, 1.f);
	Expect(Near(corrected.x, 1.f, 1e-3f), "rest calibration removes the bias");

	cfg.smooth = 0.5f;
	filter = GyroFilter{};
	AimPixels first = GyroAimStep(GyroAt(0.f, 1.f, 0.f), cfg, filter, 1.f, 1.f);
	AimPixels second = GyroAimStep(GyroAt(0.f, 1.f, 0.f), cfg, filter, 1.f, 1.f);
	Expect(Near(first.x, 1.f), "the first sample is not lagged");
	Expect(Near(second.x, 1.f), "a steady rate stays on the sample");
	filter = GyroFilter{};
	GyroAimStep(GyroAt(0.f, 0.f, 0.f), cfg, filter, 1.f, 1.f);
	AimPixels lagged = GyroAimStep(GyroAt(0.f, 1.f, 0.f), cfg, filter, 1.f, 1.f);
	Expect(Near(lagged.x, 0.5f), "smoothing pulls halfway toward a new rate");

	// Player space: gravity along Z, yaw rate along Z. Local yaw (SDL Y) is zero.
	cfg = AlwaysLocal();
	cfg.space = GyroSpace::Player;
	filter = GyroFilter{};
	GyroSample tilted = GyroAt(0.f, 0.f, 2.f);
	tilted.hasAccel = true;
	tilted.accel[0] = 0.f;
	tilted.accel[1] = 0.f;
	tilted.accel[2] = 9.8f;
	AimPixels player = GyroAimStep(tilted, cfg, filter, 1.f, 1.f);
	Expect(Near(player.x, 2.f), "player-space yaw follows gravity, not device Y");

	float dead[3] = {0.3f, 0.4f, 0.f};
	ApplyGyroDeadzone(dead, 0.5f);
	Expect(dead[0] == 0.f && dead[1] == 0.f, "vector inside the deadzone is cleared");

	using spades::gui::kSdlPaddle1;
	using spades::gui::kSdlPaddle2;
	using spades::gui::kSdlPaddle3;
	using spades::gui::kSdlPaddle4;
	using spades::gui::RearRole;
	using spades::gui::RearRoleForButton;
	using spades::gui::RearRoleToken;
	Expect(RearRoleForButton(0x045e, 0x0b00, kSdlPaddle1) == RearRole::Right, "elite paddle 1 is the right rear");
	Expect(RearRoleForButton(0x045e, 0x0b00, kSdlPaddle2) == RearRole::Left, "elite paddle 2 is the left rear");
	Expect(RearRoleForButton(0x054c, 0x0df2, kSdlPaddle3) == RearRole::Right, "edge paddle 3 is the right rear");
	Expect(RearRoleForButton(0x054c, 0x0df2, kSdlPaddle4) == RearRole::Left, "edge paddle 4 is the left rear");
	Expect(RearRoleForButton(0x054c, 0x0df2, kSdlPaddle1) == RearRole::None, "edge paddle 1 is not a rear role");
	Expect(std::string(RearRoleToken(RearRole::Right)) == "RightRear", "right role token");
	Expect(std::string(RearRoleToken(RearRole::Left)) == "LeftRear", "left role token");

	// The device config: spade is the elite right index, block is Paddle3, weapon is Paddle4.
	// On an Edge the physical rears are Paddle3 and Paddle4, and they must stay spade and grenade.
	const unsigned edgeVendor = 0x054c;
	const unsigned edgeProduct = 0x0df2;
	const unsigned eliteVendor = 0x045e;
	const unsigned eliteProduct = 0x0b00;
	const char *spade = "RightStick,Paddle1";
	const char *grenade = "Paddle2";
	const char *block = "Paddle3";
	const char *weapon = "Paddle4";
	Expect(BindingFires(edgeVendor, edgeProduct, "Paddle3", spade), "edge right rear still digs");
	Expect(BindingFires(edgeVendor, edgeProduct, "Paddle4", grenade), "edge left rear still throws");
	Expect(!BindingFires(edgeVendor, edgeProduct, "Paddle3", block), "edge right rear does not block");
	Expect(!BindingFires(edgeVendor, edgeProduct, "Paddle4", weapon),
	       "edge left rear does not switch to the weapon");
	Expect(BindingFires(edgeVendor, edgeProduct, "RightStick", spade), "stick click still digs");
	Expect(BindingFires(eliteVendor, eliteProduct, "Paddle1", spade), "elite right rear still digs");
	Expect(BindingFires(eliteVendor, eliteProduct, "Paddle2", grenade), "elite left rear still throws");
	Expect(BindingFires(eliteVendor, eliteProduct, "Paddle3", block), "elite paddle 3 still blocks");
	Expect(BindingFires(eliteVendor, eliteProduct, "Paddle4", weapon),
	       "elite paddle 4 still switches to the weapon");
	Expect(!BindingFires(eliteVendor, eliteProduct, "Paddle1", block), "elite right rear does not block");

	Expect(GyroAdsHeld(true, true, false), "a held left trigger aims on this frame");
	Expect(!GyroAdsHeld(true, false, true), "a released left trigger does not stay aimed");
	Expect(GyroAdsHeld(false, false, true), "a latched button bind still aims");
	Expect(!GyroAdsHeld(false, true, false), "the trigger does not aim when it is not alt-attack");

	if (failures) {
		std::fprintf(stderr, "%d gyro aim checks failed\n", failures);
		return 1;
	}
	std::printf("gyro aim checks passed\n");
	return 0;
}
