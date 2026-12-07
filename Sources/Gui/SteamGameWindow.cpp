/*
 This file is part of OpenSpades.

 OpenSpades is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.
 */

#include "SteamGameWindow.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

// X11 headers define Complex as 0. Keep them in this file so that macro
// does not reach the AngelScript complex-number header.
#if defined(__unix) && !defined(__APPLE__)
#include <SDL.h>
#include <SDL_syswm.h>
#endif

namespace spades {
	namespace gui {
		void TagSteamGameWindow(SDL_Window *window) {
#if defined(__unix) && !defined(__APPLE__)
			const char *idText = std::getenv("SteamGameId");
			if (idText == nullptr || idText[0] == '\0')
				idText = std::getenv("SteamAppId");
			if (idText == nullptr || idText[0] == '\0' || std::strcmp(idText, "0") == 0) {
				std::fprintf(stderr, "milestone: STEAM_GAME not set (no Steam game id)\n");
				std::fflush(stderr);
				return;
			}
			char *end = nullptr;
			unsigned long full = std::strtoul(idText, &end, 10);
			if (end == idText) {
				std::fprintf(stderr, "milestone: STEAM_GAME id is not a number (%s)\n", idText);
				std::fflush(stderr);
				return;
			}
			// Gamescope stores the id as a 32-bit cardinal. Xlib still wants a long.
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
			// SDL's syswm header undefines the X11 None macro after including Xlib.
			Atom atom = XInternAtom(info.info.x11.display, "STEAM_GAME", False);
			if (atom == 0) {
				std::fprintf(stderr, "milestone: STEAM_GAME atom missing\n");
				std::fflush(stderr);
				return;
			}
			XChangeProperty(info.info.x11.display, info.info.x11.window, atom, XA_CARDINAL, 32,
			                PropModeReplace, reinterpret_cast<unsigned char *>(&appId), 1);
			XFlush(info.info.x11.display);
			std::fprintf(stderr, "milestone: STEAM_GAME %lu (from %s)\n", appId, idText);
			std::fflush(stderr);
#else
			(void)window;
#endif
		}
	}
}
