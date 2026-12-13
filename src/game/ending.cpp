// The ending's cut scene, scripted by its time: the walk to the seal, the four Cornerstones rising into it, the flare,
// the lava cooling, the Ember King's fire flowing into the seal, the light warming.

#include "game/play.hpp"
#include "story/story.hpp"

#include <algorithm>
#include <cmath>

namespace brick_and_mortal {

void UpdateEnding(Game &game, float seconds)
{
    Player &player = game.player;
    if (game.endingTime < 0.0f) {
        // The seal lies where the King's throne stood: the arena's middle.
        game.endingTime = 0.0f;
        game.cornerstone = game.world.exit;
        game.warmth = 0.0f;
        game.lavaHeat = 1.0f;
        game.kingCrumble = 0.0f;
        game.projectiles.clear();
        game.bombs.clear();
        game.rings.clear();
        game.ally.active = false;
        player.action = PlayerAction::NONE;
        player.aura = 0.0f;
        player.fireSwordSeconds = 0.0f;
        // The King's fallen body lies beside the seal (the scene cuts to it), where his armour can be seen to crumble.
        for (Enemy &enemy : game.enemies) {
            if (enemy.kind == EnemyKind::EMBER_KING) {
                enemy.position = game.cornerstone + Vector3{-2.6f, 0.0f, 1.4f};
                enemy.yaw = PI * 0.25f;
            }
        }
    }
    float before = game.endingTime;
    float time = game.endingTime + seconds;
    game.endingTime = time;
    game.time += seconds;
    auto crossed = [before, time](float moment) {
        return before < moment && time >= moment;
    };
    // The walk: to a pace from the seal, to its side as the camera sees it (so neither hides the other).
    Vector3 stand = game.cornerstone + Vector3{2.2f, 0.0f, -0.6f};
    if (time >= ENDING_WALK_START && DistanceXZ(player.position, stand) > 0.05f) {
        Vector3 offset = Flat(stand - player.position);
        float distance = LengthXZ(offset);
        float step = std::min(distance, 2.2f * seconds);
        player.position = player.position + offset / distance * step;
        player.yaw = YawOf(offset.x, offset.z);
        player.moveSpeed = 2.2f;
        player.walkCycle += 2.2f * seconds * 2.6f;
    } else {
        player.moveSpeed = 0.0f;
        if (time >= ENDING_WALK_START)
            player.yaw = YawOf(game.cornerstone.x - player.position.x, game.cornerstone.z - player.position.z);
    }
    // Until the seal closes, the ground shakes: on the screen and in the pad.
    if (time < ENDING_FLARE) {
        game.shake = std::max(game.shake, 0.24f);
        Rumble(game, 0.48f, 0.2f, 0.15f);
    }
    // The four Cornerstones rise into the seal one after another, the Flame last: the King's own.
    for (int stone = 0; stone < CORNERSTONE_COUNT; stone++) {
        if (crossed(ENDING_RISE_START + ENDING_RISE_STEP * static_cast<float>(stone)))
            PlaySoundAt(game, Sound::UPGRADE, game.cornerstone, 0.7f, 0.8f + 0.1f * static_cast<float>(stone));
    }
    // The flare: the seal closes.
    if (crossed(ENDING_FLARE)) {
        Vector3 centre = game.cornerstone + Vector3{0.0f, 0.9f, 0.0f};
        Burst(game, centre, 70, 1.0f, 0.85f, 0.4f, 8.0f, true, 0.6f);
        game.rings.push_back({game.cornerstone, 9.0f, 0.0f, 1.2f, 1.0f, 0.85f, 0.45f, false});
        game.emberFlash = 1.0f;
        game.emberCentre = game.cornerstone;
        game.shake = 0.8f;
        Rumble(game, 1.0f, 1.0f, 0.9f);
        PlaySoundAt(game, Sound::VICTORY, game.cornerstone);
        PlaySoundAt(game, Sound::SLAM, game.cornerstone, 0.7f, 0.6f);
    }
    // The lava cools; the King's armour crumbles and his fire fades; the light warms.
    game.lavaHeat = 1.0f - 0.75f * Clamp((time - ENDING_FLARE) / 6.0f, 0.0f, 1.0f);
    game.kingCrumble = Clamp((time - ENDING_WARM_START) / 5.0f, 0.0f, 1.0f);
    game.warmth = Clamp((time - ENDING_WARM_START) / 5.0f, 0.0f, 1.0f);
    if (game.kingCrumble > 0.0f && game.kingCrumble < 1.0f) {
        for (const Enemy &enemy : game.enemies) {
            if (enemy.kind != EnemyKind::EMBER_KING)
                continue;
            // His armour falls to dust; his fire does not die: it flows across the floor into the seal and sinks.
            if (game.random.Chance(Clamp(seconds * 40.0f, 0.0f, 1.0f))) {
                Vector3 from = enemy.position + Vector3{game.random.Between(-1.5f, 1.5f), game.random.Between(0.2f, 2.5f), game.random.Between(-1.5f, 1.5f)};
                if (game.random.Chance(0.45f)) {
                    Vector3 toSeal = game.cornerstone + Vector3{0.0f, 0.3f, 0.0f} - from;
                    float life = game.random.Between(1.0f, 1.4f);
                    // (glowing particles slow at 3 a second: this start covers the distance in their life)
                    AddParticle(game, from, toSeal * (3.0f / (1.0f - std::exp(-3.0f * life))), 1.0f, game.random.Between(0.4f, 0.6f), 0.1f, life, 0.18f, 0.0f, true);
                } else {
                    AddParticle(game, from, {game.random.Between(-0.5f, 0.5f), 0.0f, game.random.Between(-0.5f, 0.5f)}, 0.2f, 0.18f, 0.16f, 1.2f, 0.22f, 6.0f,
                                false);
                }
            }
        }
    }
    game.shake = std::max(0.0f, game.shake - seconds * 2.5f);
    game.emberFlash = std::max(0.0f, game.emberFlash - seconds * 1.2f);
    game.rumbleSeconds = std::max(0.0f, game.rumbleSeconds - seconds);
    UpdateEffects(game, seconds);
}

}  // namespace brick_and_mortal
