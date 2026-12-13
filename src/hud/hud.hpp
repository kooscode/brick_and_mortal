// What is drawn over the scene: the hero's health and abilities, gems, the map, the warden's health, banners, damage
// numbers, and the title, pause, loading and end screens.

#pragma once

#include "game/game.hpp"

#include <string>

namespace brick_and_mortal {

// The best run kept in the save.
struct Records {
    int deepestFloor = 0;
    int victories = 0;
    int mostGems = 0;
    float fastestVictory = 0.0f;
};

[[nodiscard]] bool InitializeHud();

void DrawGameHud(const Game &game, float seconds);
// The title screen's name over the scene; pressStart: "PRESS START" too (without the menus, which draw their own).
void DrawTitleScreen(float time, float fade, bool pressStart);
// The best run in one line, for the title screen's frame (empty when there is none).
std::string DescribeRecords(const Records &records);
// The hero fell: the run's numbers, and how to go on.
void DrawDefeatScreen(const Game &game, float time);
// The loading screen; note (may be null) a line under the bar: the floor's mason's mark.
void DrawLoadingScreen(float progress, const char *title, const char *subtitle, float time, const char *note = nullptr);
// A prologue card: the scene darkened and letterboxed, the card's words large in the middle (alpha fades them).
void DrawStoryCard(const char *text, float alpha);
// The cut scene's frame: black bars over the top and bottom (bars 0 to 1, sliding in), a caption in the lower one.
void DrawCaption(const char *caption, float captionAlpha, float bars);
// The epilogue over black: lines rolling up from the bottom (scroll in seconds), then the run's numbers, the last words
// (end) and the name; done says the roll is over (a hint to leave then).
void DrawEpilogue(const char *const *lines, int lineCount, const char *numbers, const char *end, float scroll, bool done);
// "DEMO" and how to leave it, over a demo's play.
void DrawDemoBanner(float time);
// Black over everything at alpha.
void DrawFade(float alpha);
// The frame rate and costs in a corner (toggled with BACK).
void DrawStatistics(const char *line);

}  // namespace brick_and_mortal
