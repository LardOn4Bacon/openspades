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
#include <vector>

#include "FlickStick.h"
#include "GyroAim.h"
#include <Imports/SDL.h>

namespace spades {
	namespace gui {
		class View;

		// SDL GameController. Menus use a fixed D-pad / stick / A / B scheme so a bad
		// in-game bind cannot trap the player in settings. In-game actions are a
		// separate config map added on top of this.
		class GamepadInput {
			std::vector<SDL_GameController *> pads;
			std::vector<SDL_Joystick *> joysticks;
			int navX = 0;
			int navY = 0;
			float navRepeat = 0.f;
			bool wasMenu = false;
			bool leftTrigger = false;
			bool rightTrigger = false;
			bool moveNegX = false, movePosX = false, moveNegY = false, movePosY = false;
			bool adsHeld = false;
			bool ratchetHeld = false;
			bool gyroToggle = false;
			GyroSample sensor;
			GyroFilter gyroFilter;
			FlickStick flickStick;
			Uint32 sensorMs = 0;
			int lookProbeStep = -1;
			float probeYaw0 = 0.f;
			float probePitch0 = 0.f;
			float probeYaw1 = 0.f;
			float probePitch1 = 0.f;
			int probeSavedMode = 0;
			int probeSavedSpace = 0;
			int probeSavedFlick = 0;
			float probeSavedSmooth = 0.f;
			float probeSavedDead = 0.f;
			bool acceptSynthetic = false;
			std::vector<std::string> heldKeys;
			std::string debugText = "No gamepad opened yet.";

			void OpenIndex(int deviceIndex);
			void CloseInstance(Sint32 instanceId);
			void CloseJoystick(Sint32 instanceId);
			SDL_GameController *Active() const;
			void SendNav(View &view, int x, int y);
			void PollMenu(View &view, float dt);
			void PollGame(View &view, float dt);
			void ApplyStickLook(View &view, float dt, float rx, float ry);
			void RunLookProbe(View &view);
			void EnableSensors(SDL_GameController *pad);
			void DispatchToken(View &view, const std::string &token, bool down);
			void PressActionKey(View &view, const std::string &key, bool down);
			void ReleaseHeld(View &view);
			static std::string InputForKeySetting(const std::string &setting);
			static bool SpecHasToken(const std::string &spec, const std::string &token);
			static bool SpecMatches(const std::string &spec, const std::string &token);

		public:
			~GamepadInput();
			void OpenAll();
			void HandleEvent(const SDL_Event &event, View &view);
			void Update(View &view, float dt);
			const std::string &DebugText() const { return debugText; }
		};

		void SetPadBindCapture(bool capture);
		bool PadBindCapture();
		std::string PadDebugText();
		bool AnyGamepadOpen();
	}
}
