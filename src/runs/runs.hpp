// Named runs, saved the way the dashboard keeps saves: each run is a save of its own (its name the run's, so the
// dashboard's memory screen lists and deletes them), holding its difficulty, the floor to continue on, and a
// checkpoint for every floor reached: the hero as they set out on it, so any reached floor can be played again.

#pragma once

#include "world/world.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace brick_and_mortal {

// Chosen when a run starts, never after.
enum class Difficulty : uint8_t {
    EASY,
    NORMAL,
    HEROIC,
    LEGENDARY,
};
constexpr int DIFFICULTY_COUNT = 4;

const char *DescribeDifficulty(Difficulty difficulty);
// A line saying what the difficulty does, for the new-run screen.
const char *DescribeDifficultyEffect(Difficulty difficulty);
// How much harder enemies are: their health and their blows, times these.
float EnemyHealthScale(Difficulty difficulty);
float EnemyDamageScale(Difficulty difficulty);

// The hero as they set out on a floor.
struct Checkpoint {
    bool reached = false;
    float health = 100.0f;
    float maxHealth = 100.0f;
    int swordLevel = 1;
    int armorLevel = 0;
    int bowLevel = 1;
    int arrows = 15;
    int gems = 0;
    int kills = 0;
    float runSeconds = 0.0f;
};

struct Run {
    std::string name;   // the save's name
    Difficulty difficulty = Difficulty::NORMAL;
    int latestFloor = 1;  // where the run was left off: the floor to continue on
    int deepestFloor = 1; // the deepest floor reached
    bool won = false;     // the Ember King fell in this run
    uint32_t played = 0;  // when it was last saved, as a count across every run: the highest is the one to continue
    Checkpoint checkpoints[FLOOR_COUNT + 1];  // by floor number, 1 to FLOOR_COUNT; floor 1's is the start
};

// The longest name a run may have.
constexpr size_t RUN_NAME_CHARACTERS = 16;

// Every saved run, the one played last first; empty when there are none or the saves cannot be read.
[[nodiscard]] std::vector<Run> LoadRuns();

// A new run's name: name made unique among runs (" 2", " 3" added), or a numbered one when name is empty.
[[nodiscard]] std::string MakeRunName(const std::string &name, const std::vector<Run> &runs);

// Writes the run to its save, power-cut safe; false (logged) when it could not.
[[nodiscard]] bool WriteRun(const Run &run);

// Deletes the run's save; false (logged) when it could not.
[[nodiscard]] bool DeleteRun(const std::string &name);

}  // namespace brick_and_mortal
