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

namespace spades {
	namespace gui {
		// 0 is the CoD-style binds this port already ships. 1 is flick stick with gyro always on.
		// 2 keeps the stick look and enables gyro only while aiming.
		enum class ControlLayoutId { Default = 0, FlickGyro = 1, GyroOnAds = 2 };

		struct ControlLayout {
			int id = 0;
			int gyroMode = 0;
			int gyroSpace = 0;
			int flickStick = 0;
			float gyroSensitivity = 1.f;
			float flickTime = 0.1f;
			bool restoreBinds = false;
		};

		struct LayoutBind {
			const char *name;
			const char *value;
		};

		inline ControlLayout LayoutForPreset(int id) {
			ControlLayout layout;
			layout.gyroSensitivity = 1.f;
			layout.flickTime = 0.1f;
			if (id == static_cast<int>(ControlLayoutId::FlickGyro)) {
				layout.id = id;
				layout.gyroMode = 1;
				layout.gyroSpace = 1;
				layout.flickStick = 1;
				return layout;
			}
			if (id == static_cast<int>(ControlLayoutId::GyroOnAds)) {
				layout.id = id;
				layout.gyroMode = 2;
				layout.gyroSpace = 1;
				layout.flickStick = 0;
				return layout;
			}
			layout.id = static_cast<int>(ControlLayoutId::Default);
			layout.restoreBinds = true;
			return layout;
		}

		// The button map the handheld port already uses. Default is the only preset that writes it.
		inline const LayoutBind *DefaultControlBinds(int &count) {
			static const LayoutBind binds[] = {
			  {"cg_padAttack", "RightTrigger"},
			  {"cg_padAltAttack", "LeftTrigger"},
			  {"cg_padJump", "A"},
			  {"cg_padCrouch", "B"},
			  {"cg_padSprint", "LeftStick"},
			  {"cg_padReload", "X"},
			  {"cg_padToolNext", "Y"},
			  {"cg_padToolPrev", ""},
			  {"cg_padToolSpade", "RightStick,Paddle1"},
			  {"cg_padToolBlock", "Paddle3"},
			  {"cg_padToolWeapon", "Paddle4"},
			  {"cg_padToolGrenade", "Paddle2"},
			  {"cg_padPalettePrev", "LeftShoulder"},
			  {"cg_padPaletteNext", "RightShoulder"},
			  {"cg_padPaletteLeft", "DPadLeft"},
			  {"cg_padPaletteRight", "DPadRight"},
			  {"cg_padLimbo", "DPadUp"},
			  {"cg_padScoreboard", "Back,DPadDown"},
			  {"cg_padMenu", "Start"},
			  {"cg_padToggleStats", ""},
			  {"cg_gamepadSwapSticks", "0"},
			};
			count = static_cast<int>(sizeof(binds) / sizeof(binds[0]));
			return binds;
		}
	}
}
