// The console the title runs on: the screen it draws at and its log.

#pragma once

#include <cstdio>

namespace brick_and_mortal {

// The screen the title draws at; the video mode is the console's 720p when offered, else 480p (src/main.cpp).
struct Screen {
    int width;
    int height;
};
extern Screen screen;

// Opens the log file, D:\log.txt, made anew each start; returns it (null when D: cannot be written).
std::FILE *OpenLog();

// The title's log: printed to the debug output and written to the log file once open (flushed each line).
void Log(const char *format, ...) __attribute__((format(printf, 1, 2)));

}  // namespace brick_and_mortal
