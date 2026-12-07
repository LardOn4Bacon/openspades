#pragma once

struct SDL_Window;

namespace spades {
	namespace gui {
		// Sets the X11 STEAM_GAME property Gamescope uses to scan the window out.
		void TagSteamGameWindow(SDL_Window *window);
	}
}
