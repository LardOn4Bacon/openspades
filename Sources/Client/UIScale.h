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

namespace spades {
	namespace client {
		// cg_uiScale. 1 is the original desktop layout. The default is tuned
		// for a 7-inch 1920x1080 panel. The screenshot tour writes 1 into
		// the before config and leaves the default for the after config.
		float UIScale();
		float UIPx(float designPixels);

		// A menu pointer is allowed only after a real absolute mouse move.
		// Leaving relative mouse mode warps the cursor and must not count.
		void ResetRealMouseMove();
		void NoteRealMouseMove();
		bool RealMouseMoved();
		void NoteUIPointer(bool drawn);

		// A gamepad is the active input when one is open, and also during the
		// screenshot tour, which has no hardware pad. OPENSPADES_UI_KEY_HINTS=1
		// keeps the keyboard strings for the before frames.
		bool GamepadUiActive();
		bool KeyboardHintsHidden();
		void NoteGamepadUi();
		// True when `text` should be drawn. Logs "UI keyboard hint:" once per
		// string when that draw happens while a gamepad is active.
		bool PaintKeyboardHint(const std::string &text);
		// Short controller mark for a cg_key* row, or empty when that action
		// has no pad bind. Movement rows return "Left stick".
		std::string PadMarkForKeySetting(const std::string &keySetting);
		std::string PadMarkSetting(const std::string &padSetting);
	}
}
