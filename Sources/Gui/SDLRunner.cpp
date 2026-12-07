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

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#if defined(__unix) && !defined(__APPLE__)
#include <SDL_syswm.h>
#endif

#include "GamepadInput.h"
#include "SDLRunner.h"
#include <Client/UIScale.h>

#include "Icon.h"
#include "SDLGLDevice.h"
#include <Audio/ALDevice.h>
#include <Audio/NullDevice.h>
#include <Audio/YsrDevice.h>
#include <Client/Client.h>
#include <Core/ConcurrentDispatch.h>
#include <Core/Debug.h>
#include <Core/Disposable.h>
#include <Core/FileManager.h>
#include <Core/IStream.h>
#include <Core/Math.h>
#include <Core/Settings.h>
#include <Draw/GLRenderer.h>
#include <ScriptBindings/ScriptManager.h>
#include <Draw/SWPort.h>
#include <Draw/SWRenderer.h>
#include <OpenSpades.h>

SPADES_SETTING(r_videoWidth);
SPADES_SETTING(r_videoHeight);
DEFINE_SPADES_SETTING(r_fullscreen, "0");
DEFINE_SPADES_SETTING(r_vsync, "1");
DEFINE_SPADES_SETTING(r_allowSoftwareRendering, "0");
DEFINE_SPADES_SETTING(r_renderer, "gl");
#ifdef __APPLE__
DEFINE_SPADES_SETTING(s_audioDriver, "ysr");
#else
DEFINE_SPADES_SETTING(s_audioDriver, "openal");
#endif
DEFINE_SPADES_SETTING(cl_fps, "0");

namespace spades {
	namespace gui {

		SDLRunner::SDLRunner() : m_hasSystemMenu(false) {}

		SDLRunner::~SDLRunner() {}

		client::IAudioDevice *SDLRunner::CreateAudioDevice() {
			if (EqualsIgnoringCase(s_audioDriver, "openal")) {
				return new audio::ALDevice();
			} else if (EqualsIgnoringCase(s_audioDriver, "ysr")) {
				return new audio::YsrDevice();
			} else if (EqualsIgnoringCase(s_audioDriver, "null")) {
				return new audio::NullDevice();
			} else {
				SPRaise("Unknown audio driver name: %s (openal or ysr expected)",
				        s_audioDriver.CString());
			}
		}

		std::string SDLRunner::TranslateButton(Uint8 b) {
			SPADES_MARK_FUNCTION();
			switch (b) {
				case SDL_BUTTON_LEFT: return "LeftMouseButton";
				case SDL_BUTTON_RIGHT: return "RightMouseButton";
				case SDL_BUTTON_MIDDLE: return "MiddleMouseButton";
				case SDL_BUTTON_X1: return "MouseButton4";
				case SDL_BUTTON_X2: return "MouseButton5";
				default: return std::string();
			}
		}

		std::string SDLRunner::TranslateKey(const SDL_Keysym &k) {
			SPADES_MARK_FUNCTION();

			switch (k.sym) {
				case SDLK_ESCAPE: return "Escape";
				case SDLK_LEFT: return "Left";
				case SDLK_RIGHT: return "Right";
				case SDLK_UP: return "Up";
				case SDLK_DOWN: return "Down";
				case SDLK_SPACE: return " ";
				case SDLK_TAB: return "Tab";
				case SDLK_BACKSPACE: return "BackSpace";
				case SDLK_DELETE: return "Delete";
				case SDLK_RETURN: return "Enter";
				case SDLK_SLASH: return "/";
				default: return std::string(SDL_GetScancodeName(k.scancode));
			}
		}

		int SDLRunner::GetModState() { return SDL_GetModState(); }

		void SDLRunner::ProcessEvent(SDL_Event &event, View &view) {
			switch (event.type) {
				case SDL_QUIT:
					view.Closing();
					// running = false;
					break;
				case SDL_MOUSEBUTTONDOWN:
					view.KeyEvent(TranslateButton(event.button.button), true);
					break;
				case SDL_MOUSEBUTTONUP:
					view.KeyEvent(TranslateButton(event.button.button), false);
					break;
				case SDL_MOUSEMOTION:
					if (m_active) {
						if (view.NeedsAbsoluteMouseCoordinate()) {
							view.MouseEvent(event.motion.x, event.motion.y);
						} else {
							view.MouseEvent(event.motion.xrel, event.motion.yrel);
						}
					}
					break;
				case SDL_MOUSEWHEEL: view.WheelEvent(-event.wheel.x, -event.wheel.y); break;
				case SDL_KEYDOWN:
					SPLog("SDL key down: %s scancode %d repeat %d",
					      SDL_GetKeyName(event.key.keysym.sym), (int)event.key.keysym.scancode,
					      event.key.repeat ? 1 : 0);
					if (!event.key.repeat) {
						if (event.key.keysym.sym == SDLK_RETURN &&
						    event.key.keysym.mod & (KMOD_LALT | KMOD_RALT)) {
							SDL_Window *window = SDL_GetWindowFromID(event.key.windowID);

							// Toggle fullscreen mode
							if (r_fullscreen) {
								if (!SDL_SetWindowFullscreen(window, 0)) {
									r_fullscreen = 0;
								} else {
									SPLog("Couldn't exit fullscreen mode: %s", SDL_GetError());
								}
							} else {
								if (!SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN)) {
									r_fullscreen = 1;
								} else {
									SPLog("Couldn't enter fullscreen mode: %s", SDL_GetError());
								}
							}
							return;
						}
						view.KeyEvent(TranslateKey(event.key.keysym), true);
					}
					break;
				case SDL_KEYUP:
					SPLog("SDL key up: %s scancode %d", SDL_GetKeyName(event.key.keysym.sym),
					      (int)event.key.keysym.scancode);
					view.KeyEvent(TranslateKey(event.key.keysym), false);
					break;
				case SDL_TEXTINPUT: view.TextInputEvent(event.text.text); break;
				case SDL_TEXTEDITING:
					view.TextEditingEvent(event.edit.text, event.edit.start, event.edit.length);
					break;
				case SDL_WINDOWEVENT:
					if (event.window.type == SDL_WINDOWEVENT_FOCUS_GAINED) {
						SDL_ShowCursor(0);
						SDL_SetRelativeMouseMode(SDL_TRUE);
						m_active = true;
					} else if (event.window.type == SDL_WINDOWEVENT_FOCUS_LOST) {
						SDL_SetRelativeMouseMode(SDL_FALSE);
						m_active = false;
						SDL_ShowCursor(1);
					}
					break;
				case SDL_CONTROLLERDEVICEADDED:
				case SDL_CONTROLLERDEVICEREMOVED:
				case SDL_CONTROLLERBUTTONDOWN:
				case SDL_CONTROLLERBUTTONUP:
				case SDL_JOYDEVICEADDED:
				case SDL_JOYDEVICEREMOVED:
				case SDL_JOYBUTTONDOWN:
				case SDL_JOYBUTTONUP:
				case SDL_JOYAXISMOTION:
				case SDL_JOYHATMOTION:
					gamepad.HandleEvent(event, view);
					break;
				default: break;
			}
		}

		void SDLRunner::RunClientLoop(spades::client::IRenderer *renderer,
		                              spades::client::IAudioDevice *audio) {
			{
				Handle<View> view(CreateView(renderer, audio), false);
				Uint32 ot = SDL_GetTicks();
				bool running = true;

				bool lastShift = false;
				bool lastCtrl = false;
				bool editing = false;
				bool lastGui = false;
				bool lastAlt = false;
				bool absoluteMouseCoord = true;
				// Leaving relative mode warps the OS cursor and posts a motion
				// event. That is not the player moving the mouse, so the menu
				// pointer stays hidden until a later motion leaves that spot.
				bool dropWarp = false;
				bool haveWarpAnchor = false;
				int warpAnchorX = 0;
				int warpAnchorY = 0;

				SPLog("Starting Client Loop");

				while (running) {
					SDL_Event event;

					DispatchQueue::GetThreadQueue()->ProcessQueue();

					Uint32 dt = SDL_GetTicks() - ot;

					if ((float)cl_fps != 0) {
						// Limit the frame rate
						Uint32 desiredDelay = static_cast<Uint32>(1000.0f / (float)cl_fps);
						desiredDelay = std::max<Uint32>(std::min<Uint32>(desiredDelay, 200), 1);
						if (dt < desiredDelay) {
							SDL_Delay(desiredDelay - dt);

							// Remeasure the time delta
							dt = SDL_GetTicks() - ot;
						}
					}

					ot += dt;
					if ((int32_t)dt > 0) {
						view->RunFrame((float)dt / 1000.f);
						view->RunFrameLate((float)dt / 1000.f);
					}

					if (view->WantsToBeClosed()) {
						view->Closing();
						SPLog("Close requested by Client");
						break;
					}

					int modState = GetModState();
					if (modState & (KMOD_CTRL | KMOD_LCTRL | KMOD_RCTRL)) {
						if (!lastCtrl) {
							view->KeyEvent("Control", true);
							lastCtrl = true;
						}
					} else {
						if (lastCtrl) {
							view->KeyEvent("Control", false);
							lastCtrl = false;
						}
					}

					if (modState & KMOD_SHIFT) {
						if (!lastShift) {
							view->KeyEvent("Shift", true);
							lastShift = true;
						}
					} else {
						if (lastShift) {
							view->KeyEvent("Shift", false);
							lastShift = false;
						}
					}

					if (modState & KMOD_GUI) {
						if (!lastGui) {
							view->KeyEvent("Meta", true);
							lastGui = true;
						}
					} else {
						if (lastGui) {
							view->KeyEvent("Meta", false);
							lastGui = false;
						}
					}

					if (modState & KMOD_ALT) {
						if (!lastAlt) {
							view->KeyEvent("Alt", true);
							lastAlt = true;
						}
					} else {
						if (lastAlt) {
							view->KeyEvent("Alt", false);
							lastAlt = false;
						}
					}

					bool ed = view->AcceptsTextInput();
					if (ed && !editing) {
						SDL_StartTextInput();
					} else if (!ed && editing) {
						SDL_StopTextInput();
					}
					editing = ed;
					{
						bool active = SDL_IsTextInputActive() == SDL_TRUE;
						static int loggedActive = -1;
						int now = active ? 1 : 0;
						if (now != loggedActive) {
							loggedActive = now;
							SPLog("SDL text input active: %s", active ? "yes" : "no");
						}
					}
					if (editing) {
						AABB2 rt = view->GetTextInputRect();
						SDL_Rect srt;
						srt.x = (int)rt.GetMinX();
						srt.y = (int)rt.GetMinY();
						srt.w = (int)rt.GetWidth();
						srt.h = (int)rt.GetHeight();
						SDL_SetTextInputRect(&srt);
					}

					bool ab = view->NeedsAbsoluteMouseCoordinate();
					if (ab != absoluteMouseCoord) {
						bool openingMenu = ab;
						absoluteMouseCoord = ab;
						SDL_SetRelativeMouseMode(absoluteMouseCoord ? SDL_FALSE : SDL_TRUE);
						if (openingMenu) {
							SDL_FlushEvent(SDL_MOUSEMOTION);
							client::ResetRealMouseMove();
							dropWarp = true;
							haveWarpAnchor = false;
							SPLog("Menu mouse mode: dropped the relative-mode warp");
						}
					}

					while (SDL_PollEvent(&event)) {
						if (event.type == SDL_MOUSEMOTION && absoluteMouseCoord && dropWarp) {
							if (!haveWarpAnchor) {
								haveWarpAnchor = true;
								warpAnchorX = event.motion.x;
								warpAnchorY = event.motion.y;
								SPLog("Menu mouse mode: ignored warp motion at %d,%d", warpAnchorX,
								      warpAnchorY);
								continue;
							}
							int dx = event.motion.x - warpAnchorX;
							int dy = event.motion.y - warpAnchorY;
							if (dx < 0)
								dx = -dx;
							if (dy < 0)
								dy = -dy;
							if (dx <= 2 && dy <= 2)
								continue;
							dropWarp = false;
						}
						if (event.type == SDL_MOUSEMOTION && absoluteMouseCoord && !dropWarp)
							client::NoteRealMouseMove();
						ProcessEvent(event, *view);
					}
					gamepad.Update(*view, (float)dt / 1000.f);
				}

				SPLog("Leaving Client Loop");
			}
		}

		auto SDLRunner::GetRendererType() -> RendererType {
			if (EqualsIgnoringCase(r_renderer, "gl"))
				return RendererType::GL;
			else if (EqualsIgnoringCase(r_renderer, "sw"))
				return RendererType::SW;
			else
				SPRaise("Unknown renderer name: %s", r_renderer.CString());
		}

		class SDLSWPort : public draw::SWPort, public Disposable {
			SDL_Window *wnd;
			SDL_Surface *surface;
			bool adjusted;
			int actualW, actualH;

			Handle<Bitmap> framebuffer;

			void SetFramebufferBitmap() {
				if (adjusted) {
					framebuffer = Handle<Bitmap>::New(actualW, actualH);
				} else {
					framebuffer = Handle<Bitmap>::New(reinterpret_cast<uint32_t *>(surface->pixels),
					                                  surface->w, surface->h);
				}
			}

			void EnsureSurfaceIsValid() {
				if (!surface) {
					SPRaise("The SDL surface associated with this SDLSWPart has already been"
					        "destroyed.");
				}
			}

		protected:
			~SDLSWPort() {
				if (surface && SDL_MUSTLOCK(surface)) {
					SDL_UnlockSurface(surface);
				}
			}

		public:
			SDLSWPort(SDL_Window *wnd) : wnd(wnd), surface(nullptr) {
				surface = SDL_GetWindowSurface(wnd);
				// FIXME: check pixel format
				if (SDL_MUSTLOCK(surface)) {
					SDL_LockSurface(surface);
				}
				actualW = surface->w & ~7;
				actualH = surface->h & ~7;
				if (actualW != surface->w || actualH != surface->h) {
					SPLog("Surface size %dx%d doesn't match the software renderer's"
					      " requirements. Rounded to %dx%d using an intermediate surface.",
					      surface->w, surface->h, actualW, actualH);
					adjusted = true;
					memset(surface->pixels, 0, surface->w * surface->h * 4);
				} else {
					adjusted = false;
				}
				SetFramebufferBitmap();
			}

			void Dispose() override { surface = nullptr; }

			Bitmap &GetFramebuffer() override {
				EnsureSurfaceIsValid();

				return *framebuffer;
			}
			void Swap() override {
				EnsureSurfaceIsValid();

				if (adjusted) {
					int sy = (surface->h - actualH) >> 1;
					int sx = (surface->w - actualW) >> 1;
					uint32_t *outPixels = reinterpret_cast<uint32_t *>(surface->pixels);
					outPixels += sx + sy * (surface->pitch >> 2);

					uint32_t *inPixels = framebuffer->GetPixels();
					for (int y = 0; y < actualH; y++) {

						std::memcpy(outPixels, inPixels, actualW * 4);

						outPixels += surface->pitch >> 2;
						inPixels += actualW;
					}
				}
				if (SDL_MUSTLOCK(surface)) {
					SDL_UnlockSurface(surface);
				}
				SDL_UpdateWindowSurface(wnd);
				static bool notedFirstSwap = false;
				if (!notedFirstSwap) {
					notedFirstSwap = true;
					std::fprintf(stderr, "milestone: first frame swapped\n");
					std::fflush(stderr);
					SPLog("milestone: first frame swapped");
				}
				if (SDL_MUSTLOCK(surface)) {
					SDL_LockSurface(surface);
					if (!adjusted) {
						SetFramebufferBitmap();
					}
				}
			}
		};

		std::tuple<Handle<client::IRenderer>, Handle<Disposable>>
		SDLRunner::CreateRenderer(SDL_Window *wnd) {
			switch (GetRendererType()) {
				case RendererType::GL: {
					auto glDevice = Handle<SDLGLDevice>::New(wnd).Cast<draw::IGLDevice>();
					auto dummy = Handle<Disposable>::New(); // FIXME
					return std::make_tuple(
					  Handle<draw::GLRenderer>::New(std::move(glDevice)).Cast<client::IRenderer>(),
					  std::move(dummy));
				}
				case RendererType::SW: {
					auto port = Handle<SDLSWPort>::New(wnd).Cast<draw::SWPort>();
					return std::make_tuple(
					  Handle<draw::SWRenderer>::New(port).Cast<client::IRenderer>(),
					  port.Cast<Disposable>());
				}
				default: SPRaise("Invalid renderer type");
			}
		}

		static void NoteMilestone(const char *msg) {
			std::fprintf(stderr, "milestone: %s\n", msg);
			std::fflush(stderr);
			SPLog("milestone: %s", msg);
		}

		// Gamescope's Steam session focuses an Xwayland window only when its
		// STEAM_GAME property matches the app id Steam asked to show
		// (steamcompmgr.cpp, GAME_PROP and pick_primary_focus_and_override).
		// SDL 2.32.10 does not set that property. A missing id leaves the
		// process running and the scanout black.
		static void TagSteamGameWindow(SDL_Window *window) {
#if defined(__unix) && !defined(__APPLE__)
			const char *idText = std::getenv("SteamGameId");
			if (idText == nullptr || idText[0] == '\0')
				idText = std::getenv("SteamAppId");
			if (idText == nullptr || idText[0] == '\0' || std::strcmp(idText, "0") == 0) {
				NoteMilestone("STEAM_GAME not set (no Steam game id)");
				return;
			}
			char *end = nullptr;
			unsigned long full = std::strtoul(idText, &end, 10);
			if (end == idText) {
				std::fprintf(stderr, "milestone: STEAM_GAME id is not a number (%s)\n", idText);
				std::fflush(stderr);
				return;
			}
			unsigned long appId = full & 0xfffffffful;
			SDL_SysWMinfo info;
			SDL_VERSION(&info.version);
			if (SDL_GetWindowWMInfo(window, &info) != SDL_TRUE) {
				std::fprintf(stderr, "milestone: STEAM_GAME window info failed: %s\n",
				             SDL_GetError());
				std::fflush(stderr);
				return;
			}
			if (info.subsystem != SDL_SYSWM_X11) {
				std::fprintf(stderr, "milestone: STEAM_GAME skipped, subsystem %d\n",
				             (int)info.subsystem);
				std::fflush(stderr);
				return;
			}
			Atom atom = XInternAtom(info.info.x11.display, "STEAM_GAME", False);
			if (atom == None) {
				NoteMilestone("STEAM_GAME atom missing");
				return;
			}
			XChangeProperty(info.info.x11.display, info.info.x11.window, atom, XA_CARDINAL, 32,
			                PropModeReplace, reinterpret_cast<unsigned char *>(&appId), 1);
			XFlush(info.info.x11.display);
			std::fprintf(stderr, "milestone: STEAM_GAME %lu (from %s)\n", appId, idText);
			std::fflush(stderr);
			SPLog("milestone: STEAM_GAME %lu", appId);
#else
			(void)window;
#endif
		}

		void SDLRunner::Run(int width, int height) {
			SPADES_MARK_FUNCTION();
			// The hint must be set before text input is activated. It asks SDL not
			// to show an on-screen keyboard while text input is on. Plasma
			// Wayland still opens its keyboard when SDL_StartTextInput enables
			// text-input-v3, so text input stays off until a field is opened.
			SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "0");
			SPLog("SDL_ENABLE_SCREEN_KEYBOARD=0 (set before text input; Wayland "
			      "still follows SDL_StartTextInput)");
			NoteMilestone("SDL init");
			if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
				std::fprintf(stderr, "milestone: SDL init failed: %s\n", SDL_GetError());
				std::fflush(stderr);
				SPLog("milestone: SDL init failed: %s", SDL_GetError());
			} else {
				const char *driver = SDL_GetCurrentVideoDriver();
				std::fprintf(stderr, "milestone: SDL init ok, driver %s\n",
				             driver != nullptr ? driver : "(none)");
				std::fflush(stderr);
				SPLog("milestone: SDL init ok, driver %s", driver != nullptr ? driver : "(none)");
			}
			try {

				{
					SDL_version linked;
					SDL_GetVersion(&linked);
					SPLog("SDL Version: %d.%d.%d %s", linked.major, linked.minor, linked.patch,
					      SDL_GetRevision());
				}
				gamepad.OpenAll();

				std::string caption;
				{
					caption = PACKAGE_STRING;
#if !NDEBUG
					caption.append(" DEBUG build");
#endif
#ifdef OPENSPADES_COMPILER_STR
					caption.append(" " OPENSPADES_COMPILER_STR); // add compiler to window title
#endif
				}

				SDL_Window *window;
				auto rtype = GetRendererType();

				Uint32 sdlFlags;

				switch (rtype) {
					case RendererType::GL:
						sdlFlags = SDL_WINDOW_OPENGL;
						// A framebuffer with alpha is composited as a
						// see-through window by XWayland, KDE, and Gamescope.
						SDL_SetHint(SDL_HINT_VIDEO_EGL_ALLOW_TRANSPARENCY, "0");
						SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
						SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
						SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
						if (!r_allowSoftwareRendering)
							SDL_GL_SetAttribute(SDL_GL_ACCELERATED_VISUAL, 1);

#ifndef __APPLE__
						// The Pocket's Mesa driver is a core profile. Match it
						// so unsized internal formats and illegal pixel types
						// fail here instead of only on the device.
						SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
						                    SDL_GL_CONTEXT_PROFILE_CORE);
						SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
						SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
#endif

						break;
					case RendererType::SW: sdlFlags = 0; break;
				}

				SPLog("Fullscreen requested: %s", (int)r_fullscreen != 0 ? "yes" : "no");
				if ((int)r_fullscreen != 0) {
					SDL_DisplayMode desk;
					if (SDL_GetDesktopDisplayMode(0, &desk) == 0 && desk.w >= 640 &&
					    desk.h >= 480) {
						SPLog("Desktop display mode %d x %d at %d Hz", desk.w, desk.h,
						      desk.refresh_rate);
						width = desk.w;
						height = desk.h;
					}
					// Desktop fullscreen follows the compositor's mode, including
					// a 1920x1080 handheld panel. Exclusive fullscreen left an
					// 800x480 startup window in the corner.
					sdlFlags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
				}
				// Wayland's current/desktop mode is the logical size (xdg-output).
				// SDL_WINDOW_ALLOW_HIGHDPI asks for a backbuffer of
				// logical size times the compositor scale, which is the
				// native mode when that scale is greater than 1.
				// OPENSPADES_HIGHDPI=0 leaves the backbuffer at the logical size.
				const char *highDpiEnv = std::getenv("OPENSPADES_HIGHDPI");
				bool highDpi = highDpiEnv == nullptr || highDpiEnv[0] == '\0' || highDpiEnv[0] != '0';
				if (highDpi)
					sdlFlags |= SDL_WINDOW_ALLOW_HIGHDPI;
#ifdef __MACOSX__
				if (!m_hasSystemMenu && !r_fullscreen)
					sdlFlags |= SDL_WINDOW_BORDERLESS;
#endif

				const char *videoDriver = SDL_GetCurrentVideoDriver();
				SPLog("SDL window create: driver=%s size=%dx%d fullscreen=%s",
				      videoDriver != nullptr ? videoDriver : "(none)", width, height,
				      (sdlFlags & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0 ? "desktop" : "no");
				std::fprintf(stderr, "SDL window create: driver=%s size=%dx%d fullscreen=%s\n",
				             videoDriver != nullptr ? videoDriver : "(none)", width, height,
				             (sdlFlags & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0 ? "desktop" : "no");
				std::fflush(stderr);

				NoteMilestone("creating window");
				window = SDL_CreateWindow(caption.c_str(), SDL_WINDOWPOS_CENTERED,
				                          SDL_WINDOWPOS_CENTERED, width, height, sdlFlags);

				if (!window) {
					std::string msg = SDL_GetError();
					std::fprintf(stderr, "milestone: window create failed: %s\n", msg.c_str());
					std::fflush(stderr);
					SPRaise("Failed to create graphics window: %s", msg.c_str());
				}
				std::fprintf(stderr, "milestone: window created, driver %s\n",
				             SDL_GetCurrentVideoDriver() != nullptr ? SDL_GetCurrentVideoDriver()
				                                                     : "(none)");
				std::fflush(stderr);
				SPLog("milestone: window created, driver %s",
				      SDL_GetCurrentVideoDriver() != nullptr ? SDL_GetCurrentVideoDriver()
				                                             : "(none)");
				TagSteamGameWindow(window);
				SPLog("SDL video driver: %s", SDL_GetCurrentVideoDriver());
				std::fprintf(stderr, "SDL video driver: %s\n", SDL_GetCurrentVideoDriver());
				std::fflush(stderr);
				// SDL enables text input when the window is created. That alone
				// raises the Plasma on-screen keyboard before any field is used.
				SDL_StopTextInput();
				SPLog("SDL text input active: %s",
				      SDL_IsTextInputActive() == SDL_TRUE ? "yes" : "no");
				SDL_PumpEvents();
				{
					int winW = 0, winH = 0, drawW = 0, drawH = 0;
					SDL_GetWindowSize(window, &winW, &winH);
					SDL_GL_GetDrawableSize(window, &drawW, &drawH);
					int display = SDL_GetWindowDisplayIndex(window);
					float ddpi = 0.f, hdpi = 0.f, vdpi = 0.f;
					int dpiOk = display >= 0 ? SDL_GetDisplayDPI(display, &ddpi, &hdpi, &vdpi) : -1;
					const char *dpiHint = SDL_GetHint(SDL_HINT_VIDEO_HIGHDPI_DISABLED);
					const char *modeHint = SDL_GetHint(SDL_HINT_VIDEO_WAYLAND_MODE_EMULATION);
					SPLog("Display size: r_video %dx%d fullscreen %s highdpi %s, "
					      "window %dx%d, drawable %dx%d, dpi %.2f/%.2f/%.2f (%s), "
					      "SDL_VIDEO_HIGHDPI_DISABLED=%s, "
					      "SDL_VIDEO_WAYLAND_MODE_EMULATION=%s",
					      (int)r_videoWidth, (int)r_videoHeight,
					      (sdlFlags & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0
					        ? "desktop"
					        : ((sdlFlags & SDL_WINDOW_FULLSCREEN) != 0 ? "exclusive" : "no"),
					      highDpi ? "yes" : "no", winW, winH, drawW, drawH, ddpi, hdpi, vdpi,
					      dpiOk == 0 ? "ok" : "failed",
					      dpiHint != nullptr ? dpiHint : "(unset)",
					      modeHint != nullptr ? modeHint : "(unset)");
					int modes = display >= 0 ? SDL_GetNumDisplayModes(display) : 0;
					for (int i = 0; i < modes && i < 8; i++) {
						SDL_DisplayMode mode;
						if (SDL_GetDisplayMode(display, i, &mode) != 0)
							continue;
						SPLog("Display mode %d: %dx%d %d Hz", i, mode.w, mode.h, mode.refresh_rate);
					}
				}

#ifdef __APPLE__
#elif __unix
				SDL_Surface *icon = nullptr;
				SDL_RWops *icon_rw = nullptr;
				icon_rw = SDL_RWFromConstMem(g_appIconData, GetAppIconDataSize());
				if (icon_rw != nullptr) {
					icon = IMG_LoadPNG_RW(icon_rw);
					SDL_FreeRW(icon_rw);
				}
				if (icon == nullptr) {
					std::string msg = SDL_GetError();
					SPLog("Failed to load icon: %s", msg.c_str());
				} else {
					SDL_SetWindowIcon(window, icon);
					SDL_FreeSurface(icon);
				}
#endif
				SDL_SetRelativeMouseMode(SDL_FALSE);
				SDL_ShowCursor(0);
				m_active = true;

				bool rendererKeepsWindow = false;
				{
					Handle<client::IRenderer> renderer;
					Handle<Disposable> windowReference;

					std::tie(renderer, windowReference) = CreateRenderer(window);
					draw::GLRenderer *pinned = dynamic_cast<draw::GLRenderer *>(renderer.GetPointerOrNull());
					if (pinned)
						pinned->PinView();

					Handle<client::IAudioDevice> audio(CreateAudioDevice(), false);

#ifndef __sun
					if (rtype == RendererType::GL) {
						int vsync = r_vsync;
						if (vsync != 0 && SDL_GL_SetSwapInterval(vsync) != 0) {
							SPRaise("SDL_GL_SetSwapInterval failed: %s", SDL_GetError());
						}
						int display = SDL_GetWindowDisplayIndex(window);
						SDL_DisplayMode current;
						SDL_DisplayMode desktop;
						std::memset(&current, 0, sizeof(current));
						std::memset(&desktop, 0, sizeof(desktop));
						int currentOk = display >= 0 ? SDL_GetCurrentDisplayMode(display, &current)
						                              : -1;
						int desktopOk =
						  display >= 0 ? SDL_GetDesktopDisplayMode(display, &desktop) : -1;
						float cap = (float)cl_fps;
						SPLog("Frame pacing: r_vsync %d, swap interval requested %d, "
						      "SDL_GL_GetSwapInterval %d, cl_fps %.3f (%s), display %d "
						      "current %dx%d refresh %d Hz (%s), desktop %dx%d refresh %d Hz (%s). "
						      "RunFrame dt is SDL_GetTicks milliseconds. cl_fps 0 does not sleep.",
						      vsync, vsync, SDL_GL_GetSwapInterval(), cap,
						      cap == 0.f ? "limiter off" : "SDL_Delay cap", display,
						      currentOk == 0 ? current.w : 0, currentOk == 0 ? current.h : 0,
						      currentOk == 0 ? current.refresh_rate : 0,
						      currentOk == 0 ? "ok" : "failed", desktopOk == 0 ? desktop.w : 0,
						      desktopOk == 0 ? desktop.h : 0,
						      desktopOk == 0 ? desktop.refresh_rate : 0,
						      desktopOk == 0 ? "ok" : "failed");
					}
#endif

					RunClientLoop(renderer.GetPointerOrNull(), audio.GetPointerOrNull());
					if (pinned)
						pinned->UnpinView();

					// `SDL_Window` and its associated resources will be inaccessible
					// past this point. Some referencing objects might be still alive due to
					// the indeterministic nature of AngelScript's tracing GC, so we explicitly
					// break such references right now.
					windowReference->Dispose();
					// Drop script cycles that still hold this renderer while
					// its window is alive. SDL_Quit below destroys every window.
					asIScriptEngine *engine = ScriptManager::GetInstance()->GetEngine();
					engine->GarbageCollect(asGC_FULL_CYCLE | asGC_DETECT_GARBAGE |
					                       asGC_DESTROY_GARBAGE);
					SPLog("Collected script objects before window teardown");
					if (pinned != nullptr && pinned->GetRefCount() > 1) {
						SPLog("Renderer %p refcount %d outlives this frame loop; keeping its window",
						      static_cast<void *>(pinned), pinned->GetRefCount());
						rendererKeepsWindow = true;
					}
				}
				if (rendererKeepsWindow) {
					SPLog("Not calling SDL_Quit; a renderer still holds its window");
					return;
				}
			} catch (...) {
				SDL_Quit();
				throw;
			}

			SDL_Quit();
		}
	} // namespace gui
} // namespace spades
