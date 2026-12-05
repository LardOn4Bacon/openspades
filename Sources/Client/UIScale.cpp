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

#include <Core/Debug.h>
#include <Core/Settings.h>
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
			float ScriptScale() { return UIScale(); }
			float ScriptPx(float designPixels) { return UIPx(designPixels); }
			void ScriptNotePointer(bool drawn) { NoteUIPointer(drawn); }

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
					eng->SetDefaultNamespace("");
				}
			};
			UIScaleScriptRegistrar uiScaleScriptRegistrar;
		} // namespace
	} // namespace client
} // namespace spades
