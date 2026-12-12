// Save files + asset paths for the raylib build.
//
// Same bytes as the 3DS (core::serializeSave), just a different home:
//   web      /save/save.dat - an IDBFS (IndexedDB) mount that web/shell.html
//            mounts and syncs in BEFORE main() runs, so the title screen's
//            "Continue" check sees last session's save
//   desktop  saves/save.dat next to the executable
#include "platform/save_io.h"

#include <cstdint>
#include <cstdio>
#include <vector>

#include <raylib.h>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

#include "core/save.h"
#include "platform_raylib/paths.h"

namespace platform {

namespace rl {

std::string assetPath(const char* name) {
#if defined(__EMSCRIPTEN__)
    return std::string("/assets/") + name;
#else
    return std::string(GetApplicationDirectory()) + "assets/" + name;
#endif
}

std::string saveDir() {
#if defined(__EMSCRIPTEN__)
    return "/save";
#else
    std::string dir = std::string(GetApplicationDirectory()) + "saves";
    if (!DirectoryExists(dir.c_str())) MakeDirectory(dir.c_str());
    return dir;
#endif
}

void persistSaves() {
#if defined(__EMSCRIPTEN__)
    EM_ASM(FS.syncfs(false, function(err) {
        if (err) console.warn('MyFarm: save sync failed', err);
    }););
#endif
}

} // namespace rl

namespace {
std::string savePath() { return rl::saveDir() + "/save.dat"; }
std::string backupPath() { return rl::saveDir() + "/save.bak"; }
std::string tempPath() { return rl::saveDir() + "/save.tmp"; }

bool gBackedUp = false;

bool readSave(const std::string& path, core::GameState* outState) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0) {
        fclose(f);
        return false;
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    size_t readBytes = fread(bytes.data(), 1, bytes.size(), f);
    fclose(f);
    if (readBytes != bytes.size()) return false;

    return core::deserializeSave(bytes, outState);
}
} // namespace

void backupBeforeNextSave() { gBackedUp = false; }

bool saveToDisk(const core::GameState& state) {
    std::vector<uint8_t> bytes = core::serializeSave(state);

    // Write a temp file first, so a crash mid-write can't leave a
    // half-written save.dat behind.
    FILE* f = fopen(tempPath().c_str(), "wb");
    if (!f) return false;
    size_t written = fwrite(bytes.data(), 1, bytes.size(), f);
    bool ok = fclose(f) == 0 && written == bytes.size();
    if (!ok) {
        remove(tempPath().c_str());
        return false;
    }
    if (!gBackedUp) {
        remove(backupPath().c_str());
        rename(savePath().c_str(), backupPath().c_str());
        gBackedUp = true;
    } else {
        remove(savePath().c_str());
    }
    ok = rename(tempPath().c_str(), savePath().c_str()) == 0;
    rl::persistSaves();
    return ok;
}

bool loadFromDisk(core::GameState* outState) {
    if (readSave(savePath(), outState)) return true;
    if (readSave(tempPath(), outState)) return true; // interrupted between rename steps
    return readSave(backupPath(), outState);
}

} // namespace platform
