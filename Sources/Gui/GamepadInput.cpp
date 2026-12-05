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

#include "GamepadInput.h"

#include <cmath>

#include "View.h"
#include <Core/Debug.h>
#include <ScriptBindings/ScriptManager.h>

namespace spades {
	namespace gui {
		namespace {
			bool g_padBindCapture = false;
			std::string g_padDebugText = "No gamepad opened yet.";

			float AxisValue(SDL_GameController *pad, SDL_GameControllerAxis axis) {
				if (!pad)
					return 0.f;
				return SDL_GameControllerGetAxis(pad, axis) / 32767.f;
			}
		} // namespace

		void SetPadBindCapture(bool capture) { g_padBindCapture = capture; }
		bool PadBindCapture() { return g_padBindCapture; }
		std::string PadDebugText() { return g_padDebugText; }

		namespace {
			void SetCaptureFlag(bool capture) { SetPadBindCapture(capture); }
			std::string GetDebugText() { return PadDebugText(); }

			class PadScriptRegistrar : public ScriptObjectRegistrar {
			public:
				PadScriptRegistrar() : ScriptObjectRegistrar("Gamepad") {}
				void Register(ScriptManager *manager, Phase phase) override {
					if (phase != PhaseGlobalFunction)
						return;
					auto *eng = manager->GetEngine();
					eng->SetDefaultNamespace("spades");
					eng->RegisterGlobalFunction("void SetPadBindCapture(bool)",
					                            asFUNCTION(SetCaptureFlag), asCALL_CDECL);
					eng->RegisterGlobalFunction("string GetPadDebugText()", asFUNCTION(GetDebugText),
					                            asCALL_CDECL);
					eng->SetDefaultNamespace("");
				}
			};
			PadScriptRegistrar padScriptRegistrar;
		} // namespace

		GamepadInput::~GamepadInput() {
			for (SDL_GameController *pad : pads)
				SDL_GameControllerClose(pad);
		}

		void GamepadInput::OpenAll() {
			SDL_GameControllerEventState(SDL_ENABLE);
			for (int i = 0; i < SDL_NumJoysticks(); ++i)
				OpenIndex(i);
		}

		void GamepadInput::OpenIndex(int deviceIndex) {
			if (!SDL_IsGameController(deviceIndex)) {
				SPLog("Joystick %d is not a GameController: '%s'", deviceIndex,
				      SDL_JoystickNameForIndex(deviceIndex));
				return;
			}
			SDL_GameController *pad = SDL_GameControllerOpen(deviceIndex);
			if (!pad) {
				SPLog("SDL_GameControllerOpen(%d) failed: %s", deviceIndex, SDL_GetError());
				return;
			}
			SDL_Joystick *joy = SDL_GameControllerGetJoystick(pad);
			SPLog("Gamepad opened: '%s' (instance %d, buttons %d, axes %d, hats %d)",
			      SDL_GameControllerName(pad),
			      joy ? SDL_JoystickInstanceID(joy) : -1,
			      joy ? SDL_JoystickNumButtons(joy) : -1, joy ? SDL_JoystickNumAxes(joy) : -1,
			      joy ? SDL_JoystickNumHats(joy) : -1);
			const char *mapping = SDL_GameControllerMapping(pad);
			if (mapping) {
				SPLog("Gamepad mapping: %s", mapping);
				SDL_free((void *)mapping);
			}
			pads.push_back(pad);
			debugText = std::string("Controller: ") + SDL_GameControllerName(pad);
			g_padDebugText = debugText;
		}

		void GamepadInput::CloseInstance(Sint32 instanceId) {
			for (auto it = pads.begin(); it != pads.end(); ++it) {
				SDL_Joystick *joy = SDL_GameControllerGetJoystick(*it);
				if (joy && SDL_JoystickInstanceID(joy) == instanceId) {
					SPLog("Gamepad closed: '%s'", SDL_GameControllerName(*it));
					SDL_GameControllerClose(*it);
					pads.erase(it);
					break;
				}
			}
		}

		SDL_GameController *GamepadInput::Active() const {
			for (SDL_GameController *pad : pads) {
				if (SDL_GameControllerGetAttached(pad))
					return pad;
			}
			return nullptr;
		}

		void GamepadInput::SendNav(View &view, int x, int y) {
			if (y < 0)
				view.KeyEvent("PadUp", true);
			else if (y > 0)
				view.KeyEvent("PadDown", true);
			else if (x < 0)
				view.KeyEvent("PadLeft", true);
			else if (x > 0)
				view.KeyEvent("PadRight", true);
		}

		void GamepadInput::PollMenu(View &view, float dt) {
			SDL_GameController *pad = Active();
			if (!pad)
				return;
			float x = AxisValue(pad, SDL_CONTROLLER_AXIS_LEFTX);
			float y = AxisValue(pad, SDL_CONTROLLER_AXIS_LEFTY);
			int dx = 0;
			int dy = 0;
			if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT) || x < -0.55f)
				dx = -1;
			else if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || x > 0.55f)
				dx = 1;
			if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP) || y < -0.55f)
				dy = -1;
			else if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || y > 0.55f)
				dy = 1;
			if (dx != 0 && dy != 0) {
				if (std::fabs(x) > std::fabs(y))
					dy = 0;
				else
					dx = 0;
			}
			static bool leftTrigger = false;
			static bool rightTrigger = false;
			auto menuTrigger = [&](SDL_GameControllerAxis axis, const char *name, const char *key,
			                       bool &was) {
				bool now = AxisValue(pad, axis) > 0.55f;
				if (now == was)
					return;
				was = now;
				SPLog("Menu gamepad %s %s -> %s", name, now ? "down" : "up", now ? key : "none");
				if (now)
					view.KeyEvent(key, true);
			};
			menuTrigger(SDL_CONTROLLER_AXIS_TRIGGERLEFT, "LeftTrigger", "PadUp", leftTrigger);
			menuTrigger(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, "RightTrigger", "PadDown", rightTrigger);
			if (dx == 0 && dy == 0) {
				navX = 0;
				navY = 0;
				navRepeat = 0.f;
				return;
			}
			if (dx != navX || dy != navY) {
				navX = dx;
				navY = dy;
				navRepeat = 0.38f;
				SendNav(view, dx, dy);
				return;
			}
			navRepeat -= dt;
			if (navRepeat <= 0.f) {
				navRepeat = 0.14f;
				SendNav(view, dx, dy);
			}
		}

		void GamepadInput::HandleEvent(const SDL_Event &event, View &view) {
			if (event.type == SDL_CONTROLLERDEVICEADDED) {
				OpenIndex(event.cdevice.which);
				return;
			}
			if (event.type == SDL_CONTROLLERDEVICEREMOVED) {
				CloseInstance(event.cdevice.which);
				return;
			}
			if (event.type != SDL_CONTROLLERBUTTONDOWN && event.type != SDL_CONTROLLERBUTTONUP)
				return;

			bool down = event.type == SDL_CONTROLLERBUTTONDOWN;
			const char *token = "Unknown";
			switch (event.cbutton.button) {
				case SDL_CONTROLLER_BUTTON_A: token = "A"; break;
				case SDL_CONTROLLER_BUTTON_B: token = "B"; break;
				case SDL_CONTROLLER_BUTTON_X: token = "X"; break;
				case SDL_CONTROLLER_BUTTON_Y: token = "Y"; break;
				case SDL_CONTROLLER_BUTTON_BACK: token = "Back"; break;
				case SDL_CONTROLLER_BUTTON_GUIDE: token = "Guide"; break;
				case SDL_CONTROLLER_BUTTON_START: token = "Start"; break;
				case SDL_CONTROLLER_BUTTON_LEFTSTICK: token = "LeftStick"; break;
				case SDL_CONTROLLER_BUTTON_RIGHTSTICK: token = "RightStick"; break;
				case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: token = "LeftShoulder"; break;
				case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: token = "RightShoulder"; break;
				case SDL_CONTROLLER_BUTTON_DPAD_UP: token = "DPadUp"; break;
				case SDL_CONTROLLER_BUTTON_DPAD_DOWN: token = "DPadDown"; break;
				case SDL_CONTROLLER_BUTTON_DPAD_LEFT: token = "DPadLeft"; break;
				case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: token = "DPadRight"; break;
				default:
#if SDL_VERSION_ATLEAST(2, 0, 14)
					if (event.cbutton.button == SDL_CONTROLLER_BUTTON_PADDLE1)
						token = "Paddle1";
					else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_PADDLE2)
						token = "Paddle2";
					else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_PADDLE3)
						token = "Paddle3";
					else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_PADDLE4)
						token = "Paddle4";
					else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_MISC1)
						token = "Misc1";
					else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_TOUCHPAD)
						token = "Touchpad";
#endif
					break;
			}
			SDL_GameController *pad = SDL_GameControllerFromInstanceID(event.cbutton.which);
			const char *name = pad ? SDL_GameControllerName(pad) : "(unknown)";
			SPLog("Gamepad '%s' button %s (%d) %s", name, token, event.cbutton.button,
			      down ? "down" : "up");
			debugText = std::string("Controller: ") + name + "\nLast button: " + token + " (" +
			            std::to_string(event.cbutton.button) + ") " + (down ? "down" : "up");
			g_padDebugText = debugText;

			if (g_padBindCapture) {
				if (down && std::string(token) == "Start") {
					view.KeyEvent("PadCancel", true);
					return;
				}
				if (down)
					view.KeyEvent(std::string("PadBtn:") + token, true);
				return;
			}

			if (!view.NeedsAbsoluteMouseCoordinate())
				return;

			const char *action = nullptr;
			switch (event.cbutton.button) {
				case SDL_CONTROLLER_BUTTON_A:
				case SDL_CONTROLLER_BUTTON_X:
				case SDL_CONTROLLER_BUTTON_LEFTSTICK: action = "PadAccept"; break;
				case SDL_CONTROLLER_BUTTON_B:
				case SDL_CONTROLLER_BUTTON_Y:
				case SDL_CONTROLLER_BUTTON_BACK:
				case SDL_CONTROLLER_BUTTON_START:
				case SDL_CONTROLLER_BUTTON_RIGHTSTICK: action = "PadBack"; break;
				case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: action = "PadUp"; break;
				case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: action = "PadDown"; break;
				default: break;
			}
			SPLog("Menu gamepad button %s (sdl %d) %s -> %s", token, event.cbutton.button,
			      down ? "down" : "up", action != nullptr ? action : "none");
			if (down && action != nullptr)
				view.KeyEvent(action, true);
		}

		void GamepadInput::Update(View &view, float dt) {
			if (g_padBindCapture)
				return;
			if (view.NeedsAbsoluteMouseCoordinate())
				PollMenu(view, dt);
		}
	} // namespace gui
} // namespace spades
