// The title screen's menus, in XODK UI's widgets over the title's scene: continue the run played last, start a new
// run (its name typed on the on-screen keyboard, its difficulty chosen once), or load any saved run and continue it or
// play again any floor it reached.

#pragma once

#include "runs/runs.hpp"

#include <xodk.hpp>

#include <span>
#include <string>

namespace brick_and_mortal {

// A press for the menus: a button, and whether it is a held direction repeating.
struct MenuPress {
    xodk::input::gamepad::Button button;
    bool repeat;
};

// What the menus ask the title to do.
struct MenuChoice {
    bool start = false;  // start the run on floor (the run, new or loaded, is already saved)
    Run run;
    int floor = 1;
};

// Opens the widgets over the title's OpenGL frames, in the title's look; false when they could not be.
[[nodiscard]] bool InitializeMenus();

// Back to the attract screen (the name and PRESS START), with the saved runs read again; records is the best run's line
// for its frame (empty: none).
void ResetMenus(const std::string &records);

// The menus' frame: answers the presses, then draws (between the scene and the swap). Returns what to start, if
// anything.
MenuChoice UpdateMenus(std::span<const MenuPress> presses);

// Whether the attract screen shows, nobody having pressed anything since it opened (the demo may start).
[[nodiscard]] bool AreMenusIdle();

// The pause menu's answer.
enum class PauseChoice : uint8_t {
    NONE,
    RESUME,
    ABANDON,  // confirmed: back to the title (the run keeps its last checkpoint)
};

// Opens the pause menu on CONTINUE.
void OpenPauseMenu();

// The pause menu's frame over the paused scene: answers the presses, then draws. saved says whether the run is saved
// (the question to abandon says what is kept).
PauseChoice UpdatePauseMenu(std::span<const MenuPress> presses, bool saved);

}  // namespace brick_and_mortal
