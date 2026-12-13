// Brick & Mortal: an original voxel dungeon crawler for the original Xbox. Twenty floors of rooms and corridors built at
// random, lit by torches and lava, full of shamblers, bone archers, slimes, brutes and Sappers; every fifth is a boss's
// arena (the Hollow Warden, the Brood Mother, the Bone Lord, the Ember King). Stepping into a floor's portal saves the
// run, and the title screen goes on from it. Everything (pictures, sounds, music, levels) is made by the code at start-up and between floors.
//
// Start-up: the window and GL context, a splash swapped at once, then the pads and the making of the textures and
// sounds on a worker while a loading screen turns; each floor is generated on a worker the same way. The pad: the left
// stick moves, A swings the sword (held, it chains a three-blow combo), B rolls, X shoots, Y drinks a potion, the right
// trigger (or BLACK) lets out the Ember Burst, START pauses, BACK shows the frame statistics. Left alone for half a minute, the title
// plays a demo (the test bot of game/autoplay.hpp).
//
// The log: "brick_and_mortal: ready" once the title screen reads the pads, a line per state change and per input acted on,
// and the frame statistics every five seconds, to the debug output and D:\log.txt.

#include "audio/audio.hpp"
#include "console/console.hpp"
#include "game/autoplay.hpp"
#include "game/game.hpp"
#include "hud/hud.hpp"
#include "maths/maths.hpp"
#include "menus/menus.hpp"
#include "render/render.hpp"
#include "render/textures.hpp"
#include "scene/scene.hpp"
#include "story/story.hpp"
#include "world/world.hpp"

#include <GL/gl.h>
#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

namespace {

using namespace brick_and_mortal;
namespace gl = xodk::graphics::gl;
using Clock = std::chrono::steady_clock;

enum class Mode : uint8_t {
    TITLE,
    PROLOGUE,  // a new run's story cards
    GENERATING,
    PLAYING,
    PAUSED,
    DEFEAT,
    ENDING,    // the last boss is down: the cut scene, then the epilogue
};

const char *DescribeMode(Mode mode)
{
    switch (mode) {
    case Mode::TITLE:
        return "title";
    case Mode::PROLOGUE:
        return "prologue";
    case Mode::GENERATING:
        return "generating";
    case Mode::PLAYING:
        return "playing";
    case Mode::PAUSED:
        return "paused";
    case Mode::DEFEAT:
        return "defeat";
    case Mode::ENDING:
        return "ending";
    }
    return "?";
}

// --- The pads

// Every pad's buttons and sticks, merged: any pad can play.
struct PadState {
    bool buttons[SDL_GAMEPAD_BUTTON_COUNT];
    float leftX, leftY;
    float rightTrigger, leftTrigger;
};

struct Pads {
    SDL_Gamepad *open[4];
    PadState now;
    PadState before;
    bool anyConnected;
};
Pads pads{};

void OpenPad(SDL_JoystickID id)
{
    for (SDL_Gamepad *&slot : pads.open) {
        if (slot == nullptr) {
            slot = SDL_OpenGamepad(id);
            Log("brick_and_mortal: pad connected\n");
            return;
        }
    }
}

void ClosePad(SDL_JoystickID id)
{
    for (SDL_Gamepad *&slot : pads.open) {
        if (slot != nullptr && SDL_GetGamepadID(slot) == id) {
            SDL_CloseGamepad(slot);
            slot = nullptr;
            Log("brick_and_mortal: pad removed\n");
        }
    }
}

float StickValue(Sint16 raw)
{
    float value = static_cast<float>(raw) / 32767.0f;
    // A dead zone, then the rest rescaled so small pushes still move.
    constexpr float DEAD = 0.22f;
    if (std::fabs(value) < DEAD)
        return 0.0f;
    return (value - std::copysign(DEAD, value)) / (1.0f - DEAD);
}

void ReadPads()
{
    pads.before = pads.now;
    pads.now = {};
    pads.anyConnected = false;
    for (SDL_Gamepad *pad : pads.open) {
        if (pad == nullptr)
            continue;
        pads.anyConnected = true;
        for (int button = 0; button < SDL_GAMEPAD_BUTTON_COUNT; button++)
            pads.now.buttons[button] = pads.now.buttons[button] || SDL_GetGamepadButton(pad, static_cast<SDL_GamepadButton>(button));
        float x = StickValue(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX));
        float y = -StickValue(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY));
        if (std::fabs(x) + std::fabs(y) > std::fabs(pads.now.leftX) + std::fabs(pads.now.leftY)) {
            pads.now.leftX = x;
            pads.now.leftY = y;
        }
        pads.now.rightTrigger = std::max(pads.now.rightTrigger, static_cast<float>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) / 32767.0f);
        pads.now.leftTrigger = std::max(pads.now.leftTrigger, static_cast<float>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) / 32767.0f);
    }
    // The d-pad moves too.
    if (pads.now.buttons[SDL_GAMEPAD_BUTTON_DPAD_LEFT])
        pads.now.leftX = -1.0f;
    if (pads.now.buttons[SDL_GAMEPAD_BUTTON_DPAD_RIGHT])
        pads.now.leftX = 1.0f;
    if (pads.now.buttons[SDL_GAMEPAD_BUTTON_DPAD_UP])
        pads.now.leftY = 1.0f;
    if (pads.now.buttons[SDL_GAMEPAD_BUTTON_DPAD_DOWN])
        pads.now.leftY = -1.0f;
}

bool Pressed(SDL_GamepadButton button)
{
    return pads.now.buttons[button] && !pads.before.buttons[button];
}

bool Held(SDL_GamepadButton button)
{
    return pads.now.buttons[button];
}

bool TriggerPressed()
{
    return pads.now.rightTrigger > 0.5f && pads.before.rightTrigger <= 0.5f;
}

void Rumble(float low, float high, float seconds)
{
    for (SDL_Gamepad *pad : pads.open) {
        if (pad != nullptr)
            SDL_RumbleGamepad(pad, static_cast<Uint16>(Clamp(low, 0.0f, 1.0f) * 65535.0f), static_cast<Uint16>(Clamp(high, 0.0f, 1.0f) * 65535.0f),
                              static_cast<Uint32>(seconds * 1000.0f));
    }
}

// Built with BRICK_AND_MORTAL_AUTOPLAY, the bot plays and every screen moves on by itself.
#ifdef BRICK_AND_MORTAL_AUTOPLAY
constexpr bool AUTOPLAY = true;
#else
constexpr bool AUTOPLAY = false;
#endif
// Built with BRICK_AND_MORTAL_START_FLOOR=N, a run starts on floor N with gear to match (for testing the deeper floors).
#ifdef BRICK_AND_MORTAL_START_FLOOR
constexpr int START_FLOOR = BRICK_AND_MORTAL_START_FLOOR;
#else
constexpr int START_FLOOR = 1;
#endif

// --- Records

constexpr const char *RECORDS_SAVE = "Records";

Records LoadRecords()
{
    Records records;
    std::string folder;
    if (xodk::console::saves::OpenSave(RECORDS_SAVE, &folder) != xodk::console::saves::SaveResult::SUCCESS)
        return records;
    std::string contents;
    std::string path = folder + "records.txt";
    if (xodk::runtime::files::safe_save::ReadFileContents(path.c_str(), &contents) != xodk::runtime::files::safe_save::Result::SUCCESS)
        return records;
    std::sscanf(contents.c_str(), "%d %d %d %f", &records.deepestFloor, &records.victories, &records.mostGems, &records.fastestVictory);
    return records;
}

void SaveRecords(const Records &records)
{
    std::string folder;
    xodk::console::saves::SaveResult opened = xodk::console::saves::OpenSave(RECORDS_SAVE, &folder);
    if (opened != xodk::console::saves::SaveResult::SUCCESS) {
        Log("brick_and_mortal: records not saved: %s\n", xodk::console::saves::DescribeSaveResult(opened));
        return;
    }
    char contents[96];
    std::snprintf(contents, sizeof(contents), "%d %d %d %.1f\n", records.deepestFloor, records.victories, records.mostGems,
                  static_cast<double>(records.fastestVictory));
    std::string path = folder + "records.txt";
    auto result = xodk::runtime::files::safe_save::ReplaceFileContents(path.c_str(), contents);
    if (result != xodk::runtime::files::safe_save::Result::SUCCESS)
        Log("brick_and_mortal: records not saved: %s\n", xodk::runtime::files::safe_save::DescribeResult(result));
}

void UpdateRecords(Records &records, const Game &game, bool victory)
{
    // Test builds (the bot, a later starting floor) keep no records; a demo ends before it would.
    if (AUTOPLAY || START_FLOOR > 1)
        return;
    records.deepestFloor = std::max(records.deepestFloor, game.floorNumber);
    records.mostGems = std::max(records.mostGems, game.player.gems);
    if (victory) {
        records.victories++;
        if (records.fastestVictory <= 0.0f || game.runSeconds < records.fastestVictory)
            records.fastestVictory = std::floor(game.runSeconds);
    }
    SaveRecords(records);
}

// --- Start-up

[[noreturn]] void ShowError(const char *what)
{
    Log("brick_and_mortal: could not start: %s\n", what);
    SDL_Quit();
    if (xodk::graphics::video::SetMode(640, 480, 32, xodk::graphics::video::DEFAULT_REFRESH_HZ)) {
        xodk::debug::screen::Print("Brick & Mortal could not start:\n\n%s\n", what);
    }
    for (;;)
        SDL_Delay(1000);
}

bool IsModeOffered(int width, int height)
{
    int count = 0;
    SDL_DisplayMode **modes = SDL_GetFullscreenDisplayModes(SDL_GetPrimaryDisplay(), &count);
    bool offered = false;
    for (int index = 0; index < count && modes != nullptr; index++)
        offered = offered || (modes[index]->w == width && modes[index]->h == height);
    SDL_free(modes);
    return offered;
}

// 16-bit colour (dithered) halves the bandwidth of every pixel; Z24S8 keeps Z-cull. No multisampling: on a console
// two samples a pixel took the world from 3.3 to 9 ms of GPU time at 720p, the budget the effects spend instead.
SDL_Window *OpenWindow(SDL_GLContext &context)
{
    screen = IsModeOffered(1280, 720) ? Screen{1280, 720} : Screen{640, 480};
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 5);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 6);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 5);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_Window *window = SDL_CreateWindow("Brick & Mortal", screen.width, screen.height, SDL_WINDOW_OPENGL);
    context = window != nullptr ? SDL_GL_CreateContext(window) : nullptr;
    if (context == nullptr) {
        Log("brick_and_mortal: no window: %s\n", SDL_GetError());
        if (window != nullptr)
            SDL_DestroyWindow(window);
        return nullptr;
    }
    Log("brick_and_mortal: %d x %d, 16-bit colour, Z24S8\n", screen.width, screen.height);
    return window;
}

// --- Background work

// One job on a worker thread: the main thread draws while it runs and checks done.
struct Job {
    std::thread thread;
    std::atomic<bool> done{false};
    std::atomic<float> progress{0.0f};
};

// --- The run

struct Title {
    SDL_Window *window;
    Game game;
    World pendingWorld;
    Job worldJob;
    Mode mode = Mode::TITLE;
    Mode afterGenerating = Mode::PLAYING;
    int generatingFloor = 1;  // the floor being made (the loading screen names it)
    float modeTime = 0.0f;
    float fade = 1.0f;
    bool showStatistics = false;
    bool demo = false;       // the bot plays, from the title screen left alone
    Run run;                 // the run being played, saved at each floor's end (no name: not saved, as the demo's)
    bool justSaved = false;  // the floor being made comes after a save: the loading screen says so
    bool menusReady = false; // the title's menus opened (XODK UI over the scene)
    Run pendingRun;          // a new run waiting while its prologue plays
    int prologueCard = 0;
    float deadFor = 0.0f;    // seconds since the hero fell
    Records records;
    SceneBatches batches;
    gl::FrameStatistics *statistics = nullptr;
    char statisticsLine[256] = {};
};

void SetMode(Title &title, Mode mode)
{
    Log("brick_and_mortal: state %s\n", DescribeMode(mode));
    title.mode = mode;
    title.modeTime = 0.0f;
    // Back at the title: its menus from the start, the runs read again.
    if (mode == Mode::TITLE && title.menusReady)
        ResetMenus(DescribeRecords(title.records));
}

uint32_t NewSeed()
{
    auto ticks = static_cast<uint32_t>(SDL_GetPerformanceCounter());
    return (ticks * 2654435761u) ^ 0x5EEDu;
}

// The floor behind the title (and the demo's, played on it): a different one each time, from any region, so the
// attract mode does not repeat. Not a guardian's arena or the last floor; a test build keeps to floor 1.
int AttractFloor()
{
    if (AUTOPLAY)
        return 1;
    uint32_t pick = NewSeed() >> 7;
    int floor = 1 + static_cast<int>(pick % (FLOOR_COUNT - 1));
    return IsBossFloor(floor) ? floor - 1 : floor;
}

// Gear about as a run would have gathered by a floor (chests give about one sword upgrade every two and a half floors),
// for a test build's later start and the demo on a deeper floor.
void GearForFloor(Game &game, int floor)
{
    if (floor <= 1)
        return;
    game.player.swordLevel = 1 + floor * 2 / 5;
    game.player.armorLevel = std::min(6, floor - 1);
    game.player.fireSwordSeconds = floor >= 3 ? FIRE_SWORD_SECONDS : 0.0f;
    game.player.fireArrowsSeconds = floor >= 3 ? FIRE_ARROWS_SECONDS : 0.0f;
    game.player.maxHealth += 20.0f * static_cast<float>(std::min(floor - 1, 10));
    game.player.health = game.player.maxHealth;
}

// Starts making a floor on the worker; the title shows the loading screen until it is done.
void BeginFloor(Title &title, int floorNumber, Mode after)
{
    if (title.worldJob.thread.joinable())
        title.worldJob.thread.join();
    title.worldJob.done = false;
    uint32_t seed = NewSeed();
    title.worldJob.thread = std::thread([&title, floorNumber, seed]() {
        auto start = Clock::now();
        GenerateWorld(title.pendingWorld, floorNumber, seed);
        float milliseconds = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
        Log("brick_and_mortal: floor %d (seed %08X) made in %d ms: %zu rooms, %zu torches, %zu enemies\n", floorNumber, static_cast<unsigned>(seed),
            static_cast<int>(milliseconds), title.pendingWorld.rooms.size(), title.pendingWorld.torches.size(), title.pendingWorld.spawns.size());
        title.worldJob.done = true;
    });
    title.afterGenerating = after;
    title.generatingFloor = floorNumber;
    SetMode(title, Mode::GENERATING);
}

void FinishFloor(Title &title)
{
    title.worldJob.thread.join();
    std::swap(title.game.world, title.pendingWorld);
    UploadWorld(title.game.world);
    StartFloor(title.game);
    PlayMusic(title.game.world.bossFloor ? Music::BOSS : Music::DUNGEON);
    title.fade = 1.0f;
    SetMode(title, title.afterGenerating);
}

// The pad's input for play; logged per press unless quiet (the bot presses too often for the debugger's log).
Input ReadGameInput(bool quiet)
{
    Input input{};
    input.move = {pads.now.leftX, pads.now.leftY};
    input.attackHeld = Held(SDL_GAMEPAD_BUTTON_SOUTH);
    input.attackPressed = Pressed(SDL_GAMEPAD_BUTTON_SOUTH);
    input.rollPressed = Pressed(SDL_GAMEPAD_BUTTON_EAST);
    input.shootPressed = Pressed(SDL_GAMEPAD_BUTTON_WEST);
    input.potionPressed = Pressed(SDL_GAMEPAD_BUTTON_NORTH);
    // BLACK and WHITE come through as the shoulder buttons.
    input.emberPressed = TriggerPressed() || Pressed(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) || Pressed(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
    if (quiet)
        return input;
    if (input.attackPressed)
        Log("brick_and_mortal: input A\n");
    if (input.rollPressed)
        Log("brick_and_mortal: input B\n");
    if (input.shootPressed)
        Log("brick_and_mortal: input X\n");
    if (input.potionPressed)
        Log("brick_and_mortal: input Y\n");
    if (input.emberPressed)
        Log("brick_and_mortal: input EMBER\n");
    return input;
}

// --- Runs

// The pads' presses this frame as the menus take them: the buttons, the D-pad and the left stick as directions, the
// triggers (the keyboard's caret); a direction held repeats, first after 0.4 s, then every 0.08 s.
std::vector<MenuPress> CollectMenuPresses(float seconds)
{
    using xodk::input::gamepad::Button;
    struct Mapping {
        SDL_GamepadButton sdl;
        Button button;
    };
    static constexpr Mapping BUTTONS[] = {
        {SDL_GAMEPAD_BUTTON_SOUTH, Button::A},      {SDL_GAMEPAD_BUTTON_EAST, Button::B},          {SDL_GAMEPAD_BUTTON_WEST, Button::X},
        {SDL_GAMEPAD_BUTTON_NORTH, Button::Y},      {SDL_GAMEPAD_BUTTON_START, Button::START},     {SDL_GAMEPAD_BUTTON_BACK, Button::BACK},
        {SDL_GAMEPAD_BUTTON_DPAD_UP, Button::DPAD_UP}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, Button::DPAD_DOWN},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, Button::DPAD_LEFT}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, Button::DPAD_RIGHT},
    };
    std::vector<MenuPress> presses;
    for (const Mapping &mapping : BUTTONS) {
        // The d-pad also moves the stick's value (ReadPads), so its directions come from the buttons alone.
        if (Pressed(mapping.sdl))
            presses.push_back({mapping.button, false});
    }
    if (pads.now.rightTrigger > 0.5f && pads.before.rightTrigger <= 0.5f)
        presses.push_back({Button::RIGHT_TRIGGER, false});
    if (pads.now.leftTrigger > 0.5f && pads.before.leftTrigger <= 0.5f)
        presses.push_back({Button::LEFT_TRIGGER, false});
    // The held direction, from the d-pad or the stick, repeating.
    static Button heldDirection = Button::A;
    static float heldFor = 0.0f;
    static float sinceRepeat = 0.0f;
    Button direction = Button::A;
    bool dpad = Held(SDL_GAMEPAD_BUTTON_DPAD_UP) || Held(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || Held(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || Held(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    if (pads.now.leftY > 0.6f)
        direction = dpad ? Button::DPAD_UP : Button::LEFT_STICK_UP;
    else if (pads.now.leftY < -0.6f)
        direction = dpad ? Button::DPAD_DOWN : Button::LEFT_STICK_DOWN;
    else if (pads.now.leftX < -0.6f)
        direction = dpad ? Button::DPAD_LEFT : Button::LEFT_STICK_LEFT;
    else if (pads.now.leftX > 0.6f)
        direction = dpad ? Button::DPAD_RIGHT : Button::LEFT_STICK_RIGHT;
    if (direction == Button::A) {
        heldDirection = Button::A;
        return presses;
    }
    if (direction != heldDirection) {
        heldDirection = direction;
        heldFor = 0.0f;
        sinceRepeat = 0.0f;
        if (!dpad)
            presses.push_back({direction, false});
        return presses;
    }
    heldFor += seconds;
    sinceRepeat += seconds;
    if (heldFor > 0.4f && sinceRepeat > 0.08f) {
        sinceRepeat = 0.0f;
        presses.push_back({direction, true});
    }
    return presses;
}

// Starts a run on floor, the hero as its checkpoint there has them, under its difficulty.
void StartRun(Title &title, const Run &run, int floor)
{
    Game &game = title.game;
    ResetRun(game);
    title.run = run;
    game.difficulty = run.difficulty;
    const Checkpoint &checkpoint = run.checkpoints[floor];
    game.player.health = checkpoint.health;
    game.player.maxHealth = checkpoint.maxHealth;
    game.player.swordLevel = checkpoint.swordLevel;
    game.player.armorLevel = checkpoint.armorLevel;
    game.player.bowLevel = checkpoint.bowLevel;
    game.player.arrows = checkpoint.arrows;
    game.player.gems = checkpoint.gems;
    game.kills = checkpoint.kills;
    game.runSeconds = checkpoint.runSeconds;
    game.floorNumber = floor;
    title.justSaved = false;
    Log("brick_and_mortal: run \"%s\" (%s) on floor %d\n", run.name.c_str(), DescribeDifficulty(run.difficulty), floor);
    BeginFloor(title, floor, Mode::PLAYING);
}

// A checkpoint at a floor's end: the hero as they set out on nextFloor, which becomes where the run left off.
bool SaveCheckpoint(Title &title, int nextFloor)
{
    const Player &player = title.game.player;
    Run &run = title.run;
    Checkpoint &checkpoint = run.checkpoints[nextFloor];
    checkpoint.reached = true;
    checkpoint.health = std::max(player.health, player.maxHealth * 0.5f);
    checkpoint.maxHealth = player.maxHealth;
    checkpoint.swordLevel = player.swordLevel;
    checkpoint.armorLevel = player.armorLevel;
    checkpoint.bowLevel = player.bowLevel;
    checkpoint.arrows = player.arrows;
    checkpoint.gems = player.gems;
    checkpoint.kills = title.game.kills;
    checkpoint.runSeconds = title.game.runSeconds;
    run.latestFloor = nextFloor;
    run.deepestFloor = std::max(run.deepestFloor, nextFloor);
    return WriteRun(run);
}

// --- Drawing

// GL errors reported since the last statistics line (a few a period at most).
int glErrorsReported = 0;

// Logs a GL error raised since the last check, naming the step it followed.
void CheckGl(const char *where)
{
    GLenum error = glGetError();
    if (error != GL_NO_ERROR && glErrorsReported < 4) {
        glErrorsReported++;
        Log("brick_and_mortal: GL error 0x%04X after %s\n", error, where);
    }
}

// Draws the play's scene from game.camera as it stands: the passes, the bloom and the grade (the HUD comes after).
// hideHero leaves the hero out (the mob gallery shows them only in their own views).
void RenderScene(Title &title, Vector3 fogFocus, bool fade, bool hideHero)
{
    Game &game = title.game;
    BuildScene(game, title.batches);
    if (hideHero)
        title.batches.hero.Clear();
    FrameSettings settings{};
    settings.camera = &game.camera;
    for (int light = 0; light < title.batches.lightCount; light++)
        settings.lights[light] = title.batches.lights[light];
    settings.lightCount = title.batches.lightCount;
    settings.fogFocus = fogFocus;
    settings.lavaHeat = game.lavaHeat;
    settings.fadeCentre = game.player.position;
    settings.fade = fade;
    settings.fogStart = 11.0f;
    settings.fogEnd = 20.0f;
    settings.time = game.time + title.modeTime;
    CheckGl("before scene");
    SetUpFrame(settings);
    // Off screen first: the lantern's shadow map (from the hero, the enemies and the props as well as the world), then
    // the water's mirror image when water is near.
    gl::BeginPass(title.statistics, "shadow map");
    RenderShadowMap({&title.batches.hero, &title.batches.enemies, &title.batches.props});
    CheckGl("shadow map");
    gl::BeginPass(title.statistics, "reflection");
    RenderReflection({&title.batches.hero, &title.batches.enemies, &title.batches.props}, title.batches.glows);
    CheckGl("reflection");
    gl::BeginPass(title.statistics, "world");
    BeginScene();
    DrawWorld();
    CheckGl("world");
    DrawLiquids();
    CheckGl("liquids");
    gl::BeginPass(title.statistics, "characters");
    // The hero's silhouette first, against the world alone: it shows only where something hides them (the fade clears
    // walls on the line of sight, not every pillar), and the hero drawn next covers it wherever they are in view.
    DrawSilhouettes(title.batches.hero, {0.3f, 0.9f, 1.0f, 0.45f});
    DrawEntities(title.batches.hero);
    DrawEntities(title.batches.enemies);
    DrawEntities(title.batches.props, false, 0.35f);
    CheckGl("entities");
    gl::BeginPass(title.statistics, "effects");
    DrawShadows(title.batches.shadows);
    DrawMist(title.batches.mist);
    // The faded walls after everything on the floor beneath them (the mist too), so they lie over it, not under.
    DrawFadedWalls();
    CheckGl("faded walls");
    DrawSprites(title.batches.sprites, false);
    DrawSmoke(title.batches.smoke);
    DrawSprites(title.batches.glows, true);
    CheckGl("sprites");
    EndScene();
    gl::BeginPass(title.statistics, "bloom");
    RenderBloom(title.batches.glows);
    CheckGl("bloom");
    gl::BeginPass(title.statistics, "grade");
    // The ending warms the floor's grade towards a hearth's gold.
    const Vector3 hearth{1.0f, 0.88f, 0.7f};
    RenderGrade(game.world.theme->grade + (hearth - game.world.theme->grade) * game.warmth);
    CheckGl("grade");
    gl::BeginPass(title.statistics, "hud");
}

void DrawPlay(Title &title, bool titleCamera)
{
    Game &game = title.game;
    // The play's own view every frame, whatever the ending (or anything else) left the camera at.
    game.camera.pitch = 0.92f;
    game.camera.verticalFieldOfView = 0.5f;
    if (titleCamera) {
        // On the title screen the camera circles the first room slowly.
        game.camera.target = game.world.start + Vector3{0.0f, 0.5f, 0.0f};
        game.camera.yaw = PI * 0.25f + 0.35f * std::sin(title.modeTime * 0.15f);
        game.camera.distance = 22.0f;
        game.camera.shake = {};
        UpdateCamera(game.camera);
    } else {
        game.camera.yaw = PI * 0.25f;
        game.camera.distance = 21.0f;
    }
    RenderScene(title, titleCamera ? game.camera.target : game.player.position, !titleCamera, false);
}

// --- The ending

void HandleSounds(Game &game)
{
    for (const SoundEvent &event : game.sounds)
        PlayEffect(event);
    game.sounds.clear();
}

// The ending: the cut scene in the Ember King's arena (UpdateEnding scripts it, this frames it with a camera and
// captions), then the epilogue rolling over black. START skips to the epilogue; A at its end goes back to the title.
void DrawEnding(Title &title, float seconds)
{
    Game &game = title.game;
    if (game.endingTime < ENDING_EPILOGUE_START) {
        float before = std::max(0.0f, game.endingTime);
        if (Pressed(SDL_GAMEPAD_BUTTON_START) && game.endingTime > 1.0f) {
            Log("brick_and_mortal: ending skipped\n");
            game.endingTime = ENDING_EPILOGUE_START;
            return;
        }
        UpdateEnding(game, seconds);
        HandleSounds(game);
        float time = game.endingTime;
        // The music turns from the fight's to the dungeon's own as the stone takes the fire.
        if (before < ENDING_FLARE && time >= ENDING_FLARE)
            PlayMusic(Music::DUNGEON);
        // The camera: round the fallen King, then on the hero and the seal, rising away as the city is saved, then
        // down close over the seal for the last ember.
        Vector3 centre = game.cornerstone;
        auto smooth = [](float value) {
            value = Clamp(value, 0.0f, 1.0f);
            return value * value * (3.0f - 2.0f * value);
        };
        float rise = smooth((time - ENDING_WARM_START - 1.0f) / 7.0f);
        float close = smooth((time - ENDING_EMBER) / 3.0f);
        Camera &camera = game.camera;
        camera.yaw = time < ENDING_WALK_START ? PI * 0.25f - 0.7f + time * 0.1f : PI * 0.25f + (time - ENDING_WALK_START) * 0.02f;
        // Close in by narrowing the view, not by coming near: the projection's near plane is 10 units out, and anything
        // nearer the camera than that is cut away.
        camera.pitch = (0.5f + 0.8f * rise) + (0.95f - (0.5f + 0.8f * rise)) * close;
        camera.distance = ((time < ENDING_WALK_START ? 17.0f : 14.0f) + 18.0f * rise) * (1.0f - close) + 17.0f * close;
        camera.verticalFieldOfView = 0.5f - 0.3f * close;
        camera.target = centre + Vector3{0.0f, (1.0f + 2.0f * rise) * (1.0f - close), 0.0f};
        // The ground's shake: a fast, small tremor (a slow sway sickens), and the pad's rumble with it.
        camera.shake = Vector3{std::sin(time * 71.0f), 0.5f * std::sin(time * 83.0f), std::cos(time * 59.0f)} * (0.72f * game.shake);
        if (game.rumbleSeconds > 0.0f)
            Rumble(game.rumbleLow, game.rumbleHigh, std::min(game.rumbleSeconds, 0.1f));
        UpdateCamera(camera);
        RenderScene(title, centre, false, false);
        // The caption showing now, faded in and out.
        std::span<const Caption> captions = EndingCaptions();
        const char *caption = nullptr;
        float captionAlpha = 0.0f;
        for (size_t index = 0; index < captions.size(); index++) {
            float from = captions[index].from;
            float until = index + 1 < captions.size() ? captions[index + 1].from : ENDING_FADE_START + 1.5f;
            if (time >= from && time < until) {
                caption = captions[index].text;
                captionAlpha = std::min(1.0f, (time - from) * 1.5f) * std::min(1.0f, (until - 0.3f - time) * 1.5f);
            }
        }
        // Down over the seal, the rest of the arena darkens round the ember.
        if (close > 0.0f)
            DrawFade(0.55f * close);
        DrawCaption(caption, captionAlpha, std::min(1.0f, time * 0.8f));
        if (time > ENDING_FADE_START)
            DrawFade((time - ENDING_FADE_START) / (ENDING_EPILOGUE_START - ENDING_FADE_START));
        return;
    }
    // The epilogue, and the run's own numbers.
    game.endingTime += seconds;
    float scroll = game.endingTime - ENDING_EPILOGUE_START;
    char numbers[160];
    int wholeSeconds = static_cast<int>(game.runSeconds);
    std::snprintf(numbers, sizeof(numbers), "%s - %s - %d:%02d - %d FOES - %d GEMS", title.run.name.empty() ? "UNSAVED RUN" : title.run.name.c_str(),
                  DescribeDifficulty(game.difficulty), wholeSeconds / 60, wholeSeconds % 60, game.kills, game.player.gems);
    std::span<const char *const> lines = EpilogueLines();
    bool done = scroll > 18.0f;
    DrawEpilogue(lines.data(), static_cast<int>(lines.size()), numbers, EpilogueEnd(), scroll, done);
    if ((done && (Pressed(SDL_GAMEPAD_BUTTON_SOUTH) || Pressed(SDL_GAMEPAD_BUTTON_START))) || (AUTOPLAY && scroll > 20.0f)) {
        Log("brick_and_mortal: ending done\n");
        game.endingTime = -1.0f;
        game.warmth = 0.0f;
        BeginFloor(title, AttractFloor(), Mode::TITLE);
    }
}

// --- The mob gallery

// Built with BRICK_AND_MORTAL_GALLERY, the title shows every mob, one at a time in the first room under the lantern,
// from four views each (in play, front three-quarter, side, back), logging "gallery N VIEW NAME" as each view comes up,
// so a script can take a screenshot of it. Nothing moves but the idle animations and the flames.
#ifdef BRICK_AND_MORTAL_GALLERY
constexpr bool GALLERY = true;
#else
constexpr bool GALLERY = false;
#endif

struct GalleryEntry {
    const char *name;
    EnemyKind kind;
    bool hero;      // the hero instead of an enemy
    bool special;   // the hero: fire sword and aura shield; a Sapper: its fuse lit; a Shambler: burning and charred
    float size;     // how tall it stands, for the camera's distance
};

constexpr GalleryEntry GALLERY_ENTRIES[] = {
    {"HERO", EnemyKind::SHAMBLER, true, false, 1.6f},
    {"HERO FIRE SWORD AURA", EnemyKind::SHAMBLER, true, true, 1.6f},
    {"SHAMBLER", EnemyKind::SHAMBLER, false, false, 1.6f},
    {"SHAMBLER BURNING", EnemyKind::SHAMBLER, false, true, 1.6f},
    {"BONE ARCHER", EnemyKind::BONE_ARCHER, false, false, 1.6f},
    {"SLIME", EnemyKind::SLIME, false, false, 0.9f},
    {"SMALL SLIME", EnemyKind::SMALL_SLIME, false, false, 0.6f},
    {"BRUTE", EnemyKind::BRUTE, false, false, 2.1f},
    {"SAPPER", EnemyKind::SAPPER, false, false, 1.5f},
    {"SAPPER FUSE LIT", EnemyKind::SAPPER, false, true, 2.0f},
    {"WARDEN", EnemyKind::WARDEN, false, false, 3.4f},
    {"BROOD MOTHER", EnemyKind::BROOD_MOTHER, false, false, 2.6f},
    {"BONE LORD", EnemyKind::BONE_LORD, false, false, 4.0f},
    {"EMBER KING", EnemyKind::EMBER_KING, false, false, 4.0f},
};
constexpr int GALLERY_VIEWS = 4;
constexpr const char *GALLERY_VIEW_NAMES[GALLERY_VIEWS] = {"PLAY", "FRONT", "SIDE", "BACK"};
constexpr float GALLERY_VIEW_SECONDS = 3.0f;

struct Gallery {
    int shot = -1;        // entry x GALLERY_VIEWS + view; -1 before the first
    float shotTime = 0.0f;
    bool announced = false;
};
Gallery gallery;

void DrawGallery(Title &title, float seconds)
{
    Game &game = title.game;
    constexpr int SHOTS = static_cast<int>(sizeof(GALLERY_ENTRIES) / sizeof(GALLERY_ENTRIES[0])) * GALLERY_VIEWS;
    gallery.shotTime += seconds;
    if (gallery.shot < 0 || gallery.shotTime >= GALLERY_VIEW_SECONDS) {
        gallery.shot = (gallery.shot + 1) % SHOTS;
        gallery.shotTime = 0.0f;
        gallery.announced = false;
    }
    const GalleryEntry &entry = GALLERY_ENTRIES[gallery.shot / GALLERY_VIEWS];
    int view = gallery.shot % GALLERY_VIEWS;
    game.time += seconds;
    // The mob stands at the start, the hero (and so the lantern) with it.
    Vector3 place = game.world.start;
    game.player = Player{};
    game.player.position = place;
    game.enemies.clear();
    game.particles.clear();
    game.rings.clear();
    game.texts.clear();
    game.pickups.clear();
    float facing = PI * 0.25f;  // the play camera's yaw: a mob at this yaw faces it
    const float yaws[GALLERY_VIEWS] = {facing, facing + 0.6f, facing + PI * 0.5f, facing + PI};
    if (entry.hero) {
        game.player.yaw = yaws[view];
        if (entry.special) {
            game.player.fireSwordSeconds = FIRE_SWORD_SECONDS;
            game.player.aura = AURA_SECONDS;
        }
    } else {
        Enemy enemy{};
        enemy.kind = entry.kind;
        enemy.position = place;
        enemy.yaw = yaws[view];
        enemy.health = 1.0f;
        enemy.maxHealth = 1.0f;
        enemy.state = EnemyState::IDLE;
        enemy.walkCycle = game.time * 0.5f;
        enemy.room = -1;
        if (entry.special && entry.kind == EnemyKind::SAPPER) {
            enemy.state = EnemyState::WINDUP;
            enemy.stateTime = 0.4f + std::fmod(game.time, 0.8f);
        } else if (entry.special) {
            enemy.burning = 5.0f;
            enemy.fire = 1.0f;
            enemy.charred = 0.6f;
        }
        game.enemies.push_back(enemy);
        // The hero steps aside, out of view, but keeps the lantern over the mob.
        game.player.position = place + Vector3{0.0f, 0.0f, 0.01f};
    }
    // The views: as in play, then close and low from three sides (the mob turns, the camera stays).
    game.camera.yaw = facing;
    game.camera.shake = {};
    // Close views zoom (a narrow field of view from afar) rather than come near: the projection's near plane is 10 units
    // out, so a camera nearer than that would cut the mob away.
    if (view == 0) {
        game.camera.pitch = 0.92f;
        game.camera.distance = 21.0f;
        game.camera.verticalFieldOfView = 0.5f;
        game.camera.target = place + Vector3{0.0f, 1.0f, 0.0f};
    } else {
        game.camera.pitch = 0.42f;
        game.camera.distance = 24.0f;
        game.camera.verticalFieldOfView = 2.0f * std::atan((entry.size * 0.75f + 0.5f) / game.camera.distance);
        game.camera.target = place + Vector3{0.0f, entry.size * 0.5f, 0.0f};
    }
    UpdateCamera(game.camera);
    RenderScene(title, place, true, !entry.hero);
    // Announced once the view has settled for a moment (its first frames may still carry the last one's light).
    if (!gallery.announced && gallery.shotTime > 0.5f) {
        gallery.announced = true;
        Log("brick_and_mortal: gallery %d %s %s\n", gallery.shot, GALLERY_VIEW_NAMES[view], entry.name);
    }
}

// --- The frame

void Frame(Title &title, float seconds)
{
    Game &game = title.game;
    title.modeTime += seconds;
    if (Pressed(SDL_GAMEPAD_BUTTON_BACK))
        title.showStatistics = !title.showStatistics;
    if (GALLERY && title.mode == Mode::TITLE) {
        DrawGallery(title, seconds);
        return;
    }
    switch (title.mode) {
    case Mode::PROLOGUE: {
        // The story's cards over the title's scene: each for a while or until A, START skips them all.
        constexpr float CARD_SECONDS = 7.0f;
        std::span<const char *const> cards = PrologueCards();
        DrawPlay(title, true);
        bool next = Pressed(SDL_GAMEPAD_BUTTON_SOUTH) || title.modeTime > CARD_SECONDS;
        if (next) {
            title.prologueCard++;
            title.modeTime = 0.0f;
        }
        if (Pressed(SDL_GAMEPAD_BUTTON_START) || title.prologueCard >= static_cast<int>(cards.size())) {
            Log("brick_and_mortal: prologue done\n");
            StartRun(title, title.pendingRun, 1);
            return;
        }
        float alpha = std::min(1.0f, title.modeTime * 2.0f) * std::min(1.0f, (CARD_SECONDS - title.modeTime) * 2.0f);
        DrawStoryCard(cards[static_cast<size_t>(title.prologueCard)], alpha);
        return;
    }
    case Mode::GENERATING: {
        // Going down, the loading screen stays long enough to read the floor's note (A goes on sooner).
        bool reading = title.afterGenerating == Mode::PLAYING && !AUTOPLAY && !title.demo;
        bool read = !reading || title.modeTime > 3.5f || (title.modeTime > 0.6f && Pressed(SDL_GAMEPAD_BUTTON_SOUTH));
        if (title.worldJob.done && read) {
            FinishFloor(title);
            break;
        }
        char subtitle[48];
        int floor = title.generatingFloor;
        std::snprintf(subtitle, sizeof(subtitle), title.justSaved && title.afterGenerating != Mode::TITLE ? "FLOOR %d   GAME SAVED" : "FLOOR %d", floor);
        // Going down, the floor's mason's mark.
        const char *note = title.afterGenerating == Mode::PLAYING ? FloorNote(floor) : nullptr;
        DrawLoadingScreen(std::min(0.95f, title.modeTime * 2.0f), ThemeOf(floor).name, subtitle, title.modeTime, note);
        return;
    }
    case Mode::TITLE: {
        title.fade = std::max(0.0f, title.fade - seconds * 1.5f);
        DrawPlay(title, true);
        DrawTitleScreen(title.modeTime, std::min(1.0f, title.modeTime * 2.0f), !title.menusReady);
        CheckGl("title screen");
        DrawFade(title.fade);
        CheckGl("fade");
        // The menus (XODK UI) over it all: continue, a new run, or a saved one.
        std::vector<MenuPress> presses = CollectMenuPresses(seconds);
        MenuChoice choice = title.menusReady ? UpdateMenus(presses) : MenuChoice{};
        if (choice.start) {
            PlayEffect({Sound::MENU_SELECT, 1.0f, 1.0f, 0.0f});
            // A run that has not yet left the first floor opens with the story.
            if (choice.floor == 1 && choice.run.deepestFloor == 1 && !choice.run.won) {
                title.pendingRun = choice.run;
                title.prologueCard = 0;
                SetMode(title, Mode::PROLOGUE);
                return;
            }
            StartRun(title, choice.run, choice.floor);
            return;
        }
        // Left alone for half a minute, the title plays a demo; a test build starts by itself.
        title.demo = !AUTOPLAY && title.modeTime > 30.0f && (!title.menusReady || AreMenusIdle());
        bool startUnsaved = (!title.menusReady && (Pressed(SDL_GAMEPAD_BUTTON_START) || Pressed(SDL_GAMEPAD_BUTTON_SOUTH))) || (AUTOPLAY && title.modeTime > 3.0f);
        if (startUnsaved || title.demo) {
            Log(title.demo ? "brick_and_mortal: demo\n" : "brick_and_mortal: input START\n");
            ResetRun(game);
            title.run = Run{};
            if (START_FLOOR > 1) {
                GearForFloor(game, START_FLOOR);
                game.floorNumber = START_FLOOR;
                BeginFloor(title, START_FLOOR, Mode::PLAYING);
                return;
            }
            // Unsaved play and the demo go on the floor already made behind the title.
            StartFloor(game);
            GearForFloor(game, game.floorNumber);
            title.fade = 0.6f;
            SetMode(title, Mode::PLAYING);
        }
        return;
    }
    case Mode::PLAYING: {
        title.fade = std::max(0.0f, title.fade - seconds * 2.0f);
        Input input = ReadGameInput(AUTOPLAY || title.demo);
        if (AUTOPLAY || title.demo)
            input = AutoplayInput(game, seconds);
        if (title.demo && (Pressed(SDL_GAMEPAD_BUTTON_START) || Pressed(SDL_GAMEPAD_BUTTON_SOUTH) || !game.player.alive || game.exitReached)) {
            // Any press (or the demo's end) goes back to the title.
            title.demo = false;
            BeginFloor(title, AttractFloor(), Mode::TITLE);
            return;
        }
        UpdateGame(game, input, seconds);
        HandleSounds(game);
        // Only a player's own play rumbles their pad; a demo runs with nobody holding it.
        if (game.rumbleSeconds > 0.0f && !title.demo)
            Rumble(game.rumbleLow, game.rumbleHigh, std::min(game.rumbleSeconds, 0.1f));
        DrawPlay(title, false);
        DrawGameHud(game, seconds);
        CheckGl("game hud");
        if (title.demo)
            DrawDemoBanner(title.modeTime);
        if (game.exitReached) {
            // Into the portal: fade, then make the next floor.
            title.fade = std::min(1.0f, title.fade + seconds * 3.0f + 0.04f);
            if (title.fade >= 1.0f) {
                // A checkpoint: the run is saved to go on from the next floor (not the demo's or a test build's).
                title.justSaved = false;
                if (!title.demo && !title.run.name.empty() && game.floorNumber + 1 <= FLOOR_COUNT)
                    title.justSaved = SaveCheckpoint(title, game.floorNumber + 1);
                game.player.position = {-100.0f, 0.0f, -100.0f};
                BeginFloor(title, game.floorNumber + 1, Mode::PLAYING);
                game.floorNumber++;
                title.records.deepestFloor = std::max(title.records.deepestFloor, game.floorNumber);
            }
        }
        DrawFade(title.fade);
        if (!game.player.alive && title.mode == Mode::PLAYING) {
            title.deadFor += seconds;
            if (title.deadFor > 1.6f) {
                title.deadFor = 0.0f;
                UpdateRecords(title.records, game, false);
                SetMode(title, Mode::DEFEAT);
            }
        }
        // Victory once the Ember King has fallen and all four Cornerstones are held (the Flame from his armour), after
        // a moment for its banner.
        constexpr uint8_t ALL_CORNERSTONES = (1u << CORNERSTONE_COUNT) - 1u;
        if (game.floorNumber >= FLOOR_COUNT && game.cornerstoneTaken && game.cornerstones == ALL_CORNERSTONES && game.cornerstoneAge > 2.5f &&
            title.mode == Mode::PLAYING) {
            UpdateRecords(title.records, game, true);
            // The run is won: it says so in its save.
            if (!title.demo && !title.run.name.empty()) {
                title.run.won = true;
                static_cast<void>(WriteRun(title.run));
            }
            SetMode(title, Mode::ENDING);
        }
        if (Pressed(SDL_GAMEPAD_BUTTON_START) && title.mode == Mode::PLAYING && game.player.alive) {
            Log("brick_and_mortal: input START\n");
            PlayEffect({Sound::MENU_SELECT, 1.0f, 1.0f, 0.0f});
            OpenPauseMenu();
            SetMode(title, Mode::PAUSED);
        }
        return;
    }
    case Mode::PAUSED: {
        DrawPlay(title, false);
        DrawGameHud(game, 0.0f);
        PauseChoice choice = PauseChoice::NONE;
        if (title.menusReady) {
            std::vector<MenuPress> presses = CollectMenuPresses(seconds);
            choice = UpdatePauseMenu(presses, !title.run.name.empty());
        } else {
            // Without the widgets: START resumes, BACK abandons.
            DrawFade(0.5f);
            choice = Pressed(SDL_GAMEPAD_BUTTON_START) ? PauseChoice::RESUME : (Pressed(SDL_GAMEPAD_BUTTON_BACK) ? PauseChoice::ABANDON : PauseChoice::NONE);
        }
        if (choice == PauseChoice::RESUME) {
            Log("brick_and_mortal: input resume\n");
            PlayEffect({Sound::MENU_SELECT, 1.0f, 1.0f, 0.0f});
            SetMode(title, Mode::PLAYING);
        } else if (choice == PauseChoice::ABANDON) {
            Log("brick_and_mortal: input abandon\n");
            PlayEffect({Sound::MENU_SELECT, 1.0f, 0.8f, 0.0f});
            UpdateRecords(title.records, game, false);
            BeginFloor(title, AttractFloor(), Mode::TITLE);
        }
        return;
    }
    case Mode::ENDING:
        DrawEnding(title, seconds);
        return;
    case Mode::DEFEAT: {
        Input idle{};
        UpdateGame(game, idle, seconds);
        game.sounds.clear();
        DrawPlay(title, false);
        DrawDefeatScreen(game, title.modeTime);
        if (title.modeTime > 1.5f && (Pressed(SDL_GAMEPAD_BUTTON_START) || Pressed(SDL_GAMEPAD_BUTTON_SOUTH) || (AUTOPLAY && title.modeTime > 8.0f))) {
            Log("brick_and_mortal: input START\n");
            PlayEffect({Sound::MENU_SELECT, 1.0f, 1.0f, 0.0f});
            BeginFloor(title, AttractFloor(), Mode::TITLE);
        }
        return;
    }
    }
}

}  // namespace

int main()
{
    std::FILE *logFile = OpenLog();
    auto launched = Clock::now();
    if (!SDL_Init(SDL_INIT_VIDEO))
        ShowError(SDL_GetError());
    SDL_GLContext context = nullptr;
    SDL_Window *window = OpenWindow(context);
    if (window == nullptr)
        ShowError("The window or its OpenGL context could not be made.");
    SDL_GL_SetSwapInterval(1);
    if (!InitializeHud())
        ShowError("The font could not be made.");

    // The splash, before anything slow.
    DrawLoadingScreen(0.0f, "BRICK & MORTAL", "WAKING THE DEPTHS", 0.0f);
    SDL_GL_SwapWindow(window);
    Log("brick_and_mortal: splash after %d ms\n", static_cast<int>(std::chrono::duration<float, std::milli>(Clock::now() - launched).count()));

    // The pictures and sounds are made on a worker while the loading screen turns.
    static TexturePixels pixels;
    static AudioData sounds;
    Job assets;
    assets.thread = std::thread([&assets]() {
        auto start = Clock::now();
        PaintTextures(pixels);
        assets.progress = 0.1f;
        float progress = 0.0f;
        std::thread::id self = std::this_thread::get_id();
        static_cast<void>(self);
        SynthesizeAudio(sounds, &progress);
        Log("brick_and_mortal: assets made in %d ms\n", static_cast<int>(std::chrono::duration<float, std::milli>(Clock::now() - start).count()));
        assets.done = true;
    });
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD))
        Log("brick_and_mortal: no gamepads: %s\n", SDL_GetError());
    float loadingTime = 0.0f;
    while (!assets.done) {
        loadingTime += 1.0f / 60.0f;
        DrawLoadingScreen(std::min(0.9f, loadingTime * 0.4f), "BRICK & MORTAL", "WAKING THE DEPTHS", loadingTime);
        SDL_GL_SwapWindow(window);
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_GAMEPAD_ADDED)
                OpenPad(event.gdevice.which);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    assets.thread.join();
    Textures textures = UploadTextures(pixels);
    if (!InitializeRenderer(textures))
        ShowError("The vertex programs could not be loaded.");
    if (!InitializeAudio(sounds))
        Log("brick_and_mortal: running without sound\n");

    static Title title;
    title.window = window;
    title.records = LoadRecords();
    // The title's menus: XODK UI's widgets over the scene (without them, START begins a run that is not saved).
    title.menusReady = !AUTOPLAY && !GALLERY && InitializeMenus();
    if (!title.menusReady && !AUTOPLAY && !GALLERY)
        Log("brick_and_mortal: no menus: runs are not saved\n");
    title.statistics = gl::CreateFrameStatistics({.reportSeconds = 5.0f, .file = logFile, .name = "brick_and_mortal"});
    title.game.random.state = NewSeed() | 1u;
    title.game.camera.target = {48.0f, 1.0f, 48.0f};
    UpdateCamera(title.game.camera);
    BeginFloor(title, AttractFloor(), Mode::TITLE);
    Log("brick_and_mortal: free memory %u KB\n", static_cast<unsigned>(xodk::runtime::memory::GetAvailableMemoryBytes() / 1024));

    auto last = Clock::now();
    bool announcedReady = false;
    for (;;) {
        gl::BeginFrame(title.statistics);
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_GAMEPAD_ADDED)
                OpenPad(event.gdevice.which);
            else if (event.type == SDL_EVENT_GAMEPAD_REMOVED)
                ClosePad(event.gdevice.which);
        }
        ReadPads();
        auto now = Clock::now();
        // A pause (a breakpoint, a screenshot) steps the world a tenth of a second at most.
        float seconds = std::min(0.1f, std::chrono::duration<float>(now - last).count());
        last = now;
        Frame(title, seconds);
        if (!announcedReady && title.mode == Mode::TITLE) {
            announcedReady = true;
            Log("brick_and_mortal: ready\n");
        }
        float musicGain = title.mode == Mode::PAUSED ? 0.4f : 1.0f;
        UpdateAudio(seconds, musicGain);
        if (title.showStatistics) {
            const gl::FrameReport &report = gl::GetLastFrameReport(title.statistics);
            std::snprintf(title.statisticsLine, sizeof(title.statisticsLine), "%.1f FPS  CPU %.2f MS  GPU %.2f MS  %d CHUNKS  %d TRIS  %zu PARTICLES",
                          static_cast<double>(report.framesPerSecond), static_cast<double>(report.averageCpuMilliseconds),
                          static_cast<double>(report.averageGpuMilliseconds), GetDrawnChunkCount(), GetDrawnTriangleCount(), title.game.particles.size());
            DrawStatistics(title.statisticsLine);
        }
        gl::EndPass(title.statistics);
        if (gl::EndFrame(title.statistics)) {
            glErrorsReported = 0;
            Log("brick_and_mortal: %d chunks, %d triangles, %zu particles, %zu enemies\n", GetDrawnChunkCount(), GetDrawnTriangleCount(), title.game.particles.size(),
                title.game.enemies.size());
            GLenum error = glGetError();
            if (error != GL_NO_ERROR)
                Log("brick_and_mortal: GL error 0x%04X\n", error);
        }
        SDL_GL_SwapWindow(window);
    }
}
