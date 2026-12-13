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
} // namespace

bool saveToDisk(const core::GameState& state) {
    std::vector<uint8_t> bytes = core::serializeSave(state);

    FILE* f = fopen(savePath().c_str(), "wb");
    if (!f) return false;
    size_t written = fwrite(bytes.data(), 1, bytes.size(), f);
    fclose(f);
    rl::persistSaves();
    return written == bytes.size();
}

bool loadFromDisk(core::GameState* outState) {
    FILE* f = fopen(savePath().c_str(), "rb");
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

} // namespace platform
