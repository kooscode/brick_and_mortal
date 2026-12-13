// The console the title runs on: the screen it draws at, and the log printed to the debug output and kept in a file.

#include "console/console.hpp"

#include <cstdarg>

namespace brick_and_mortal {

Screen screen{1280, 720};

namespace {

// The log file, kept open; null when D: cannot be written.
std::FILE *logFile = nullptr;

}  // namespace

std::FILE *OpenLog()
{
    logFile = std::fopen("D:\\log.txt", "w");
    return logFile;
}

void Log(const char *format, ...)
{
    char line[512];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    std::fputs(line, stdout);
    std::fflush(stdout);
    if (logFile != nullptr) {
        std::fputs(line, logFile);
        std::fflush(logFile);
    }
}

}  // namespace brick_and_mortal
