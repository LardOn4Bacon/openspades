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

#include "UIScale.h"

#include <cstdlib>
#include <cstring>
#include <set>
#include <sstream>

#include <Core/Debug.h>
#include <Core/Settings.h>
#include <Gui/GamepadInput.h>
#include <ScriptBindings/ScriptManager.h>

// One factor for fonts, rows, buttons, the server browser, limbo, and the
// pause menu. 2 fits a 7-inch 1920x1080 panel: the old 16px GUI font becomes
// 32px, and the 750px server list stays inside the frame.
DEFINE_SPADES_SETTING(cg_uiScale, "2");

namespace spades {
	namespace client {
		float UIScale() {
			float scale = (float)cg_uiScale;
			if (scale < 1.f)
				scale = 1.f;
			if (scale > 3.f)
				scale = 3.f;
			return scale;
		}

		float UIPx(float designPixels) { return designPixels * UIScale(); }

		namespace {
			bool g_realMouseMoved = false;
		}

		void ResetRealMouseMove() { g_realMouseMoved = false; }

		void NoteRealMouseMove() { g_realMouseMoved = true; }

		bool RealMouseMoved() { return g_realMouseMoved; }

		void NoteUIPointer(bool drawn) {
			static int last = -1;
			int now = drawn ? 1 : 0;
			if (now == last)
				return;
			last = now;
			if (drawn && !g_realMouseMoved)
				SPLog("UI pointer drawn before mouse move");
			else if (!drawn)
				SPLog("UI pointer hidden");
			else
				SPLog("UI pointer drawn");
		}

		namespace {
			bool EnvSet(const char *name) {
				const char *value = std::getenv(name);
				return value != nullptr && value[0] != '\0';
			}

			bool EnvIs(const char *name, const char *expect) {
				const char *value = std::getenv(name);
				return value != nullptr && std::strcmp(value, expect) == 0;
			}

			std::string TrimToken(std::string token) {
				std::size_t start = 0;
				while (start < token.size() &&
				       (token[start] == ' ' || token[start] == '\t'))
					start++;
				std::size_t end = token.size();
				while (end > start && (token[end - 1] == ' ' || token[end - 1] == '\t'))
					end--;
				return token.substr(start, end - start);
			}

			std::string ShortPadToken(const std::string &token) {
				if (token == "RightTrigger")
					return "RT";
				if (token == "LeftTrigger")
					return "LT";
				if (token == "LeftStick")
					return "L3";
				if (token == "RightStick")
					return "R3";
				if (token == "LeftShoulder")
					return "LB";
				if (token == "RightShoulder")
					return "RB";
				if (token == "DPadUp")
					return "D-pad up";
				if (token == "DPadDown")
					return "D-pad down";
				if (token == "DPadLeft")
					return "D-pad left";
				if (token == "DPadRight")
					return "D-pad right";
				if (token == "Paddle1" || token == "RightRear")
					return "Paddle 1";
				if (token == "Paddle2" || token == "LeftRear")
					return "Paddle 2";
				if (token == "Paddle3")
					return "Paddle 3";
				if (token == "Paddle4")
					return "Paddle 4";
				if (token == "Back")
					return "View";
				return token;
			}
		} // namespace

		bool GamepadUiActive() {
			if (EnvSet("OPENSPADES_UI_TOUR"))
				return true;
			return gui::AnyGamepadOpen();
		}

		bool KeyboardHintsHidden() {
			return GamepadUiActive() && !EnvIs("OPENSPADES_UI_KEY_HINTS", "1");
		}

		void NoteGamepadUi() {
			static int logged = -1;
			bool active = GamepadUiActive();
			int now = !active ? 0 : (KeyboardHintsHidden() ? 2 : 1);
			if (now == logged)
				return;
			logged = now;
			if (!active)
				return;
			SPLog("UI gamepad active: yes");
			SPLog("UI keyboard hints: %s", KeyboardHintsHidden() ? "hidden" : "shown");
		}

		bool PaintKeyboardHint(const std::string &text) {
			NoteGamepadUi();
			if (text.empty() || KeyboardHintsHidden())
				return false;
			if (GamepadUiActive()) {
				static std::set<std::string> seen;
				if (seen.insert(text).second)
					SPLog("UI keyboard hint: %s", text.c_str());
			}
			return true;
		}

		std::string PadMarkSetting(const std::string &padSetting) {
			Settings::ItemHandle handle(padSetting, nullptr);
			std::string spec = static_cast<std::string>(handle);
			std::string out;
			std::stringstream stream(spec);
			std::string token;
			while (std::getline(stream, token, ',')) {
				token = TrimToken(token);
				if (token.empty())
					continue;
				if (!out.empty())
					out += " / ";
				out += ShortPadToken(token);
			}
			return out;
		}

		std::string PadMarkForKeySetting(const std::string &keySetting) {
			if (keySetting == "cg_keyMoveForward" || keySetting == "cg_keyMoveBackward" ||
			    keySetting == "cg_keyMoveLeft" || keySetting == "cg_keyMoveRight")
				return "Left stick";
			const char *pad = nullptr;
			if (keySetting == "cg_keyAttack")
				pad = "cg_padAttack";
			else if (keySetting == "cg_keyAltAttack")
				pad = "cg_padAltAttack";
			else if (keySetting == "cg_keyReloadWeapon")
				pad = "cg_padReload";
			else if (keySetting == "cg_keyJump")
				pad = "cg_padJump";
			else if (keySetting == "cg_keyCrouch")
				pad = "cg_padCrouch";
			else if (keySetting == "cg_keySprint")
				pad = "cg_padSprint";
			else if (keySetting == "cg_keyToolSpade")
				pad = "cg_padToolSpade";
			else if (keySetting == "cg_keyToolBlock")
				pad = "cg_padToolBlock";
			else if (keySetting == "cg_keyToolWeapon")
				pad = "cg_padToolWeapon";
			else if (keySetting == "cg_keyToolGrenade")
				pad = "cg_padToolGrenade";
			else if (keySetting == "cg_keyPaletteLeft")
				pad = "cg_padPaletteLeft";
			else if (keySetting == "cg_keyPaletteRight")
				pad = "cg_padPaletteRight";
			else if (keySetting == "cg_keyPaletteUp")
				pad = "cg_padPalettePrev";
			else if (keySetting == "cg_keyPaletteDown")
				pad = "cg_padPaletteNext";
			else if (keySetting == "cg_keyLimbo")
				pad = "cg_padLimbo";
			else if (keySetting == "cg_keyScoreboard")
				pad = "cg_padScoreboard";
			else if (keySetting == "cg_keyToggleStats")
				pad = "cg_padToggleStats";
			if (pad == nullptr)
				return "";
			return PadMarkSetting(pad);
		}

		namespace {
			float ScriptScale() { return UIScale(); }
			float ScriptPx(float designPixels) { return UIPx(designPixels); }
			void ScriptNotePointer(bool drawn) { NoteUIPointer(drawn); }
			bool ScriptHidden() { return KeyboardHintsHidden(); }
			void ScriptNoteGamepad() { NoteGamepadUi(); }
			bool ScriptPaintHint(const std::string &text) { return PaintKeyboardHint(text); }
			std::string ScriptPadMark(const std::string &name) { return PadMarkForKeySetting(name); }

			class UIScaleScriptRegistrar : public ScriptObjectRegistrar {
			public:
				UIScaleScriptRegistrar() : ScriptObjectRegistrar("UIScale") {}
				void Register(ScriptManager *manager, Phase phase) override {
					if (phase != PhaseGlobalFunction)
						return;
					auto *eng = manager->GetEngine();
					eng->SetDefaultNamespace("spades");
					int r = eng->RegisterGlobalFunction("float UiScale()", asFUNCTION(ScriptScale),
					                                    asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction("float UiPx(float)", asFUNCTION(ScriptPx),
					                                asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction("void NoteUIPointer(bool)",
					                                asFUNCTION(ScriptNotePointer), asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction("bool KeyboardHintsHidden()",
					                                asFUNCTION(ScriptHidden), asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction("void NoteGamepadUi()",
					                                asFUNCTION(ScriptNoteGamepad), asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction("bool PaintKeyboardHint(const string &in)",
					                                asFUNCTION(ScriptPaintHint), asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction(
					  "string PadMarkForKeySetting(const string &in)", asFUNCTION(ScriptPadMark),
					  asCALL_CDECL);
					manager->CheckError(r);
					eng->SetDefaultNamespace("");
				}
			};
			UIScaleScriptRegistrar uiScaleScriptRegistrar;
		} // namespace
	} // namespace client
} // namespace spades
