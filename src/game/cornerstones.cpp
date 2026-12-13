// The Cornerstones: taking one (its gift, its guardian at rest) and the Bone Cornerstone's skeleton ally.

#include "console/console.hpp"
#include "game/play.hpp"
#include "story/story.hpp"

#include <algorithm>
#include <cmath>

namespace brick_and_mortal {

// Takes a Cornerstone (0 Stone, 1 Nature, 2 Bone, 3 Flame): its gift, and its guardian at rest at last. The Flame
// Cornerstone, from the Ember King's armour, completes the four: the ending follows.
void TakeCornerstone(Game &game, int cornerstone)
{
    Player &player = game.player;
    game.cornerstones = static_cast<uint8_t>(game.cornerstones | (1u << cornerstone));
    game.cornerstoneTaken = true;
    game.cornerstoneAge = 0.0f;
    ShowBanner(game, CornerstoneName(cornerstone), CornerstoneGift(cornerstone));
    PlaySoundAt(game, Sound::UPGRADE, player.position);
    PlaySoundAt(game, Sound::PORTAL, player.position, 0.6f, 1.3f);
    Rumble(game, 0.4f, 0.6f, 0.4f);
    Log("brick_and_mortal: cornerstone %d taken\n", cornerstone);
    const Vector3 colours[CORNERSTONE_COUNT] = {{0.75f, 0.75f, 0.8f}, {0.4f, 1.0f, 0.4f}, {0.85f, 0.9f, 1.0f}, {1.0f, 0.55f, 0.15f}};
    Burst(game, player.position + Vector3{0.0f, 1.0f, 0.0f}, 40, colours[cornerstone].x, colours[cornerstone].y, colours[cornerstone].z, 4.0f, true, 0.4f);
    for (Enemy &enemy : game.enemies) {
        if (!IsBoss(enemy.kind) || enemy.state != EnemyState::DYING)
            continue;
        Vector3 body = enemy.position;
        if (cornerstone == 0) {
            // The Warden, his stone pulled from his armour, collapses: free of his duty at last.
            Burst(game, body + Vector3{0.0f, 1.2f, 0.0f}, 60, 0.45f, 0.42f, 0.4f, 4.0f, false, 0.25f);
            game.shake = std::max(game.shake, 0.5f);
            PlaySoundAt(game, Sound::SLAM, body, 0.8f, 0.7f);
        } else if (cornerstone == 2) {
            // The souls bound to the Bone Lord's kingdom rise and go.
            for (int soul = 0; soul < 70; soul++) {
                float angle = game.random.Between(-PI, PI);
                float reach = game.random.Between(0.5f, 11.0f);
                Vector3 from = body + Vector3{std::sin(angle) * reach, game.random.Between(0.2f, 1.0f), std::cos(angle) * reach};
                AddParticle(game, from, {0.0f, game.random.Between(1.0f, 2.5f), 0.0f}, 0.65f, 0.8f, 1.0f, game.random.Between(1.5f, 3.0f), 0.35f, -0.8f,
                            true);
            }
        }
        enemy.stateTime = 100.0f;  // gone with the next frame
    }
    if (cornerstone == 2) {
        game.ally.active = true;
        game.ally.position = player.position + Vector3{1.0f, 0.0f, 1.0f};
        Burst(game, game.ally.position + Vector3{0.0f, 1.0f, 0.0f}, 30, 0.65f, 0.8f, 1.0f, 3.0f, true, 0.35f);
    }
}

// The Bone Cornerstone's skeleton: keeps close behind the hero, draws on the nearest enemy in sight and looses.
void UpdateAlly(Game &game, float seconds)
{
    Ally &ally = game.ally;
    if (!ally.active)
        return;
    const Player &player = game.player;
    ally.cooldown = std::max(0.0f, ally.cooldown - seconds);
    Vector3 behind = player.position - Forward(player.yaw) * 1.4f + Vector3{-Forward(player.yaw).z, 0.0f, Forward(player.yaw).x} * 0.8f;
    float apart = DistanceXZ(ally.position, behind);
    if (apart > 12.0f) {
        ally.position = behind;  // left far behind: it catches up at once
    } else if (apart > 0.6f) {
        Vector3 direction = NormalizeXZ(behind - ally.position);
        float speed = std::min(6.5f, 2.0f + apart * 2.0f);
        Vector3 step = direction * (speed * seconds);
        MoveCircle(game.world, ally.position, 0.3f, step.x, step.z);
        ally.yaw = YawOf(direction.x, direction.z);
        ally.moveSpeed = speed;
    } else {
        ally.moveSpeed = 0.0f;
    }
    ally.walkCycle += ally.moveSpeed * seconds * 2.4f;
    // The nearest live enemy in reach and in sight.
    int target = -1;
    float best = 10.0f;
    for (size_t index = 0; index < game.enemies.size(); index++) {
        const Enemy &enemy = game.enemies[index];
        if (enemy.state == EnemyState::DYING || !enemy.awake)
            continue;
        float distance = DistanceXZ(enemy.position, ally.position);
        if (distance < best && HasLineOfSight(game.world, ally.position, enemy.position)) {
            best = distance;
            target = static_cast<int>(index);
        }
    }
    if (target < 0) {
        ally.drawing = 0.0f;
        return;
    }
    const Enemy &enemy = game.enemies[static_cast<size_t>(target)];
    Vector3 aim = NormalizeXZ(enemy.position - ally.position);
    ally.yaw = YawOf(aim.x, aim.z);
    if (ally.cooldown > 0.0f)
        return;
    ally.drawing += seconds;
    if (ally.drawing < 0.45f)
        return;
    Vector3 start = ally.position + Vector3{0.0f, 1.1f, 0.0f} + aim * 0.5f;
    float damage = 6.0f + 2.5f * static_cast<float>(game.floorNumber);
    // With the hero's fire arrows, its arrows burn too.
    game.projectiles.push_back({ProjectileKind::BONE_ARROW, start, aim * 18.0f, damage, 1.2f, true, game.player.fireArrowsSeconds > 0.0f});
    PlaySoundAt(game, Sound::BOW, ally.position, 0.5f, 1.2f);
    ally.cooldown = 1.3f;
    ally.drawing = 0.0f;
}

}  // namespace brick_and_mortal
