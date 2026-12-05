#include "Gui/ControlLayout.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

using spades::gui::ControlLayout;
using spades::gui::ControlLayoutId;
using spades::gui::CvarsForMenuIndex;
using spades::gui::DefaultControlBinds;
using spades::gui::LayoutBind;
using spades::gui::LayoutCvars;
using spades::gui::LayoutForPreset;
using spades::gui::LayoutMenuCaption;
using spades::gui::LayoutMenuCount;
using spades::gui::LayoutMenuPreset;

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

static std::string ReadText(const char *path) {
	std::ifstream in(path);
	if (!in)
		return {};
	std::stringstream buffer;
	buffer << in.rdbuf();
	return buffer.str();
}

static std::string FunctionBody(const std::string &src, const std::string &signature) {
	std::size_t at = src.find(signature);
	if (at == std::string::npos)
		return {};
	std::size_t brace = src.find('{', at);
	if (brace == std::string::npos)
		return {};
	int depth = 0;
	for (std::size_t i = brace; i < src.size(); ++i) {
		if (src[i] == '{')
			++depth;
		else if (src[i] == '}') {
			--depth;
			if (depth == 0)
				return src.substr(brace, i - brace + 1);
		}
	}
	return {};
}

static std::string PreferencesScript() {
	const char *paths[] = {"Resources/Scripts/Gui/Preferences.as",
	                       "../Resources/Scripts/Gui/Preferences.as",
	                       "../../Resources/Scripts/Gui/Preferences.as"};
	for (const char *path : paths) {
		std::string text = ReadText(path);
		if (!text.empty())
			return text;
	}
	return {};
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

	// The setup row. Index 1 is "Flick + gyro" and must write flick on, not layout 2.
	Expect(LayoutMenuCount() == 3, "the row has three layouts");
	Expect(std::strcmp(LayoutMenuCaption(0), "Default") == 0, "first caption is Default");
	Expect(std::strcmp(LayoutMenuCaption(1), "Flick + gyro") == 0, "second caption is Flick + gyro");
	Expect(std::strcmp(LayoutMenuCaption(2), "Gyro on aim") == 0, "third caption is Gyro on aim");
	for (int i = 0; i < LayoutMenuCount(); ++i)
		Expect(LayoutMenuPreset(i) == i, "the preset id is the row index");
	Expect(LayoutMenuPreset(3) == -1, "the row does not wrap past Gyro on aim");
	Expect(LayoutMenuPreset(-1) == -1, "a negative index is not a preset");

	LayoutCvars def = CvarsForMenuIndex(0);
	Expect(def.wrote && def.controlLayout == 0 && def.gyroMode == 0 && def.flickStick == 0 &&
	         def.restoreBinds,
	       "Default clears gyro and the flick stick and restores binds");
	LayoutCvars flickRow = CvarsForMenuIndex(1);
	Expect(flickRow.wrote && flickRow.controlLayout == 1 && flickRow.gyroMode == 1 &&
	         flickRow.gyroSpace == 1 && flickRow.flickStick == 1 && !flickRow.restoreBinds &&
	         flickRow.flickTime == 0.1f,
	       "Flick + gyro writes cg_flickStick 1 and gyro mode 1");
	LayoutCvars aimRow = CvarsForMenuIndex(2);
	Expect(aimRow.wrote && aimRow.controlLayout == 2 && aimRow.gyroMode == 2 &&
	         aimRow.flickStick == 0 && !aimRow.restoreBinds,
	       "Gyro on aim writes cg_gyroMode 2 and leaves cg_flickStick 0");
	Expect(!CvarsForMenuIndex(3).wrote, "walking off the row writes no cvars");

	std::string script = PreferencesScript();
	Expect(!script.empty(), "Preferences.as is readable from the source root");
	std::size_t buttonAt = script.find("class LayoutPresetButton");
	std::size_t layouterAt = script.find("class StandardPreferenceLayouter {");
	Expect(buttonAt != std::string::npos && layouterAt > buttonAt, "the layout button class is present");
	std::string button = script.substr(buttonAt, layouterAt - buttonAt);
	std::string activated = FunctionBody(button, "void OnActivated()");
	Expect(activated.find("ApplyControlLayout(preset)") != std::string::npos,
	       "A applies the focused preset immediately");
	Expect(activated.find("RequestClose") == std::string::npos,
	       "activating a layout does not wait until the screen closes");
	std::string row = FunctionBody(script, "void AddLayoutPresets()");
	Expect(row.find("LayoutMenuCount()") != std::string::npos, "the row asks for the shared count");
	Expect(row.find("LayoutMenuCaption(i)") != std::string::npos, "the row uses the shared captions");
	Expect(row.find("LayoutMenuPreset(i)") != std::string::npos, "the row passes the shared preset id");
	Expect(row.find("int(i)") == std::string::npos, "the row does not invent its own index");
	std::string close = FunctionBody(script, "void RequestClose()");
	Expect(close.find("ApplyControlLayout") == std::string::npos,
	       "leaving setup does not apply a layout");

	if (failures) {
		std::fprintf(stderr, "%d layout checks failed\n", failures);
		return 1;
	}
	std::printf("layout checks passed\n");
	return 0;
}
