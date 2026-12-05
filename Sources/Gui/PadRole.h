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

#include <sstream>
#include <string>

namespace spades {
	namespace gui {
		// The two gpio-keys rear buttons, named by side rather than by SDL's index.
		// Elite (045e:0b00): SDL Paddle 1 is BTN_TRIGGER_HAPPY5 / RightPaddle1 / BTN_C,
		// Paddle 2 is BTN_TRIGGER_HAPPY7 / LeftPaddle1 / BTN_Z (SDL_sysjoystick.c).
		// DualSense Edge (054c:0df2): the guessed map is paddle4:b17, paddle3:b18
		// (SDL_gamecontroller.c). Those joystick buttons are the function bits, which
		// InputPlumber fills from LeftPaddle1 and RightPaddle1 (dualsense.rs).
		enum class RearRole { None, Right, Left };

		// SDL_CONTROLLER_BUTTON_PADDLE1 is 16. Counted from SDL_gamecontroller.h.
		constexpr int kSdlPaddle1 = 16;
		constexpr int kSdlPaddle2 = 17;
		constexpr int kSdlPaddle3 = 18;
		constexpr int kSdlPaddle4 = 19;

		inline RearRole RearRoleForButton(unsigned vendor, unsigned product, int button) {
			if (vendor == 0x054c && product == 0x0df2) {
				if (button == kSdlPaddle3)
					return RearRole::Right;
				if (button == kSdlPaddle4)
					return RearRole::Left;
				return RearRole::None;
			}
			if (button == kSdlPaddle1)
				return RearRole::Right;
			if (button == kSdlPaddle2)
				return RearRole::Left;
			return RearRole::None;
		}

		inline const char *RearRoleToken(RearRole role) {
			switch (role) {
				case RearRole::Right: return "RightRear";
				case RearRole::Left: return "LeftRear";
				case RearRole::None: break;
			}
			return nullptr;
		}

		inline int PaddleIndexForToken(const std::string &token) {
			if (token == "Paddle1")
				return kSdlPaddle1;
			if (token == "Paddle2")
				return kSdlPaddle2;
			if (token == "Paddle3")
				return kSdlPaddle3;
			if (token == "Paddle4")
				return kSdlPaddle4;
			return -1;
		}

		inline bool PadSpecHasToken(const std::string &spec, const std::string &token) {
			std::stringstream stream(spec);
			std::string part;
			while (std::getline(stream, part, ',')) {
				std::size_t begin = part.find_first_not_of(" \t");
				if (begin == std::string::npos)
					continue;
				std::size_t end = part.find_last_not_of(" \t");
				if (part.substr(begin, end - begin + 1) == token)
					return true;
			}
			return false;
		}

		// RightRear still matches a config saved as Paddle1, and LeftRear matches Paddle2.
		inline bool PadSpecMatches(const std::string &spec, const std::string &token) {
			if (PadSpecHasToken(spec, token))
				return true;
			if (token == "RightRear" && PadSpecHasToken(spec, "Paddle1"))
				return true;
			if (token == "LeftRear" && PadSpecHasToken(spec, "Paddle2"))
				return true;
			return false;
		}

		// A rear-role button is dispatched as that role only. The raw SDL index is not
		// also sent, so a saved Paddle3=Block does not fire on the Edge's right rear.
		// Elite Paddle3 and Paddle4 are not roles, so those binds stay on the raw token.
		inline std::string EventTokenForButton(unsigned vendor, unsigned product,
		                                       const std::string &raw) {
			int button = PaddleIndexForToken(raw);
			if (button >= 0) {
				if (const char *role = RearRoleToken(RearRoleForButton(vendor, product, button)))
					return role;
			}
			return raw;
		}

		inline bool BindingFires(unsigned vendor, unsigned product, const std::string &raw,
		                         const std::string &spec) {
			return PadSpecMatches(spec, EventTokenForButton(vendor, product, raw));
		}
	}
}
