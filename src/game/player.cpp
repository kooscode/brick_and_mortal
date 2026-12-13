// The hero: moving, the three-blow combo, the roll, the bow, the potion, the Ember Burst and the Cornerstones' gifts.

#include "game/play.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace brick_and_mortal {

namespace {

// The nearest live enemy within reach and within arc of the direction; -1 when none.
int FindTarget(const Game &game, Vector3 from, Vector3 direction, float reach, float arc, bool needSight)
{
    int best = -1;
    float bestScore = 1e9f;
    for (size_t index = 0; index < game.enemies.size(); index++) {
        const Enemy &enemy = game.enemies[index];
        if (enemy.state == EnemyState::DYING)
            continue;
        Vector3 offset = Flat(enemy.position - from);
        float distance = LengthXZ(offset);
        if (distance > reach + StatsOf(enemy.kind).radius)
            continue;
        float angle = distance > 0.01f ? std::fabs(AngleDifference(YawOf(direction.x, direction.z), YawOf(offset.x, offset.z))) : 0.0f;
        if (angle > arc)
            continue;
        if (needSight && !HasLineOfSight(game.world, from, enemy.position))
            continue;
        float score = distance + angle * 2.0f;
        if (score < bestScore) {
            bestScore = score;
            best = static_cast<int>(index);
        }
    }
    return best;
}

void StartSwing(Game &game, Vector3 moveDirection)
{
    Player &player = game.player;
    player.combo = player.comboWindow > 0.0f ? (player.combo + 1) % 3 : 0;
    player.action = PlayerAction::ATTACK;
    player.actionTime = 0.0f;
    player.actionLength = SWING_SECONDS[player.combo];
    player.actionDone = false;
    Vector3 aim = LengthXZ(moveDirection) > 0.2f ? moveDirection : Forward(player.yaw);
    int target = FindTarget(game, player.position, aim, 3.2f, 1.4f, true);
    if (target >= 0) {
        Vector3 offset = game.enemies[static_cast<size_t>(target)].position - player.position;
        player.yaw = YawOf(offset.x, offset.z);
    } else if (LengthXZ(moveDirection) > 0.2f) {
        player.yaw = YawOf(moveDirection.x, moveDirection.z);
    }
    // A small lunge into each blow.
    player.push = player.push + Forward(player.yaw) * (player.combo == 2 ? 3.5f : 2.2f);
    PlaySoundAt(game, Sound::SWING, player.position, 0.8f, player.combo == 2 ? 0.8f : 1.0f + 0.1f * static_cast<float>(player.combo));
}

void LandSwing(Game &game)
{
    Player &player = game.player;
    int combo = player.combo;
    float damage = (9.0f + 4.0f * static_cast<float>(player.swordLevel)) * (combo == 2 ? 1.8f : 1.0f);
    Vector3 facing = Forward(player.yaw);
    bool hitAny = false;
    for (size_t index = 0; index < game.enemies.size(); index++) {
        Enemy &enemy = game.enemies[index];
        if (enemy.state == EnemyState::DYING)
            continue;
        Vector3 offset = Flat(enemy.position - player.position);
        float distance = LengthXZ(offset);
        if (distance > SWING_REACH[combo] + StatsOf(enemy.kind).radius)
            continue;
        float angle = distance > 0.2f ? std::fabs(AngleDifference(player.yaw, YawOf(offset.x, offset.z))) : 0.0f;
        if (angle > SWING_ARC[combo])
            continue;
        bool critical = game.random.Chance(0.1f);
        DamageEnemy(game, index, damage * (critical ? 1.5f : 1.0f), offset, combo == 2 ? 9.0f : 5.0f, combo == 2 || critical);
        if (player.fireSwordSeconds > 0.0f)
            IgniteEnemy(game, index, FIRE_SWORD_BURN_SECONDS);
        hitAny = true;
    }
    // The blade's sweep leaves a trail of light: cold steel, or flame from the fire sword.
    for (int spark = 0; spark < 9; spark++) {
        float side = (static_cast<float>(spark) / 8.0f - 0.5f) * SWING_ARC[combo] * 1.4f;
        Vector3 direction = Forward(player.yaw + side);
        Vector3 colour = player.fireSwordSeconds > 0.0f ? Vector3{1.0f, 0.5f, 0.12f} : Vector3{0.6f, 0.8f, 1.0f};
        AddParticle(game, player.position + direction * 1.3f + Vector3{0.0f, combo == 2 ? 0.5f : 1.05f, 0.0f}, direction * 1.5f, colour.x, colour.y, colour.z,
                    0.22f, 0.55f, 0.0f, true);
        if (player.fireSwordSeconds > 0.0f)
            AddParticle(game, player.position + direction * 1.2f + Vector3{0.0f, combo == 2 ? 0.5f : 1.0f, 0.0f}, direction * 0.8f + Vector3{0.0f, 1.6f, 0.0f},
                        1.0f, 0.75f, 0.25f, 0.35f, 0.4f, -2.0f, true);
    }
    if (hitAny) {
        game.hitStop = combo == 2 ? 0.08f : 0.045f;
        game.shake = std::max(game.shake, combo == 2 ? 0.3f : 0.12f);
        Rumble(game, combo == 2 ? 0.5f : 0.2f, 0.4f, 0.12f);
    }
    if (combo == 2) {
        game.rings.push_back({player.position + facing * 1.2f, 1.6f, 0.0f, 0.3f, 0.7f, 0.8f, 1.0f, false});
        Burst(game, player.position + facing * 1.3f, 10, 0.55f, 0.5f, 0.45f, 3.0f, false);
    }
}

void FireArrow(Game &game)
{
    Player &player = game.player;
    Vector3 facing = Forward(player.yaw);
    Vector3 start = player.position + Vector3{0.0f, 1.1f, 0.0f} + facing * 0.5f;
    Vector3 direction = facing;
    int target = FindTarget(game, player.position, facing, 15.0f, 0.6f, true);
    if (target >= 0) {
        const Enemy &enemy = game.enemies[static_cast<size_t>(target)];
        Vector3 aim = enemy.position + Vector3{0.0f, 0.9f * StatsOf(enemy.kind).scale, 0.0f} - start;
        aim.y = 0.0f;
        direction = NormalizeXZ(aim);
        player.yaw = YawOf(direction.x, direction.z);
    }
    float damage = 10.0f + 5.0f * static_cast<float>(player.bowLevel);
    game.projectiles.push_back({ProjectileKind::ARROW, start, direction * 22.0f, damage, 1.2f, true, player.fireArrowsSeconds > 0.0f});
    player.arrows--;
    PlaySoundAt(game, Sound::BOW, player.position);
}

void TriggerEmber(Game &game)
{
    Player &player = game.player;
    player.emberCooldown = EMBER_COOLDOWN;
    game.emberFlash = 1.0f;
    game.emberCentre = player.position;
    game.rings.push_back({player.position, EMBER_RADIUS, 0.0f, 0.45f, 1.0f, 0.55f, 0.15f, false});
    game.shake = std::max(game.shake, 0.4f);
    Rumble(game, 0.8f, 0.8f, 0.3f);
    PlaySoundAt(game, Sound::EMBER, player.position);
    for (int spark = 0; spark < 90; spark++) {
        float angle = game.random.Between(0.0f, TWO_PI);
        float speed = game.random.Between(4.0f, 10.0f);
        Vector3 velocity{std::sin(angle) * speed, game.random.Between(0.5f, 3.0f), std::cos(angle) * speed};
        AddParticle(game, player.position + Vector3{0.0f, 0.6f, 0.0f}, velocity, 1.0f, game.random.Between(0.35f, 0.7f), 0.1f, game.random.Between(0.35f, 0.6f),
                    game.random.Between(0.4f, 0.8f), 0.0f, true);
    }
    float damage = 24.0f + 6.0f * static_cast<float>(game.floorNumber);
    for (size_t index = 0; index < game.enemies.size(); index++) {
        Enemy &enemy = game.enemies[index];
        if (enemy.state == EnemyState::DYING)
            continue;
        Vector3 offset = Flat(enemy.position - player.position);
        if (LengthXZ(offset) < EMBER_RADIUS + StatsOf(enemy.kind).radius)
            DamageEnemy(game, index, damage, offset, 10.0f, true);
    }
}

}  // namespace

void UpdatePlayer(Game &game, const Input &input, float seconds)
{
    Player &player = game.player;
    player.rollCooldown = std::max(0.0f, player.rollCooldown - seconds);
    player.potionCooldown = std::max(0.0f, player.potionCooldown - seconds);
    player.emberCooldown = std::max(0.0f, player.emberCooldown - seconds);
    player.invulnerable = std::max(0.0f, player.invulnerable - seconds);
    player.hurtFlash = std::max(0.0f, player.hurtFlash - seconds);
    player.comboWindow = std::max(0.0f, player.comboWindow - seconds);
    if (!player.alive)
        return;
    // The Nature Cornerstone: left alone for a while, the hero heals.
    player.sinceHurt += seconds;
    if (HasCornerstone(game, 1) && player.sinceHurt > 4.0f && player.health < player.maxHealth)
        player.health = std::min(player.maxHealth, player.health + 2.5f * seconds);
    // The fire gifts burn down, and say when they go out.
    for (float *gift : {&player.fireSwordSeconds, &player.fireArrowsSeconds}) {
        if (*gift <= 0.0f)
            continue;
        *gift = std::max(0.0f, *gift - seconds);
        if (*gift <= 0.0f)
            AddText(game, player.position + Vector3{0.0f, 2.2f, 0.0f}, 0xFFFF9030, 2.0f, gift == &player.fireSwordSeconds ? "BLADE COOLS" : "FIRE ARROWS SPENT");
    }
    if (player.aura > 0.0f) {
        player.aura = std::max(0.0f, player.aura - seconds);
        // Motes of gold rise round the hero while the shield holds.
        if (game.random.Chance(Clamp(seconds * 30.0f, 0.0f, 1.0f))) {
            float angle = game.random.Between(-PI, PI);
            Vector3 offset{std::sin(angle) * 0.55f, game.random.Between(0.1f, 1.6f), std::cos(angle) * 0.55f};
            AddParticle(game, player.position + offset, {0.0f, game.random.Between(0.8f, 1.8f), 0.0f}, 1.0f, 0.82f, 0.3f, 0.6f, 0.22f, 0.0f, true);
        }
        if (player.aura <= 0.0f)
            AddText(game, player.position + Vector3{0.0f, 2.2f, 0.0f}, 0xFFE0B040, 2.0f, "AURA FADES");
    }

    // The stick in the camera's frame: up leads away from the camera.
    Vector3 cameraForward = NormalizeXZ(game.camera.forward);
    Vector3 cameraRight = NormalizeXZ(game.camera.right);
    Vector3 move = cameraRight * input.move.x + cameraForward * input.move.y;
    float strength = std::min(1.0f, LengthXZ(move));
    Vector3 moveDirection = strength > 0.15f ? NormalizeXZ(move) : Vector3{};

    if (input.rollPressed && player.rollCooldown <= 0.0f && player.action != PlayerAction::ROLL) {
        player.action = PlayerAction::ROLL;
        player.actionTime = 0.0f;
        player.actionLength = ROLL_SECONDS;
        player.rollDirection = strength > 0.15f ? moveDirection : Forward(player.yaw);
        player.yaw = YawOf(player.rollDirection.x, player.rollDirection.z);
        player.rollCooldown = ROLL_COOLDOWN;
        player.invulnerable = std::max(player.invulnerable, ROLL_SECONDS);
        PlaySoundAt(game, Sound::ROLL, player.position);
        Burst(game, player.position + Vector3{0.0f, 0.1f, 0.0f}, 6, 0.6f, 0.55f, 0.5f, 1.5f, false);
    }
    bool free = player.action == PlayerAction::NONE;
    bool canChain = player.action == PlayerAction::ATTACK && player.actionTime > player.actionLength * 0.7f;
    if ((free || canChain) && (input.attackPressed || (input.attackHeld && free)))
        StartSwing(game, moveDirection);
    else if (free && input.shootPressed) {
        if (player.arrows > 0) {
            player.action = PlayerAction::SHOOT;
            player.actionTime = 0.0f;
            player.actionLength = 0.32f;
            player.actionDone = false;
            if (strength > 0.15f)
                player.yaw = YawOf(moveDirection.x, moveDirection.z);
        } else {
            AddText(game, player.position + Vector3{0.0f, 2.2f, 0.0f}, 0xFFC0C0C0, 2.0f, "NO ARROWS");
        }
    } else if (free && input.potionPressed) {
        if (player.potionCooldown <= 0.0f && player.health < player.maxHealth) {
            player.action = PlayerAction::DRINK;
            player.actionTime = 0.0f;
            player.actionLength = 0.6f;
            player.actionDone = false;
        }
    }
    if (input.emberPressed && player.emberCooldown <= 0.0f && player.action != PlayerAction::ROLL)
        TriggerEmber(game);

    float speed = PLAYER_SPEED;
    Vector3 velocity{};
    switch (player.action) {
    case PlayerAction::NONE:
        velocity = moveDirection * (speed * strength);
        if (strength > 0.15f)
            player.yaw += AngleDifference(player.yaw, YawOf(moveDirection.x, moveDirection.z)) * std::min(1.0f, seconds * 18.0f);
        break;
    case PlayerAction::ROLL:
        velocity = player.rollDirection * ROLL_SPEED * (1.0f - 0.4f * player.actionTime / ROLL_SECONDS);
        break;
    case PlayerAction::ATTACK:
        velocity = moveDirection * (speed * strength * 0.2f);
        if (!player.actionDone && player.actionTime >= player.actionLength * 0.42f) {
            player.actionDone = true;
            LandSwing(game);
        }
        break;
    case PlayerAction::SHOOT:
        velocity = moveDirection * (speed * strength * 0.3f);
        if (!player.actionDone && player.actionTime >= 0.14f) {
            player.actionDone = true;
            FireArrow(game);
        }
        break;
    case PlayerAction::DRINK:
        velocity = moveDirection * (speed * strength * 0.5f);
        if (!player.actionDone && player.actionTime >= 0.35f) {
            player.actionDone = true;
            float healed = std::min(player.maxHealth - player.health, player.maxHealth * 0.5f);
            player.health += healed;
            player.potionCooldown = POTION_COOLDOWN;
            PlaySoundAt(game, Sound::HEAL, player.position);
            AddText(game, player.position + Vector3{0.0f, 2.2f, 0.0f}, 0xFF60FF60, 3.0f, "+%d", static_cast<int>(healed + 0.5f));
            for (int bubble = 0; bubble < 24; bubble++) {
                Vector3 offset{game.random.Between(-0.5f, 0.5f), game.random.Between(0.0f, 1.6f), game.random.Between(-0.5f, 0.5f)};
                AddParticle(game, player.position + offset, {0.0f, game.random.Between(1.0f, 2.5f), 0.0f}, 0.9f, 0.2f, 0.4f, 0.8f, 0.3f, 0.0f, true);
            }
        }
        break;
    }
    if (player.action != PlayerAction::NONE) {
        player.actionTime += seconds;
        if (player.actionTime >= player.actionLength) {
            if (player.action == PlayerAction::ATTACK)
                player.comboWindow = player.combo == 2 ? 0.0f : COMBO_WINDOW;
            player.action = PlayerAction::NONE;
        }
    }
    if (IsWaterAt(game.world, player.position.x, player.position.z))
        velocity = velocity * 0.65f;
    Vector3 step = (velocity + player.push) * seconds;
    MoveCircle(game.world, player.position, PLAYER_RADIUS, step.x, step.z);
    player.push = player.push * std::max(0.0f, 1.0f - seconds * 9.0f);
    player.moveSpeed = LengthXZ(velocity);
    player.walkCycle += player.moveSpeed * seconds * 2.2f;
    if (player.action == PlayerAction::ROLL && game.random.Chance(0.5f))
        AddParticle(game, player.position + Vector3{0.0f, 0.1f, 0.0f}, {0.0f, 0.6f, 0.0f}, 0.5f, 0.45f, 0.4f, 0.4f, 0.1f, 0.0f, false);
}

}  // namespace brick_and_mortal
