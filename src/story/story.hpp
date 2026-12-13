// Brick & Mortal's story (Brick_and_Mortal_Storyline.md): Ashlar was built on a bargain with the Ember King, its mortar
// made from his fire and rock. Four Cornerstones (Stone, Nature, Bone, Flame) sealed him away under four guardians, until
// his voice turned the guardians and the stones were lost. The player frees each guardian, takes back its Cornerstone,
// and rebuilds the seal. Told in a prologue, a note on every floor's loading screen, the Ember King's voice on some
// floors, the guardians' banners, the Cornerstones' banners, and the ending.

#pragma once

#include "world/world.hpp"

#include <span>

namespace brick_and_mortal {

// The line under the title on the title screen.
const char *TitleSubtitle();

// The prologue's cards, one after another.
std::span<const char *const> PrologueCards();

// A note found on a floor (1 to FLOOR_COUNT), for its loading screen.
const char *FloorNote(int floorNumber);

// What the Ember King says on a floor, partway in (null on floors where he says nothing).
const char *EmberVoice(int floorNumber);

// A boss's name, the title under it when it wakes, and the banner when it falls (below the last).
const char *BossName(EnemyKind kind);
const char *BossTitle(EnemyKind kind);
const char *BossFallTitle(EnemyKind kind);
const char *BossFallLine(EnemyKind kind);

// The four Cornerstones (0 Stone, 1 Nature, 2 Bone, 3 Flame): name, and what taking it gives the player.
constexpr int CORNERSTONE_COUNT = 4;
const char *CornerstoneName(int cornerstone);
const char *CornerstoneGift(int cornerstone);

// The ending's captions, in order, each with the second it shows from (in the cut scene's time).
struct Caption {
    float from;
    const char *text;
};
std::span<const Caption> EndingCaptions();

// The epilogue's lines, rolling up after the cut scene (before the run's own numbers), and its last words.
std::span<const char *const> EpilogueLines();
const char *EpilogueEnd();

}  // namespace brick_and_mortal
