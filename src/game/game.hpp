// The play itself: the hero, the enemies and their minds, projectiles, loot, chests, particles and the effects the
// player feels (hit pauses, shakes, rumble, sounds). One Game holds a run from the first floor to the last.

#pragma once

#include "maths/maths.hpp"
#include "render/render.hpp"
#include "runs/runs.hpp"
#include "world/world.hpp"

#include <vector>

namespace brick_and_mortal {

enum class Sound : uint8_t {
    SWING,
    HIT,
    HEAVY_HIT,
    ENEMY_DEATH,
    PLAYER_HURT,
    BOW,
    ARROW_HIT,
    ROLL,
    GEM,
    HEAL,
    CHEST,
    EMBER,
    PORTAL,
    SLAM,
    CHARGE,
    SLIME_HOP,
    UPGRADE,
    MENU_MOVE,
    MENU_SELECT,
    DEFEAT,
    VICTORY,
    ROAR,
    HISS,   // a Sapper's fuse
    BOOM,   // a Sapper bursting
    AURA,   // the aura shield taken up
    COUNT,
};

struct SoundEvent {
    Sound sound;
    float gain;
    float pitch;
    float pan;
};

// What the pad asks for this frame.
struct Input {
    Vector2 move;        // left stick, -1 to 1, y up (away from the camera)
    bool attackHeld;     // A
    bool attackPressed;
    bool rollPressed;    // B
    bool shootPressed;   // X
    bool potionPressed;  // Y
    bool emberPressed;   // right trigger or white/black
};

enum class PlayerAction : uint8_t {
    NONE,
    ATTACK,
    ROLL,
    SHOOT,
    DRINK,
};

// Seconds between Ember Bursts.
constexpr float EMBER_COOLDOWN = 11.0f;
// Seconds the aura shield lasts, and the last stretch of it in which it flickers to warn it is ending.
constexpr float AURA_SECONDS = 7.0f;
constexpr float AURA_WARNING_SECONDS = 1.5f;
// Seconds the fire sword and the fire arrows last once a chest gives them (another chest's gift fills them again).
constexpr float FIRE_SWORD_SECONDS = 40.0f;
constexpr float FIRE_ARROWS_SECONDS = 45.0f;
// Seconds a Sapper's fuse burns once lit, and its blast's reach.
constexpr float SAPPER_FUSE_SECONDS = 1.3f;
constexpr float SAPPER_BLAST_RADIUS = 2.7f;

struct Player {
    Vector3 position{};
    Vector3 push{};  // knockback, decaying
    float yaw = 0.0f;
    float health = 100.0f;
    float maxHealth = 100.0f;
    int swordLevel = 1;
    int armorLevel = 0;
    int bowLevel = 1;
    int arrows = 15;
    int gems = 0;
    PlayerAction action = PlayerAction::NONE;
    float actionTime = 0.0f;
    float actionLength = 0.0f;
    int combo = 0;
    float comboWindow = 0.0f;
    bool actionDone = false;  // the swing's hit or the shot happened
    float swingTwist = 0.0f;
    Vector3 rollDirection{};
    float rollCooldown = 0.0f;
    float potionCooldown = 0.0f;
    float emberCooldown = 0.0f;  // seconds until the Ember Burst is ready again (EMBER_COOLDOWN after one)
    float fireSwordSeconds = 0.0f;   // from a chest, for FIRE_SWORD_SECONDS: the blade burns and sets what it strikes alight
    float fireArrowsSeconds = 0.0f;  // from a chest, for FIRE_ARROWS_SECONDS: arrows fly burning and set what they strike ablaze
    float aura = 0.0f;           // seconds of the aura shield left: nothing harms the hero while it lasts
    float sinceHurt = 0.0f;      // seconds since a blow last landed (the Nature Cornerstone heals after a while)
    float invulnerable = 0.0f;
    float hurtFlash = 0.0f;
    float walkCycle = 0.0f;
    float moveSpeed = 0.0f;
    bool alive = true;
};

enum class EnemyState : uint8_t {
    IDLE,
    CHASE,
    WINDUP,
    STRIKE,
    RECOVER,
    CHARGE,
    STUNNED,
    DYING,
};

struct Enemy {
    EnemyKind kind;
    Vector3 position;
    Vector3 push;
    float yaw;
    float health;
    float maxHealth;
    EnemyState state;
    float stateTime;
    float cooldown;
    float hurtFlash;
    float walkCycle;
    float moveSpeed;
    float hop;          // slimes: height of the hop, 0 on the floor
    float hopVelocity;
    Vector3 chargeDirection;
    Vector3 origin;     // the Brood Mother: where a leap set off from, and target, where it lands
    Vector3 target;
    int room;
    int attackKind;     // a boss: which attack it is winding up (each boss its own: 0 the first, 1 the second)
    int summonsDone;
    bool awake;
    float burnStacks[3];  // each fire hit's burn, seconds left (0: none): a fire arrow's lasts 5 s, a sword blow's 3 s
    float burning;      // seconds until its last burn goes out: while over 0 it takes damage in ticks and smokes
    float burnTick;     // seconds to the next tick of burn damage
    float fire;         // how engulfed it is, 0 to 1: its burns alight over three; more flames, faster harm
    float charred;      // 0 to 1, growing while it burns and kept after: it blackens to charcoal
};

enum class ProjectileKind : uint8_t {
    ARROW,
    BONE_ARROW,
};

struct Projectile {
    ProjectileKind kind;
    Vector3 position;
    Vector3 velocity;
    float damage;
    float life;
    bool fromPlayer;
    bool fire;  // a fire arrow: it trails flame and sets what it strikes ablaze
};

enum class PickupKind : uint8_t {
    GEM,
    HEALTH,
    ARROWS,
    AURA,         // the aura shield: now and then from a slain enemy
    CORNERSTONE,  // a guardian's Cornerstone, left where it fell (amount: which, 0 Stone to 2 Bone)
};

struct Pickup {
    PickupKind kind;
    Vector3 position;
    Vector3 velocity;
    float age;
    int amount;
};

struct Chest {
    Vector3 position;
    float yaw;
    bool opened;
    float openTime;
    ChestGift gift;
};

struct Particle {
    Vector3 position;
    Vector3 velocity;
    float red, green, blue;
    float age;
    float life;
    float size;
    float gravity;
    bool additive;
    bool smoke = false;  // a soft round puff that grows and thins as it rises (drawn alpha-blended, not as a square)
};

struct FloatingText {
    Vector3 position;
    char text[24];
    uint32_t color;
    float age;
    float scale;
};

// A bomb the Ember King lobs: it flies from from to target over its flight, lands, and bursts when its fuse burns out
// (a ring on the floor shows where).
struct Bomb {
    Vector3 from;
    Vector3 target;
    Vector3 position;
    float age;
    float flight;
    float fuse;
};

// The Bone Cornerstone's gift: a skeleton that follows the hero and shoots at the enemies near them. It cannot be hurt.
struct Ally {
    bool active = false;
    Vector3 position{};
    float yaw = 0.0f;
    float cooldown = 0.0f;
    float walkCycle = 0.0f;
    float moveSpeed = 0.0f;
    float drawing = 0.0f;  // seconds into drawing the bow (0: not)
};

// A ring on the floor: a telegraph before a blow lands (growing to its radius), or a shockwave after.
struct Ring {
    Vector3 centre;
    float radius;
    float age;
    float life;
    float red, green, blue;
    bool telegraph;
};

enum class Banner : uint8_t {
    NONE,
    FLOOR_NAME,
    PICKUP,
    HINT,
};

struct Game {
    World world;
    FlowField flow;
    float flowTimer = 0.0f;
    Player player;
    std::vector<Enemy> enemies;
    std::vector<Projectile> projectiles;
    std::vector<Pickup> pickups;
    std::vector<Chest> chests;
    std::vector<Particle> particles;
    std::vector<FloatingText> texts;
    std::vector<Ring> rings;
    std::vector<Bomb> bombs;
    Ally ally;
    uint8_t cornerstones = 0;        // the Cornerstones held, a bit each (1 Stone, 2 Nature, 4 Bone, 8 Flame)
    bool cornerstoneTaken = false;   // on a guardian's floor: its Cornerstone is taken (the portal opens; on the last, the ending)
    float cornerstoneAge = 0.0f;     // seconds since a Cornerstone was last taken
    float floorTime = 0.0f;          // seconds on this floor (the Ember King speaks partway in)
    float lavaHeat = 1.0f;           // how hot the lava glows (the ending cools it)
    float kingCrumble = 0.0f;        // the ending: how far the Ember King's armour has crumbled away
    std::vector<SoundEvent> sounds;
    Camera camera;
    Random random;
    float time = 0.0f;
    float hitStop = 0.0f;
    float shake = 0.0f;
    float rumbleLow = 0.0f;
    float rumbleHigh = 0.0f;
    float rumbleSeconds = 0.0f;
    float damageVignette = 0.0f;
    float emberFlash = 0.0f;
    Vector3 emberCentre{};
    int floorNumber = 1;
    int kills = 0;
    float runSeconds = 0.0f;
    char bannerTitle[48] = {};
    char bannerSubtitle[64] = {};
    float bannerTime = 0.0f;
    bool exitReached = false;
    bool bossDefeated = false;
    float bossDefeatedTime = 0.0f;
    int bossIndex = -1;
    Difficulty difficulty = Difficulty::NORMAL;  // the run's, chosen when it started
    // The ending, once the Ember King is down: seconds into its cut scene (below 0: not playing), where the last
    // cornerstone is set, and how far the picture has warmed (0 the floor's grade, 1 the hearth's gold).
    float endingTime = -1.0f;
    Vector3 cornerstone{};
    float warmth = 0.0f;
    bool fireGiftOnFloor = false;  // a chest on this floor gave a fire gift (from the second floor down, the first does)
    bool lastGiftSword = false;    // the last fire gift was the sword: the next is the arrows, and the other way round
};

// Whether the run holds a Cornerstone (0 Stone to 3 Flame).
inline bool HasCornerstone(const Game &game, int cornerstone)
{
    return (game.cornerstones & (1u << cornerstone)) != 0;
}

// What the Ember King says on this floor, and how far into showing it is: the line (null when he is silent) and 0 to 1
// over its showing (below 0 or above 1: not showing).
struct VoiceShown {
    const char *line;
    float progress;
};
VoiceShown GetEmberVoice(const Game &game);

// Starts a run on the first floor (the world itself comes from StartFloor).
void ResetRun(Game &game);

// Puts the player, enemies and chests on the world GenerateWorld just made (game.world), keeping the hero's gear.
void StartFloor(Game &game);

void UpdateGame(Game &game, const Input &input, float seconds);

// The ending's cut scene, scripted by its time (game.endingTime): the hero walks to the throne, the last cornerstone
// rises, bricks fly in to bind it, a flare, the fire turning warm. Starts it when endingTime is below 0.
void UpdateEnding(Game &game, float seconds);

// The ending's moments, in its seconds: the walk to the seal; the four Cornerstones rising one after another into it;
// the flare as the seal closes; the King's armour crumbling and the light warming; the last ember; the fade; the
// epilogue.
constexpr float ENDING_WALK_START = 5.0f;
constexpr float ENDING_RISE_START = 8.0f;
constexpr float ENDING_RISE_STEP = 1.6f;
constexpr float ENDING_FLARE = 15.0f;
constexpr float ENDING_WARM_START = 21.0f;
constexpr float ENDING_EMBER = 31.0f;
constexpr float ENDING_FADE_START = 37.0f;
constexpr float ENDING_EPILOGUE_START = 40.0f;

// The camera follows the hero, looking a little ahead.
void UpdateGameCamera(Game &game, float seconds, bool snap);

}  // namespace brick_and_mortal
