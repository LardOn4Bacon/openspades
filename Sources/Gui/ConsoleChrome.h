/*
 Copyright (c) 2026 the OpenSpades contributors

 This file is part of OpenSpades.

 OpenSpades is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 OpenSpades is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with OpenSpades.  If not, see <http://www.gnu.org/licenses/>.

 */

#pragma once

#include <string>

#include <Core/Math.h>

namespace spades {
	namespace client {
		class IRenderer;
		class IFont;
	}
	namespace gui {
		// Handheld menu chrome. OPENSPADES_UI_BEFORE=1 draws the previous
		// focus box and skips the prompt bar so the screenshot tour can
		// save a before image from the same binary.
		bool ConsoleChromeOn();
		float ConsoleBarHeight(float screenHeight);
		void DrawConsoleFocus(client::IRenderer &renderer, const AABB2 &rect);
		// spec is "A|Select;B|Back;LB|Page;RB|Page;DPAD|Move".
		void DrawPromptBar(client::IRenderer &renderer, client::IFont &font, const std::string &spec);

		bool UiTourOn();
		std::string UiTourMode();
		void RequestUiShot(const std::string &name);
		bool ConsumeUiShot(client::IRenderer &renderer);
		void RequestUiTourExit();
		bool UiTourShouldExit();
		void UiTourComplete();

		// The world-tour phase the client is drawing. -1 when that tour is not running.
		void NoteTourPhase(int phase);
		int TourPhase();
		// While set, the world tour stays on the current in-world frame.
		void SetLookProbeBusy(bool busy);
		bool LookProbeBusy();
	}
}
