// The test bot: chooses a goal (an enemy, a chest, the exit), follows a flow field to it, and turns what it wants into
// the same Input a pad gives.

#include "game/autoplay.hpp"

namespace brick_and_mortal {

namespace {

// The bot's memory between frames.
struct Bot {
    FlowField field;
    Vector3 goal{};
    float replanTimer = 0.0f;
    float stuckTimer = 0.0f;
    Vector3 lastPosition{};
    float wanderAngle = 0.0f;
    bool attackHeld = false;
};
Bot bot;

}  // namespace

Input AutoplayInput(const Game &game, float seconds)
{
    Input input{};
    const Player &player = game.player;
    if (!player.alive)
        return input;

    // The goal: the nearest live enemy, else an unopened chest, else the exit.
    bot.replanTimer -= seconds;
    if (bot.replanTimer <= 0.0f) {
        bot.replanTimer = 0.4f;
        float best = 1e9f;
        bool found = false;
        for (const Enemy &enemy : game.enemies) {
            if (enemy.state == EnemyState::DYING)
                continue;
            float distance = DistanceXZ(enemy.position, player.position);
            if (distance < best) {
                best = distance;
                bot.goal = enemy.position;
                found = true;
            }
        }
        for (const Chest &chest : game.chests) {
            float distance = DistanceXZ(chest.position, player.position) - 6.0f;
            if (!chest.opened && distance < best) {
                best = distance;
                bot.goal = chest.position;
                found = true;
            }
        }
        if (!found || (best > 60.0f && !game.world.bossFloor))
            bot.goal = game.world.exit;
        // A guardian's Cornerstone first: the portal opens only once it is taken.
        for (const Pickup &pickup : game.pickups) {
            if (pickup.kind == PickupKind::CORNERSTONE) {
                bot.goal = pickup.position;
                found = true;
            }
        }
        UpdateFlowField(game.world, bot.field, bot.goal);
    }

    Vector3 direction = FlowDirection(game.world, bot.field, player.position);
    float goalDistance = DistanceXZ(bot.goal, player.position);
    if (goalDistance < 2.5f || LengthXZ(direction) < 0.1f) {
        Vector3 offset = bot.goal - player.position;
        float length = LengthXZ(offset);
        direction = length > 0.01f ? Vector3{offset.x / length, 0.0f, offset.z / length} : Vector3{};
    }
    // Unstick by wandering for a moment.
    bot.stuckTimer += seconds;
    if (bot.stuckTimer > 1.0f) {
        if (DistanceXZ(player.position, bot.lastPosition) < 0.3f)
            bot.wanderAngle = static_cast<float>(static_cast<int>(game.time * 7.0f) % 8) * PI * 0.25f;
        else
            bot.wanderAngle = 0.0f;
        bot.lastPosition = player.position;
        bot.stuckTimer = 0.0f;
    }
    if (bot.wanderAngle != 0.0f)
        direction = {std::sin(bot.wanderAngle), 0.0f, std::cos(bot.wanderAngle)};

    // Danger: a telegraphed blow about to land nearby, or a charging warden.
    bool danger = false;
    Vector3 away{};
    for (const Ring &ring : game.rings) {
        if (ring.telegraph && DistanceXZ(ring.centre, player.position) < ring.radius + 0.5f && ring.age > ring.life * 0.55f) {
            danger = true;
            away = player.position - ring.centre;
        }
    }
    for (const Enemy &enemy : game.enemies) {
        if (enemy.kind == EnemyKind::WARDEN && enemy.state == EnemyState::CHARGE && DistanceXZ(enemy.position, player.position) < 5.0f) {
            danger = true;
            away = Vector3{enemy.chargeDirection.z, 0.0f, -enemy.chargeDirection.x};
        }
    }
    bool fighting = goalDistance < 2.0f && bot.goal.x != game.world.exit.x;
    if (danger && player.rollCooldown <= 0.0f) {
        float length = LengthXZ(away);
        direction = length > 0.01f ? away / length : Vector3{1.0f, 0.0f, 0.0f};
        input.rollPressed = true;
    } else if (fighting) {
        // Close: hold the sword down, the combo chains itself.
        input.attackHeld = true;
        input.attackPressed = !bot.attackHeld;
    } else if (goalDistance < 9.0f && player.arrows > 0 && static_cast<int>(game.time * 2.0f) % 5 == 0 && bot.goal.x != game.world.exit.x) {
        input.shootPressed = true;
    }
    bot.attackHeld = input.attackHeld;
    if (player.health < player.maxHealth * 0.45f && player.potionCooldown <= 0.0f)
        input.potionPressed = true;
    int crowd = 0;
    for (const Enemy &enemy : game.enemies)
        crowd += enemy.state != EnemyState::DYING && DistanceXZ(enemy.position, player.position) < 4.0f ? 1 : 0;
    if (crowd >= 3 && player.emberCooldown <= 0.0f)
        input.emberPressed = true;

    // From a world direction to the stick, in the camera's frame.
    Vector3 forward = game.camera.forward;
    forward.y = 0.0f;
    float forwardLength = LengthXZ(forward);
    if (forwardLength > 0.001f)
        forward = forward / forwardLength;
    Vector3 right{-forward.z, 0.0f, forward.x};
    if (!fighting || danger)
        input.move = {xodk::math::Dot(direction, right), xodk::math::Dot(direction, forward)};
    else
        input.move = {xodk::math::Dot(direction, right) * 0.3f, xodk::math::Dot(direction, forward) * 0.3f};
    return input;
}

}  // namespace brick_and_mortal
