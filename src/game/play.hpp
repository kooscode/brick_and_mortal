// What the play's files share (not for the rest of the title): the tuning, and the functions one part of the play calls
// in another. The play is split by job: effects, loot, combat, the hero, enemies, guardians, projectiles, Cornerstones.

#pragma once

#include "game/game.hpp"

#include <cmath>
#include <cstddef>

namespace brick_and_mortal {

// --- Tuning

inline constexpr float PLAYER_RADIUS = 0.32f;
inline constexpr float PLAYER_SPEED = 5.0f;
inline constexpr float ROLL_SPEED = 11.0f;
inline constexpr float ROLL_SECONDS = 0.36f;
inline constexpr float ROLL_COOLDOWN = 0.85f;
inline constexpr float POTION_COOLDOWN = 14.0f;
inline constexpr float EMBER_RADIUS = 4.8f;
inline constexpr float SWING_SECONDS[3] = {0.30f, 0.30f, 0.44f};
inline constexpr float SWING_REACH[3] = {2.0f, 2.0f, 2.4f};
inline constexpr float SWING_ARC[3] = {1.35f, 1.35f, 1.9f};  // radians either side of the facing
inline constexpr float COMBO_WINDOW = 0.35f;
inline constexpr float WAKE_DISTANCE = 11.0f;
inline constexpr size_t MAX_ENEMIES = 256;
struct EnemyStats {
    float health;
    float speed;
    float damage;
    float radius;
    float reach;
    float windup;
    float recover;
    float cooldown;
    float scale;
    int gems;
};
inline constexpr EnemyStats STATS[10] = {
    {34.0f, 2.3f, 10.0f, 0.34f, 1.45f, 0.50f, 0.45f, 1.1f, 1.0f, 1},   // SHAMBLER
    {24.0f, 2.7f, 8.0f, 0.30f, 9.0f, 0.75f, 0.30f, 2.3f, 1.0f, 1},     // BONE_ARCHER
    {40.0f, 3.6f, 9.0f, 0.44f, 0.95f, 0.0f, 0.0f, 1.05f, 1.0f, 2},     // SLIME
    {12.0f, 4.2f, 5.0f, 0.26f, 0.6f, 0.0f, 0.0f, 0.8f, 0.55f, 0},      // SMALL_SLIME
    {95.0f, 1.8f, 22.0f, 0.48f, 2.0f, 0.85f, 0.70f, 1.6f, 1.35f, 4},   // BRUTE
    {950.0f, 2.4f, 28.0f, 0.95f, 4.3f, 1.0f, 0.9f, 1.4f, 2.2f, 0},     // WARDEN
    {30.0f, 3.3f, 34.0f, 0.36f, 1.7f, SAPPER_FUSE_SECONDS, 0.0f, 0.0f, 1.0f, 2},  // SAPPER: reach lights the fuse, damage the blast's
    {2400.0f, 2.0f, 26.0f, 1.1f, 3.4f, 0.7f, 0.9f, 1.0f, 2.6f, 0},   // BROOD_MOTHER: reach is her landing's
    {3600.0f, 2.2f, 20.0f, 0.8f, 2.8f, 0.9f, 0.7f, 0.8f, 2.4f, 0},   // BONE_LORD: damage an arrow's, reach the bone ring's
    {5200.0f, 2.3f, 30.0f, 1.0f, 4.2f, 1.0f, 0.9f, 1.1f, 2.4f, 0},   // EMBER_KING: reach the slam's
};
// The Ember King's voice: seconds into a floor it speaks, and for how long.
inline constexpr float EMBER_VOICE_AT = 7.0f;
inline constexpr float EMBER_VOICE_SECONDS = 6.0f;
// The Brood Mother's leap: seconds in the air, and how high.
inline constexpr float LEAP_SECONDS = 0.85f;
inline constexpr float LEAP_HEIGHT = 4.0f;
// The Ember King's bombs: seconds in flight and to the burst (from the throw), their blast's reach.
inline constexpr float BOMB_FLIGHT_SECONDS = 0.9f;
inline constexpr float BOMB_FUSE_SECONDS = 1.7f;
inline constexpr float BOMB_RADIUS = 2.2f;
// The share of burn damage a boss takes: fire is no shortcut through a boss fight.
inline constexpr float BOSS_BURN_SHARE = 0.25f;
// The aura shield's chance to drop from a slain enemy.
inline constexpr float AURA_DROP_CHANCE = 0.045f;
// Burning: each fire hit adds a burn of its own, which goes out after its seconds (a fire arrow's after 5, a sword
// blow's after 3); up to three burn at once, and the more that do, the more the flames and the harm.
inline constexpr float FIRE_ARROW_BURN_SECONDS = 5.0f;
inline constexpr float FIRE_SWORD_BURN_SECONDS = 3.0f;
inline constexpr int MAX_BURNS = 3;
inline constexpr float BURN_TICK_SECONDS = 0.5f;
// Seconds of full blaze to burn an enemy to charcoal.
inline constexpr float CHAR_SECONDS = 4.0f;

// --- Shorthands

// An enemy kind's numbers.
inline const EnemyStats &StatsOf(EnemyKind kind)
{
    return STATS[static_cast<int>(kind)];
}

inline Vector3 Flat(Vector3 vector)
{
    return {vector.x, 0.0f, vector.z};
}

inline Vector3 NormalizeXZ(Vector3 vector)
{
    float length = LengthXZ(vector);
    return length > 0.0001f ? Vector3{vector.x / length, 0.0f, vector.z / length} : Vector3{};
}

inline Vector3 Forward(float yaw)
{
    return {std::sin(yaw), 0.0f, std::cos(yaw)};
}

// --- Each file's functions the others call

// effects.cpp
// Plays an effect from a place in the room: panned by where it is on screen, its pitch varied a little.
void PlaySoundAt(Game &game, Sound sound, Vector3 position, float gain = 1.0f, float pitch = 1.0f);
// Asks for the pad's rumble (low and high motors, 0 to 1) for some seconds; each motor keeps its strongest ask, the
// rumble its longest.
void Rumble(Game &game, float low, float high, float seconds);
// Adds one particle: additive ones glow and slow down, the others fall with their gravity and bounce off the floor.
void AddParticle(Game &game, Vector3 position, Vector3 velocity, float red, float green, float blue, float life, float size, float gravity, bool additive);
// A puff of smoke: soft and round, drifting up, growing and thinning as it goes.
void AddSmoke(Game &game, Vector3 position, Vector3 velocity, float grey, float life, float size);
// Smoke billowing out from a point: count puffs, rising and spreading.
void SmokeCloud(Game &game, Vector3 position, int count, float grey, float spread);
// A burst of count particles from a point, in one colour with a little variation.
void Burst(Game &game, Vector3 position, int count, float red, float green, float blue, float speed, bool additive, float size = 0.12f);
// A number or word floating up from a place in the room (damage, healing, pickups).
void AddText(Game &game, Vector3 position, uint32_t color, float scale, const char *format, ...) __attribute__((format(printf, 5, 6)));
// Shows a banner across the top of the screen: a title and a line under it.
void ShowBanner(Game &game, const char *title, const char *subtitle);
// Ages the particles, floating text, rings and shakes.
void UpdateEffects(Game &game, float seconds);
// Ambient motes: embers from torches and lava, sparkles around the exit.
void EmitAmbience(Game &game, float seconds);

// loot.cpp
// What a slain enemy drops: gems, and now and then health, arrows or an aura shield.
void DropLoot(Game &game, const Enemy &enemy);
// Pickups fall and bounce, are drawn to the hero once close, and are taken on touch.
void UpdatePickups(Game &game, float seconds);
// Opens a chest the hero walks up to: gems and one piece of gear.
void UpdateChests(Game &game, float seconds);

// combat.cpp
// An enemy of a kind at a place: its kind's health, scaled with the floor (not a guardian's) and the difficulty.
Enemy MakeEnemy(Game &game, EnemyKind kind, Vector3 position, int room);
// An enemy kind's blow, scaled for the difficulty.
float EnemyDamage(const Game &game, EnemyKind kind);
// Harms the hero (armour, the Stone Cornerstone and the aura shield first) and knocks them back from a place.
void DamagePlayer(Game &game, float amount, Vector3 from, float knockback);
// Slays an enemy: its loot, a slime's split, and a guardian's fall with its Cornerstone.
void KillEnemy(Game &game, size_t index);
// Harms an enemy, knocks it back along direction and staggers it; heavy blows hit harder.
void DamageEnemy(Game &game, size_t index, float amount, Vector3 direction, float knockback, bool heavy);
// A Sapper lights its fuse: it stops, hisses and swells, and a ring shows where its blast will reach.
void LightFuse(Game &game, Enemy &enemy);
// Counts an enemy's burns alight, and sets how engulfed it is and how long until the last goes out.
void TallyBurns(Enemy &enemy);
// Adds a burn to an enemy, lasting seconds: in a free place, else in place of the one nearest going out (so a fourth
// hit keeps the blaze at three, renewed). A Sapper's fuse catches at once.
void IgniteEnemy(Game &game, size_t index, float seconds);
// A burst of fire at centre: harms the hero within radius (heroDamage, less towards its edge), every other enemy in
// reach but the one at skip and the bosses (enemyDamage), and lights the fuses of Sappers it does not kill.
void ExplodeAt(Game &game, Vector3 centre, float radius, float heroDamage, float enemyDamage, size_t skip);
// A Sapper's bomb bursts where it stands. It leaves no loot: only a Sapper cut down before it bursts pays.
void Explode(Game &game, size_t index);

// player.cpp
// The hero's frame: moving, the sword, the roll, the bow, the potion, the Ember Burst and the gifts.
void UpdatePlayer(Game &game, const Input &input, float seconds);

// enemies.cpp
// Puts an enemy into a state, its time in it starting from 0.
void SetState(Enemy &enemy, EnemyState state);
// Turns an enemy towards a place, at most rate radians a second.
void FacePlayer(Enemy &enemy, Vector3 target, float seconds, float rate);
// Which way to walk to reach the player: straight when in sight and near, else along the flow field.
Vector3 PathTowards(const Game &game, const Enemy &enemy, bool inSight, float distance);
// Every enemy's frame: waking, its mind, knockback and the shoves that keep a crowd apart; the dead are cleared.
void UpdateEnemies(Game &game, float seconds);

// guardians.cpp
// The Hollow Warden's mind: slams around it, charges across the arena, dazed when it hits a wall.
void UpdateWarden(Game &game, Enemy &enemy, float seconds, float distance);
// The Brood Mother: creeps after the hero, then crouches and leaps, landing where the hero stood (the ring shows
// where) in a shockwave; each landing shakes a small slime loose, and she calls slimes as she is hurt.
void UpdateBroodMother(Game &game, size_t index, float seconds, float distance);
// The Bone Lord: keeps his distance, drawing a great bow for a fan of five arrows; close in and he stamps, a ring of
// bone shards bursting out round him (the ring shows its reach first). He calls archers as he is hurt.
void UpdateBoneLord(Game &game, size_t index, float seconds, float distance, bool inSight);
// The Ember King: slams a ring of fire round him when the hero is close; from afar he lobs three bombs at and round
// the hero (rings show where they land). He calls Sappers as he is hurt.
void UpdateEmberKing(Game &game, size_t index, float seconds, float distance);

// projectiles.cpp
// Arrows and bolts in flight: walls stop them, the first body in their way is hit (and set alight by fire arrows).
void UpdateProjectiles(Game &game, float seconds);

// cornerstones.cpp
// Takes a Cornerstone (0 Stone, 1 Nature, 2 Bone, 3 Flame): its gift, and its guardian at rest at last. The Flame
// Cornerstone, from the Ember King's armour, completes the four: the ending follows.
void TakeCornerstone(Game &game, int cornerstone);
// The Bone Cornerstone's skeleton: keeps close behind the hero, draws on the nearest enemy in sight and looses.
void UpdateAlly(Game &game, float seconds);

}  // namespace brick_and_mortal
