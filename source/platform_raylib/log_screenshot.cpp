// Logging and screenshots for the raylib build - both thin: the log goes to
// stdout (the browser console on the web), and a screenshot is raylib's
// whole-window capture (a file download on the web).
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <string>

#include <raylib.h>

#include "platform/log.h"
#include "platform/screenshot.h"
#include "platform_raylib/paths.h"

namespace platform {

void logInit() {}

void logf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    std::vprintf(fmt, args);
    va_end(args);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

void logClose() {}

bool saveScreenshot(bool* wasStereo) {
    if (wasStereo) *wasStereo = false;
    char name[64];
    std::time_t t = std::time(nullptr);
    std::strftime(name, sizeof(name), "myfarm_%Y%m%d_%H%M%S.png", std::localtime(&t));
    // TakeScreenshot() writes relative to the working directory (and on the
    // web hands the PNG to the browser as a download).
    TakeScreenshot(name);
    return true;
}

} // namespace platform
