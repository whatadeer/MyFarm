#pragma once

#include "core/game_state.h"

namespace platform {

inline constexpr const char* kSaveDir = "sdmc:/3ds/myfarm";
inline constexpr const char* kSavePath = "sdmc:/3ds/myfarm/save.dat";

// Writes state to sdmc:/3ds/myfarm/save.dat, creating the parent
// directories first if needed (plain fopen() won't create them). Returns
// false on any I/O failure.
bool saveToDisk(const core::GameState& state);

// Reads and parses sdmc:/3ds/myfarm/save.dat into outState. Returns false
// if the file doesn't exist, can't be read, or fails to parse (bad
// magic/version/truncated) - callers treat all of these the same as "no
// save found" and start a fresh game.
bool loadFromDisk(core::GameState* outState);

// The first save of each session (and the first one after this is called,
// e.g. when a New Game replaces a farm) moves the previous save.dat aside
// to save.bak instead of overwriting it. loadFromDisk falls back to
// save.bak if save.dat is missing or damaged.
void backupBeforeNextSave();

} // namespace platform
