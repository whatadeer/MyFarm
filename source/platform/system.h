#pragma once

// Window, settings and save-file services the pause menu's Settings page
// needs. Implemented in source/platform_raylib/system.cpp.

namespace platform {

// Fullscreen: the browser's Fullscreen API on the web (a no-op where the
// browser has none, e.g. iPhone Safari - the home-screen app is already
// full-screen), borderless full-screen on desktop.
bool fullscreenSupported();
bool isFullscreen();
void toggleFullscreen();

// Player settings (music/sound volume) - read once at startup, written
// whenever the Settings page changes one.
void loadSettings();
void saveSettings();

// Save files as files the player can keep. On the web, export downloads
// myfarm-save.dat and import opens a file picker; the picked file is only
// used if it parses as a save (see importedSaveReady()). On desktop both
// just point at the saves/ folder next to the game.
bool saveTransferSupported();
bool exportSave();
void beginImportSave();
// True once (then false again) after beginImportSave()'s file was checked
// and installed as the save - the caller reloads from disk.
bool importedSaveReady();
// After a failed import (not a MyFarm save, or unreadable): true once.
bool importedSaveRejected();

} // namespace platform
