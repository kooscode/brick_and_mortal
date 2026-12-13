// Harm in both directions: enemies made and slain, damage to the hero and to enemies, burns that stack and char, and
// explosions.

#include "console/console.hpp"
#include "game/play.hpp"
#include "story/story.hpp"

#include <algorithm>

namespace brick_and_mortal {

Enemy MakeEnemy(Game &game, EnemyKind kind, Vector3 position, int room)
{
    const EnemyStats &stats = StatsOf(kind);
    // Gentle enough that twenty floors stay fair: the gear from the chests keeps pace.
    float scaling = 1.0f + 0.18f * static_cast<float>(game.floorNumber - 1);
    if (IsBoss(kind))
        scaling = 1.0f;
    scaling *= EnemyHealthScale(game.difficulty);
    Enemy enemy{};
    enemy.kind = kind;
    enemy.position = position;
    enemy.yaw = game.random.Between(-PI, PI);
    enemy.health = stats.health * scaling;
    enemy.maxHealth = enemy.health;
    enemy.state = EnemyState::IDLE;
    enemy.cooldown = game.random.Between(0.3f, 1.2f);
    enemy.room = room;
    enemy.walkCycle = game.random.Between(0.0f, TWO_PI);
    return enemy;
}

float EnemyDamage(const Game &game, EnemyKind kind)
{
    return StatsOf(kind).damage * (1.0f + 0.08f * static_cast<float>(game.floorNumber - 1)) * EnemyDamageScale(game.difficulty);
}

void DamagePlayer(Game &game, float amount, Vector3 from, float knockback)
{
    Player &player = game.player;
    if (!player.alive || player.invulnerable > 0.0f)
        return;
    // The aura shield turns every blow aside, with a flash of gold.
    if (player.aura > 0.0f) {
        player.invulnerable = 0.3f;
        Burst(game, player.position + Vector3{0.0f, 1.0f, 0.0f}, 14, 1.0f, 0.8f, 0.25f, 3.5f, true, 0.3f);
        PlaySoundAt(game, Sound::ARROW_HIT, player.position, 0.6f, 1.6f);
        AddText(game, player.position + Vector3{0.0f, 2.2f, 0.0f}, 0xFFFFD040, 2.0f, "BLOCKED");
        return;
    }
    float reduced = amount * (1.0f - 0.09f * static_cast<float>(player.armorLevel));
    if (HasCornerstone(game, 0))
        reduced *= 0.8f;  // the Stone Cornerstone's strength
    player.sinceHurt = 0.0f;
    player.health -= reduced;
    player.invulnerable = 0.6f;
    player.hurtFlash = 0.25f;
    Vector3 away = NormalizeXZ(player.position - from);
    player.push = player.push + away * knockback;
    game.damageVignette = 1.0f;
    game.shake = std::max(game.shake, 0.35f);
    Rumble(game, 0.6f, 0.3f, 0.25f);
    PlaySoundAt(game, Sound::PLAYER_HURT, player.position);
    Burst(game, player.position + Vector3{0.0f, 1.0f, 0.0f}, 10, 0.9f, 0.1f, 0.1f, 2.5f, false);
    AddText(game, player.position + Vector3{0.0f, 2.0f, 0.0f}, 0xFFFF5050, 3.0f, "-%d", static_cast<int>(reduced + 0.5f));
    if (player.health <= 0.0f) {
        player.health = 0.0f;
        player.alive = false;
        player.action = PlayerAction::NONE;
        Burst(game, player.position + Vector3{0.0f, 1.0f, 0.0f}, 40, 0.3f, 0.7f, 0.8f, 4.0f, false, 0.16f);
        PlaySoundAt(game, Sound::DEFEAT, player.position);
        Rumble(game, 1.0f, 0.6f, 0.6f);
    }
}

void KillEnemy(Game &game, size_t index)
{
    Enemy &enemy = game.enemies[index];
    enemy.state = EnemyState::DYING;
    enemy.stateTime = 0.0f;
    game.kills++;
    const EnemyStats &stats = StatsOf(enemy.kind);
    Vector3 centre = enemy.position + Vector3{0.0f, 0.8f * stats.scale, 0.0f};
    PlaySoundAt(game, Sound::ENEMY_DEATH, enemy.position, 1.0f, enemy.kind == EnemyKind::SMALL_SLIME ? 1.4f : 1.0f);
    switch (enemy.kind) {
    case EnemyKind::SLIME:
    case EnemyKind::SMALL_SLIME:
        Burst(game, centre, 24, 0.4f, 0.85f, 0.3f, 4.0f, false, 0.14f);
        break;
    case EnemyKind::BONE_ARCHER:
        Burst(game, centre, 24, 0.85f, 0.83f, 0.75f, 4.0f, false, 0.14f);
        break;
    case EnemyKind::SAPPER:
        // Cut down before it could throw: goblin bits, and its dropped bomb's fuse fizzles out.
        Burst(game, centre, 26, 0.42f, 0.55f, 0.3f, 4.5f, false, 0.15f);
        Burst(game, centre + Vector3{0.0f, 0.4f, 0.0f}, 8, 1.0f, 0.6f, 0.2f, 2.0f, true, 0.3f);
        break;
    default:
        Burst(game, centre, 28, 0.45f, 0.55f, 0.35f, 4.0f, false, 0.15f);
        break;
    }
    Burst(game, centre, 10, 1.0f, 1.0f, 1.0f, 2.0f, true, 0.6f);
    // Burnt through, it falls apart in ash and cinders.
    if (enemy.charred > 0.3f) {
        Burst(game, centre, 30, 0.12f, 0.1f, 0.09f, 2.5f, false, 0.18f);
        Burst(game, centre, 16, 1.0f, 0.45f, 0.08f, 3.0f, true, 0.18f);
    }
    DropLoot(game, enemy);
    if (enemy.kind == EnemyKind::SLIME) {
        Vector3 position = enemy.position;
        int room = enemy.room;
        for (int child = 0; child < 2 && game.enemies.size() + 1 < MAX_ENEMIES; child++) {
            Enemy small = MakeEnemy(game, EnemyKind::SMALL_SLIME, position + Vector3{child == 0 ? -0.3f : 0.3f, 0.0f, 0.0f}, room);
            small.awake = true;
            small.state = EnemyState::CHASE;
            small.hopVelocity = 4.0f;
            small.push = {child == 0 ? -3.0f : 3.0f, 0.0f, 0.0f};
            game.enemies.push_back(small);
        }
    }
    if (IsBoss(enemy.kind)) {
        game.bossDefeated = true;
        game.bossDefeatedTime = 0.0f;
        Log("brick_and_mortal: boss falls\n");
        game.shake = 1.0f;
        Rumble(game, 1.0f, 1.0f, 1.2f);
        Burst(game, centre, 80, 1.0f, 0.5f, 0.2f, 7.0f, true, 0.9f);
        PlaySoundAt(game, Sound::VICTORY, enemy.position);
        // Its minions crumble with it; below the last boss the way down opens where it stood.
        for (Enemy &other : game.enemies) {
            if (&other != &enemy && other.state != EnemyState::DYING) {
                other.state = EnemyState::DYING;
                other.stateTime = 0.0f;
            }
        }
        game.bombs.clear();
        ShowBanner(game, BossFallTitle(enemy.kind), BossFallLine(enemy.kind));
        // A guardian leaves its Cornerstone where it fell. The Ember King's armour cracks open on the Flame
        // Cornerstone that was bound into it to imprison him; the ending waits until it is claimed.
        Vector3 place = enemy.position + Vector3{0.0f, 0.6f, 0.0f};
        if (enemy.kind == EnemyKind::BROOD_MOTHER)
            Burst(game, place, 40, 0.85f, 0.9f, 0.7f, 5.0f, false, 0.2f);  // her shell breaks open
        if (enemy.kind == EnemyKind::EMBER_KING) {
            Vector3 chest = enemy.position + Vector3{0.0f, 2.0f, 0.0f};
            Burst(game, chest, 50, 0.25f, 0.2f, 0.18f, 5.0f, false, 0.22f);  // shards of his armour
            Burst(game, chest, 60, 1.0f, 0.55f, 0.15f, 6.0f, true, 0.5f);
            SmokeCloud(game, chest, 12, 0.18f, 1.5f);
            PlaySoundAt(game, Sound::SLAM, enemy.position, 0.9f, 0.6f);
            place = enemy.position + Vector3{0.0f, 1.2f, 0.0f};
        }
        game.pickups.push_back({PickupKind::CORNERSTONE, place, Vector3{0.0f, 3.0f, 0.0f}, 0.0f, RegionOf(game.floorNumber)});
    }
}

void DamageEnemy(Game &game, size_t index, float amount, Vector3 direction, float knockback, bool heavy)
{
    Enemy &enemy = game.enemies[index];
    if (enemy.state == EnemyState::DYING)
        return;
    enemy.health -= amount;
    enemy.hurtFlash = 0.18f;
    enemy.awake = true;
    float resistance = IsBoss(enemy.kind) ? 0.08f : (enemy.kind == EnemyKind::BRUTE ? 0.4f : 1.0f);
    enemy.push = enemy.push + NormalizeXZ(direction) * (knockback * resistance);
    // A light blow interrupts a small enemy's wind-up (a lit fuse burns on).
    if (!IsBoss(enemy.kind) && enemy.kind != EnemyKind::BRUTE && enemy.kind != EnemyKind::SAPPER && enemy.state == EnemyState::WINDUP) {
        enemy.state = EnemyState::RECOVER;
        enemy.stateTime = 0.0f;
    }
    const EnemyStats &stats = StatsOf(enemy.kind);
    Vector3 centre = enemy.position + Vector3{0.0f, 0.9f * stats.scale, 0.0f};
    uint32_t color = heavy ? 0xFFFFD040 : 0xFFFFFFFF;
    AddText(game, centre + Vector3{0.0f, 0.9f * stats.scale, 0.0f}, color, heavy ? 3.0f : 2.0f, "%d", static_cast<int>(amount + 0.5f));
    Burst(game, centre, heavy ? 14 : 8, 1.0f, 0.85f, 0.6f, 3.5f, true, 0.35f);
    PlaySoundAt(game, heavy ? Sound::HEAVY_HIT : Sound::HIT, enemy.position);
    if (enemy.health <= 0.0f)
        KillEnemy(game, index);
}

// A Sapper lights its fuse: it stops, hisses and swells, and a ring shows where its blast will reach.
void LightFuse(Game &game, Enemy &enemy)
{
    if (enemy.state == EnemyState::WINDUP || enemy.state == EnemyState::DYING)
        return;
    enemy.state = EnemyState::WINDUP;
    enemy.stateTime = 0.0f;
    enemy.moveSpeed = 0.0f;
    PlaySoundAt(game, Sound::HISS, enemy.position);
    Log("brick_and_mortal: sapper fuse lit\n");
    game.rings.push_back({enemy.position, SAPPER_BLAST_RADIUS, 0.0f, SAPPER_FUSE_SECONDS, 1.0f, 0.35f, 0.1f, true});
}

// Counts an enemy's burns alight, and sets how engulfed it is and how long until the last goes out.
void TallyBurns(Enemy &enemy)
{
    int alight = 0;
    enemy.burning = 0.0f;
    for (float burn : enemy.burnStacks) {
        if (burn > 0.0f)
            alight++;
        enemy.burning = std::max(enemy.burning, burn);
    }
    enemy.fire = static_cast<float>(alight) / MAX_BURNS;
}

// Adds a burn to an enemy, lasting seconds: in a free place, else in place of the one nearest going out (so a fourth
// hit keeps the blaze at three, renewed). A Sapper's fuse catches at once.
void IgniteEnemy(Game &game, size_t index, float seconds)
{
    Enemy &enemy = game.enemies[index];
    if (enemy.state == EnemyState::DYING)
        return;
    if (enemy.burning <= 0.0f)
        enemy.burnTick = BURN_TICK_SECONDS;
    float *slot = &enemy.burnStacks[0];
    for (float &burn : enemy.burnStacks) {
        if (burn < *slot)
            slot = &burn;
    }
    *slot = std::max(*slot, seconds);
    TallyBurns(enemy);
    Burst(game, enemy.position + Vector3{0.0f, 0.9f * StatsOf(enemy.kind).scale, 0.0f}, 3 + static_cast<int>(4.0f * enemy.fire), 1.0f, 0.55f, 0.1f,
          2.0f, true, 0.18f);
    if (enemy.kind == EnemyKind::SAPPER)
        LightFuse(game, enemy);
}

// A burst of fire at centre: harms the hero within radius (heroDamage, less towards its edge), every other enemy in
// reach but the one at skip and the bosses (enemyDamage), and lights the fuses of Sappers it does not kill.
void ExplodeAt(Game &game, Vector3 centre, float radius, float heroDamage, float enemyDamage, size_t skip)
{
    Player &player = game.player;
    float toHero = DistanceXZ(centre, player.position);
    if (toHero < radius + PLAYER_RADIUS) {
        float falloff = 1.0f - 0.4f * Clamp(toHero / radius, 0.0f, 1.0f);
        DamagePlayer(game, heroDamage * falloff, centre, 16.0f);
    }
    for (size_t other = 0; other < game.enemies.size(); other++) {
        Enemy &enemy = game.enemies[other];
        if (other == skip || enemy.state == EnemyState::DYING || IsBoss(enemy.kind))
            continue;
        Vector3 offset = Flat(enemy.position - centre);
        if (LengthXZ(offset) > radius + StatsOf(enemy.kind).radius)
            continue;
        DamageEnemy(game, other, enemyDamage, offset, 10.0f, true);
        if (game.enemies[other].kind == EnemyKind::SAPPER)
            LightFuse(game, game.enemies[other]);
    }
    Vector3 middle = centre + Vector3{0.0f, 0.6f, 0.0f};
    Burst(game, middle, 50, 1.0f, 0.55f, 0.12f, 7.5f, true, 0.55f);
    Burst(game, middle, 24, 1.0f, 0.9f, 0.5f, 4.0f, true, 0.9f);
    SmokeCloud(game, middle, 16, 0.22f, 1.8f);
    Burst(game, middle, 18, 0.2f, 0.2f, 0.22f, 6.0f, false, 0.14f);
    game.rings.push_back({centre, radius + 0.4f, 0.0f, 0.4f, 1.0f, 0.6f, 0.2f, false});
    // Its flash lights the room through the burst's light slot.
    game.emberFlash = 1.0f;
    game.emberCentre = centre;
    game.shake = std::max(game.shake, 0.8f);
    game.hitStop = std::max(game.hitStop, 0.06f);
    Rumble(game, 1.0f, 0.7f, 0.45f);
    PlaySoundAt(game, Sound::BOOM, centre);
}

// A Sapper's bomb bursts where it stands. It leaves no loot: only a Sapper cut down before it bursts pays.
void Explode(Game &game, size_t index)
{
    Enemy &sapper = game.enemies[index];
    Vector3 centre = sapper.position;
    sapper.state = EnemyState::DYING;
    sapper.stateTime = 0.4f;
    game.kills++;
    Log("brick_and_mortal: sapper burst (hero %.1f away)\n", static_cast<double>(DistanceXZ(centre, game.player.position)));
    ExplodeAt(game, centre, SAPPER_BLAST_RADIUS, EnemyDamage(game, EnemyKind::SAPPER), 22.0f + 6.0f * static_cast<float>(game.floorNumber), index);
}

}  // namespace brick_and_mortal
