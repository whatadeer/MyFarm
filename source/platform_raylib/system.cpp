// platform/system.h for raylib: fullscreen, the settings file, and save
// export/import.
#include "platform/system.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <raylib.h>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

#include "core/save.h"
#include "platform/audio.h"
#include "platform/input.h"
#include "platform/log.h"
#include "platform_raylib/layout.h"
#include "platform_raylib/paths.h"

namespace platform {

// Set by myfarm_import_check() below, read (and cleared) by the scenes.
bool gImportReady = false;
bool gImportRejected = false;

namespace {

std::string settingsPath() { return rl::saveDir() + "/settings.txt"; }

} // namespace

namespace rl {

void toggleFullscreen() { platform::toggleFullscreen(); }

} // namespace rl

bool fullscreenSupported() {
#if defined(__EMSCRIPTEN__)
    return EM_ASM_INT({ return document.fullscreenEnabled || document.webkitFullscreenEnabled ? 1 : 0; }) != 0;
#else
    return true;
#endif
}

bool isFullscreen() {
#if defined(__EMSCRIPTEN__)
    return EM_ASM_INT({ return (document.fullscreenElement || document.webkitFullscreenElement) ? 1 : 0; }) != 0;
#else
    return IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE);
#endif
}

void toggleFullscreen() {
#if defined(__EMSCRIPTEN__)
    // The page shell resizes the canvas to #game every frame, so going
    // full-screen on the whole page is enough.
    EM_ASM({
        var d = document;
        var el = d.documentElement;
        if (d.fullscreenElement || d.webkitFullscreenElement) {
            (d.exitFullscreen || d.webkitExitFullscreen).call(d);
        } else if (el.requestFullscreen) {
            el.requestFullscreen().catch(function () {});
        } else if (el.webkitRequestFullscreen) {
            el.webkitRequestFullscreen();
        }
    });
#else
    ToggleBorderlessWindowed();
#endif
}

void loadSettings() {
    FILE* f = std::fopen(settingsPath().c_str(), "r");
    if (!f) return;
    char line[64];
    while (std::fgets(line, sizeof(line), f)) {
        char k[32];
        float v = 0.0f;
        if (std::sscanf(line, " %31[^=]=%f", k, &v) != 2) continue;
        std::string key = k;
        if (key == "music") {
            setMusicVolume(v);
        } else if (key == "sfx") {
            setSfxVolume(v);
        } else if (key.rfind("key", 0) == 0) {
            int a = std::atoi(key.c_str() + 3);
            if (a >= 0 && a < static_cast<int>(Action::Count))
                setActionKey(static_cast<Action>(a), static_cast<int>(v));
        }
    }
    std::fclose(f);
}

void saveSettings() {
    FILE* f = std::fopen(settingsPath().c_str(), "w");
    if (!f) return;
    std::fprintf(f, "music=%.2f\nsfx=%.2f\n", musicVolume(), sfxVolume());
    for (int a = 0; a < static_cast<int>(Action::Count); a++)
        std::fprintf(f, "key%d=%d\n", a, actionKey(static_cast<Action>(a)));
    std::fclose(f);
    rl::persistSaves();
}

bool saveTransferSupported() {
#if defined(__EMSCRIPTEN__)
    return true;
#else
    return false;
#endif
}

bool exportSave() {
#if defined(__EMSCRIPTEN__)
    return EM_ASM_INT({
        try {
            var bytes = FS.readFile('/save/save.dat');
            var blob = new Blob([bytes], { type: 'application/octet-stream' });
            var a = document.createElement('a');
            var d = new Date();
            var stamp = d.getFullYear() + '-' + String(d.getMonth() + 1).padStart(2, '0') + '-' +
                        String(d.getDate()).padStart(2, '0');
            a.href = URL.createObjectURL(blob);
            a.download = 'myfarm-save-' + stamp + '.dat';
            document.body.appendChild(a);
            a.click();
            setTimeout(function () { URL.revokeObjectURL(a.href); a.remove(); }, 1000);
            return 1;
        } catch (e) {
            console.warn('MyFarm: export failed', e);
            return 0;
        }
    }) != 0;
#else
    return false;
#endif
}

void beginImportSave() {
#if defined(__EMSCRIPTEN__)
    EM_ASM({
        var input = document.createElement('input');
        input.type = 'file';
        input.accept = '.dat,application/octet-stream';
        input.style.display = 'none';
        document.body.appendChild(input); // Safari wants it in the page
        input.onchange = function () {
            var file = input.files && input.files[0];
            input.remove();
            if (!file) return;
            file.arrayBuffer().then(function (buf) {
                FS.writeFile('/save/import.tmp', new Uint8Array(buf));
                Module.ccall('myfarm_import_check', null, [], []);
            });
        };
        input.click();
    });
#endif
}

bool importedSaveReady() {
    bool r = gImportReady;
    gImportReady = false;
    return r;
}

bool importedSaveRejected() {
    bool r = gImportRejected;
    gImportRejected = false;
    return r;
}

} // namespace platform

// Called by beginImportSave()'s file picker once the file is in the
// virtual FS: installs it as the save only if it parses.
extern "C" void myfarm_import_check() {
    std::string dir = platform::rl::saveDir();
    std::string tmp = dir + "/import.tmp";
    int size = 0;
    unsigned char* data = LoadFileData(tmp.c_str(), &size);
    bool ok = false;
    if (data && size > 0) {
        std::vector<uint8_t> bytes(data, data + size);
        core::GameState probe(0);
        ok = core::deserializeSave(bytes, &probe);
    }
    if (data) UnloadFileData(data);
    if (ok) {
        std::string save = dir + "/save.dat", bak = dir + "/save.bak";
        std::remove(bak.c_str());
        std::rename(save.c_str(), bak.c_str()); // keep the farm it replaces
        ok = std::rename(tmp.c_str(), save.c_str()) == 0;
        platform::rl::persistSaves();
    } else {
        std::remove(tmp.c_str());
    }
    LOG("import: %s", ok ? "installed" : "rejected");
    (ok ? platform::gImportReady : platform::gImportRejected) = true;
}
