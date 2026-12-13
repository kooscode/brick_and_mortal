// Brick & Mortal's play, from the top: a run begun, a floor begun, each frame's update in order, and the camera. The
// parts are in the files beside it, by job (play.hpp lists them).

#include "game/game.hpp"

#include "console/console.hpp"
#include "game/play.hpp"
#include "story/story.hpp"

#include <algorithm>
#include <cstdio>

namespace brick_and_mortal {
void ResetRun(Game &game)
{
    uint32_t seed = game.random.state;
    game.player = Player{};
    game.floorNumber = 1;
    game.kills = 0;
    game.runSeconds = 0.0f;
    game.lastGiftSword = false;
    game.difficulty = Difficulty::NORMAL;
    game.random.state = seed;
}

void StartFloor(Game &game)
{
    World &world = game.world;
    game.floorNumber = world.floorNumber;
    Player &player = game.player;
    player.position = world.start;
    player.push = {};
    player.yaw = PI * 1.25f;
    player.action = PlayerAction::NONE;
    player.alive = true;
    player.invulnerable = 1.0f;
    game.enemies.clear();
    game.projectiles.clear();
    game.pickups.clear();
    game.chests.clear();
    game.particles.clear();
    game.texts.clear();
    game.rings.clear();
    game.bombs.clear();
    // The Cornerstones of the guardians already freed (one region each), their gifts with them.
    game.cornerstones = 0;
    for (int guardian = 0; guardian < 3; guardian++) {
        if (game.floorNumber > (guardian + 1) * BOSS_EVERY)
            game.cornerstones = static_cast<uint8_t>(game.cornerstones | (1u << guardian));
    }
    game.cornerstoneTaken = false;
    game.floorTime = 0.0f;
    game.warmth = 0.0f;
    game.lavaHeat = 1.0f;
    game.kingCrumble = 0.0f;
    game.endingTime = -1.0f;
    game.ally = Ally{};
    game.ally.active = HasCornerstone(game, 2);
    game.ally.position = game.world.start + Vector3{1.0f, 0.0f, 1.0f};
    game.flow = FlowField{};
    game.exitReached = false;
    game.bossDefeated = false;
    game.bossIndex = -1;
    game.hitStop = 0.0f;
    game.shake = 0.0f;
    game.damageVignette = 0.0f;
    // Room for every enemy a floor can ever hold, so references stay valid while slimes split and the warden summons.
    game.enemies.reserve(MAX_ENEMIES);
    for (const Spawn &spawn : world.spawns)
        game.enemies.push_back(MakeEnemy(game, spawn.kind, spawn.position, spawn.room));
    for (const ChestPlacement &placement : world.chests)
        game.chests.push_back({placement.position, placement.yaw, false, 0.0f, placement.gift});
    game.fireGiftOnFloor = false;
    char subtitle[32];
    std::snprintf(subtitle, sizeof(subtitle), "FLOOR %d OF %d", world.floorNumber, FLOOR_COUNT);
    ShowBanner(game, world.theme->name, subtitle);
    UpdateGameCamera(game, 0.0f, true);
}

void UpdateGame(Game &game, const Input &input, float seconds)
{
    game.time += seconds;
    game.bannerTime += seconds;
    game.shake = std::max(0.0f, game.shake - seconds * 2.5f);
    game.damageVignette = std::max(0.0f, game.damageVignette - seconds * 2.0f);
    game.emberFlash = std::max(0.0f, game.emberFlash - seconds * 2.5f);
    game.rumbleSeconds = std::max(0.0f, game.rumbleSeconds - seconds);
    if (game.rumbleSeconds <= 0.0f) {
        game.rumbleLow = 0.0f;
        game.rumbleHigh = 0.0f;
    }
    // A hit pause freezes the fight for a few frames; effects keep moving.
    if (game.hitStop > 0.0f) {
        game.hitStop -= seconds;
        UpdateEffects(game, seconds * 0.25f);
        UpdateGameCamera(game, seconds, false);
        return;
    }
    if (game.player.alive)
        game.runSeconds += seconds;
    // The Ember King speaks on some floors, a while in: a rumble under his words.
    float before = game.floorTime;
    game.floorTime += seconds;
    if (before < EMBER_VOICE_AT && game.floorTime >= EMBER_VOICE_AT && EmberVoice(game.floorNumber) != nullptr) {
        PlaySoundAt(game, Sound::ROAR, game.player.position, 0.55f, 0.55f);
        game.shake = std::max(game.shake, 0.35f);
        Rumble(game, 0.4f, 0.1f, 0.6f);
        Log("brick_and_mortal: ember voice\n");
    }
    // The Brood Nest, its Cornerstone taken: the corruption fades and the light clears.
    if (game.world.bossFloor && game.cornerstoneTaken && RegionOf(game.floorNumber) == 1)
        game.warmth = std::min(1.0f, game.warmth + seconds / 3.0f);
    game.flowTimer -= seconds;
    if (game.flowTimer <= 0.0f) {
        UpdateFlowField(game.world, game.flow, game.player.position);
        game.flowTimer = 0.15f;
    }
    UpdatePlayer(game, input, seconds);
    UpdateAlly(game, seconds);
    UpdateEnemies(game, seconds);
    UpdateProjectiles(game, seconds);
    UpdatePickups(game, seconds);
    UpdateChests(game, seconds);
    EmitAmbience(game, seconds);
    UpdateEffects(game, seconds);
    Explore(game.world, game.player.position, 9);
    if (game.bossDefeated)
        game.bossDefeatedTime += seconds;
    game.cornerstoneAge += seconds;
    // Below the last boss, the portal opens once the guardian's Cornerstone is taken.
    bool exitOpen = !game.world.bossFloor || (game.cornerstoneTaken && game.floorNumber < FLOOR_COUNT);
    if (exitOpen && game.player.alive && DistanceXZ(game.player.position, game.world.exit) < 0.9f && !game.exitReached) {
        game.exitReached = true;
        PlaySoundAt(game, Sound::PORTAL, game.player.position);
    }
    UpdateGameCamera(game, seconds, false);
}

VoiceShown GetEmberVoice(const Game &game)
{
    return {EmberVoice(game.floorNumber), (game.floorTime - EMBER_VOICE_AT) / EMBER_VOICE_SECONDS};
}

void UpdateGameCamera(Game &game, float seconds, bool snap)
{
    const Player &player = game.player;
    Vector3 lookAhead = Forward(player.yaw) * (player.moveSpeed > 0.5f ? 1.2f : 0.4f);
    Vector3 target = player.position + lookAhead + Vector3{0.0f, 0.6f, 0.0f};
    if (snap)
        game.camera.target = target;
    else
        game.camera.target = xodk::math::Lerp(game.camera.target, target, std::min(1.0f, seconds * 5.0f));
    float shake = game.shake * game.shake * 0.5f;
    game.camera.shake = {game.random.Between(-shake, shake), game.random.Between(-shake, shake) * 0.5f, game.random.Between(-shake, shake)};
    UpdateCamera(game.camera);
}

}  // namespace brick_and_mortal
