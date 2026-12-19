#pragma once

// 1.9.7.20 port: "Borderless Fullscreen" option (see BorderlessFullscreen.cpp).
namespace BorderlessFullscreen {
	// True unless the game's UseExclusiveFullscreen option is set.
	bool IsEnabled();
	// Sets UseExclusiveFullscreen = !enabled and re-applies fullscreen if the game is fullscreen.
	void SetEnabled(bool enabled);
}
