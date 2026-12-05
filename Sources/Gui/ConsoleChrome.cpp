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

#include "ConsoleChrome.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

#include <Core/Bitmap.h>
#include <Core/Debug.h>
#include <Core/Exception.h>
#include <Core/IBitmapCodec.h>
#include <Core/StdStream.h>
#include <Client/IFont.h>
#include <Client/IImage.h>
#include <Client/IRenderer.h>
#include <Client/UIScale.h>
#include <ScriptBindings/ScriptManager.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif

namespace spades {
	namespace gui {
		namespace {
			bool EnvOn(const char *name) {
				const char *value = std::getenv(name);
				return value != nullptr && value[0] != '\0' && value[0] != '0';
			}

			void SetNP(client::IRenderer &r, float red, float green, float blue, float alpha) {
				r.SetColorAlphaPremultiplied(MakeVector4(red * alpha, green * alpha, blue * alpha, alpha));
			}

			void StrokeRect(client::IRenderer &r, client::IImage &image, float x, float y, float w,
			                float h, float t) {
				if (w <= 0.f || h <= 0.f || t <= 0.f)
					return;
				if (t > w)
					t = w;
				if (t > h)
					t = h;
				r.DrawImage(image, AABB2(x, y, w, t));
				r.DrawImage(image, AABB2(x, y + h - t, w, t));
				r.DrawImage(image, AABB2(x, y, t, h));
				r.DrawImage(image, AABB2(x + w - t, y, t, h));
			}

			std::string Trim(const std::string &text) {
				std::size_t begin = text.find_first_not_of(" \t");
				if (begin == std::string::npos)
					return "";
				std::size_t end = text.find_last_not_of(" \t");
				return text.substr(begin, end - begin + 1);
			}

			struct Prompt {
				std::string id;
				std::string label;
			};

			std::vector<Prompt> ParsePrompts(const std::string &spec) {
				std::vector<Prompt> prompts;
				std::stringstream stream(spec);
				std::string token;
				while (std::getline(stream, token, ';')) {
					token = Trim(token);
					if (token.empty())
						continue;
					Prompt prompt;
					std::size_t bar = token.find('|');
					if (bar == std::string::npos) {
						prompt.id = token;
					} else {
						prompt.id = Trim(token.substr(0, bar));
						prompt.label = Trim(token.substr(bar + 1));
					}
					prompts.push_back(prompt);
				}
				return prompts;
			}

			void GlyphColor(const std::string &id, float &red, float &green, float &blue) {
				if (id == "A") {
					red = 0.18f;
					green = 0.62f;
					blue = 0.28f;
				} else if (id == "B") {
					red = 0.78f;
					green = 0.18f;
					blue = 0.16f;
				} else if (id == "X") {
					red = 0.18f;
					green = 0.38f;
					blue = 0.78f;
				} else if (id == "Y") {
					red = 0.78f;
					green = 0.62f;
					blue = 0.12f;
				} else {
					red = 0.22f;
					green = 0.22f;
					blue = 0.24f;
				}
			}

			int GlyphCell(const std::string &id) {
				if (id == "A" || id == "B" || id == "X" || id == "Y")
					return 0;
				if (id == "DPAD")
					return 2;
				return 1;
			}

			std::string GlyphLetter(const std::string &id) {
				if (id == "A" || id == "B" || id == "X" || id == "Y")
					return id;
				if (id == "LB" || id == "RB" || id == "LT" || id == "RT")
					return id;
				if (id == "VIEW")
					return "View";
				return "";
			}

			std::string g_pendingShot;
			bool g_tourExit = false;

			void MakeShotDir(const std::string &dir) {
#ifdef _WIN32
				_mkdir(dir.c_str());
#else
				mkdir(dir.c_str(), 0755);
#endif
			}
		} // namespace

		bool ConsoleChromeOn() { return !EnvOn("OPENSPADES_UI_BEFORE"); }

		float ConsoleBarHeight(float screenHeight) {
			(void)screenHeight;
			if (!ConsoleChromeOn())
				return 0.f;
			// 48 design pixels. At the RP6 default scale of 2 this is 96px.
			float height = client::UIPx(48.f);
			if (height < 36.f)
				height = 36.f;
			if (height > 140.f)
				height = 140.f;
			return std::floor(height);
		}

		void DrawConsoleFocus(client::IRenderer &renderer, const AABB2 &rect) {
			Handle<client::IImage> image = renderer.RegisterImage("Gfx/White.tga");
			float x = rect.GetMinX() - 3.f;
			float y = rect.GetMinY() - 3.f;
			float w = rect.GetWidth() + 6.f;
			float h = rect.GetHeight() + 6.f;
			float thickness = renderer.ScreenHeight() / 270.f;
			if (thickness < 3.f)
				thickness = 3.f;
			if (thickness > 6.f)
				thickness = 6.f;
			SetNP(renderer, 0.f, 0.f, 0.f, 0.8f);
			StrokeRect(renderer, *image, x - 1.f, y - 1.f, w + 2.f, h + 2.f, thickness + 2.f);
			SetNP(renderer, 1.f, 0.78f, 0.18f, 0.98f);
			StrokeRect(renderer, *image, x, y, w, h, thickness);
		}

		void DrawPromptBar(client::IRenderer &renderer, client::IFont &font, const std::string &spec) {
			if (!ConsoleChromeOn() || spec.empty())
				return;
			std::vector<Prompt> prompts = ParsePrompts(spec);
			if (prompts.empty())
				return;
			float screenWidth = renderer.ScreenWidth();
			float screenHeight = renderer.ScreenHeight();
			float bar = ConsoleBarHeight(screenHeight);
			float top = screenHeight - bar;
			Handle<client::IImage> white = renderer.RegisterImage("Gfx/White.tga");
			Handle<client::IImage> glyphs = renderer.RegisterImage("Gfx/UI/PadGlyphs.png");
			SetNP(renderer, 0.f, 0.f, 0.f, 0.84f);
			renderer.DrawImage(white, AABB2(0.f, top, screenWidth, bar));
			SetNP(renderer, 1.f, 0.78f, 0.18f, 0.95f);
			renderer.DrawImage(white, AABB2(0.f, top, screenWidth, 3.f));

			// The GUI font is already sized by cg_uiScale. Shrink only when a
			// label would be taller than the bar.
			float scale = 1.f;
			Vector2 sample = font.Measure("Ag");
			if (sample.y > bar * 0.62f && sample.y > 0.f)
				scale = (bar * 0.62f) / sample.y;
			float glyph = bar * 0.56f;
			float cursor = 28.f;
			float midY = top + bar * 0.5f;
			for (const Prompt &prompt : prompts) {
				float red, green, blue;
				GlyphColor(prompt.id, red, green, blue);
				int cell = GlyphCell(prompt.id);
				bool wide = cell == 1;
				float gw = glyph;
				if (prompt.id == "VIEW")
					gw = glyph * 2.35f;
				else if (wide)
					gw = glyph * 2.05f;
				float gh = wide ? glyph * 0.78f : glyph;
				float gx = cursor;
				float gy = midY - gh * 0.5f;
				SetNP(renderer, red, green, blue, 1.f);
				renderer.DrawImage(glyphs, AABB2(gx, gy, gw, gh),
				                   AABB2(cell * 64.f, 0.f, 64.f, 64.f));
				std::string letter = GlyphLetter(prompt.id);
				if (!letter.empty()) {
					float letterScale = wide ? scale * 0.72f : scale * 0.95f;
					Vector2 size = font.Measure(letter) * letterScale;
					Vector2 pos(gx + (gw - size.x) * 0.5f, midY - size.y * 0.5f);
					font.DrawShadow(letter, pos, letterScale, MakeVector4(1.f, 1.f, 1.f, 1.f),
					                MakeVector4(0.f, 0.f, 0.f, 0.55f));
				}
				cursor = gx + gw + 10.f;
				if (!prompt.label.empty()) {
					Vector2 size = font.Measure(prompt.label) * scale;
					Vector2 pos(cursor, midY - size.y * 0.5f);
					font.DrawShadow(prompt.label, pos, scale, MakeVector4(1.f, 1.f, 1.f, 1.f),
					                MakeVector4(0.f, 0.f, 0.f, 0.65f));
					cursor += size.x;
				}
				cursor += 28.f;
			}
		}

		bool UiTourOn() { return std::getenv("OPENSPADES_UI_SHOTS") != nullptr; }

		std::string UiTourMode() {
			const char *mode = std::getenv("OPENSPADES_UI_TOUR");
			if (mode == nullptr)
				return "";
			return mode;
		}

		void RequestUiShot(const std::string &name) { g_pendingShot = name; }

		bool ConsumeUiShot(client::IRenderer &renderer) {
			if (g_pendingShot.empty())
				return false;
			const char *dir = std::getenv("OPENSPADES_UI_SHOTS");
			if (dir == nullptr || dir[0] == '\0')
				SPRaise("UI shot '%s' requested without OPENSPADES_UI_SHOTS", g_pendingShot.c_str());
			std::string name = g_pendingShot;
			g_pendingShot.clear();
			for (char c : name) {
				bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
				          c == '-' || c == '_';
				if (!ok)
					SPRaise("UI shot name is not a file name: %s", name.c_str());
			}
			MakeShotDir(dir);
			std::string path = std::string(dir) + "/" + name + ".png";
			Handle<Bitmap> bitmap = renderer.ReadBitmap();
			uint32_t *pixels = bitmap->GetPixels();
			for (size_t i = bitmap->GetWidth() * bitmap->GetHeight(); i > 0; i--)
				*(pixels++) |= 0xff000000UL;
			FILE *file = std::fopen(path.c_str(), "wb");
			if (!file)
				SPRaise("Could not write UI shot %s", path.c_str());
			StdStream stream(file, true);
			bool saved = false;
			for (IBitmapCodec *codec : IBitmapCodec::GetAllCodecs()) {
				if (codec->CanSave() && codec->CheckExtension(path)) {
					codec->Save(&stream, bitmap.GetPointerOrNull());
					saved = true;
					break;
				}
			}
			if (!saved)
				SPRaise("No PNG codec for %s", path.c_str());
			SPLog("UI shot saved: %s (%dx%d)", path.c_str(), bitmap->GetWidth(), bitmap->GetHeight());
			return true;
		}

		int g_tourPhase = -1;
		bool g_lookProbeBusy = false;

		void NoteTourPhase(int phase) { g_tourPhase = phase; }
		int TourPhase() { return g_tourPhase; }
		void SetLookProbeBusy(bool busy) { g_lookProbeBusy = busy; }
		bool LookProbeBusy() { return g_lookProbeBusy; }

		void RequestUiTourExit() { g_tourExit = true; }

		bool UiTourShouldExit() { return g_tourExit; }

		void UiTourComplete() {
			SPLog("UI tour passed");
			std::fflush(nullptr);
			std::_Exit(0);
		}

		namespace {
			void ScriptRequestShot(const std::string &name) { RequestUiShot(name); }
			bool ScriptConsumeShot(client::IRenderer *renderer) {
				if (renderer == nullptr)
					return false;
				return ConsumeUiShot(*renderer);
			}
			void ScriptRequestExit() { RequestUiTourExit(); }
			bool ScriptChromeOn() { return ConsoleChromeOn(); }
			float ScriptBarHeight(float screenHeight) { return ConsoleBarHeight(screenHeight); }
			std::string ScriptTourMode() { return UiTourMode(); }
			void ScriptDrawFocus(float x, float y, float w, float h, client::IRenderer *renderer) {
				if (renderer != nullptr)
					DrawConsoleFocus(*renderer, AABB2(x, y, w, h));
			}
			void ScriptDrawBar(client::IRenderer *renderer, client::IFont *font, const std::string &spec) {
				if (renderer != nullptr && font != nullptr)
					DrawPromptBar(*renderer, *font, spec);
			}

			class ChromeScriptRegistrar : public ScriptObjectRegistrar {
			public:
				ChromeScriptRegistrar() : ScriptObjectRegistrar("ConsoleChrome") {}
				void Register(ScriptManager *manager, Phase phase) override {
					if (phase != PhaseGlobalFunction)
						return;
					asIScriptEngine *eng = manager->GetEngine();
					eng->SetDefaultNamespace("spades");
					int r;
					r = eng->RegisterGlobalFunction("bool ConsoleChromeOn()", asFUNCTION(ScriptChromeOn),
					                                asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction("float ConsoleBarHeight(float)",
					                                asFUNCTION(ScriptBarHeight), asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction("void DrawConsoleFocus(float, float, float, float, Renderer@)",
					                                asFUNCTION(ScriptDrawFocus), asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction(
					  "void DrawPromptBar(Renderer@, Font@, const string &in)", asFUNCTION(ScriptDrawBar),
					  asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction("string UiTourMode()", asFUNCTION(ScriptTourMode),
					                                asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction("void RequestUiShot(const string &in)",
					                                asFUNCTION(ScriptRequestShot), asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction("bool ConsumeUiShot(Renderer@)", asFUNCTION(ScriptConsumeShot),
					                                asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction("void RequestUiTourExit()", asFUNCTION(ScriptRequestExit),
					                                asCALL_CDECL);
					manager->CheckError(r);
					r = eng->RegisterGlobalFunction("void UiTourComplete()", asFUNCTION(UiTourComplete),
					                                asCALL_CDECL);
					manager->CheckError(r);
					eng->SetDefaultNamespace("");
				}
			};
			ChromeScriptRegistrar chromeScriptRegistrar;
		} // namespace
	} // namespace gui
} // namespace spades
