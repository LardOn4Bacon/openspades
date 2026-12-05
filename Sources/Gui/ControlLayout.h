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

		// The setup row, left to right. The id is the index. An index past the row
		// does not wrap, so the last caption cannot be selected by walking off the end.
		struct LayoutMenuEntry {
			int id;
			const char *caption;
		};

		inline const LayoutMenuEntry *LayoutMenuEntries(int &count) {
			static const LayoutMenuEntry entries[] = {
			  {0, "Default"},
			  {1, "Flick + gyro"},
			  {2, "Gyro on aim"},
			};
			count = static_cast<int>(sizeof(entries) / sizeof(entries[0]));
			return entries;
		}

		inline int LayoutMenuCount() {
			int count = 0;
			LayoutMenuEntries(count);
			return count;
		}

		inline int LayoutMenuPreset(int index) {
			int count = 0;
			const LayoutMenuEntry *entries = LayoutMenuEntries(count);
			if (index < 0 || index >= count)
				return -1;
			return entries[index].id;
		}

		inline const char *LayoutMenuCaption(int index) {
			int count = 0;
			const LayoutMenuEntry *entries = LayoutMenuEntries(count);
			if (index < 0 || index >= count)
				return "";
			return entries[index].caption;
		}

		// The cvars ApplyControlLayout writes when the setup row activates this index.
		struct LayoutCvars {
			bool wrote = false;
			int controlLayout = 0;
			int gyroMode = 0;
			int gyroSpace = 0;
			int flickStick = 0;
			float gyroSensitivity = 0.f;
			float flickTime = 0.f;
			bool restoreBinds = false;
		};

		inline LayoutCvars CvarsForMenuIndex(int index) {
			LayoutCvars out;
			int preset = LayoutMenuPreset(index);
			if (preset < 0)
				return out;
			ControlLayout layout = LayoutForPreset(preset);
			out.wrote = true;
			out.controlLayout = layout.id;
			out.gyroMode = layout.gyroMode;
			out.gyroSpace = layout.gyroSpace;
			out.flickStick = layout.flickStick;
			out.gyroSensitivity = layout.gyroSensitivity;
			out.flickTime = layout.flickTime;
			out.restoreBinds = layout.restoreBinds;
			return out;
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
			  {"cg_padToolSpade", "RightStick,RightRear"},
			  {"cg_padToolBlock", ""},
			  {"cg_padToolWeapon", ""},
			  {"cg_padToolGrenade", "LeftRear"},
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
