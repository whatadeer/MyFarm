#pragma once

#include <string>

namespace platform::rl {

// Read-only game data (atlas.png, sfx/*.pcm, font.ttf): preloaded into the
// virtual FS at /assets on the web, next to the executable on desktop.
std::string assetPath(const char* name);

// Writable directory for save.dat (and screenshots on desktop). On the web
// this is an IndexedDB-backed mount - see web/shell.html.
std::string saveDir();

// Web only: flush the IndexedDB mount after a write. No-op on desktop.
void persistSaves();

} // namespace platform::rl
