// The four guardians' minds: the Hollow Warden's slam and charge, the Brood Mother's leap, the Bone Lord's arrows and
// bone ring, the Ember King's fire rings and bombs.

#include "game/play.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace brick_and_mortal {

namespace {

// A boss calls three minions round it: the first of one kind, the others of another.
void SpawnMinions(Game &game, const Enemy &boss, EnemyKind first, EnemyKind rest)
{
    Enemy copy = boss;  // the list may grow under the reference
    const Enemy &warden = copy;
    float reach = StatsOf(boss.kind).radius + 2.0f;
    for (int minion = 0; minion < 3; minion++) {
        float angle = static_cast<float>(minion) * TWO_PI / 3.0f + game.random.Between(0.0f, 1.0f);
        Vector3 position = warden.position + Vector3{std::sin(angle) * reach, 0.0f, std::cos(angle) * reach};
        if (IsBlockedAt(game.world, position.x, position.z) || game.enemies.size() + 1 >= MAX_ENEMIES)
            continue;
        Enemy enemy = MakeEnemy(game, minion == 0 ? first : rest, position, warden.room);
        enemy.awake = true;
        enemy.state = EnemyState::CHASE;
        game.enemies.push_back(enemy);
        Burst(game, position + Vector3{0.0f, 0.5f, 0.0f}, 20, 0.6f, 0.2f, 0.9f, 3.0f, true, 0.5f);
    }
    PlaySoundAt(game, Sound::ROAR, warden.position);
}

// Calls a boss's minions at two thirds and a third of its health; true when it did this frame.
bool SummonAtThresholds(Game &game, Enemy &enemy, EnemyKind first, EnemyKind rest)
{
    float fraction = enemy.health / enemy.maxHealth;
    int wanted = fraction < 0.33f ? 2 : (fraction < 0.66f ? 1 : 0);
    if (enemy.summonsDone >= wanted)
        return false;
    enemy.summonsDone++;
    game.shake = std::max(game.shake, 0.5f);
    SpawnMinions(game, enemy, first, rest);
    return true;
}

}  // namespace

void UpdateWarden(Game &game, Enemy &enemy, float seconds, float distance)
{
    const EnemyStats &stats = StatsOf(enemy.kind);
    Player &player = game.player;
    float fraction = enemy.health / enemy.maxHealth;
    int summonsWanted = fraction < 0.33f ? 2 : (fraction < 0.66f ? 1 : 0);
    if (enemy.summonsDone < summonsWanted && enemy.state == EnemyState::CHASE) {
        enemy.summonsDone++;
        SpawnMinions(game, enemy, EnemyKind::BONE_ARCHER, EnemyKind::SHAMBLER);
        game.shake = std::max(game.shake, 0.5f);
    }
    float enrage = fraction < 0.5f ? 1.25f : 1.0f;
    switch (enemy.state) {
    case EnemyState::CHASE: {
        FacePlayer(enemy, player.position, seconds, 4.0f);
        Vector3 direction = PathTowards(game, enemy, true, distance);
        Vector3 step = direction * (stats.speed * enrage * seconds);
        MoveCircle(game.world, enemy.position, stats.radius, step.x, step.z);
        enemy.moveSpeed = stats.speed * enrage;
        if (enemy.cooldown <= 0.0f && player.alive) {
            if (distance < stats.reach - 0.5f) {
                enemy.attackKind = 0;
                SetState(enemy, EnemyState::WINDUP);
                game.rings.push_back({enemy.position, stats.reach, 0.0f, stats.windup / enrage, 1.0f, 0.2f, 0.1f, true});
            } else if (distance > 6.0f && distance < 16.0f) {
                enemy.attackKind = 1;
                SetState(enemy, EnemyState::WINDUP);
                PlaySoundAt(game, Sound::ROAR, enemy.position, 0.7f, 1.2f);
            }
        }
        break;
    }
    case EnemyState::WINDUP:
        enemy.moveSpeed = 0.0f;
        FacePlayer(enemy, player.position, seconds, enemy.attackKind == 1 ? 8.0f : 2.0f);
        if (enemy.stateTime >= (enemy.attackKind == 1 ? 0.75f : stats.windup) / enrage) {
            if (enemy.attackKind == 0) {
                // The slam: a shockwave over the telegraphed ring.
                game.rings.push_back({enemy.position, stats.reach, 0.0f, 0.4f, 1.0f, 0.5f, 0.2f, false});
                game.shake = std::max(game.shake, 0.8f);
                Rumble(game, 1.0f, 0.5f, 0.35f);
                PlaySoundAt(game, Sound::SLAM, enemy.position);
                Burst(game, enemy.position + Vector3{0.0f, 0.2f, 0.0f}, 40, 0.45f, 0.4f, 0.4f, 6.0f, false, 0.18f);
                if (distance < stats.reach + PLAYER_RADIUS)
                    DamagePlayer(game, EnemyDamage(game, enemy.kind), enemy.position, 12.0f);
                SetState(enemy, EnemyState::RECOVER);
            } else {
                enemy.chargeDirection = Forward(enemy.yaw);
                SetState(enemy, EnemyState::CHARGE);
                PlaySoundAt(game, Sound::CHARGE, enemy.position);
            }
        }
        break;
    case EnemyState::CHARGE: {
        Vector3 step = enemy.chargeDirection * (11.0f * seconds);
        enemy.moveSpeed = 11.0f;
        bool wall = MoveCircle(game.world, enemy.position, stats.radius, step.x, step.z);
        if (game.random.Chance(0.6f))
            AddParticle(game, enemy.position + Vector3{0.0f, 0.2f, 0.0f}, {0.0f, 1.0f, 0.0f}, 0.5f, 0.45f, 0.4f, 0.5f, 0.2f, 0.0f, false);
        if (distance < stats.radius + PLAYER_RADIUS + 0.4f)
            DamagePlayer(game, EnemyDamage(game, enemy.kind) * 0.9f, enemy.position, 16.0f);
        if (wall) {
            // Into a wall: dazed, open to blows.
            game.shake = std::max(game.shake, 0.7f);
            Rumble(game, 0.8f, 0.3f, 0.3f);
            PlaySoundAt(game, Sound::SLAM, enemy.position, 0.8f, 1.3f);
            Burst(game, enemy.position + Vector3{0.0f, 2.0f, 0.0f}, 20, 1.0f, 0.95f, 0.4f, 3.0f, true, 0.4f);
            SetState(enemy, EnemyState::STUNNED);
        } else if (enemy.stateTime > 1.3f) {
            SetState(enemy, EnemyState::RECOVER);
        }
        break;
    }
    case EnemyState::STUNNED:
        enemy.moveSpeed = 0.0f;
        if (enemy.stateTime > 1.6f)
            SetState(enemy, EnemyState::RECOVER);
        break;
    case EnemyState::RECOVER:
        enemy.moveSpeed = 0.0f;
        if (enemy.stateTime > stats.recover / enrage) {
            enemy.cooldown = stats.cooldown / enrage;
            SetState(enemy, EnemyState::CHASE);
        }
        break;
    default:
        SetState(enemy, EnemyState::CHASE);
        break;
    }
}

// The Brood Mother: creeps after the hero, then crouches and leaps, landing where the hero stood (the ring shows
// where) in a shockwave; each landing shakes a small slime loose, and she calls slimes as she is hurt.
void UpdateBroodMother(Game &game, size_t index, float seconds, float distance)
{
    Enemy &enemy = game.enemies[index];
    const EnemyStats &stats = StatsOf(enemy.kind);
    Player &player = game.player;
    float enrage = enemy.health < enemy.maxHealth * 0.5f ? 1.3f : 1.0f;
    if (enemy.state == EnemyState::CHASE && SummonAtThresholds(game, enemy, EnemyKind::SLIME, EnemyKind::SLIME))
        return;
    Enemy &mother = game.enemies[index];
    switch (mother.state) {
    case EnemyState::CHASE: {
        FacePlayer(mother, player.position, seconds, 3.0f);
        Vector3 direction = PathTowards(game, mother, true, distance);
        Vector3 step = direction * (stats.speed * seconds);
        MoveCircle(game.world, mother.position, stats.radius, step.x, step.z);
        mother.moveSpeed = stats.speed;
        if (mother.cooldown <= 0.0f && player.alive && distance < 15.0f) {
            mother.origin = mother.position;
            mother.target = player.position;
            if (IsBlockedAt(game.world, mother.target.x, mother.target.z))
                mother.target = mother.position;
            SetState(mother, EnemyState::WINDUP);
            game.rings.push_back({mother.target, stats.reach, 0.0f, stats.windup / enrage + LEAP_SECONDS, 0.5f, 1.0f, 0.3f, true});
            PlaySoundAt(game, Sound::SLIME_HOP, mother.position, 1.0f, 0.5f);
        }
        break;
    }
    case EnemyState::WINDUP:
        // Crouched, gathering herself.
        mother.moveSpeed = 0.0f;
        mother.hopVelocity = -6.0f;
        if (mother.stateTime >= stats.windup / enrage) {
            SetState(mother, EnemyState::CHARGE);
            PlaySoundAt(game, Sound::CHARGE, mother.position, 0.8f, 0.7f);
        }
        break;
    case EnemyState::CHARGE: {
        float t = Clamp(mother.stateTime / LEAP_SECONDS, 0.0f, 1.0f);
        mother.position = mother.origin + (mother.target - mother.origin) * t;
        mother.hop = std::sin(t * PI) * LEAP_HEIGHT;
        mother.hopVelocity = std::cos(t * PI) * 10.0f;
        if (t >= 1.0f) {
            mother.hop = 0.0f;
            mother.hopVelocity = 0.0f;
            game.rings.push_back({mother.position, stats.reach + 0.4f, 0.0f, 0.4f, 0.6f, 1.0f, 0.3f, false});
            game.shake = std::max(game.shake, 0.8f);
            Rumble(game, 1.0f, 0.5f, 0.35f);
            PlaySoundAt(game, Sound::SLAM, mother.position, 1.0f, 0.8f);
            Burst(game, mother.position + Vector3{0.0f, 0.3f, 0.0f}, 40, 0.4f, 0.85f, 0.3f, 6.0f, false, 0.2f);
            if (DistanceXZ(mother.position, player.position) < stats.reach + PLAYER_RADIUS)
                DamagePlayer(game, EnemyDamage(game, mother.kind), mother.position, 14.0f);
            Vector3 landing = mother.position;
            int room = mother.room;
            SetState(mother, EnemyState::RECOVER);
            if (game.enemies.size() + 1 < MAX_ENEMIES) {
                Enemy small = MakeEnemy(game, EnemyKind::SMALL_SLIME, landing + Vector3{1.4f, 0.0f, 0.0f}, room);
                small.awake = true;
                small.state = EnemyState::CHASE;
                game.enemies.push_back(small);
            }
        }
        break;
    }
    case EnemyState::RECOVER:
        mother.moveSpeed = 0.0f;
        mother.hopVelocity = 0.0f;
        if (mother.stateTime > stats.recover / enrage) {
            mother.cooldown = stats.cooldown / enrage;
            SetState(mother, EnemyState::CHASE);
        }
        break;
    default:
        SetState(mother, EnemyState::CHASE);
        break;
    }
}

// The Bone Lord: keeps his distance, drawing a great bow for a fan of five arrows; close in and he stamps, a ring of
// bone shards bursting out round him (the ring shows its reach first). He calls archers as he is hurt.
void UpdateBoneLord(Game &game, size_t index, float seconds, float distance, bool inSight)
{
    Enemy &enemy = game.enemies[index];
    const EnemyStats &stats = StatsOf(enemy.kind);
    Player &player = game.player;
    float enrage = enemy.health < enemy.maxHealth * 0.5f ? 1.25f : 1.0f;
    if (enemy.state == EnemyState::CHASE && SummonAtThresholds(game, enemy, EnemyKind::BONE_ARCHER, EnemyKind::BONE_ARCHER))
        return;
    Enemy &lord = game.enemies[index];
    auto shoot = [&game, &lord](Vector3 direction, float speed) {
        Vector3 start = lord.position + Vector3{0.0f, 2.2f, 0.0f} + direction * 1.2f;
        game.projectiles.push_back({ProjectileKind::BONE_ARROW, start, direction * speed, EnemyDamage(game, lord.kind), 2.4f, false, false});
    };
    switch (lord.state) {
    case EnemyState::CHASE: {
        FacePlayer(lord, player.position, seconds, 5.0f);
        // Between seven and ten away: back off when pressed, close in when far.
        Vector3 direction{};
        if (distance < 6.0f)
            direction = NormalizeXZ(lord.position - player.position);
        else if (distance > 10.0f || !inSight)
            direction = PathTowards(game, lord, inSight, distance);
        Vector3 step = direction * (stats.speed * seconds);
        MoveCircle(game.world, lord.position, stats.radius, step.x, step.z);
        lord.moveSpeed = LengthXZ(direction) > 0.1f ? stats.speed : 0.0f;
        if (lord.cooldown <= 0.0f && player.alive) {
            if (distance < stats.reach + 1.2f) {
                lord.attackKind = 1;
                SetState(lord, EnemyState::WINDUP);
                game.rings.push_back({lord.position, stats.reach, 0.0f, 1.1f / enrage, 0.7f, 0.8f, 1.0f, true});
            } else if (inSight && distance < 16.0f) {
                lord.attackKind = 0;
                SetState(lord, EnemyState::WINDUP);
                PlaySoundAt(game, Sound::BOW, lord.position, 1.0f, 0.6f);
            }
        }
        break;
    }
    case EnemyState::WINDUP:
        lord.moveSpeed = 0.0f;
        FacePlayer(lord, player.position, seconds, lord.attackKind == 0 ? 6.0f : 1.0f);
        if (lord.stateTime >= (lord.attackKind == 0 ? stats.windup : 1.1f) / enrage) {
            if (lord.attackKind == 0) {
                // The volley: five arrows in a fan at the hero.
                for (int arrow = -2; arrow <= 2; arrow++)
                    shoot(Forward(lord.yaw + static_cast<float>(arrow) * 0.18f), 14.0f);
                PlaySoundAt(game, Sound::BOW, lord.position, 1.0f, 0.8f);
            } else {
                // The stamp: shards all round, and the blow itself to whoever is in the ring.
                for (int shard = 0; shard < 14; shard++)
                    shoot(Forward(static_cast<float>(shard) * TWO_PI / 14.0f + lord.stateTime), 10.0f);
                game.rings.push_back({lord.position, stats.reach + 0.4f, 0.0f, 0.4f, 0.8f, 0.85f, 1.0f, false});
                game.shake = std::max(game.shake, 0.6f);
                PlaySoundAt(game, Sound::SLAM, lord.position, 0.9f, 1.2f);
                Burst(game, lord.position + Vector3{0.0f, 0.3f, 0.0f}, 30, 0.85f, 0.83f, 0.75f, 5.0f, false, 0.15f);
                if (distance < stats.reach + PLAYER_RADIUS)
                    DamagePlayer(game, EnemyDamage(game, lord.kind) * 1.4f, lord.position, 12.0f);
            }
            SetState(lord, EnemyState::RECOVER);
        }
        break;
    case EnemyState::RECOVER:
        lord.moveSpeed = 0.0f;
        if (lord.stateTime > stats.recover / enrage) {
            lord.cooldown = stats.cooldown / enrage;
            SetState(lord, EnemyState::CHASE);
        }
        break;
    default:
        SetState(lord, EnemyState::CHASE);
        break;
    }
}

// The Ember King: slams a ring of fire round him when the hero is close; from afar he lobs three bombs at and round
// the hero (rings show where they land). He calls Sappers as he is hurt.
void UpdateEmberKing(Game &game, size_t index, float seconds, float distance)
{
    Enemy &enemy = game.enemies[index];
    const EnemyStats &stats = StatsOf(enemy.kind);
    Player &player = game.player;
    float enrage = enemy.health < enemy.maxHealth * 0.5f ? 1.25f : 1.0f;
    if (enemy.state == EnemyState::CHASE && SummonAtThresholds(game, enemy, EnemyKind::SAPPER, EnemyKind::SAPPER))
        return;
    Enemy &king = game.enemies[index];
    switch (king.state) {
    case EnemyState::CHASE: {
        FacePlayer(king, player.position, seconds, 4.0f);
        Vector3 direction = PathTowards(game, king, true, distance);
        Vector3 step = direction * (stats.speed * enrage * seconds);
        MoveCircle(game.world, king.position, stats.radius, step.x, step.z);
        king.moveSpeed = stats.speed * enrage;
        if (king.cooldown <= 0.0f && player.alive) {
            if (distance < stats.reach - 0.5f) {
                king.attackKind = 0;
                SetState(king, EnemyState::WINDUP);
                game.rings.push_back({king.position, stats.reach, 0.0f, stats.windup / enrage, 1.0f, 0.35f, 0.05f, true});
            } else if (distance < 17.0f) {
                king.attackKind = 1;
                SetState(king, EnemyState::WINDUP);
                PlaySoundAt(game, Sound::ROAR, king.position, 0.7f, 0.8f);
            }
        }
        break;
    }
    case EnemyState::WINDUP:
        king.moveSpeed = 0.0f;
        FacePlayer(king, player.position, seconds, king.attackKind == 1 ? 8.0f : 2.0f);
        if (king.stateTime >= (king.attackKind == 1 ? 0.7f : stats.windup) / enrage) {
            if (king.attackKind == 0) {
                // The slam: a ring of fire bursting out over the telegraphed reach.
                game.rings.push_back({king.position, stats.reach + 0.5f, 0.0f, 0.5f, 1.0f, 0.5f, 0.1f, false});
                game.shake = std::max(game.shake, 0.9f);
                Rumble(game, 1.0f, 0.6f, 0.4f);
                PlaySoundAt(game, Sound::SLAM, king.position);
                PlaySoundAt(game, Sound::EMBER, king.position, 0.8f, 0.8f);
                for (int flame = 0; flame < 36; flame++) {
                    Vector3 out = Forward(static_cast<float>(flame) * TWO_PI / 36.0f);
                    AddParticle(game, king.position + out * stats.reach * 0.6f + Vector3{0.0f, 0.2f, 0.0f}, out * 6.0f + Vector3{0.0f, 1.5f, 0.0f}, 1.0f,
                                game.random.Between(0.35f, 0.7f), 0.08f, 0.5f, 0.45f, -1.0f, true);
                }
                if (distance < stats.reach + PLAYER_RADIUS)
                    DamagePlayer(game, EnemyDamage(game, king.kind), king.position, 14.0f);
            } else {
                // The throw: three bombs, the first where the hero stands, the others either side of the way they run.
                Vector3 hand = king.position + Vector3{0.0f, 3.2f, 0.0f};
                for (int bomb = 0; bomb < 3; bomb++) {
                    Vector3 target = player.position;
                    if (bomb > 0) {
                        float angle = game.random.Between(-PI, PI);
                        target = target + Vector3{std::sin(angle), 0.0f, std::cos(angle)} * game.random.Between(2.0f, 3.5f);
                    }
                    if (IsBlockedAt(game.world, target.x, target.z))
                        target = player.position;
                    target.y = FLOOR_TOP;
                    game.bombs.push_back({hand, target, hand, 0.0f, BOMB_FLIGHT_SECONDS + 0.1f * static_cast<float>(bomb), BOMB_FUSE_SECONDS + 0.15f * static_cast<float>(bomb)});
                    game.rings.push_back({target, BOMB_RADIUS, 0.0f, BOMB_FUSE_SECONDS + 0.15f * static_cast<float>(bomb), 1.0f, 0.35f, 0.1f, true});
                }
                PlaySoundAt(game, Sound::HISS, king.position);
            }
            SetState(king, EnemyState::RECOVER);
        }
        break;
    case EnemyState::RECOVER:
        king.moveSpeed = 0.0f;
        if (king.stateTime > stats.recover / enrage) {
            king.cooldown = stats.cooldown / enrage;
            SetState(king, EnemyState::CHASE);
        }
        break;
    default:
        SetState(king, EnemyState::CHASE);
        break;
    }
}

}  // namespace brick_and_mortal
