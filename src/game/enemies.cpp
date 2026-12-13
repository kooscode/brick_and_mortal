// The enemies' minds: waking, chasing along the flow field, melee, archers, hopping slimes, Sappers, and the shoves that
// keep a crowd apart; each guardian's own mind is in guardians.cpp.

#include "game/play.hpp"
#include "story/story.hpp"

#include <algorithm>
#include <cmath>

namespace brick_and_mortal {

void SetState(Enemy &enemy, EnemyState state)
{
    enemy.state = state;
    enemy.stateTime = 0.0f;
}

void FacePlayer(Enemy &enemy, Vector3 target, float seconds, float rate)
{
    Vector3 offset = target - enemy.position;
    if (LengthXZ(offset) > 0.01f)
        enemy.yaw += AngleDifference(enemy.yaw, YawOf(offset.x, offset.z)) * std::min(1.0f, seconds * rate);
}

// Which way to walk to reach the player: straight when in sight and near, else along the flow field.
Vector3 PathTowards(const Game &game, const Enemy &enemy, bool inSight, float distance)
{
    if (inSight && distance < 7.0f)
        return NormalizeXZ(game.player.position - enemy.position);
    Vector3 flow = FlowDirection(game.world, game.flow, enemy.position);
    if (LengthXZ(flow) < 0.1f)
        return NormalizeXZ(game.player.position - enemy.position);
    return flow;
}

namespace {

void UpdateMelee(Game &game, Enemy &enemy, float seconds, float distance, bool inSight)
{
    const EnemyStats &stats = StatsOf(enemy.kind);
    Player &player = game.player;
    switch (enemy.state) {
    case EnemyState::CHASE: {
        FacePlayer(enemy, player.position, seconds, 8.0f);
        if (distance > stats.reach * 0.8f) {
            Vector3 direction = PathTowards(game, enemy, inSight, distance);
            float speed = stats.speed * (1.0f + 0.05f * static_cast<float>(game.floorNumber));
            if (IsWaterAt(game.world, enemy.position.x, enemy.position.z))
                speed *= 0.65f;
            Vector3 step = direction * (speed * seconds);
            MoveCircle(game.world, enemy.position, stats.radius, step.x, step.z);
            enemy.moveSpeed = speed;
        } else {
            enemy.moveSpeed = 0.0f;
        }
        if (distance < stats.reach && enemy.cooldown <= 0.0f && player.alive)
            SetState(enemy, EnemyState::WINDUP);
        break;
    }
    case EnemyState::WINDUP:
        enemy.moveSpeed = 0.0f;
        FacePlayer(enemy, player.position, seconds, 5.0f);
        if (enemy.stateTime >= stats.windup) {
            Vector3 offset = player.position - enemy.position;
            float angle = std::fabs(AngleDifference(enemy.yaw, YawOf(offset.x, offset.z)));
            if (distance < stats.reach + 0.45f && angle < 1.3f)
                DamagePlayer(game, EnemyDamage(game, enemy.kind), enemy.position, enemy.kind == EnemyKind::BRUTE ? 12.0f : 6.0f);
            if (enemy.kind == EnemyKind::BRUTE) {
                game.shake = std::max(game.shake, 0.3f);
                PlaySoundAt(game, Sound::SLAM, enemy.position, 0.6f, 1.4f);
                Burst(game, enemy.position + Forward(enemy.yaw) * 1.4f, 12, 0.45f, 0.4f, 0.4f, 3.0f, false);
            }
            SetState(enemy, EnemyState::RECOVER);
        }
        break;
    case EnemyState::RECOVER:
        enemy.moveSpeed = 0.0f;
        if (enemy.stateTime >= stats.recover) {
            enemy.cooldown = stats.cooldown;
            SetState(enemy, EnemyState::CHASE);
        }
        break;
    default:
        SetState(enemy, EnemyState::CHASE);
        break;
    }
}

// The Sapper: runs at the hero, lights its fuse once close, and bursts when it burns down, unless cut down first.
void UpdateSapper(Game &game, size_t index, float seconds, float distance, bool inSight)
{
    Enemy &enemy = game.enemies[index];
    const EnemyStats &stats = StatsOf(enemy.kind);
    Player &player = game.player;
    switch (enemy.state) {
    case EnemyState::CHASE: {
        FacePlayer(enemy, player.position, seconds, 10.0f);
        Vector3 direction = PathTowards(game, enemy, inSight, distance);
        float speed = stats.speed * (1.0f + 0.05f * static_cast<float>(game.floorNumber));
        if (IsWaterAt(game.world, enemy.position.x, enemy.position.z))
            speed *= 0.65f;
        Vector3 step = direction * (speed * seconds);
        MoveCircle(game.world, enemy.position, stats.radius, step.x, step.z);
        enemy.moveSpeed = speed;
        if (distance < stats.reach && player.alive)
            LightFuse(game, enemy);
        break;
    }
    case EnemyState::WINDUP:
        // The fuse burns: sparks spit from its top, faster as it nears the powder.
        enemy.moveSpeed = 0.0f;
        FacePlayer(enemy, player.position, seconds, 4.0f);
        if (game.random.Chance(Clamp(seconds * (20.0f + 40.0f * enemy.stateTime), 0.0f, 1.0f))) {
            Vector3 velocity{game.random.Between(-1.2f, 1.2f), game.random.Between(1.5f, 3.0f), game.random.Between(-1.2f, 1.2f)};
            AddParticle(game, enemy.position + Vector3{0.0f, 1.0f, 0.0f}, velocity, 1.0f, 0.8f, 0.3f, 0.3f, 0.16f, 6.0f, true);
        }
        if (enemy.stateTime >= SAPPER_FUSE_SECONDS)
            Explode(game, index);
        break;
    default:
        SetState(enemy, EnemyState::CHASE);
        break;
    }
}

void UpdateArcher(Game &game, Enemy &enemy, float seconds, float distance, bool inSight)
{
    const EnemyStats &stats = StatsOf(enemy.kind);
    Player &player = game.player;
    switch (enemy.state) {
    case EnemyState::CHASE: {
        FacePlayer(enemy, player.position, seconds, 8.0f);
        Vector3 direction{};
        if (!inSight || distance > 9.0f)
            direction = PathTowards(game, enemy, inSight, distance);
        else if (distance < 4.5f)
            direction = NormalizeXZ(enemy.position - player.position);
        else
            direction = NormalizeXZ(Vector3{-(player.position.z - enemy.position.z), 0.0f, player.position.x - enemy.position.x}) *
                        (std::sin(game.time * 0.7f + static_cast<float>(enemy.room)) > 0.0f ? 0.4f : -0.4f);
        Vector3 step = direction * (stats.speed * seconds);
        MoveCircle(game.world, enemy.position, stats.radius, step.x, step.z);
        enemy.moveSpeed = stats.speed * LengthXZ(direction);
        if (inSight && distance < stats.reach + 4.0f && enemy.cooldown <= 0.0f && player.alive)
            SetState(enemy, EnemyState::WINDUP);
        break;
    }
    case EnemyState::WINDUP:
        enemy.moveSpeed = 0.0f;
        FacePlayer(enemy, player.position, seconds, 10.0f);
        if (enemy.stateTime >= stats.windup) {
            Vector3 start = enemy.position + Vector3{0.0f, 1.1f, 0.0f} + Forward(enemy.yaw) * 0.4f;
            // Lead the player a little.
            Vector3 aim = NormalizeXZ(player.position + player.push * 0.1f - enemy.position);
            game.projectiles.push_back({ProjectileKind::BONE_ARROW, start, aim * 13.0f, EnemyDamage(game, enemy.kind), 1.6f, false, false});
            PlaySoundAt(game, Sound::BOW, enemy.position, 0.6f, 0.8f);
            SetState(enemy, EnemyState::RECOVER);
        }
        break;
    case EnemyState::RECOVER:
        enemy.moveSpeed = 0.0f;
        if (enemy.stateTime >= stats.recover) {
            enemy.cooldown = stats.cooldown + game.random.Between(0.0f, 0.8f);
            SetState(enemy, EnemyState::CHASE);
        }
        break;
    default:
        SetState(enemy, EnemyState::CHASE);
        break;
    }
}

void UpdateSlime(Game &game, Enemy &enemy, float seconds, float distance, bool inSight)
{
    const EnemyStats &stats = StatsOf(enemy.kind);
    if (enemy.state != EnemyState::CHASE)
        SetState(enemy, EnemyState::CHASE);
    bool airborne = enemy.hop > 0.0f || enemy.hopVelocity > 0.0f;
    if (airborne) {
        enemy.hopVelocity -= 22.0f * seconds;
        enemy.hop += enemy.hopVelocity * seconds;
        Vector3 step = Forward(enemy.yaw) * (stats.speed * seconds);
        MoveCircle(game.world, enemy.position, stats.radius, step.x, step.z);
        enemy.moveSpeed = stats.speed;
        if (enemy.hop <= 0.0f) {
            enemy.hop = 0.0f;
            enemy.hopVelocity = 0.0f;
            enemy.cooldown = stats.cooldown * game.random.Between(0.8f, 1.2f);
            Burst(game, enemy.position + Vector3{0.0f, 0.05f, 0.0f}, 5, 0.4f, 0.8f, 0.3f, 1.5f, false, 0.1f);
        }
    } else {
        enemy.moveSpeed = 0.0f;
        Vector3 direction = PathTowards(game, enemy, inSight, distance);
        if (LengthXZ(direction) > 0.1f)
            enemy.yaw += AngleDifference(enemy.yaw, YawOf(direction.x, direction.z)) * std::min(1.0f, seconds * 10.0f);
        if (enemy.cooldown <= 0.0f && game.player.alive) {
            enemy.hopVelocity = enemy.kind == EnemyKind::SMALL_SLIME ? 5.0f : 6.0f;
            enemy.hop = 0.001f;
            if (distance < 10.0f)
                PlaySoundAt(game, Sound::SLIME_HOP, enemy.position, 0.5f, enemy.kind == EnemyKind::SMALL_SLIME ? 1.5f : 1.0f);
        }
    }
    float contact = stats.radius + PLAYER_RADIUS + 0.1f;
    if (distance < contact && enemy.hop < 0.6f)
        DamagePlayer(game, EnemyDamage(game, enemy.kind), enemy.position, 7.0f);
}

}  // namespace

void UpdateEnemies(Game &game, float seconds)
{
    Player &player = game.player;
    int playerRoom = RoomAt(game.world, player.position);
    for (size_t index = 0; index < game.enemies.size(); index++) {
        Enemy &enemy = game.enemies[index];
        enemy.stateTime += seconds;
        enemy.hurtFlash = std::max(0.0f, enemy.hurtFlash - seconds);
        enemy.cooldown = std::max(0.0f, enemy.cooldown - seconds);
        if (enemy.state == EnemyState::DYING)
            continue;
        // Burning: damage in ticks, flames licking up and a little smoke.
        if (enemy.burning > 0.0f) {
            // Each burn goes out on its own.
            for (float &burn : enemy.burnStacks)
                burn = std::max(0.0f, burn - seconds);
            TallyBurns(enemy);
            enemy.burnTick -= seconds;
            enemy.charred = std::min(1.0f, enemy.charred + seconds * (0.3f + 0.7f * enemy.fire) / CHAR_SECONDS);
            float height = StatsOf(enemy.kind).scale;
            // Embers and smoke: more of both the more it is engulfed (the flames themselves are drawn with it).
            if (game.random.Chance(Clamp(seconds * (4.0f + 12.0f * enemy.fire), 0.0f, 1.0f))) {
                Vector3 offset{game.random.Between(-0.3f, 0.3f) * height, game.random.Between(0.2f, 1.6f) * height, game.random.Between(-0.3f, 0.3f) * height};
                AddParticle(game, enemy.position + offset, {game.random.Between(-0.3f, 0.3f), game.random.Between(1.5f, 3.0f), game.random.Between(-0.3f, 0.3f)},
                            1.0f, game.random.Between(0.35f, 0.7f), 0.08f, 0.45f, 0.14f, -1.0f, true);
            }
            if (game.random.Chance(Clamp(seconds * (2.0f + 8.0f * enemy.fire), 0.0f, 1.0f)))
                AddSmoke(game, enemy.position + Vector3{game.random.Between(-0.2f, 0.2f), 1.5f * height, game.random.Between(-0.2f, 0.2f)},
                         {game.random.Between(-0.2f, 0.2f), 0.9f, game.random.Between(-0.2f, 0.2f)}, 0.2f, 1.6f, 0.5f + 0.4f * enemy.fire);
            if (enemy.burnTick <= 0.0f && enemy.burning > 0.0f) {
                enemy.burnTick += BURN_TICK_SECONDS;
                // Harm grows with the blaze: a lick of flame stings, a body engulfed burns away.
                float damage = (1.5f + 0.8f * static_cast<float>(game.floorNumber)) * (0.6f + 2.0f * enemy.fire) * (IsBoss(enemy.kind) ? BOSS_BURN_SHARE : 1.0f);
                enemy.health -= damage;
                enemy.hurtFlash = std::max(enemy.hurtFlash, 0.06f);
                AddText(game, enemy.position + Vector3{0.0f, 1.9f * height, 0.0f}, 0xFFFF9030, 1.6f, "%d", static_cast<int>(damage + 0.5f));
                if (enemy.health <= 0.0f) {
                    KillEnemy(game, index);
                    continue;
                }
            }
        }
        float distance = DistanceXZ(enemy.position, player.position);
        if (!enemy.awake) {
            bool near = distance < WAKE_DISTANCE && HasLineOfSight(game.world, enemy.position, player.position);
            bool sameRoom = enemy.room >= 0 && enemy.room == playerRoom;
            if (near || sameRoom) {
                enemy.awake = true;
                SetState(enemy, EnemyState::CHASE);
                if (IsBoss(enemy.kind)) {
                    PlaySoundAt(game, Sound::ROAR, enemy.position);
                    ShowBanner(game, BossName(enemy.kind), BossTitle(enemy.kind));
                    game.shake = 0.6f;
                }
            }
            enemy.walkCycle += seconds * 0.5f;
            continue;
        }
        // Far from the player, enemies wait (and cost nothing).
        if (distance > 30.0f) {
            enemy.moveSpeed = 0.0f;
            continue;
        }
        bool inSight = distance < 16.0f && HasLineOfSight(game.world, enemy.position, player.position);
        switch (enemy.kind) {
        case EnemyKind::SHAMBLER:
        case EnemyKind::BRUTE:
            UpdateMelee(game, enemy, seconds, distance, inSight);
            break;
        case EnemyKind::BONE_ARCHER:
            UpdateArcher(game, enemy, seconds, distance, inSight);
            break;
        case EnemyKind::SLIME:
        case EnemyKind::SMALL_SLIME:
            UpdateSlime(game, enemy, seconds, distance, inSight);
            break;
        case EnemyKind::WARDEN:
            UpdateWarden(game, enemy, seconds, distance);
            break;
        case EnemyKind::SAPPER:
            UpdateSapper(game, index, seconds, distance, inSight);
            break;
        case EnemyKind::BROOD_MOTHER:
            UpdateBroodMother(game, index, seconds, distance);
            break;
        case EnemyKind::BONE_LORD:
            UpdateBoneLord(game, index, seconds, distance, inSight);
            break;
        case EnemyKind::EMBER_KING:
            UpdateEmberKing(game, index, seconds, distance);
            break;
        }
        if (enemy.state == EnemyState::DYING)
            continue;
        // Knockback, and a gentle shove away from close neighbours so crowds spread round the hero.
        Vector3 shove{};
        const EnemyStats &stats = StatsOf(enemy.kind);
        for (size_t other = 0; other < game.enemies.size(); other++) {
            const Enemy &neighbour = game.enemies[other];
            if (other == index || neighbour.state == EnemyState::DYING || !neighbour.awake)
                continue;
            Vector3 offset = Flat(enemy.position - neighbour.position);
            float gap = LengthXZ(offset);
            float wanted = stats.radius + StatsOf(neighbour.kind).radius + 0.1f;
            if (gap < wanted && gap > 0.001f)
                shove = shove + offset * ((wanted - gap) / gap * 4.0f);
        }
        if (distance < stats.radius + PLAYER_RADIUS && distance > 0.001f && !IsBoss(enemy.kind))
            shove = shove + NormalizeXZ(enemy.position - player.position) * 3.0f;
        Vector3 step = (enemy.push + shove) * seconds;
        MoveCircle(game.world, enemy.position, stats.radius, step.x, step.z);
        enemy.push = enemy.push * std::max(0.0f, 1.0f - seconds * 8.0f);
        enemy.walkCycle += enemy.moveSpeed * seconds * 2.4f;
    }
    // The dead linger for their fall, then go.
    // A fallen guardian's body stays until its Cornerstone is taken (the Ember King's for the ending).
    bool keepBoss = !game.cornerstoneTaken || game.floorNumber >= FLOOR_COUNT;
    std::erase_if(game.enemies, [keepBoss](const Enemy &enemy) {
        return enemy.state == EnemyState::DYING && enemy.stateTime > 0.5f && !(IsBoss(enemy.kind) && keepBoss);
    });
    game.bossIndex = -1;
    for (size_t index = 0; index < game.enemies.size(); index++) {
        if (IsBoss(game.enemies[index].kind) && game.enemies[index].state != EnemyState::DYING)
            game.bossIndex = static_cast<int>(index);
    }
}

}  // namespace brick_and_mortal
