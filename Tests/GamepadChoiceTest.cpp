#include "Gui/GamepadChoice.h"

#include <cstdio>
#include <string>
#include <vector>

using spades::gui::ControllerCandidate;
using spades::gui::ControllerPreference;
using spades::gui::ChooseControllerIndex;
using spades::gui::PreferenceForGuid;

static int failures = 0;

static void Expect(bool ok, const char *what) {
	if (ok)
		return;
	std::fprintf(stderr, "FAIL %s\n", what);
	++failures;
}

static ControllerCandidate Dev(const char *guid, bool gameController) {
	ControllerCandidate c;
	c.guid = guid;
	c.gameController = gameController;
	return c;
}

int main() {
	const char *rsinput = "03000000202000000130000000000000";
	const char *series = "030000005e040000120b000000000000";
	const char *seriesBt = "050000005e040000120b000000783f80";
	const char *elite = "030000005e040000000b000000000000";
	const char *steam = "03000000de280000ff11000000000000";
	const char *swappedProduct = "030000005e0400000b12000000000000";

	Expect(PreferenceForGuid(elite) == ControllerPreference::Elite, "elite guid");
	Expect(PreferenceForGuid(series) == ControllerPreference::Series, "series guid");
	Expect(PreferenceForGuid(seriesBt) == ControllerPreference::Series, "series bluetooth guid");
	Expect(PreferenceForGuid(std::string("030000005E040000000B000000000000")) ==
	           ControllerPreference::Elite,
	       "elite guid uppercase");
	Expect(PreferenceForGuid(rsinput) == ControllerPreference::None, "rsinput is not microsoft");
	Expect(PreferenceForGuid(steam) == ControllerPreference::None, "steam is not microsoft");
	Expect(PreferenceForGuid(swappedProduct) == ControllerPreference::None,
	       "product 0x120b is not 0x0b12");
	Expect(PreferenceForGuid("Xbox Series") == ControllerPreference::None, "name is not a guid");

	std::vector<ControllerCandidate> rsinputSeriesSteam;
	rsinputSeriesSteam.push_back(Dev(rsinput, true));
	rsinputSeriesSteam.push_back(Dev(series, true));
	rsinputSeriesSteam.push_back(Dev(steam, true));
	Expect(ChooseControllerIndex(rsinputSeriesSteam) == 1, "series beats rsinput and steam");

	std::vector<ControllerCandidate> seriesThenElite;
	seriesThenElite.push_back(Dev(series, true));
	seriesThenElite.push_back(Dev(elite, true));
	seriesThenElite.push_back(Dev(rsinput, true));
	Expect(ChooseControllerIndex(seriesThenElite) == 1, "elite beats an earlier series pad");

	std::vector<ControllerCandidate> eliteFirst;
	eliteFirst.push_back(Dev(elite, true));
	eliteFirst.push_back(Dev(series, true));
	Expect(ChooseControllerIndex(eliteFirst) == 0, "earlier elite stays selected");

	std::vector<ControllerCandidate> rawElite;
	rawElite.push_back(Dev(elite, false));
	rawElite.push_back(Dev(rsinput, true));
	Expect(ChooseControllerIndex(rawElite) == 1, "non-gamecontroller elite is ignored");

	std::vector<ControllerCandidate> onlyGeneric;
	onlyGeneric.push_back(Dev(steam, true));
	onlyGeneric.push_back(Dev(rsinput, true));
	Expect(ChooseControllerIndex(onlyGeneric) == 0, "first generic gamecontroller is the fallback");

	Expect(ChooseControllerIndex(std::vector<ControllerCandidate>()) == -1, "empty list");

	if (failures != 0) {
		std::fprintf(stderr, "%d gamepad choice checks failed\n", failures);
		return 1;
	}
	std::printf("Gamepad choice checks passed\n");
	return 0;
}
