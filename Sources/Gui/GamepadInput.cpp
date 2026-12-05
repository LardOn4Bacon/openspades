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

#include "GamepadChoice.h"
#include "GamepadInput.h"
#include "PadRole.h"

#include <cctype>
#include <cmath>
#include <cstring>
#include <sstream>

#include "ConsoleChrome.h"
#include "ControlLayout.h"
#include "View.h"
#include <Core/Exception.h>
#include <Core/Debug.h>
#include <Core/Settings.h>
#include <Core/Strings.h>
#include <ScriptBindings/ScriptManager.h>

// Defaults follow a Call of Duty layout, adapted to OpenSpades. Each value is a
// comma-separated list of controller tokens. Edit them in Setup or in SPConfig.cfg.
// Sticks stay analog for move and aim; these names are the click (L3/R3), not the tilt.
DEFINE_SPADES_SETTING(cg_padAttack, "RightTrigger");
DEFINE_SPADES_SETTING(cg_padAltAttack, "LeftTrigger");
DEFINE_SPADES_SETTING(cg_padJump, "A");
DEFINE_SPADES_SETTING(cg_padCrouch, "B");
DEFINE_SPADES_SETTING(cg_padSprint, "LeftStick");
DEFINE_SPADES_SETTING(cg_padReload, "X");
DEFINE_SPADES_SETTING(cg_padToolNext, "Y");
DEFINE_SPADES_SETTING(cg_padToolPrev, "");
DEFINE_SPADES_SETTING(cg_padToolSpade, "RightStick,RightRear");
DEFINE_SPADES_SETTING(cg_padToolBlock, "");
DEFINE_SPADES_SETTING(cg_padToolWeapon, "");
DEFINE_SPADES_SETTING(cg_padToolGrenade, "LeftRear");
DEFINE_SPADES_SETTING(cg_padPalettePrev, "LeftShoulder");
DEFINE_SPADES_SETTING(cg_padPaletteNext, "RightShoulder");
DEFINE_SPADES_SETTING(cg_padPaletteLeft, "DPadLeft");
DEFINE_SPADES_SETTING(cg_padPaletteRight, "DPadRight");
DEFINE_SPADES_SETTING(cg_padLimbo, "DPadUp");
DEFINE_SPADES_SETTING(cg_padScoreboard, "Back,DPadDown");
DEFINE_SPADES_SETTING(cg_padMenu, "Start");
DEFINE_SPADES_SETTING(cg_padToggleStats, "");
DEFINE_SPADES_SETTING(cg_padMisc1, "");
DEFINE_SPADES_SETTING(cg_gamepadSensitivity, "1.2");
DEFINE_SPADES_SETTING(cg_gamepadDeadzone, "0.18");
DEFINE_SPADES_SETTING(cg_gamepadAimExponent, "1.7");
DEFINE_SPADES_SETTING(cg_gamepadSwapSticks, "0");
// 0 off, 1 always, 2 while aiming, 3 toggle, 4 ratchet (held). Empty button until a layout binds one.
DEFINE_SPADES_SETTING(cg_gyroMode, "0");
DEFINE_SPADES_SETTING(cg_gyroSensitivity, "1");
DEFINE_SPADES_SETTING(cg_gyroDeadzone, "0.02");
DEFINE_SPADES_SETTING(cg_gyroSmooth, "0.25");
DEFINE_SPADES_SETTING(cg_gyroInvertYaw, "0");
DEFINE_SPADES_SETTING(cg_gyroInvertPitch, "0");
DEFINE_SPADES_SETTING(cg_gyroSpace, "0");
DEFINE_SPADES_SETTING(cg_padGyro, "");
DEFINE_SPADES_SETTING(cg_flickStick, "0");
DEFINE_SPADES_SETTING(cg_flickTime, "0.1");
DEFINE_SPADES_SETTING(cg_flickThreshold, "0.9");
DEFINE_SPADES_SETTING(cg_controlLayout, "0");

SPADES_SETTING(cg_keyAttack);
SPADES_SETTING(cg_keyAltAttack);
SPADES_SETTING(cg_keyJump);
SPADES_SETTING(cg_keyCrouch);
SPADES_SETTING(cg_keySprint);
SPADES_SETTING(cg_keyReloadWeapon);
SPADES_SETTING(cg_keyToolSpade);
SPADES_SETTING(cg_keyToolBlock);
SPADES_SETTING(cg_keyToolWeapon);
SPADES_SETTING(cg_keyToolGrenade);
SPADES_SETTING(cg_keyPaletteLeft);
SPADES_SETTING(cg_keyPaletteRight);
SPADES_SETTING(cg_keyLimbo);
SPADES_SETTING(cg_keyScoreboard);
SPADES_SETTING(cg_keyToggleStats);
SPADES_SETTING(cg_keyMoveLeft);
SPADES_SETTING(cg_keyMoveRight);
SPADES_SETTING(cg_keyMoveForward);
SPADES_SETTING(cg_keyMoveBackward);

namespace spades {
	namespace gui {
		namespace {
			bool g_padBindCapture = false;
			std::string g_padDebugText = "No gamepad opened yet.";
			int g_openGamepads = 0;

			float AxisValue(SDL_GameController *pad, SDL_GameControllerAxis axis) {
				if (!pad)
					return 0.f;
				return SDL_GameControllerGetAxis(pad, axis) / 32767.f;
			}
		} // namespace

		void SetPadBindCapture(bool capture) { g_padBindCapture = capture; }
		bool PadBindCapture() { return g_padBindCapture; }
		std::string PadDebugText() { return g_padDebugText; }
		bool AnyGamepadOpen() { return g_openGamepads > 0; }

		namespace {
			void SetCaptureFlag(bool capture) { SetPadBindCapture(capture); }
			std::string GetDebugText() { return PadDebugText(); }
			int ScriptLayoutMenuCount() { return LayoutMenuCount(); }
			int ScriptLayoutMenuPreset(int index) { return LayoutMenuPreset(index); }
			std::string ScriptLayoutMenuCaption(int index) { return LayoutMenuCaption(index); }

			void ApplyControlLayout(int id) {
				if (id < 0)
					return;
				ControlLayout layout = LayoutForPreset(id);
				cg_controlLayout = layout.id;
				cg_gyroMode = layout.gyroMode;
				cg_gyroSpace = layout.gyroSpace;
				cg_flickStick = layout.flickStick;
				cg_gyroSensitivity = layout.gyroSensitivity;
				cg_flickTime = layout.flickTime;
				SPLog("Layout preset %d applied: gyro mode %d, flick %d", layout.id, layout.gyroMode,
				      layout.flickStick);
				if (!layout.restoreBinds)
					return;
				int count = 0;
				const LayoutBind *binds = DefaultControlBinds(count);
				for (int i = 0; i < count; ++i) {
					Settings::ItemHandle item(binds[i].name, nullptr);
					item = std::string(binds[i].value);
				}
			}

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
					eng->RegisterGlobalFunction("void ApplyControlLayout(int)",
					                            asFUNCTION(ApplyControlLayout), asCALL_CDECL);
					eng->RegisterGlobalFunction("int LayoutMenuCount()",
					                            asFUNCTION(ScriptLayoutMenuCount), asCALL_CDECL);
					eng->RegisterGlobalFunction("int LayoutMenuPreset(int)",
					                            asFUNCTION(ScriptLayoutMenuPreset), asCALL_CDECL);
					eng->RegisterGlobalFunction("string LayoutMenuCaption(int)",
					                            asFUNCTION(ScriptLayoutMenuCaption), asCALL_CDECL);
					eng->SetDefaultNamespace("");
				}
			};
			PadScriptRegistrar padScriptRegistrar;
		} // namespace

		GamepadInput::~GamepadInput() {
			for (SDL_GameController *pad : pads)
				SDL_GameControllerClose(pad);
			for (SDL_Joystick *joy : joysticks)
				SDL_JoystickClose(joy);
		}

		namespace {
			std::string GuidText(SDL_JoystickGUID guid) {
				char text[64];
				SDL_JoystickGetGUIDString(guid, text, sizeof text);
				std::string out(text);
				for (char &c : out)
					c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
				return out;
			}

			void LogJoystick(int deviceIndex) {
				SDL_Joystick *joy = SDL_JoystickOpen(deviceIndex);
				const char *name = joy ? SDL_JoystickName(joy) : SDL_JoystickNameForIndex(deviceIndex);
				SPLog("SDL joystick %d '%s' guid %s instance %d buttons %d axes %d hats %d "
				      "gamecontroller %s",
				      deviceIndex, name != nullptr ? name : "(null)",
				      GuidText(SDL_JoystickGetDeviceGUID(deviceIndex)).c_str(),
				      joy ? static_cast<int>(SDL_JoystickInstanceID(joy)) : -1,
				      joy ? SDL_JoystickNumButtons(joy) : -1, joy ? SDL_JoystickNumAxes(joy) : -1,
				      joy ? SDL_JoystickNumHats(joy) : -1,
				      SDL_IsGameController(deviceIndex) == SDL_TRUE ? "yes" : "no");
				if (joy)
					SDL_JoystickClose(joy);
			}
		} // namespace

		void GamepadInput::OpenAll() {
			SDL_GameControllerEventState(SDL_ENABLE);
			SDL_JoystickEventState(SDL_ENABLE);
			int count = SDL_NumJoysticks();
			SPLog("SDL reports %d joystick(s)", count);
			std::vector<ControllerCandidate> candidates;
			candidates.reserve(static_cast<std::size_t>(count));
			for (int i = 0; i < count; ++i) {
				LogJoystick(i);
				ControllerCandidate candidate;
				candidate.guid = GuidText(SDL_JoystickGetDeviceGUID(i));
				candidate.gameController = SDL_IsGameController(i) == SDL_TRUE;
				candidates.push_back(candidate);
			}
			// Elite (045e:0b00) before Series (045e:0b12), then the first other pad.
			int chosen = ChooseControllerIndex(candidates);
			if (chosen < 0) {
				SPLog("No GameController to use");
				return;
			}
			OpenIndex(chosen);
			const char *name = SDL_JoystickNameForIndex(chosen);
			SPLog("Using controller '%s' device %d instance %d guid %s. Other pads stay closed.",
			      name != nullptr ? name : "(null)", chosen,
			      static_cast<int>(SDL_JoystickGetDeviceInstanceID(chosen)),
			      candidates[static_cast<std::size_t>(chosen)].guid.c_str());
		}

		void GamepadInput::OpenIndex(int deviceIndex) {
			SDL_JoystickID instance = SDL_JoystickGetDeviceInstanceID(deviceIndex);
			for (SDL_GameController *pad : pads) {
				SDL_Joystick *joy = SDL_GameControllerGetJoystick(pad);
				if (joy && SDL_JoystickInstanceID(joy) == instance)
					return;
			}
			if (!pads.empty()) {
				const char *name = SDL_JoystickNameForIndex(deviceIndex);
				SPLog("Not opening '%s' device %d; a controller is already in use",
				      name != nullptr ? name : "(null)", deviceIndex);
				return;
			}
			for (SDL_Joystick *joy : joysticks) {
				if (SDL_JoystickInstanceID(joy) == instance)
					return;
			}
			if (!SDL_IsGameController(deviceIndex)) {
				SDL_Joystick *joy = SDL_JoystickOpen(deviceIndex);
				if (!joy) {
					SPLog("SDL_JoystickOpen(%d) failed: %s", deviceIndex, SDL_GetError());
					return;
				}
				SPLog("Joystick opened (not a GameController): '%s' (instance %d, buttons %d, "
				      "axes %d, hats %d)",
				      SDL_JoystickName(joy), SDL_JoystickInstanceID(joy), SDL_JoystickNumButtons(joy),
				      SDL_JoystickNumAxes(joy), SDL_JoystickNumHats(joy));
				joysticks.push_back(joy);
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
			g_openGamepads++;
			sensor = GyroSample{};
			gyroFilter = GyroFilter{};
			sensorMs = 0;
			gyroToggle = false;
			adsHeld = false;
			ratchetHeld = false;
			EnableSensors(pad);
			debugText = std::string("Controller: ") + SDL_GameControllerName(pad);
			g_padDebugText = debugText;
		}

		void GamepadInput::EnableSensors(SDL_GameController *pad) {
#if SDL_VERSION_ATLEAST(2, 0, 14)
			bool gyro = SDL_GameControllerHasSensor(pad, SDL_SENSOR_GYRO) == SDL_TRUE;
			bool accel = SDL_GameControllerHasSensor(pad, SDL_SENSOR_ACCEL) == SDL_TRUE;
			if (gyro)
				SDL_GameControllerSetSensorEnabled(pad, SDL_SENSOR_GYRO, SDL_TRUE);
			if (accel)
				SDL_GameControllerSetSensorEnabled(pad, SDL_SENSOR_ACCEL, SDL_TRUE);
			float rate = 0.f;
			if (gyro)
				rate = SDL_GameControllerGetSensorDataRate(pad, SDL_SENSOR_GYRO);
			const char *name = SDL_GameControllerName(pad);
			unsigned vid = SDL_GameControllerGetVendor(pad);
			unsigned pid = SDL_GameControllerGetProduct(pad);
			// The Linux joystick backend registers a gyro it found on a second
			// evdev node with rate 0 (SDL_sysjoystick.c). That is "rate unknown",
			// not a dead sensor. The PS5 HIDAPI path reports 250 or 1000.
			if (gyro && !(rate > 0.f))
				SPLog("Gyro sensor: present (%s, %04x:%04x, rate unknown)",
				      name != nullptr ? name : "unknown", vid, pid);
			else
				SPLog("Gyro sensor: %s (%s, %04x:%04x, %.0f Hz)", gyro ? "present" : "absent",
				      name != nullptr ? name : "unknown", vid, pid, rate);
#else
			(void)pad;
			SPLog("Controller sensors: gyro no, accel no");
#endif
		}

		void GamepadInput::CloseJoystick(Sint32 instanceId) {
			for (auto it = joysticks.begin(); it != joysticks.end(); ++it) {
				if (SDL_JoystickInstanceID(*it) == instanceId) {
					SPLog("Joystick closed: '%s'", SDL_JoystickName(*it));
					SDL_JoystickClose(*it);
					joysticks.erase(it);
					break;
				}
			}
		}

		void GamepadInput::CloseInstance(Sint32 instanceId) {
			for (auto it = pads.begin(); it != pads.end(); ++it) {
				SDL_Joystick *joy = SDL_GameControllerGetJoystick(*it);
				if (joy && SDL_JoystickInstanceID(joy) == instanceId) {
					SPLog("Gamepad closed: '%s'", SDL_GameControllerName(*it));
					SDL_GameControllerClose(*it);
					pads.erase(it);
					if (g_openGamepads > 0)
						g_openGamepads--;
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

		bool GamepadInput::SpecMatches(const std::string &spec, const std::string &token) {
			return PadSpecMatches(spec, token);
		}

		bool GamepadInput::SpecHasToken(const std::string &spec, const std::string &token) {
			return PadSpecHasToken(spec, token);
		}

		std::string GamepadInput::InputForKeySetting(const std::string &setting) {
			if (EqualsIgnoringCase(setting, "space") || EqualsIgnoringCase(setting, "spacebar") ||
			    EqualsIgnoringCase(setting, "spacekey"))
				return " ";
			return setting;
		}

		void GamepadInput::PressActionKey(View &view, const std::string &key, bool down) {
			if (key.empty())
				return;
			view.KeyEvent(key, down);
			if (down) {
				heldKeys.push_back(key);
			} else {
				for (auto it = heldKeys.begin(); it != heldKeys.end(); ++it) {
					if (*it == key) {
						heldKeys.erase(it);
						break;
					}
				}
			}
		}

		void GamepadInput::ReleaseHeld(View &view) {
			for (const std::string &key : heldKeys)
				view.KeyEvent(key, false);
			heldKeys.clear();
			leftTrigger = false;
			rightTrigger = false;
			moveNegX = movePosX = moveNegY = movePosY = false;
			adsHeld = false;
			ratchetHeld = false;
		}

		void GamepadInput::DispatchToken(View &view, const std::string &token, bool down) {
			// A role-bearing button is that role and not also its raw paddle index.
			std::string event = token;
			if (SDL_GameController *pad = Active())
				event = EventTokenForButton(SDL_GameControllerGetVendor(pad),
				                            SDL_GameControllerGetProduct(pad), token);
			auto hit = [&](const std::string &spec) { return SpecMatches(spec, event); };
			auto fire = [&](spades::Settings::ItemHandle &pad, spades::Settings::ItemHandle &key) {
				if (hit((std::string)pad))
					PressActionKey(view, InputForKeySetting((std::string)key), down);
			};
			fire(cg_padAttack, cg_keyAttack);
			fire(cg_padAltAttack, cg_keyAltAttack);
			fire(cg_padJump, cg_keyJump);
			fire(cg_padCrouch, cg_keyCrouch);
			fire(cg_padSprint, cg_keySprint);
			fire(cg_padReload, cg_keyReloadWeapon);
			fire(cg_padToolSpade, cg_keyToolSpade);
			fire(cg_padToolBlock, cg_keyToolBlock);
			fire(cg_padToolWeapon, cg_keyToolWeapon);
			fire(cg_padToolGrenade, cg_keyToolGrenade);
			fire(cg_padPaletteLeft, cg_keyPaletteLeft);
			fire(cg_padPaletteRight, cg_keyPaletteRight);
			fire(cg_padPalettePrev, cg_keyPaletteLeft);
			fire(cg_padPaletteNext, cg_keyPaletteRight);
			fire(cg_padLimbo, cg_keyLimbo);
			fire(cg_padScoreboard, cg_keyScoreboard);
			fire(cg_padToggleStats, cg_keyToggleStats);
			if (SpecHasToken((std::string)cg_padToolNext, event) && down)
				view.KeyEvent("PadToolNext", true);
			if (SpecHasToken((std::string)cg_padToolPrev, event) && down)
				view.KeyEvent("PadToolPrev", true);
			if (SpecHasToken((std::string)cg_padMenu, event) && down)
				view.KeyEvent("Escape", true);
			fire(cg_padMisc1, cg_keyToggleStats);
			if (hit((std::string)cg_padAltAttack))
				adsHeld = down;
			if (hit((std::string)cg_padGyro)) {
				int mode = (int)cg_gyroMode;
				if (mode == static_cast<int>(GyroMode::Ratchet))
					ratchetHeld = down;
				if (mode == static_cast<int>(GyroMode::Toggle) && down)
					gyroToggle = !gyroToggle;
			}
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

		void GamepadInput::ApplyStickLook(View &view, float dt, float rx, float ry) {
			float dead = (float)cg_gamepadDeadzone;
			if (dead < 0.f)
				dead = 0.f;
			if (dead > 0.9f)
				dead = 0.9f;
			float exponent = (float)cg_gamepadAimExponent;
			if (exponent < 0.2f)
				exponent = 1.f;
			auto shape = [&](float v) {
				float mag = std::fabs(v);
				if (mag <= dead)
					return 0.f;
				float sign = v < 0.f ? -1.f : 1.f;
				float scaled = (mag - dead) / (1.f - dead);
				return sign * std::pow(scaled, exponent);
			};
			float yawBefore = 0.f;
			float pitchBefore = 0.f;
			float yawAfter = 0.f;
			float pitchAfter = 0.f;
			bool haveView = view.CopyViewAngles(yawBefore, pitchBefore);
			float sens = (float)cg_gamepadSensitivity;
			if (sens < 0.05f)
				sens = 1.f;
			bool flick = (int)cg_flickStick != 0;
			float flickYaw = 0.f;
			if (!flick) {
				float aimX = shape(rx);
				float aimY = shape(ry);
				if (aimX != 0.f || aimY != 0.f)
					view.MouseEvent(aimX * 900.f * sens * dt, aimY * 900.f * sens * dt);
			} else {
				// SDL Y is down. The flick-stick article's Y is forward.
				float flickTime = (float)cg_flickTime;
				float flickGate = (float)cg_flickThreshold;
				if (flickGate < 0.1f)
					flickGate = 0.1f;
				if (flickGate > 0.99f)
					flickGate = 0.99f;
				flickYaw = FlickStickStep(flickStick, rx, -ry, dt, flickTime, flickGate);
				// The article's right-flick is negative. Look-right in this game is positive.
				if (flickYaw != 0.f)
					view.LookRadians(-flickYaw, 0.f, false);
			}
			float lookDt = dt;
			if (lookDt > 0.05f)
				lookDt = 0.05f;
			GyroSample sample = sensor;
			if (sensorMs == 0 || SDL_GetTicks() - sensorMs > 150)
				sample.hasGyro = false;
			GyroConfig gyro;
			int mode = (int)cg_gyroMode;
			if (mode < 0 || mode > static_cast<int>(GyroMode::Ratchet))
				mode = 0;
			gyro.mode = static_cast<GyroMode>(mode);
			gyro.space = (int)cg_gyroSpace != 0 ? GyroSpace::Player : GyroSpace::Local;
			gyro.sensitivity = (float)cg_gyroSensitivity;
			gyro.deadzone = (float)cg_gyroDeadzone;
			gyro.smooth = (float)cg_gyroSmooth;
			gyro.invertYaw = (int)cg_gyroInvertYaw != 0;
			gyro.invertPitch = (int)cg_gyroInvertPitch != 0;
			// Sample the trigger before the step. The edge below runs later in
			// this frame, so a latched adsHeld would miss the press frame.
			bool triggerDown = false;
			if (SDL_GameController *pad = Active())
				triggerDown = AxisValue(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 0.45f;
			bool altIsTrigger = SpecHasToken((std::string)cg_padAltAttack, "LeftTrigger");
			gyro.adsHeld = GyroAdsHeld(altIsTrigger, triggerDown, adsHeld);
			gyro.ratchetHeld = ratchetHeld;
			gyro.toggledOn = gyroToggle;
			// Sensitivity 1 keeps the view's yaw rate equal to the sensor's, in radians.
			AimPixels look = GyroAimStep(sample, gyro, gyroFilter, lookDt, 1.f);
			if (look.x != 0.f || look.y != 0.f)
				view.LookRadians(look.x, look.y, true);
			if (!view.CopyViewAngles(yawAfter, pitchAfter))
				haveView = false;
			// Once a second while gyro or the flick stick is enabled. raw is the
			// last sensor payload, in deg/s, even when it is too old to apply.
			// flick angle is the latched flick, so it stays put while the stick is held.
			// flick yaw is the turn consumed this frame. player yaw is the view after it.
			static Uint32 lastAimLog = 0;
			Uint32 nowMs = SDL_GetTicks();
			bool fresh = sensorMs != 0 && nowMs - sensorMs <= 150;
			if ((mode != 0 || flick) && (lastAimLog == 0 || nowMs - lastAimLog >= 1000)) {
				lastAimLog = nowMs;
				const float toDeg = 57.2957795f;
				float flickDeg = flick ? flickStick.size * toDeg : 0.f;
				SPLog("Gyro aim: raw %.1f %.1f %.1f deg/s, applied yaw %.4f pitch %.4f rad, "
				      "flick yaw %.4f rad, layout %d, flick %s, flick angle %.1f deg, ads %d, "
				      "fresh %d, view %d, player yaw %.4f -> %.4f pitch %.4f -> %.4f rad",
				      sensor.gyro[0] * toDeg, sensor.gyro[1] * toDeg, sensor.gyro[2] * toDeg,
				      look.x, look.y, -flickYaw, (int)cg_controlLayout, flick ? "on" : "off",
				      flickDeg, gyro.adsHeld ? 1 : 0, fresh ? 1 : 0, haveView ? 1 : 0, yawBefore,
				      yawAfter, pitchBefore, pitchAfter);
			}
		}

		void GamepadInput::PollGame(View &view, float dt) {
			SDL_GameController *pad = Active();
			if (!pad)
				return;
			float dead = (float)cg_gamepadDeadzone;
			if (dead < 0.f)
				dead = 0.f;
			if (dead > 0.9f)
				dead = 0.9f;
			float exponent = (float)cg_gamepadAimExponent;
			if (exponent < 0.2f)
				exponent = 1.f;
			auto shape = [&](float v) {
				float mag = std::fabs(v);
				if (mag <= dead)
					return 0.f;
				float sign = v < 0.f ? -1.f : 1.f;
				float scaled = (mag - dead) / (1.f - dead);
				return sign * std::pow(scaled, exponent);
			};
			bool swap = (int)cg_gamepadSwapSticks != 0;
			float lx = AxisValue(pad, swap ? SDL_CONTROLLER_AXIS_RIGHTX : SDL_CONTROLLER_AXIS_LEFTX);
			float ly = AxisValue(pad, swap ? SDL_CONTROLLER_AXIS_RIGHTY : SDL_CONTROLLER_AXIS_LEFTY);
			float rx = AxisValue(pad, swap ? SDL_CONTROLLER_AXIS_LEFTX : SDL_CONTROLLER_AXIS_RIGHTX);
			float ry = AxisValue(pad, swap ? SDL_CONTROLLER_AXIS_LEFTY : SDL_CONTROLLER_AXIS_RIGHTY);
			if (!g_padBindCapture)
				ApplyStickLook(view, dt, rx, ry);

			auto digital = [&](float axis, const std::string &negKey, const std::string &posKey,
			                   bool &neg, bool &pos) {
				float shaped = shape(axis);
				bool wantNeg = shaped < -0.35f;
				bool wantPos = shaped > 0.35f;
				if (wantNeg != neg) {
					PressActionKey(view, negKey, wantNeg);
					neg = wantNeg;
				}
				if (wantPos != pos) {
					PressActionKey(view, posKey, wantPos);
					pos = wantPos;
				}
			};
			if (!g_padBindCapture) {
				digital(lx, InputForKeySetting((std::string)cg_keyMoveLeft),
				        InputForKeySetting((std::string)cg_keyMoveRight), moveNegX, movePosX);
				// Positive left-stick Y is down, which is backward.
				digital(ly, InputForKeySetting((std::string)cg_keyMoveForward),
				        InputForKeySetting((std::string)cg_keyMoveBackward), moveNegY, movePosY);
			}

			auto trigger = [&](SDL_GameControllerAxis axis, const char *token, bool &was) {
				bool now = AxisValue(pad, axis) > 0.45f;
				if (now == was)
					return;
				was = now;
				if (g_padBindCapture) {
					if (now)
						view.KeyEvent(std::string("PadBtn:") + token, true);
				} else {
					DispatchToken(view, token, now);
				}
			};
			trigger(SDL_CONTROLLER_AXIS_TRIGGERLEFT, "LeftTrigger", leftTrigger);
			trigger(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, "RightTrigger", rightTrigger);
		}

		void GamepadInput::HandleEvent(const SDL_Event &event, View &view) {
			if (event.type == SDL_CONTROLLERDEVICEADDED || event.type == SDL_JOYDEVICEADDED) {
				int index = event.type == SDL_CONTROLLERDEVICEADDED ? event.cdevice.which
				                                                    : event.jdevice.which;
				OpenIndex(index);
				return;
			}
			if (event.type == SDL_CONTROLLERDEVICEREMOVED) {
				CloseInstance(event.cdevice.which);
				return;
			}
			if (event.type == SDL_JOYDEVICEREMOVED) {
				CloseInstance(event.jdevice.which);
				CloseJoystick(event.jdevice.which);
				return;
			}
#if SDL_VERSION_ATLEAST(2, 0, 14)
			if (event.type == SDL_CONTROLLERSENSORUPDATE) {
				// which < 0 is the offline tour's synthetic event. A real pad still
				// has to match the open controller.
				bool synthetic = acceptSynthetic && event.csensor.which < 0;
				if (!synthetic) {
					SDL_GameController *pad = Active();
					SDL_Joystick *joy = pad ? SDL_GameControllerGetJoystick(pad) : nullptr;
					if (!joy || SDL_JoystickInstanceID(joy) != event.csensor.which)
						return;
				}
				float *dest = nullptr;
				if (event.csensor.sensor == SDL_SENSOR_GYRO) {
					dest = sensor.gyro;
					sensor.hasGyro = true;
				} else if (event.csensor.sensor == SDL_SENSOR_ACCEL) {
					dest = sensor.accel;
					sensor.hasAccel = true;
				}
				if (!dest)
					return;
				dest[0] = event.csensor.data[0];
				dest[1] = event.csensor.data[1];
				dest[2] = event.csensor.data[2];
				sensorMs = SDL_GetTicks();
				return;
			}
#endif
			if (event.type == SDL_JOYAXISMOTION || event.type == SDL_JOYHATMOTION) {
				const char *name = nullptr;
				SDL_JoystickID instance = event.type == SDL_JOYAXISMOTION ? event.jaxis.which
				                                                          : event.jhat.which;
				if (SDL_GameController *pad = SDL_GameControllerFromInstanceID(instance))
					name = SDL_GameControllerName(pad);
				else if (SDL_Joystick *joy = SDL_JoystickFromInstanceID(instance))
					name = SDL_JoystickName(joy);
				if (!name)
					name = "(unknown)";
				if (event.type == SDL_JOYAXISMOTION)
					SPLog("Gamepad '%s' raw axis %d = %d (instance %d)", name, event.jaxis.axis,
					      event.jaxis.value, event.jaxis.which);
				else
					SPLog("Gamepad '%s' raw hat %d = %d (instance %d)", name, event.jhat.hat,
					      event.jhat.value, event.jhat.which);
				return;
			}
			if (event.type == SDL_JOYBUTTONDOWN || event.type == SDL_JOYBUTTONUP) {
				bool down = event.type == SDL_JOYBUTTONDOWN;
				SDL_GameController *pad = SDL_GameControllerFromInstanceID(event.jbutton.which);
				bool mapped = false;
				if (pad) {
					int maxButton = SDL_CONTROLLER_BUTTON_MAX;
					for (int i = 0; i < maxButton; ++i) {
						SDL_GameControllerButtonBind bind = SDL_GameControllerGetBindForButton(
						  pad, (SDL_GameControllerButton)i);
						if (bind.bindType == SDL_CONTROLLER_BINDTYPE_BUTTON &&
						    bind.value.button == event.jbutton.button)
							mapped = true;
					}
				}
				std::string token = "Joy" + std::to_string(event.jbutton.button);
				const char *name = nullptr;
				if (pad)
					name = SDL_GameControllerName(pad);
				else if (SDL_Joystick *joy = SDL_JoystickFromInstanceID(event.jbutton.which))
					name = SDL_JoystickName(joy);
				if (!name)
					name = "(unknown)";
				SPLog("Gamepad '%s' raw joy button %d %s%s", name, event.jbutton.button,
				      down ? "down" : "up",
				      mapped ? "" : " (not in the GameController mapping)");
				if (mapped)
					return;
				debugText = std::string("Controller: ") + name + "\nLast raw joy button: " + token +
				            " " + (down ? "down" : "up");
				g_padDebugText = debugText;
				if (g_padBindCapture) {
					if (down)
						view.KeyEvent("PadBtn:" + token, true);
					return;
				}
				if (view.NeedsAbsoluteMouseCoordinate()) {
					const char *action = nullptr;
					switch (event.jbutton.button) {
						case 0: action = "PadAccept"; break;
						case 1: action = "PadBack"; break;
						case 2: action = "PadAccept"; break;
						case 3: action = "PadBack"; break;
						case 4: action = "PadPageUp"; break;
						case 5: action = "PadPageDown"; break;
						case 6: action = "PadBack"; break;
						case 7: action = "PadBack"; break;
						case 9: action = "PadAccept"; break;
						case 10: action = "PadBack"; break;
						default: break;
					}
					SPLog("Menu gamepad raw joy button %d %s -> %s", event.jbutton.button,
					      down ? "down" : "up", action != nullptr ? action : "none");
					if (down && action != nullptr)
						view.KeyEvent(action, true);
					return;
				}
				DispatchToken(view, token, down);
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
			int joyIndex = -1;
			if (pad) {
				SDL_GameControllerButtonBind bind = SDL_GameControllerGetBindForButton(
				  pad, (SDL_GameControllerButton)event.cbutton.button);
				if (bind.bindType == SDL_CONTROLLER_BINDTYPE_BUTTON)
					joyIndex = bind.value.button;
			}
			const char *roleName = nullptr;
			if (pad)
				roleName = RearRoleToken(RearRoleForButton(SDL_GameControllerGetVendor(pad),
				                                           SDL_GameControllerGetProduct(pad),
				                                           event.cbutton.button));
			SPLog("Gamepad '%s' button %s role %s (sdl %d, joy %d) %s", name, token,
			      roleName != nullptr ? roleName : "-", event.cbutton.button, joyIndex,
			      down ? "down" : "up");
			debugText = std::string("Controller: ") + name + "\nLast button: " +
			            (roleName != nullptr ? roleName : token) + " (sdl " +
			            std::to_string(event.cbutton.button) + ", joy " + std::to_string(joyIndex) +
			            ") " + (down ? "down" : "up");
			g_padDebugText = debugText;

			if (g_padBindCapture) {
				if (down && std::string(token) == "Start") {
					view.KeyEvent("PadCancel", true);
					return;
				}
				if (down)
					view.KeyEvent(std::string("PadBtn:") + (roleName != nullptr ? roleName : token),
					              true);
				return;
			}

			if (view.NeedsAbsoluteMouseCoordinate()) {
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
					case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: action = "PadPageUp"; break;
					case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: action = "PadPageDown"; break;
					default: break;
				}
				SPLog("Menu gamepad button %s (sdl %d) %s -> %s", token, event.cbutton.button,
				      down ? "down" : "up", action != nullptr ? action : "none");
				if (down && action != nullptr)
					view.KeyEvent(action, true);
				return;
			}

			DispatchToken(view, token, down);
		}

		void GamepadInput::RunLookProbe(View &view) {
			if (UiTourMode() != "world" || lookProbeStep >= 5)
				return;
			if (lookProbeStep < 0) {
				if (TourPhase() != 3 || view.NeedsAbsoluteMouseCoordinate())
					return;
				if (!view.CopyViewAngles(probeYaw0, probePitch0))
					return;
				probeSavedMode = (int)cg_gyroMode;
				probeSavedSpace = (int)cg_gyroSpace;
				probeSavedFlick = (int)cg_flickStick;
				probeSavedSmooth = (float)cg_gyroSmooth;
				probeSavedDead = (float)cg_gyroDeadzone;
				// Local axes, no smoothing, so the synthetic yaw is the sensor rate times dt
				// plus the flick. The device's own settings are put back afterwards.
				cg_gyroMode = 1;
				cg_gyroSpace = 0;
				cg_flickStick = 1;
				cg_gyroSmooth = 0.f;
				cg_gyroDeadzone = 0.f;
				SetLookProbeBusy(true);
				RequestUiShot("world-before-gyro");
				lookProbeStep = 0;
				return;
			}
			const int applyFrames = 3;
			if (lookProbeStep < applyFrames) {
#if SDL_VERSION_ATLEAST(2, 0, 14)
				SDL_Event ev;
				std::memset(&ev, 0, sizeof(ev));
				ev.type = SDL_CONTROLLERSENSORUPDATE;
				ev.csensor.which = -1;
				ev.csensor.sensor = SDL_SENSOR_GYRO;
				ev.csensor.data[1] = 1.f;
				acceptSynthetic = true;
				HandleEvent(ev, view);
				acceptSynthetic = false;
#else
				sensor.hasGyro = true;
				sensor.gyro[0] = 0.f;
				sensor.gyro[1] = 1.f;
				sensor.gyro[2] = 0.f;
				sensorMs = SDL_GetTicks();
#endif
				// Full right. The flick article's angle for that stick is -pi/2, and the
				// game negates it, so the player yaws right by a quarter turn.
				ApplyStickLook(view, 0.05f, 1.f, 0.f);
				lookProbeStep++;
				return;
			}
			if (lookProbeStep == applyFrames) {
				bool haveView = view.CopyViewAngles(probeYaw1, probePitch1);
				float dy = probeYaw1 - probeYaw0;
				const float pi = 3.14159265f;
				while (dy > pi)
					dy -= pi * 2.f;
				while (dy < -pi)
					dy += pi * 2.f;
				cg_gyroMode = probeSavedMode;
				cg_gyroSpace = probeSavedSpace;
				cg_flickStick = probeSavedFlick;
				cg_gyroSmooth = probeSavedSmooth;
				cg_gyroDeadzone = probeSavedDead;
				// Stay on this frame until the shot is captured. The tour's next
				// picture would replace a shot that has not been written yet.
				RequestUiShot("world-after-gyro");
				lookProbeStep = applyFrames + 1;
				if (!haveView || std::fabs(dy) < 0.5f) {
					SPRaise("Look probe failed: player yaw %.4f -> %.4f (delta %.4f, view %d)",
					        probeYaw0, probeYaw1, dy, haveView ? 1 : 0);
				}
				SPLog("Look probe passed: yaw %.4f -> %.4f pitch %.4f -> %.4f", probeYaw0,
				      probeYaw1, probePitch0, probePitch1);
				return;
			}
			SetLookProbeBusy(false);
			lookProbeStep = 5;
		}

		void GamepadInput::Update(View &view, float dt) {
			RunLookProbe(view);
			bool menu = view.NeedsAbsoluteMouseCoordinate() || g_padBindCapture;
			if (menu && !wasMenu)
				ReleaseHeld(view);
			wasMenu = menu;
			if (g_padBindCapture) {
				PollGame(view, 0.f);
				return;
			}
			if (view.NeedsAbsoluteMouseCoordinate())
				PollMenu(view, dt);
			else
				PollGame(view, dt);
		}
	} // namespace gui
} // namespace spades
