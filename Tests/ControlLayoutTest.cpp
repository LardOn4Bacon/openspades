#include "Gui/ControlLayout.h"

#include <cstdio>
#include <cstring>

using spades::gui::ControlLayout;
using spades::gui::ControlLayoutId;
using spades::gui::DefaultControlBinds;
using spades::gui::LayoutBind;
using spades::gui::LayoutForPreset;

static int failures = 0;

static void Expect(bool ok, const char *what) {
	if (ok)
		return;
	std::fprintf(stderr, "FAIL %s\n", what);
	++failures;
}

static const char *Bind(const char *name) {
	int count = 0;
	const LayoutBind *binds = DefaultControlBinds(count);
	for (int i = 0; i < count; ++i) {
		if (std::strcmp(binds[i].name, name) == 0)
			return binds[i].value;
	}
	return nullptr;
}

int main() {
	ControlLayout fallback = LayoutForPreset(9);
	Expect(fallback.id == 0 && fallback.restoreBinds && fallback.gyroMode == 0 &&
	         fallback.flickStick == 0,
	       "an unknown preset is the default layout");

	ControlLayout flick = LayoutForPreset(static_cast<int>(ControlLayoutId::FlickGyro));
	Expect(flick.gyroMode == 1 && flick.gyroSpace == 1 && flick.flickStick == 1 &&
	         !flick.restoreBinds && flick.flickTime == 0.1f,
	       "flick preset enables gyro and the flick stick");

	ControlLayout aim = LayoutForPreset(static_cast<int>(ControlLayoutId::GyroOnAds));
	Expect(aim.gyroMode == 2 && aim.gyroSpace == 1 && aim.flickStick == 0 && !aim.restoreBinds,
	       "aim preset enables gyro only while aiming");

	Expect(std::strcmp(Bind("cg_padToolSpade"), "RightStick,RightRear") == 0,
	       "spade stays on the right rear role");
	Expect(std::strcmp(Bind("cg_padToolGrenade"), "LeftRear") == 0, "grenade stays on the left rear role");
	Expect(std::strcmp(Bind("cg_padToolBlock"), "") == 0, "block has no rear index of its own");
	Expect(std::strcmp(Bind("cg_padAttack"), "RightTrigger") == 0, "fire stays on the right trigger");
	Expect(Bind("cg_padMissing") == nullptr, "unknown bind is absent");

	if (failures) {
		std::fprintf(stderr, "%d layout checks failed\n", failures);
		return 1;
	}
	std::printf("layout checks passed\n");
	return 0;
}
