// Named runs in the dashboard's saves: a run.txt in each run's save, read and written with XODK's power-cut-safe files.

#include "runs/runs.hpp"

#include "console/console.hpp"
#include "maths/maths.hpp"

#include <xodk.hpp>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace brick_and_mortal {

namespace {

namespace saves = xodk::console::saves;
namespace safe_save = xodk::runtime::files::safe_save;

// The file in each run's save, and the first word of its first line: other saves of the title (its records) have none.
constexpr const char *RUN_FILE = "run.txt";
constexpr const char *RUN_HEADER = "BRICK_AND_MORTAL_RUN 1";

// Reads a run from a save's folder; false when the folder holds none.
bool ReadRun(const saves::Save &save, Run &run)
{
    std::string contents;
    std::string path = save.path + RUN_FILE;
    if (safe_save::ReadFileContents(path.c_str(), &contents) != safe_save::Result::SUCCESS)
        return false;
    if (contents.compare(0, std::strlen(RUN_HEADER), RUN_HEADER) != 0)
        return false;
    run = Run{};
    run.name = save.name;
    const char *line = std::strchr(contents.c_str(), '\n');
    if (line == nullptr)
        return false;
    line++;
    int difficulty = 1;
    int won = 0;
    unsigned played = 0;
    if (std::sscanf(line, "%d %d %d %d %u", &difficulty, &run.latestFloor, &run.deepestFloor, &won, &played) != 5)
        return false;
    run.difficulty = static_cast<Difficulty>(std::clamp(difficulty, 0, DIFFICULTY_COUNT - 1));
    run.latestFloor = std::clamp(run.latestFloor, 1, FLOOR_COUNT);
    run.deepestFloor = std::clamp(run.deepestFloor, run.latestFloor, FLOOR_COUNT);
    run.won = won != 0;
    run.played = played;
    // One line a checkpoint: its floor, then the hero as they set out on it.
    for (line = std::strchr(line, '\n'); line != nullptr; line = std::strchr(line, '\n')) {
        line++;
        int floor = 0;
        Checkpoint checkpoint;
        int read = std::sscanf(line, "%d %f %f %d %d %d %d %d %d %f", &floor, &checkpoint.health, &checkpoint.maxHealth, &checkpoint.swordLevel,
                               &checkpoint.armorLevel, &checkpoint.bowLevel, &checkpoint.arrows, &checkpoint.gems, &checkpoint.kills, &checkpoint.runSeconds);
        if (read != 10 || floor < 1 || floor > FLOOR_COUNT || checkpoint.maxHealth <= 0.0f)
            continue;
        checkpoint.reached = true;
        run.checkpoints[floor] = checkpoint;
    }
    run.checkpoints[1].reached = true;
    if (!run.checkpoints[run.latestFloor].reached)
        run.latestFloor = 1;
    return true;
}

}  // namespace

const char *DescribeDifficulty(Difficulty difficulty)
{
    switch (difficulty) {
    case Difficulty::EASY:
        return "EASY";
    case Difficulty::NORMAL:
        return "NORMAL";
    case Difficulty::HEROIC:
        return "HEROIC";
    case Difficulty::LEGENDARY:
        return "LEGENDARY";
    }
    return "NORMAL";
}

const char *DescribeDifficultyEffect(Difficulty difficulty)
{
    switch (difficulty) {
    case Difficulty::EASY:
        return "FOES: 65% HEALTH, HALF DAMAGE";
    case Difficulty::NORMAL:
        return "FOES AT FULL STRENGTH";
    case Difficulty::HEROIC:
        return "FOES: 140% HEALTH, 145% DAMAGE";
    case Difficulty::LEGENDARY:
        return "FOES: 190% HEALTH, DOUBLE DAMAGE";
    }
    return "";
}

float EnemyHealthScale(Difficulty difficulty)
{
    constexpr float SCALES[DIFFICULTY_COUNT] = {0.65f, 1.0f, 1.4f, 1.9f};
    return SCALES[static_cast<int>(difficulty)];
}

float EnemyDamageScale(Difficulty difficulty)
{
    constexpr float SCALES[DIFFICULTY_COUNT] = {0.55f, 1.0f, 1.45f, 2.1f};
    return SCALES[static_cast<int>(difficulty)];
}

std::vector<Run> LoadRuns()
{
    std::vector<Run> runs;
    std::vector<saves::Save> found;
    saves::SaveResult listed = saves::ListSaves(&found);
    if (listed != saves::SaveResult::SUCCESS) {
        Log("brick_and_mortal: saves not listed: %s\n", saves::DescribeSaveResult(listed));
        return runs;
    }
    for (const saves::Save &save : found) {
        Run run;
        if (ReadRun(save, run))
            runs.push_back(run);
    }
    std::sort(runs.begin(), runs.end(), [](const Run &a, const Run &b) {
        return a.played > b.played;
    });
    return runs;
}

std::string MakeRunName(const std::string &name, const std::vector<Run> &runs)
{
    auto taken = [&runs](const std::string &candidate) {
        return std::any_of(runs.begin(), runs.end(), [&candidate](const Run &run) {
            return run.name == candidate;
        });
    };
    std::string base = name.empty() ? std::string("RUN") : name.substr(0, RUN_NAME_CHARACTERS);
    if (!name.empty() && !taken(base))
        return base;
    for (int number = 2; number < 1000; number++) {
        char suffix[8];
        std::snprintf(suffix, sizeof(suffix), " %d", name.empty() ? number - 1 : number);
        std::string candidate = base.substr(0, RUN_NAME_CHARACTERS - std::strlen(suffix)) + suffix;
        if (!taken(candidate))
            return candidate;
    }
    return base;
}

bool WriteRun(const Run &run)
{
    std::string folder;
    saves::SaveResult opened = saves::OpenSave(run.name, &folder);
    if (opened != saves::SaveResult::SUCCESS) {
        Log("brick_and_mortal: run not saved: %s\n", saves::DescribeSaveResult(opened));
        return false;
    }
    std::string contents = std::string(RUN_HEADER) + "\n";
    char line[160];
    std::snprintf(line, sizeof(line), "%d %d %d %d %u\n", static_cast<int>(run.difficulty), run.latestFloor, run.deepestFloor, run.won ? 1 : 0,
                  static_cast<unsigned>(run.played));
    contents += line;
    for (int floor = 1; floor <= FLOOR_COUNT; floor++) {
        const Checkpoint &checkpoint = run.checkpoints[floor];
        if (!checkpoint.reached)
            continue;
        std::snprintf(line, sizeof(line), "%d %.1f %.1f %d %d %d %d %d %d %.1f\n", floor, static_cast<double>(checkpoint.health),
                      static_cast<double>(checkpoint.maxHealth), checkpoint.swordLevel, checkpoint.armorLevel, checkpoint.bowLevel, checkpoint.arrows,
                      checkpoint.gems, checkpoint.kills, static_cast<double>(checkpoint.runSeconds));
        contents += line;
    }
    std::string path = folder + RUN_FILE;
    safe_save::Result result = safe_save::ReplaceFileContents(path.c_str(), contents.c_str());
    if (result != safe_save::Result::SUCCESS) {
        Log("brick_and_mortal: run not saved: %s\n", safe_save::DescribeResult(result));
        return false;
    }
    Log("brick_and_mortal: run \"%s\" saved, floor %d\n", run.name.c_str(), run.latestFloor);
    return true;
}

bool DeleteRun(const std::string &name)
{
    saves::SaveResult result = saves::DeleteSave(name);
    if (result != saves::SaveResult::SUCCESS) {
        Log("brick_and_mortal: run not deleted: %s\n", saves::DescribeSaveResult(result));
        return false;
    }
    Log("brick_and_mortal: run \"%s\" deleted\n", name.c_str());
    return true;
}

}  // namespace brick_and_mortal
