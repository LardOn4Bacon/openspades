/*
 Copyright (c) 2013 yvt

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

#include "MainScreen.h"
#include "MainScreenHelper.h"
#include "SDLGLDevice.h"
#include <Client/Client.h>
#include <Imports/SDL.h>
#include <Client/Fonts.h>
#include <Client/SceneDefinition.h>
#include <Draw/GLRenderer.h>
#include <Draw/IGLDevice.h>
#include <Core/Exception.h>
#include <Core/Strings.h>
#include <ScriptBindings/Config.h>
#include <ScriptBindings/ScriptFunction.h>
#include <ScriptBindings/ScriptManager.h>

#include <cstdio>
#include <cstdlib>

namespace spades {
	namespace gui {
		MainScreen::MainScreen(Handle<client::IRenderer> _renderer,
		                       Handle<client::IAudioDevice> _audioDevice,
		                       Handle<client::FontManager> _fontManager)
		    : renderer(std::move(_renderer)),
		      audioDevice(std::move(_audioDevice)),
		      fontManager(std::move(_fontManager)) {
			SPADES_MARK_FUNCTION();
			if (!renderer) {
				SPInvalidArgument("renderer");
			}
			if (!audioDevice) {
				SPInvalidArgument("audioDevice");
			}
			if (!fontManager) {
				SPInvalidArgument("fontManager");
			}

			helper = new MainScreenHelper(this);

			// first call to RunFrame tends to have larger dt value.
			// so this value is set in the first call.
			timeToStartInitialization = 1000.f;
		}

		MainScreen::~MainScreen() {
			SPADES_MARK_FUNCTION();
			helper->MainScreenDestroyed();
		}

		// The startup window's GLRenderer can be destroyed after the main
		// screen has switched contexts. This builds that situation once the
		// title map and fonts exist: a second context allocates the same
		// texture numbers, then is destroyed while the menu context is current.
		static void DropForeignContextRenderer(draw::GLRenderer &live) {
			SDL_Window *foreign = SDL_CreateWindow(
			  "openspades-foreign-context", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 64,
			  64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
			if (!foreign)
				SPRaise("Foreign context window failed: %s", SDL_GetError());
			auto dev = Handle<SDLGLDevice>::New(foreign);
			{
				auto extra = Handle<draw::GLRenderer>::New(Handle<draw::IGLDevice>(*dev));
				extra->Init();
				SPLog("Foreign context renderer %p (live %p)",
				      static_cast<void *>(extra.GetPointerOrNull()), static_cast<void *>(&live));
				auto *liveDev = dynamic_cast<SDLGLDevice *>(&live.GetGLDevice());
				if (!liveDev)
					SPRaise("Live renderer has no SDL GL device");
				liveDev->BeginContext();
				extra.Set(nullptr);
				liveDev->EndContext();
			}
			dev.Set(nullptr);
			SDL_DestroyWindow(foreign);
			auto *liveDev = dynamic_cast<SDLGLDevice *>(&live.GetGLDevice());
			if (liveDev) {
				liveDev->BeginContext();
				liveDev->EndContext();
			}
			SPLog("Foreign context renderer dropped");
		}

		// Restores renderer's state (game map, fog color)
		// after returning from the game client.
		void MainScreen::RestoreRenderer() {
			ScopedPrivilegeEscalation privilege;
			static ScriptFunction func("MainScreenUI", "void SetupRenderer()");
			ScriptContextHandle c = func.Prepare();
			c->SetObject(&*ui);
			c.ExecuteChecked();
		}

		bool MainScreen::NeedsAbsoluteMouseCoordinate() {
			SPADES_MARK_FUNCTION();
			if (subview) {
				return subview->NeedsAbsoluteMouseCoordinate();
			}
			return true;
		}

		void MainScreen::LookRadians(float yaw, float pitch, bool respectZoom) {
			SPADES_MARK_FUNCTION();
			if (subview)
				subview->LookRadians(yaw, pitch, respectZoom);
		}

		bool MainScreen::CopyViewAngles(float &yaw, float &pitch) {
			SPADES_MARK_FUNCTION();
			if (!subview)
				return false;
			return subview->CopyViewAngles(yaw, pitch);
		}

		void MainScreen::MouseEvent(float x, float y) {
			SPADES_MARK_FUNCTION();
			if (subview) {
				subview->MouseEvent(x, y);
				return;
			}
			if (!ui) {
				return;
			}

			ScopedPrivilegeEscalation privilege;
			static ScriptFunction func("MainScreenUI", "void MouseEvent(float, float)");
			ScriptContextHandle c = func.Prepare();
			c->SetObject(&*ui);
			c->SetArgFloat(0, x);
			c->SetArgFloat(1, y);
			c.ExecuteChecked();
		}

		void MainScreen::WheelEvent(float x, float y) {
			SPADES_MARK_FUNCTION();
			if (subview) {
				subview->WheelEvent(x, y);
				return;
			}
			if (!ui) {
				return;
			}

			ScopedPrivilegeEscalation privilege;
			static ScriptFunction func("MainScreenUI", "void WheelEvent(float, float)");
			ScriptContextHandle c = func.Prepare();
			c->SetObject(&*ui);
			c->SetArgFloat(0, x);
			c->SetArgFloat(1, y);
			c.ExecuteChecked();
		}

		void MainScreen::KeyEvent(const std::string &key, bool down) {
			SPADES_MARK_FUNCTION();
			if (subview) {
				subview->KeyEvent(key, down);
				return;
			}
			if (!ui) {
				return;
			}
			ScopedPrivilegeEscalation privilege;
			static ScriptFunction func("MainScreenUI", "void KeyEvent(string, bool)");
			ScriptContextHandle c = func.Prepare();
			std::string k = key;
			c->SetObject(&*ui);
			c->SetArgObject(0, reinterpret_cast<void *>(&k));
			c->SetArgByte(1, down ? 1 : 0);
			c.ExecuteChecked();
		}

		void MainScreen::TextInputEvent(const std::string &ch) {
			SPADES_MARK_FUNCTION();
			if (subview) {
				subview->TextInputEvent(ch);
				return;
			}
			if (!ui) {
				return;
			}
			ScopedPrivilegeEscalation privilege;
			static ScriptFunction func("MainScreenUI", "void TextInputEvent(string)");
			ScriptContextHandle c = func.Prepare();
			std::string k = ch;
			c->SetObject(&*ui);
			c->SetArgObject(0, reinterpret_cast<void *>(&k));
			c.ExecuteChecked();
		}

		void MainScreen::TextEditingEvent(const std::string &ch, int start, int len) {
			SPADES_MARK_FUNCTION();
			if (subview) {
				subview->TextEditingEvent(ch, start, len);
				return;
			}
			if (!ui) {
				return;
			}
			ScopedPrivilegeEscalation privilege;
			static ScriptFunction func("MainScreenUI", "void TextEditingEvent(string, int, int)");
			ScriptContextHandle c = func.Prepare();
			std::string k = ch;
			c->SetObject(&*ui);
			c->SetArgObject(0, reinterpret_cast<void *>(&k));
			c->SetArgDWord(1, static_cast<asDWORD>(start));
			c->SetArgDWord(2, static_cast<asDWORD>(len));
			c.ExecuteChecked();
		}

		bool MainScreen::AcceptsTextInput() {
			SPADES_MARK_FUNCTION();
			if (subview) {
				return subview->AcceptsTextInput();
			}
			if (!ui) {
				return false;
			}
			ScopedPrivilegeEscalation privilege;
			static ScriptFunction func("MainScreenUI", "bool AcceptsTextInput()");
			ScriptContextHandle c = func.Prepare();
			c->SetObject(&*ui);
			c.ExecuteChecked();
			return c->GetReturnByte() != 0;
		}

		AABB2 MainScreen::GetTextInputRect() {
			SPADES_MARK_FUNCTION();
			if (subview) {
				return subview->GetTextInputRect();
			}
			if (!ui) {
				return AABB2();
			}
			ScopedPrivilegeEscalation privilege;
			static ScriptFunction func("MainScreenUI", "AABB2 GetTextInputRect()");
			ScriptContextHandle c = func.Prepare();
			c->SetObject(&*ui);
			c.ExecuteChecked();
			return *reinterpret_cast<AABB2 *>(c->GetReturnObject());
		}

		bool MainScreen::WantsToBeClosed() {
			SPADES_MARK_FUNCTION();
			if (!ui) {
				return false;
			}
			ScopedPrivilegeEscalation privilege;
			static ScriptFunction func("MainScreenUI", "bool WantsToBeClosed()");
			ScriptContextHandle c = func.Prepare();
			c->SetObject(&*ui);
			c.ExecuteChecked();
			return c->GetReturnByte() != 0;
		}

		void MainScreen::DrawStartupScreen() {
			SPADES_MARK_FUNCTION();
			Handle<client::IImage> img;
			Vector2 scrSize = {renderer->ScreenWidth(), renderer->ScreenHeight()};

			renderer->SetColorAlphaPremultiplied(MakeVector4(0, 0, 0, 1.));
			img = renderer->RegisterImage("Gfx/White.tga");
			renderer->DrawImage(img, AABB2(0, 0, scrSize.x, scrSize.y));

			std::string str = _Tr("MainScreen", "NOW LOADING");
			client::IFont &font = fontManager->GetGuiFont();
			Vector2 size = font.Measure(str);
			Vector2 pos = MakeVector2(scrSize.x - 16.f, scrSize.y - 16.f);
			pos -= size;
			font.DrawShadow(str, pos, 1.f, MakeVector4(1, 1, 1, 1), MakeVector4(0, 0, 0, 0.5));

			renderer->FrameDone();
			renderer->Flip();
		}

		void MainScreen::RunFrame(float dt) {
			SPADES_MARK_FUNCTION();
			// A client failure used to fall through into the title script in the
			// same call. That script's EndScene then threw with the map already
			// cleared, and that second exception was the one the runner reported.
			auto runSubview = [&]() -> bool {
				if (!subview)
					return false;
				try {
					subview->RunFrame(dt);
				} catch (const std::exception &ex) {
					SPLog("[!] Error while running a game client: %s", ex.what());
					subview->Closing();
					subview = NULL;
					try {
						RestoreRenderer();
					} catch (const std::exception &restoreEx) {
						SPLog("[!] Error while restoring the main screen renderer: %s",
						      restoreEx.what());
					}
					helper->errorMessage = ex.what();
				}
				return true;
			};
			if (runSubview())
				return;
			if (timeToStartInitialization > 100.f) {
				timeToStartInitialization = 0.2f;
			}
			if (timeToStartInitialization > 0.f) {
				DrawStartupScreen();
				timeToStartInitialization -= dt;
				if (timeToStartInitialization <= 0.f) {
					// do init
					DoInit();
				}
				return;
			}

			if (ui && !subview) {
				const char *recreate = std::getenv("OPENSPADES_RECREATE_RENDERER");
				if (recreate != nullptr && recreate[0] != '\0' && recreate[0] != '0') {
					static bool recreated = false;
					if (!recreated) {
						recreated = true;
						// Build a second renderer on the same context, draw one
						// scene, and destroy it. That is the startup-window
						// teardown the device hits before the main screen keeps
						// drawing. Shutting down the live renderer would drop
						// the images the script still holds.
						auto *live = dynamic_cast<draw::GLRenderer *>(&*renderer);
						if (live) {
							SPLog("Test recreate renderer");
							Handle<draw::GLRenderer> extra = Handle<draw::GLRenderer>::New(
							  Handle<draw::IGLDevice>(live->GetGLDevice()));
							extra->Init();
							client::SceneDefinition def;
							def.viewportLeft = 0;
							def.viewportTop = 0;
							def.viewportWidth = static_cast<int>(live->ScreenWidth());
							def.viewportHeight = static_cast<int>(live->ScreenHeight());
							def.fovX = 1.2f;
							def.fovY = 0.8f;
							def.viewOrigin = MakeVector3(256.f, 256.f, 30.f);
							def.viewAxis[0] = MakeVector3(1.f, 0.f, 0.f);
							def.viewAxis[1] = MakeVector3(0.f, 0.f, 1.f);
							def.viewAxis[2] = MakeVector3(0.f, -1.f, 0.f);
							def.zNear = 0.05f;
							def.zFar = 130.f;
							def.skipWorld = true;
							extra->StartScene(def);
							extra->EndScene();
							extra->FrameDone();
							extra->Flip();
						}
					}
				}
				const char *clearMap = std::getenv("OPENSPADES_CLEAR_MAP");
				if (clearMap != nullptr && clearMap[0] != '\0' && clearMap[0] != '0') {
					static int clearFrames = 0;
					static bool cleared = false;
					if (!cleared && ++clearFrames >= 3) {
						cleared = true;
						SPLog("Test clear map before title EndScene");
						renderer->SetGameMap(stmp::optional<client::GameMap &>());
					}
				}
				const char *autoHost = std::getenv("OPENSPADES_CONNECT_AFTER");
				const char *mapDelay = std::getenv("OPENSPADES_MAP_DELAY");
				bool delayMap = mapDelay != nullptr && mapDelay[0] != '\0' && mapDelay[0] != '0';
				if (delayMap) {
					// Connect, return to this screen, and do it again. The
					// title map is already loaded. Drop a second GL context
					// first so a stale renderer cannot delete this screen's
					// textures, then draw the connect splash and come back.
					static bool droppedForeign = false;
					if (!droppedForeign) {
						droppedForeign = true;
						auto *live = dynamic_cast<draw::GLRenderer *>(&*renderer);
						if (!live)
							SPRaise("Map-delay test requires the GL renderer");
						DropForeignContextRenderer(*live);
					}
					static int cyclesDone = 0;
					static bool sawClient = false;
					static int wait = 0;
					static int tail = 0;
					if (sawClient) {
						sawClient = false;
						cyclesDone++;
						wait = 0;
						SPLog("Main screen after disconnect");
					}
					if (cyclesDone >= 2) {
						if (++tail >= 4) {
							SPLog("Join cycle test passed");
							std::fflush(nullptr);
							std::_Exit(0);
						}
					} else if (++wait == 8) {
						const char *host =
						  (autoHost != nullptr && autoHost[0] != '\0') ? autoHost
						                                                : "127.0.0.1:32886";
						SPLog("Test connect from main screen cycle %d to %s", cyclesDone + 1,
						      host);
						std::string err = Connect(ServerAddress(host, ProtocolVersion::v075));
						if (!err.empty())
							SPLog("Test connect from main screen failed: %s", err.c_str());
						else
							sawClient = true;
					}
				} else if (autoHost != nullptr && autoHost[0] != '\0') {
					static int connectFrames = 0;
					static bool connected = false;
					if (!connected && ++connectFrames >= 8) {
						connected = true;
						SPLog("Test connect from main screen to %s", autoHost);
						std::string err = Connect(ServerAddress(autoHost, ProtocolVersion::v075));
						if (!err.empty())
							SPLog("Test connect from main screen failed: %s", err.c_str());
					}
				}
			}
			if (runSubview())
				return;

			ScopedPrivilegeEscalation privilege;
			static ScriptFunction func("MainScreenUI", "void RunFrame(float)");
			ScriptContextHandle c = func.Prepare();
			c->SetObject(&*ui);
			c->SetArgFloat(0, dt);
			c.ExecuteChecked();

			// The device crash was the GC freeing a live font during a
			// script frame. The CI run asks for a few full cycles here.
			static int gcPasses = 0;
			if (gcPasses < 4 && std::getenv("OPENSPADES_FORCE_GC") != nullptr) {
				++gcPasses;
				asIScriptEngine *engine = ScriptManager::GetInstance()->GetEngine();
				engine->GarbageCollect(asGC_FULL_CYCLE | asGC_DETECT_GARBAGE |
				                       asGC_DESTROY_GARBAGE);
				SPLog("GC cycle finished");
			}
		}

		void MainScreen::RunFrameLate(float dt) {
			SPADES_MARK_FUNCTION();
			if (subview) {
				try {
					subview->RunFrameLate(dt);
					if (subview->WantsToBeClosed()) {
						subview->Closing();
						subview = NULL;
						try {
							RestoreRenderer();
						} catch (const std::exception &restoreEx) {
							SPLog("[!] Error while restoring the main screen renderer: %s",
							      restoreEx.what());
						}
					} else {
						return;
					}
				} catch (const std::exception &ex) {
					SPLog("[!] Error while running a game client: %s", ex.what());
					subview->Closing();
					subview = NULL;
					try {
						RestoreRenderer();
					} catch (const std::exception &restoreEx) {
						SPLog("[!] Error while restoring the main screen renderer: %s",
						      restoreEx.what());
					}
					helper->errorMessage = ex.what();
					return;
				}
			}

			if (!ui) {
				return;
			}
			ScopedPrivilegeEscalation privilege;
			static ScriptFunction func("MainScreenUI", "void RunFrameLate(float)");
			ScriptContextHandle c = func.Prepare();
			c->SetObject(&*ui);
			c->SetArgFloat(0, dt);
			c.ExecuteChecked();
		}

		void MainScreen::DoInit() {
			SPADES_MARK_FUNCTION();
			renderer->Init();

			ScopedPrivilegeEscalation privilege;
			static ScriptFunction uiFactory("MainScreenUI@ CreateMainScreenUI(Renderer@, "
			                                "AudioDevice@, FontManager@, MainScreenHelper@)");
			{
				ScriptContextHandle ctx = uiFactory.Prepare();
				ctx->SetArgObject(0, renderer.GetPointerOrNull());
				ctx->SetArgObject(1, audioDevice.GetPointerOrNull());
				ctx->SetArgObject(2, fontManager.GetPointerOrNull());
				ctx->SetArgObject(3, &*helper);

				ctx.ExecuteChecked();
				ui = reinterpret_cast<asIScriptObject *>(ctx->GetReturnObject());
			}
		}

		void MainScreen::Closing() {
			SPADES_MARK_FUNCTION();
			if (subview) {
				subview->Closing();
				subview = NULL;
			}

			if (!ui) {
				return;
			}
			ScopedPrivilegeEscalation privilege;
			static ScriptFunction func("MainScreenUI", "void Closing()");
			ScriptContextHandle c = func.Prepare();
			c->SetObject(&*ui);
			c.ExecuteChecked();
		}

		bool MainScreen::ExecCommand(const Handle<ConsoleCommand> &cmd) {
			SPADES_MARK_FUNCTION();
			if (subview) {
				return subview->ExecCommand(cmd);
			}
			return View::ExecCommand(cmd);
		}

		Handle<ConsoleCommandCandidateIterator>
		MainScreen::AutocompleteCommandName(const std::string &name) {
			SPADES_MARK_FUNCTION();
			if (subview) {
				return subview->AutocompleteCommandName(name);
			}
			return View::AutocompleteCommandName(name);
		}

		std::string MainScreen::Connect(const ServerAddress &host) {
			try {
				subview = Handle<client::Client>::New(&*renderer, &*audioDevice, host, fontManager)
				            .Cast<View>();
			} catch (const std::exception &ex) {
				SPLog("[!] Error while initializing a game client: %s", ex.what());
				return ex.what();
			}
			return "";
		}
	} // namespace gui
} // namespace spades
