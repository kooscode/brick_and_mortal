// The look of everything that moves: blocky characters on a small rig (legs, body, head, arms, what they hold), posed
// from their state each frame into the batches, with blob shadows, loot, projectiles, the exit portal, telegraph rings,
// particles, and the four moving lights the vertex program adds.

#include "scene/scene.hpp"

#include "story/story.hpp"

#include <algorithm>

namespace brick_and_mortal {

namespace {

// --- The rig

struct Rig {
    BoxTiles head;
    BoxTiles body;
    BoxTiles arm;
    BoxTiles leg;
    Vector3 headHalf;
    Vector3 bodyHalf;
    Vector3 armHalf;
    Vector3 legHalf;
};

struct Pose {
    float leftLeg = 0.0f;
    float rightLeg = 0.0f;
    float leftArm = 0.0f;   // pitch about X: negative raises the arm forward
    float rightArm = 0.0f;
    float leftArmOut = 0.0f;  // roll away from the body
    float rightArmOut = 0.0f;
    float twist = 0.0f;  // the upper body about Y
    float lean = 0.0f;   // the upper body forward about X
    float bob = 0.0f;
};

struct RigResult {
    Transform rightArm;
    Transform leftArm;
    Transform upper;
};

constexpr float HIP = 0.6f;

RigResult DrawRig(Batch &batch, const Rig &rig, const Pose &pose, const Transform &base, const BoxLook &look)
{
    Transform root = Compose(base, TranslationOf({0.0f, pose.bob, 0.0f}));
    float legX = rig.bodyHalf.x * 0.5f;
    for (int side = 0; side < 2; side++) {
        float x = side == 0 ? -legX : legX;
        float swing = side == 0 ? pose.leftLeg : pose.rightLeg;
        Transform leg = Compose(root, AboutPivot({x, HIP, 0.0f}, RotationX(swing)));
        AddBox(batch, leg, {x, HIP - rig.legHalf.y, 0.0f}, rig.legHalf, rig.leg, look);
    }
    Transform upper = Compose(root, AboutPivot({0.0f, HIP, 0.0f}, Compose(RotationY(pose.twist), RotationX(pose.lean))));
    float bodyCentre = HIP + rig.bodyHalf.y;
    AddBox(batch, upper, {0.0f, bodyCentre, 0.0f}, rig.bodyHalf, rig.body, look);
    float headCentre = HIP + rig.bodyHalf.y * 2.0f + rig.headHalf.y;
    AddBox(batch, upper, {0.0f, headCentre, 0.0f}, rig.headHalf, rig.head, look);
    RigResult result;
    result.upper = upper;
    float shoulderY = HIP + rig.bodyHalf.y * 2.0f - rig.armHalf.x;
    float armX = rig.bodyHalf.x + rig.armHalf.x;
    for (int side = 0; side < 2; side++) {
        float x = side == 0 ? -armX : armX;
        float pitch = side == 0 ? pose.leftArm : pose.rightArm;
        float out = side == 0 ? -pose.leftArmOut : pose.rightArmOut;
        Transform arm = Compose(upper, AboutPivot({x, shoulderY, 0.0f}, Compose(RotationZ(out), RotationX(pitch))));
        AddBox(batch, arm, {x, shoulderY + rig.armHalf.x - rig.armHalf.y, 0.0f}, rig.armHalf, rig.arm, look);
        if (side == 0)
            result.leftArm = arm;
        else
            result.rightArm = arm;
    }
    return result;
}

// The hand's position in an arm's space (the bottom of the arm).
Vector3 HandOf(const Rig &rig, bool right)
{
    float armX = rig.bodyHalf.x + rig.armHalf.x;
    float shoulderY = HIP + rig.bodyHalf.y * 2.0f - rig.armHalf.x;
    return {right ? armX : -armX, shoulderY + rig.armHalf.x - rig.armHalf.y * 2.0f + 0.04f, 0.0f};
}

const Rig HERO_RIG = {
    {Tile::HERO_FACE, Tile::HERO_BACK, Tile::HERO_BACK, Tile::HERO_BACK, Tile::HERO_HAIR, Tile::HERO_BACK},
    AllSides(Tile::HERO_TUNIC),
    AllSides(Tile::HERO_ARM),
    AllSides(Tile::HERO_LEGS),
    {0.25f, 0.25f, 0.25f},
    {0.23f, 0.29f, 0.13f},
    {0.09f, 0.29f, 0.09f},
    {0.105f, 0.3f, 0.105f},
};

const Rig SHAMBLER_RIG = {
    Sides(Tile::SHAMBLER_FACE, Tile::SHAMBLER_SKIN, Tile::SHAMBLER_SKIN),
    AllSides(Tile::SHAMBLER_SHIRT),
    AllSides(Tile::SHAMBLER_SKIN),
    AllSides(Tile::SHAMBLER_PANTS),
    {0.25f, 0.25f, 0.25f},
    {0.24f, 0.3f, 0.14f},
    {0.095f, 0.3f, 0.095f},
    {0.11f, 0.3f, 0.11f},
};

const Rig BRUTE_RIG = {
    Sides(Tile::BRUTE_FACE, Tile::SHAMBLER_SKIN, Tile::BRUTE_ARMOR),
    AllSides(Tile::BRUTE_ARMOR),
    AllSides(Tile::SHAMBLER_SKIN),
    AllSides(Tile::SHAMBLER_PANTS),
    {0.26f, 0.25f, 0.26f},
    {0.3f, 0.3f, 0.18f},
    {0.12f, 0.31f, 0.12f},
    {0.13f, 0.3f, 0.13f},
};

const Rig SKELETON_RIG = {
    Sides(Tile::SKULL_FACE, Tile::BONE, Tile::BONE),
    {Tile::RIBS, Tile::RIBS, Tile::BONE, Tile::BONE, Tile::BONE, Tile::BONE},
    AllSides(Tile::BONE),
    AllSides(Tile::BONE),
    {0.23f, 0.23f, 0.23f},
    {0.2f, 0.3f, 0.1f},
    {0.055f, 0.3f, 0.055f},
    {0.06f, 0.3f, 0.06f},
};

const Rig WARDEN_RIG = {
    Sides(Tile::WARDEN_FACE, Tile::WARDEN_ARMOR, Tile::WARDEN_ARMOR),
    AllSides(Tile::WARDEN_ARMOR),
    AllSides(Tile::WARDEN_ARMOR),
    AllSides(Tile::WARDEN_CLOTH),
    {0.24f, 0.22f, 0.24f},
    {0.3f, 0.32f, 0.18f},
    {0.12f, 0.32f, 0.12f},
    {0.13f, 0.3f, 0.13f},
};

const Rig EMBER_KING_RIG = {
    Sides(Tile::BRUTE_FACE, Tile::BASALT, Tile::BASALT),
    AllSides(Tile::BASALT),
    AllSides(Tile::BASALT),
    AllSides(Tile::DARK_BRICK),
    {0.26f, 0.25f, 0.26f},
    {0.32f, 0.31f, 0.19f},
    {0.13f, 0.31f, 0.13f},
    {0.14f, 0.3f, 0.14f},
};

Transform BaseTransform(Vector3 position, float yaw, float scale)
{
    return Compose(TranslationOf(position), Compose(RotationY(yaw), ScaleOf(scale)));
}

void WalkPose(Pose &pose, float cycle, float amount)
{
    float swing = std::sin(cycle) * 0.75f * amount;
    pose.leftLeg = swing;
    pose.rightLeg = -swing;
    pose.leftArm = -swing * 0.8f;
    pose.rightArm = swing * 0.8f;
    pose.bob = std::fabs(std::cos(cycle)) * 0.05f * amount;
}

// A dying character topples backwards and sinks a little, then lies still (progress past 1 changes nothing: a fallen
// guardian's body stays until its Cornerstone is taken).
Transform DyingTransform(Vector3 position, float yaw, float scale, float progress)
{
    progress = std::min(progress, 1.0f);
    Transform base = BaseTransform(position + Vector3{0.0f, -0.25f * progress * scale, 0.0f}, yaw, scale);
    return Compose(base, RotationX(-1.45f * std::min(1.0f, progress * 1.6f)));
}

// --- The hero

// The fire sword's flames: soft tongues of light rising off the blade from hilt to tip, each its own phase, shrinking
// and reddening as they climb; made from the time alone, so they need no state.
void AddBladeFlames(SpriteBatch &glows, const Camera &camera, Vector3 hilt, Vector3 tip, float time)
{
    constexpr int TONGUES = 7;
    for (int tongue = 0; tongue < TONGUES; tongue++) {
        float along = (static_cast<float>(tongue) + 0.5f) / TONGUES;
        float rise = std::fmod(time * 2.6f + static_cast<float>(tongue) * 0.37f, 1.0f);
        float sway = 0.05f * std::sin(time * 9.0f + static_cast<float>(tongue) * 1.7f);
        Vector3 position = hilt + (tip - hilt) * along + Vector3{sway, 0.05f + rise * 0.38f, -sway};
        float size = 0.26f * (1.0f - rise) + 0.08f;
        AddBillboardDot(glows, camera, position, size, PackColor(1.0f, 0.7f - 0.45f * rise, 0.2f - 0.18f * rise, 0.7f * (1.0f - rise)));
    }
    // The blade's own heat, a steady core along it.
    AddBillboardDot(glows, camera, (hilt + tip) * 0.5f, 0.55f, PackColor(1.0f, 0.45f, 0.1f, 0.25f + 0.08f * std::sin(time * 13.0f)));
}

void DrawSword(Batch &batch, SpriteBatch &glows, const Game &game, const Transform &arm, Vector3 hand, int level, bool fire, const BoxLook &look)
{
    BoxLook blade = look;
    blade.shine = 1.0f;
    if (fire)
        blade.glow = blade.glow + Vector3{0.35f, 0.12f, 0.02f} * (0.8f + 0.2f * std::sin(game.time * 11.0f));
    else if (level >= 3)
        blade.glow = blade.glow + Vector3{0.05f, 0.12f, 0.25f} * static_cast<float>(std::min(level - 2, 3));
    Transform grip = Compose(arm, AboutPivot(hand, RotationX(0.25f)));
    AddBox(batch, grip, hand + Vector3{0.0f, 0.04f, 0.0f}, {0.035f, 0.09f, 0.035f}, AllSides(Tile::WOOD_HANDLE), look);
    AddBox(batch, grip, hand + Vector3{0.0f, -0.07f, 0.0f}, {0.05f, 0.03f, 0.15f}, AllSides(Tile::GOLD_TRIM), blade);
    float length = 0.42f + 0.03f * static_cast<float>(std::min(level, 5));
    AddBox(batch, grip, hand + Vector3{0.0f, -0.1f - length, 0.0f}, {0.03f, length, 0.075f}, AllSides(fire ? Tile::FIRE_BLADE : Tile::BLADE), blade);
    if (fire)
        AddBladeFlames(glows, game.camera, grip.Apply(hand + Vector3{0.0f, -0.12f, 0.0f}), grip.Apply(hand + Vector3{0.0f, -0.1f - 2.0f * length, 0.0f}), game.time);
}

void DrawBow(Batch &batch, const Transform &arm, Vector3 hand, const BoxLook &look, bool bone)
{
    Tile wood = bone ? Tile::BONE : Tile::BOW_WOOD;
    AddBox(batch, arm, hand + Vector3{0.0f, 0.0f, 0.0f}, {0.03f, 0.04f, 0.34f}, AllSides(wood), look);
    AddBox(batch, arm, hand + Vector3{0.0f, 0.06f, 0.36f}, {0.03f, 0.08f, 0.04f}, AllSides(wood), look);
    AddBox(batch, arm, hand + Vector3{0.0f, 0.06f, -0.36f}, {0.03f, 0.08f, 0.04f}, AllSides(wood), look);
}

// How strongly the aura shield shows now, 0 to 1: a slow golden throb, flickering in its last stretch to warn it ends.
float AuraStrength(const Player &player, float time)
{
    if (player.aura <= 0.0f)
        return 0.0f;
    float strength = 0.65f + 0.35f * std::sin(time * 6.0f);
    if (player.aura < AURA_WARNING_SECONDS && std::fmod(time, 0.24f) < 0.1f)
        strength *= 0.25f;
    return strength * Clamp(player.aura * 4.0f, 0.0f, 1.0f);
}

void DrawHero(const Game &game, Batch &batch, SpriteBatch &glows)
{
    const Player &player = game.player;
    BoxLook look;
    look.light = LightAt(game.world, player.position);
    // Keep the hero readable in dark corners: never fully black.
    look.light = {std::max(look.light.x, 0.35f), std::max(look.light.y, 0.33f), std::max(look.light.z, 0.33f)};
    float aura = AuraStrength(player, game.time);
    if (aura > 0.0f) {
        // The aura shield: the hero glows gold from within, wrapped in a throbbing halo, sparks circling.
        look.glow = Vector3{0.3f, 0.18f, 0.0f} * aura;
        Vector3 chest = player.position + Vector3{0.0f, 1.0f, 0.0f};
        AddBillboardDot(glows, game.camera, chest, 2.4f + 0.4f * aura, PackColor(1.0f, 0.65f, 0.1f, 0.26f * aura));
        for (int spark = 0; spark < 3; spark++) {
            float angle = game.time * 3.2f + static_cast<float>(spark) * TWO_PI / 3.0f;
            Vector3 position = player.position + Vector3{std::sin(angle) * 0.75f, 0.5f + 0.4f * std::sin(game.time * 2.0f + static_cast<float>(spark)), std::cos(angle) * 0.75f};
            AddBillboardDot(glows, game.camera, position, 0.3f, PackColor(1.0f, 0.8f, 0.3f, 0.8f * aura));
        }
    }
    if (player.hurtFlash > 0.0f)
        look.glow = Vector3{1.0f, 0.3f, 0.3f} * (player.hurtFlash / 0.25f);
    else if (player.invulnerable > 0.0f && player.action != PlayerAction::ROLL && std::fmod(game.time, 0.2f) < 0.1f)
        look.glow = {0.25f, 0.25f, 0.25f};
    if (!player.alive) {
        Transform dying = DyingTransform(player.position, player.yaw, 1.0f, 1.0f);
        DrawRig(batch, HERO_RIG, {}, dying, look);
        return;
    }
    Pose pose;
    float moving = Clamp(player.moveSpeed / 5.0f, 0.0f, 1.0f);
    WalkPose(pose, player.walkCycle, moving);
    Transform base = BaseTransform(player.position, player.yaw, 1.0f);
    float progress = player.actionLength > 0.0f ? Clamp(player.actionTime / player.actionLength, 0.0f, 1.0f) : 0.0f;
    // Ease out: fast through the blow, slow at the end.
    float eased = 1.0f - (1.0f - progress) * (1.0f - progress) * (1.0f - progress);
    switch (player.action) {
    case PlayerAction::ATTACK:
        pose.leftLeg = -0.4f;
        pose.rightLeg = 0.35f;
        if (player.combo == 0) {
            pose.rightArm = -1.55f;
            pose.rightArmOut = 0.2f;
            pose.twist = 1.3f - 2.5f * eased;
        } else if (player.combo == 1) {
            pose.rightArm = -1.45f;
            pose.rightArmOut = 0.1f;
            pose.twist = -1.1f + 2.4f * eased;
        } else {
            pose.rightArm = -3.0f + 2.6f * eased;
            pose.lean = 0.35f * eased;
            pose.leftArm = -0.6f;
        }
        break;
    case PlayerAction::ROLL: {
        // Tucked and tumbling forward about the middle.
        float spin = progress * TWO_PI;
        base = Compose(BaseTransform(player.position + Vector3{0.0f, 0.05f, 0.0f}, player.yaw, 1.0f), AboutPivot({0.0f, 0.55f, 0.0f}, RotationX(spin)));
        pose = Pose{};
        pose.leftLeg = -1.2f;
        pose.rightLeg = -1.2f;
        pose.leftArm = -1.0f;
        pose.rightArm = -1.0f;
        break;
    }
    case PlayerAction::SHOOT:
        pose.leftArm = -1.57f;
        pose.rightArm = -1.57f + 0.3f * (1.0f - progress);
        pose.rightArmOut = -0.35f;
        pose.leftArmOut = -0.1f;
        pose.twist = 0.25f;
        break;
    case PlayerAction::DRINK:
        pose.rightArm = -2.4f;
        pose.rightArmOut = -0.45f;
        break;
    case PlayerAction::NONE:
        if (moving < 0.1f) {
            float breath = std::sin(game.time * 2.0f);
            pose.rightArm = -0.15f + 0.03f * breath;
            pose.leftArm = 0.05f;
            pose.bob = 0.01f * breath;
        }
        break;
    }
    RigResult rig = DrawRig(batch, HERO_RIG, pose, base, look);
    if (player.action == PlayerAction::SHOOT) {
        DrawBow(batch, rig.leftArm, HandOf(HERO_RIG, false), look, false);
    } else if (player.action == PlayerAction::DRINK) {
        BoxLook glass = look;
        glass.glow = {0.4f, 0.05f, 0.15f};
        AddBox(batch, rig.rightArm, HandOf(HERO_RIG, true) + Vector3{0.0f, -0.05f, 0.08f}, {0.07f, 0.1f, 0.07f}, AllSides(Tile::ICON_POTION), glass);
    } else {
        DrawSword(batch, glows, game, rig.rightArm, HandOf(HERO_RIG, true), player.swordLevel, player.fireSwordSeconds > 0.0f, look);
    }
}

// --- Enemies

BoxLook EnemyLook(const Game &game, const Enemy &enemy)
{
    BoxLook look;
    look.light = LightAt(game.world, enemy.position);
    look.light = {std::max(look.light.x, 0.22f), std::max(look.light.y, 0.2f), std::max(look.light.z, 0.22f)};
    if (enemy.hurtFlash > 0.0f) {
        look.glow = Vector3{1.0f, 1.0f, 1.0f} * (enemy.hurtFlash / 0.18f);
    } else if (enemy.kind == EnemyKind::SAPPER && enemy.state == EnemyState::WINDUP) {
        // A lit Sapper flashes white, faster and faster as its fuse burns down.
        float burnt = Clamp(enemy.stateTime / SAPPER_FUSE_SECONDS, 0.0f, 1.0f);
        float flash = std::sin(enemy.stateTime * (10.0f + 40.0f * burnt));
        look.glow = flash > 0.0f ? Vector3{0.85f, 0.8f, 0.7f} * (0.5f + 0.5f * burnt) : Vector3{};
    } else if (enemy.state == EnemyState::WINDUP) {
        // A red pulse warns of the blow.
        float pulse = 0.5f + 0.5f * std::sin(enemy.stateTime * 30.0f);
        look.glow = Vector3{0.55f, 0.05f, 0.0f} * pulse;
    } else if (enemy.state == EnemyState::DYING) {
        look.glow = Vector3{1.0f, 1.0f, 1.0f} * std::max(0.0f, 1.0f - enemy.stateTime * 2.0f);
    }
    // Charring: it blackens as it burns, and stays so.
    if (enemy.charred > 0.0f) {
        const Vector3 charcoal{0.16f, 0.13f, 0.11f};
        look.tint = Vector3{1.0f, 1.0f, 1.0f} + (charcoal - Vector3{1.0f, 1.0f, 1.0f}) * enemy.charred;
    }
    // Burning: the flames' light flickers over it, and its charred skin glows with embers.
    if (enemy.burning > 0.0f && enemy.state != EnemyState::DYING) {
        float flicker = 0.7f + 0.3f * std::sin(game.time * 17.0f + enemy.walkCycle);
        look.light = look.light + Vector3{0.22f, 0.1f, 0.02f} * ((0.4f + 0.6f * enemy.fire) * flicker);
        look.glow = look.glow + Vector3{0.14f, 0.04f, 0.0f} * (enemy.charred * enemy.fire * flicker);
    }
    return look;
}

// How tall a kind of enemy stands, in world units: where the flames of a burning one reach.
float BodyHeight(EnemyKind kind)
{
    switch (kind) {
    case EnemyKind::SLIME:
        return 0.8f;
    case EnemyKind::SMALL_SLIME:
        return 0.5f;
    case EnemyKind::SAPPER:
        return 1.5f;
    case EnemyKind::BRUTE:
        return 2.1f;
    case EnemyKind::WARDEN:
        return 3.4f;
    case EnemyKind::BROOD_MOTHER:
        return 2.4f;
    case EnemyKind::BONE_LORD:
    case EnemyKind::EMBER_KING:
        return 3.8f;
    case EnemyKind::SHAMBLER:
    case EnemyKind::BONE_ARCHER:
        break;
    }
    return 1.6f;
}

// Flames over a burning body: small tongues licking up round its surface, rising, shrinking and reddening as they
// climb; more of them, a little larger, the more it burns (engulf 0 to 1), but never hiding it. Made from the time
// alone, each tongue placed by a hash of its number.
void AddBodyFlames(SpriteBatch &glows, const Camera &camera, Vector3 feet, float height, float engulf, float time, float seed)
{
    int tongues = 3 + static_cast<int>(6.0f * engulf);
    float girth = 0.18f + 0.1f * height;
    for (int tongue = 0; tongue < tongues; tongue++) {
        float angle = TWO_PI * Hash3(tongue, 7, static_cast<int>(seed)) + time * 0.6f;
        float along = Hash3(tongue, 11, static_cast<int>(seed));
        float rise = std::fmod(time * (1.8f + 0.9f * Hash3(tongue, 13, 1)) + along + seed * 0.1f, 1.0f);
        float radius = girth * (1.05f - 0.3f * rise);
        Vector3 position = feet + Vector3{std::sin(angle) * radius, height * (0.1f + 0.75f * along) + rise * 0.35f * height, std::cos(angle) * radius};
        float size = (0.12f + 0.1f * engulf) * (0.6f + 0.4f * height) * (1.0f - 0.7f * rise);
        AddBillboardDot(glows, camera, position, size, PackColor(1.0f, 0.62f - 0.35f * rise, 0.14f - 0.12f * rise, (1.0f - rise) * (0.35f + 0.25f * engulf)));
    }
}

void DrawHumanoidEnemy(const Game &game, const Enemy &enemy, Batch &batch, SpriteBatch &glows)
{
    const Rig *rig = &SHAMBLER_RIG;
    float scale = 1.0f;
    if (enemy.kind == EnemyKind::BRUTE) {
        rig = &BRUTE_RIG;
        scale = 1.35f;
    } else if (enemy.kind == EnemyKind::BONE_ARCHER) {
        rig = &SKELETON_RIG;
    } else if (enemy.kind == EnemyKind::WARDEN) {
        rig = &WARDEN_RIG;
        scale = 2.2f;
    } else if (enemy.kind == EnemyKind::BONE_LORD) {
        rig = &SKELETON_RIG;
        scale = 2.4f;
    } else if (enemy.kind == EnemyKind::EMBER_KING) {
        rig = &EMBER_KING_RIG;
        scale = 2.4f;
    }
    BoxLook look = EnemyLook(game, enemy);
    // Bone and armour catch the lantern's light; skin and cloth hardly.
    look.shine = enemy.kind == EnemyKind::BONE_ARCHER ? 0.5f : (enemy.kind == EnemyKind::BRUTE ? 0.7f : 0.15f);
    if (enemy.kind == EnemyKind::WARDEN) {
        look.shine = 1.0f;
        // The warden stands out of the dark of its throne room, its armour catching a violet light.
        look.light = {std::max(look.light.x, 0.75f), std::max(look.light.y, 0.6f), std::max(look.light.z, 0.85f)};
        look.glow = look.glow + Vector3{0.06f, 0.02f, 0.1f};
    } else if (enemy.kind == EnemyKind::BONE_LORD) {
        // Old bone in a cold light.
        look.shine = 0.55f;
        look.light = {std::max(look.light.x, 0.62f), std::max(look.light.y, 0.68f), std::max(look.light.z, 0.85f)};
    } else if (enemy.kind == EnemyKind::EMBER_KING) {
        // Basalt plates over a molten body: the seams throb with heat.
        look.shine = 0.6f;
        look.light = {std::max(look.light.x, 0.7f), std::max(look.light.y, 0.5f), std::max(look.light.z, 0.4f)};
        look.glow = look.glow + Vector3{0.22f, 0.07f, 0.0f} * (0.7f + 0.3f * std::sin(game.time * 3.0f));
    }
    Transform base = BaseTransform(enemy.position, enemy.yaw, scale);
    if (enemy.state == EnemyState::DYING)
        base = DyingTransform(enemy.position, enemy.yaw, scale, enemy.stateTime / 0.5f);
    // The ending: the fallen Ember King's armour crumbles, sinking into the floor, his fire going out.
    if (enemy.kind == EnemyKind::EMBER_KING && enemy.state == EnemyState::DYING && game.kingCrumble > 0.0f) {
        float crumble = game.kingCrumble;
        base = Compose(TranslationOf({0.0f, -1.2f * crumble, 0.0f}), Compose(base, ScaleOf(1.0f - 0.5f * crumble)));
        look.glow = look.glow * (1.0f - crumble);
        look.tint = look.tint * (1.0f - 0.6f * crumble);
    }
    Pose pose;
    float moving = Clamp(enemy.moveSpeed / 3.0f, 0.0f, 1.0f);
    WalkPose(pose, enemy.walkCycle, moving);
    float progress = enemy.stateTime;
    bool shambling = enemy.kind == EnemyKind::SHAMBLER || enemy.kind == EnemyKind::BRUTE || enemy.kind == EnemyKind::EMBER_KING;
    if (shambling) {
        float sway = std::sin(enemy.walkCycle * 0.5f) * 0.1f;
        pose.leftArm = -1.35f + sway;
        pose.rightArm = -1.35f - sway;
        if (enemy.kind == EnemyKind::BRUTE || enemy.kind == EnemyKind::EMBER_KING)
            pose.rightArm = -0.4f + sway;
        if (enemy.state == EnemyState::WINDUP) {
            pose.leftArm = -2.7f;
            pose.rightArm = -2.7f;
            pose.lean = -0.15f;
        } else if (enemy.state == EnemyState::RECOVER) {
            pose.leftArm = -0.8f;
            pose.rightArm = -0.8f;
            pose.lean = 0.25f;
        }
    } else if (enemy.kind == EnemyKind::BONE_ARCHER || enemy.kind == EnemyKind::BONE_LORD) {
        if (enemy.kind == EnemyKind::BONE_LORD && enemy.state == EnemyState::WINDUP && enemy.attackKind == 1) {
            // Rearing to stamp.
            pose.lean = -0.25f;
            pose.leftArm = -2.6f;
            pose.rightArm = -2.6f;
            pose.leftLeg = -0.6f * std::min(1.0f, progress / 0.9f);
        }
        pose.leftArm = -0.5f + pose.leftArm * 0.3f;
        if (enemy.state == EnemyState::WINDUP || enemy.state == EnemyState::RECOVER) {
            pose.leftArm = -1.57f;
            pose.rightArm = -1.57f + 0.4f * std::min(1.0f, progress / 0.6f);
            pose.rightArmOut = -0.3f;
            pose.twist = 0.2f;
        }
    } else if (enemy.kind == EnemyKind::WARDEN) {
        pose.leftArm = -0.3f + pose.leftArm * 0.5f;
        pose.rightArm = -0.5f;
        if (enemy.state == EnemyState::WINDUP && enemy.attackKind == 0) {
            pose.leftArm = -3.0f;
            pose.rightArm = -3.0f;
            pose.lean = -0.2f;
        } else if (enemy.state == EnemyState::WINDUP) {
            pose.lean = 0.35f;
            pose.leftArm = 0.6f;
            pose.rightArm = 0.6f;
            pose.leftLeg = -0.5f;
            pose.rightLeg = 0.5f;
        } else if (enemy.state == EnemyState::CHARGE) {
            pose.lean = 0.5f;
            pose.leftArm = 0.7f;
            pose.rightArm = 0.7f;
        } else if (enemy.state == EnemyState::RECOVER) {
            pose.leftArm = -0.9f;
            pose.rightArm = -0.9f;
            pose.lean = 0.3f;
        } else if (enemy.state == EnemyState::STUNNED) {
            pose.twist = std::sin(enemy.stateTime * 9.0f) * 0.3f;
            pose.leftArm = 0.2f;
            pose.rightArm = 0.2f;
            for (int star = 0; star < 4; star++) {
                float angle = game.time * 5.0f + static_cast<float>(star) * TWO_PI / 4.0f;
                Vector3 position = enemy.position + Vector3{std::sin(angle) * 0.7f, 3.9f, std::cos(angle) * 0.7f};
                AddBillboardDot(glows, game.camera, position, 0.45f, PackColor(1.0f, 0.9f, 0.3f, 0.9f));
            }
        }
    }
    RigResult result = DrawRig(batch, *rig, pose, base, look);
    if (enemy.kind == EnemyKind::BONE_ARCHER) {
        DrawBow(batch, result.leftArm, HandOf(*rig, false), look, true);
    } else if (enemy.kind == EnemyKind::BONE_LORD) {
        DrawBow(batch, result.leftArm, HandOf(*rig, false), look, true);
        // A crown of tarnished gold, and eyes burning cold blue.
        BoxLook gold = look;
        gold.shine = 1.0f;
        for (int point = 0; point < 4; point++) {
            float x = -0.17f + 0.113f * static_cast<float>(point);
            AddBox(batch, result.upper, {x, 1.6f, 0.0f}, {0.035f, 0.07f, 0.2f}, AllSides(Tile::GOLD_TRIM), gold);
        }
        AddBox(batch, result.upper, {0.0f, 1.55f, 0.0f}, {0.24f, 0.03f, 0.24f}, AllSides(Tile::GOLD_TRIM), gold);
        Vector3 eyes = result.upper.Apply({0.0f, 1.38f, 0.24f});
        bool angry = enemy.state == EnemyState::WINDUP;
        AddBillboardDot(glows, game.camera, eyes, angry ? 1.1f : 0.8f, PackColor(0.4f, 0.7f, 1.0f, angry ? 0.9f : 0.6f));
    } else if (enemy.kind == EnemyKind::EMBER_KING) {
        // The war hammer: a long haft and a block of obsidian, and a crown of gold.
        Vector3 hand = HandOf(*rig, true);
        AddBox(batch, result.rightArm, hand + Vector3{0.0f, -0.3f, 0.0f}, {0.05f, 0.4f, 0.05f}, AllSides(Tile::WOOD_HANDLE), look);
        BoxLook stone = look;
        stone.glow = look.glow * 1.5f;
        AddBox(batch, result.rightArm, hand + Vector3{0.0f, -0.75f, 0.0f}, {0.18f, 0.15f, 0.3f}, AllSides(Tile::OBSIDIAN), stone);
        BoxLook gold = look;
        gold.shine = 1.0f;
        gold.glow = {};
        for (int point = 0; point < 5; point++) {
            float x = -0.22f + 0.11f * static_cast<float>(point);
            AddBox(batch, result.upper, {x, 1.62f, 0.0f}, {0.035f, 0.08f, 0.24f}, AllSides(Tile::GOLD_TRIM), gold);
        }
        AddBox(batch, result.upper, {0.0f, 1.56f, 0.0f}, {0.28f, 0.035f, 0.28f}, AllSides(Tile::GOLD_TRIM), gold);
        Vector3 eyes = result.upper.Apply({0.0f, 1.38f, 0.27f});
        AddBillboardDot(glows, game.camera, eyes, 1.2f, PackColor(1.0f, 0.5f, 0.1f, 0.7f));
    } else if (enemy.kind == EnemyKind::BRUTE) {
        Vector3 hand = HandOf(*rig, true);
        AddBox(batch, result.rightArm, hand + Vector3{0.0f, -0.25f, 0.0f}, {0.05f, 0.3f, 0.05f}, AllSides(Tile::WOOD_HANDLE), look);
        AddBox(batch, result.rightArm, hand + Vector3{0.0f, -0.62f, 0.0f}, {0.14f, 0.14f, 0.14f}, AllSides(Tile::DARK_BRICK), look);
    } else if (enemy.kind == EnemyKind::WARDEN) {
        Vector3 hand = HandOf(*rig, true);
        AddBox(batch, result.rightArm, hand + Vector3{0.0f, -0.35f, 0.0f}, {0.05f, 0.42f, 0.05f}, AllSides(Tile::WOOD_HANDLE), look);
        AddBox(batch, result.rightArm, hand + Vector3{0.0f, -0.8f, 0.0f}, {0.15f, 0.12f, 0.28f}, AllSides(Tile::OBSIDIAN), look);
        // Shoulder plates.
        AddBox(batch, result.upper, {-0.36f, 1.18f, 0.0f}, {0.15f, 0.08f, 0.16f}, AllSides(Tile::GOLD_TRIM), look);
        AddBox(batch, result.upper, {0.36f, 1.18f, 0.0f}, {0.15f, 0.08f, 0.16f}, AllSides(Tile::GOLD_TRIM), look);
        // The eyes burn.
        Vector3 eyes = result.upper.Apply({0.0f, 1.48f, 0.26f});
        float glow = enemy.state == EnemyState::WINDUP ? 1.0f : 0.6f;
        AddBillboardDot(glows, game.camera, eyes, 1.1f, PackColor(1.0f, 0.45f, 0.1f, glow));
    }
}

// The Sapper: a small hunched goblin, its big riveted bomb strapped on its back as it scuttles at the hero. In reach
// it hoists the bomb over its head, shaking, the fuse spitting, the iron swelling and glowing red until it bursts.
void DrawSapper(const Game &game, const Enemy &enemy, Batch &batch, SpriteBatch &glows)
{
    constexpr float SCALE = 0.85f;
    BoxLook look = EnemyLook(game, enemy);
    look.shine = 0.2f;
    bool lit = enemy.state == EnemyState::WINDUP;
    float burnt = lit ? Clamp(enemy.stateTime / SAPPER_FUSE_SECONDS, 0.0f, 1.0f) : 0.0f;
    Transform base = BaseTransform(enemy.position, enemy.yaw, SCALE);
    if (enemy.state == EnemyState::DYING)
        base = DyingTransform(enemy.position, enemy.yaw, SCALE, enemy.stateTime / 0.5f);
    Pose pose;
    float moving = Clamp(enemy.moveSpeed / 3.0f, 0.0f, 1.0f);
    WalkPose(pose, enemy.walkCycle, moving);
    // Running bent low, arms flailing.
    pose.lean = 0.4f * moving + 0.15f;
    pose.leftArm = -0.4f + 1.2f * std::sin(enemy.walkCycle) * moving;
    pose.rightArm = -0.4f - 1.2f * std::sin(enemy.walkCycle) * moving;
    pose.leftArmOut = 0.35f;
    pose.rightArmOut = 0.35f;
    if (lit) {
        // The bomb held high, the whole goblin quaking harder as the fuse burns down.
        float quake = (0.05f + 0.12f * burnt) * std::sin(enemy.stateTime * 50.0f);
        pose.lean = -0.15f;
        pose.leftArm = -3.0f;
        pose.rightArm = -3.0f;
        pose.leftArmOut = 0.15f;
        pose.rightArmOut = 0.15f;
        pose.twist = quake;
        pose.leftLeg = -0.25f;
        pose.rightLeg = 0.25f;
    }
    static const Rig SAPPER_RIG = {
        {Tile::SAPPER_FACE, Tile::SAPPER_SKIN, Tile::SAPPER_SKIN, Tile::SAPPER_SKIN, Tile::SAPPER_COAT, Tile::SAPPER_SKIN},
        AllSides(Tile::SAPPER_COAT),
        AllSides(Tile::SAPPER_SKIN),
        AllSides(Tile::SHAMBLER_PANTS),
        {0.27f, 0.24f, 0.25f},
        {0.22f, 0.24f, 0.14f},
        {0.08f, 0.27f, 0.08f},
        {0.1f, 0.3f, 0.1f},
    };
    RigResult rig = DrawRig(batch, SAPPER_RIG, pose, base, look);
    if (enemy.state == EnemyState::DYING)
        return;
    // The bomb: on the back while running, over the head once lit. Rounded from three crossed boxes.
    Vector3 centre = lit ? Vector3{0.0f, 1.95f, 0.05f} : Vector3{0.0f, 1.2f, -0.34f};
    float size = 1.0f + 0.22f * burnt + 0.03f * std::sin(enemy.stateTime * 40.0f) * burnt;
    BoxLook iron = look;
    // Black iron: dark even under the lantern, a little of the room's light in its shine.
    iron.shine = 0.6f;
    iron.tint = {0.5f, 0.5f, 0.56f};
    if (lit) {
        // Red-hot, throbbing faster and brighter towards the end.
        float throb = 0.5f + 0.5f * std::sin(enemy.stateTime * (12.0f + 40.0f * burnt));
        iron.glow = Vector3{0.9f, 0.18f, 0.02f} * (0.25f + 0.75f * burnt) * (0.6f + 0.4f * throb);
    }
    const Transform &carrier = rig.upper;
    BoxTiles shell = AllSides(Tile::BOMB);
    AddBox(batch, carrier, centre, Vector3{0.22f, 0.22f, 0.22f} * size, shell, iron);
    AddBox(batch, carrier, centre, Vector3{0.27f, 0.16f, 0.16f} * size, shell, iron);
    AddBox(batch, carrier, centre, Vector3{0.16f, 0.27f, 0.16f} * size, shell, iron);
    AddBox(batch, carrier, centre, Vector3{0.16f, 0.16f, 0.27f} * size, shell, iron);
    // The fuse and its spark: a dull ember until lit, then fierce and flickering.
    BoxLook cord = look;
    cord.light = {0.15f, 0.13f, 0.12f};
    cord.tint = {1.0f, 1.0f, 1.0f};
    Vector3 fuseBase = centre + Vector3{0.0f, 0.27f * size, 0.0f};
    AddBox(batch, carrier, fuseBase + Vector3{0.03f, 0.06f, 0.0f}, {0.025f, 0.07f, 0.025f}, AllSides(Tile::WOOD_HANDLE), cord);
    Vector3 spark = carrier.Apply(fuseBase + Vector3{0.04f, 0.15f, 0.0f});
    float flicker = 0.75f + 0.25f * std::sin(game.time * 31.0f + enemy.walkCycle);
    AddBillboardDot(glows, game.camera, spark, (lit ? 0.6f : 0.25f) * flicker, lit ? PackColor(1.0f, 0.7f, 0.25f, 0.9f) : PackColor(1.0f, 0.4f, 0.1f, 0.5f));
    // The goggles glow amber in the dark.
    Vector3 eyes = rig.upper.Apply({0.0f, 1.43f, 0.27f});
    AddBillboardDot(glows, game.camera, eyes, 0.35f, PackColor(1.0f, 0.6f, 0.15f, 0.35f));
}

// The Brood Mother: a vast slime, darker and older, crusted with eggs on her back, eyes glowing; she crouches, stretches
// as she leaps and squashes as she lands.
void DrawBroodMother(const Game &game, const Enemy &enemy, Batch &batch, SpriteBatch &glows)
{
    constexpr float SIZE = 1.15f;
    float stretch = 1.0f + Clamp(enemy.hopVelocity * 0.03f, -0.25f, 0.3f);
    if (enemy.state == EnemyState::RECOVER)
        stretch = 1.0f - 0.2f * Clamp(1.0f - enemy.stateTime * 3.0f, 0.0f, 1.0f);
    else if (enemy.state == EnemyState::CHASE)
        stretch = 1.0f + 0.04f * std::sin(game.time * 4.0f);
    float squash = 1.0f / std::sqrt(stretch);
    Transform base = BaseTransform(enemy.position + Vector3{0.0f, enemy.hop, 0.0f}, enemy.yaw, 1.0f);
    if (enemy.state == EnemyState::DYING)
        base = Compose(base, ScaleOf(std::max(0.05f, 1.0f - enemy.stateTime * 2.0f)));
    BoxLook look = EnemyLook(game, enemy);
    look.light = look.light + Vector3{0.05f, 0.12f, 0.04f};
    look.tint = look.tint * 0.75f;
    look.shine = 0.9f;
    Vector3 half{SIZE * squash, SIZE * stretch, SIZE * squash};
    AddBox(batch, base, {0.0f, half.y, 0.0f}, half, Sides(Tile::SLIME_FACE, Tile::SLIME_SIDE, Tile::SLIME_SIDE), look);
    if (enemy.state == EnemyState::DYING)
        return;
    // Eggs: pale, translucent-looking lumps on her back.
    BoxLook egg = look;
    egg.tint = {1.1f, 1.15f, 0.9f};
    egg.light = egg.light + Vector3{0.15f, 0.15f, 0.1f};
    const Vector3 eggs[4] = {{-0.45f, 0.0f, -0.4f}, {0.35f, 0.0f, -0.5f}, {0.05f, 0.0f, -0.1f}, {-0.2f, 0.0f, 0.35f}};
    for (const Vector3 &place : eggs) {
        float pulse = 1.0f + 0.08f * std::sin(game.time * 3.0f + place.x * 7.0f);
        AddBox(batch, base, {place.x * squash, half.y * 2.0f + 0.1f, place.z * squash}, Vector3{0.2f, 0.17f, 0.2f} * pulse, AllSides(Tile::SLIME_SIDE), egg);
    }
    for (float side : {-0.4f, 0.4f}) {
        Vector3 eye = base.Apply({side * squash, half.y * 1.25f, half.z + 0.02f});
        AddBillboardDot(glows, game.camera, eye, 0.6f, PackColor(0.85f, 1.0f, 0.3f, enemy.state == EnemyState::WINDUP ? 0.9f : 0.5f));
    }
}

void DrawSlime(const Game &game, const Enemy &enemy, Batch &batch)
{
    float size = enemy.kind == EnemyKind::SMALL_SLIME ? 0.26f : 0.45f;
    // Squash on the floor before a hop, stretch in the air.
    float stretch = 1.0f + Clamp(enemy.hopVelocity * 0.04f, -0.2f, 0.25f);
    if (enemy.hop <= 0.0f)
        stretch = 1.0f - 0.12f * Clamp(1.0f - enemy.cooldown * 3.0f, 0.0f, 1.0f) + 0.03f * std::sin(game.time * 6.0f + enemy.walkCycle);
    float squash = 1.0f / std::sqrt(stretch);
    Transform base = BaseTransform(enemy.position + Vector3{0.0f, enemy.hop, 0.0f}, enemy.yaw, 1.0f);
    if (enemy.state == EnemyState::DYING)
        base = Compose(base, ScaleOf(std::max(0.05f, 1.0f - enemy.stateTime * 2.0f)));
    BoxLook look = EnemyLook(game, enemy);
    look.light = look.light + Vector3{0.08f, 0.15f, 0.05f};
    look.shine = 0.9f;  // wet
    Vector3 half{size * squash, size * stretch, size * squash};
    AddBox(batch, base, {0.0f, half.y, 0.0f}, half, Sides(Tile::SLIME_FACE, Tile::SLIME_SIDE, Tile::SLIME_SIDE), look);
}

// --- Things

void DrawChest(const Game &game, const Chest &chest, Batch &batch)
{
    BoxLook look;
    look.light = LightAt(game.world, chest.position);
    look.light = {std::max(look.light.x, 0.3f), std::max(look.light.y, 0.27f), std::max(look.light.z, 0.25f)};
    // A closed chest breathes a warm light: in its light rather than added over it, so the wood and the bands stay.
    if (!chest.opened)
        look.light = look.light + Vector3{0.22f, 0.15f, 0.04f} * (0.5f + 0.5f * std::sin(game.time * 2.4f));
    Transform base = BaseTransform(chest.position, chest.yaw, 1.0f);
    AddBox(batch, base, {0.0f, 0.25f, 0.0f}, {0.38f, 0.25f, 0.28f}, Sides(Tile::CHEST_FRONT, Tile::CHEST_SIDE, Tile::CHEST_TOP), look);
    float open = chest.opened ? std::min(1.0f, chest.openTime * 5.0f) * 1.9f : 0.0f;
    Transform lid = Compose(base, AboutPivot({0.0f, 0.5f, -0.28f}, RotationX(-open)));
    AddBox(batch, lid, {0.0f, 0.58f, 0.0f}, {0.4f, 0.09f, 0.3f}, Sides(Tile::CHEST_SIDE, Tile::CHEST_SIDE, Tile::CHEST_TOP), look);
}

void DrawProjectile(const Game &game, const Projectile &projectile, Batch &batch, SpriteBatch &glows)
{
    BoxLook look;
    look.light = LightAt(game.world, projectile.position) + Vector3{0.2f, 0.2f, 0.2f};
    if (projectile.fire) {
        // A fire arrow: its head ablaze, a short trail of flame behind.
        float speed = LengthXZ(projectile.velocity);
        Vector3 heading = speed > 0.001f ? Vector3{projectile.velocity.x / speed, 0.0f, projectile.velocity.z / speed} : Vector3{};
        float flicker = 0.85f + 0.15f * std::sin(game.time * 29.0f + projectile.position.x);
        look.glow = {0.35f, 0.12f, 0.0f};
        AddBillboardDot(glows, game.camera, projectile.position + heading * 0.34f, 0.6f * flicker, PackColor(1.0f, 0.7f, 0.25f, 0.9f));
        for (int trail = 1; trail <= 3; trail++)
            AddBillboardDot(glows, game.camera, projectile.position - heading * (0.18f * static_cast<float>(trail)), 0.42f - 0.08f * static_cast<float>(trail),
                            PackColor(1.0f, 0.45f, 0.1f, 0.5f - 0.12f * static_cast<float>(trail)));
    }
    if (!projectile.fromPlayer)
        look.glow = {0.25f, 0.05f, 0.05f};
    float yaw = YawOf(projectile.velocity.x, projectile.velocity.z);
    Transform base = Compose(TranslationOf(projectile.position), RotationY(yaw));
    Tile shaft = projectile.kind == ProjectileKind::BONE_ARROW ? Tile::BONE : Tile::BOW_WOOD;
    AddBox(batch, base, {0.0f, 0.0f, 0.0f}, {0.025f, 0.025f, 0.32f}, AllSides(shaft), look);
    AddBox(batch, base, {0.0f, 0.0f, 0.34f}, {0.045f, 0.045f, 0.06f}, AllSides(Tile::BLADE), look);
    AddBox(batch, base, {0.0f, 0.0f, -0.3f}, {0.01f, 0.07f, 0.06f}, AllSides(Tile::WHITE), look);
}

uint32_t Rgba(float red, float green, float blue, float alpha)
{
    return PackColor(red, green, blue, alpha);
}

void DrawRings(const Game &game, SceneBatches &batches)
{
    for (const Ring &ring : game.rings) {
        float progress = ring.age / ring.life;
        if (ring.telegraph) {
            // A filling disc shows where and when the blow lands.
            AddFloorDecal(batches.shadows, ring.centre, ring.radius * progress, Rgba(ring.red, ring.green, ring.blue, 0.45f));
            int dots = 36;
            for (int dot = 0; dot < dots; dot++) {
                float angle = static_cast<float>(dot) * TWO_PI / static_cast<float>(dots) + game.time;
                Vector3 position = ring.centre + Vector3{std::sin(angle) * ring.radius, 0.15f, std::cos(angle) * ring.radius};
                AddBillboardDot(batches.glows, game.camera, position, 0.4f, Rgba(ring.red, ring.green, ring.blue, 0.8f));
            }
        } else {
            float radius = ring.radius * (0.3f + 0.7f * progress);
            int dots = 40;
            for (int dot = 0; dot < dots; dot++) {
                float angle = static_cast<float>(dot) * TWO_PI / static_cast<float>(dots);
                Vector3 position = ring.centre + Vector3{std::sin(angle) * radius, 0.3f, std::cos(angle) * radius};
                AddBillboardDot(batches.glows, game.camera, position, 0.9f * (1.0f - progress) + 0.2f, Rgba(ring.red, ring.green, ring.blue, 1.0f - progress));
            }
        }
    }
}

void DrawPortal(const Game &game, SceneBatches &batches)
{
    // On a boss's floor the portal opens only once the boss has fallen.
    if ((game.world.bossFloor && !game.bossDefeated) || game.endingTime >= 0.0f)
        return;
    Vector3 centre = game.world.exit;
    if (DistanceXZ(centre, game.player.position) > 24.0f)
        return;
    float pulse = 0.75f + 0.25f * std::sin(game.time * 3.0f);
    AddFloorDecal(batches.glows, centre, 1.6f * pulse, Rgba(0.6f, 0.25f, 1.0f, 0.9f));
    for (int dot = 0; dot < 24; dot++) {
        float angle = static_cast<float>(dot) * TWO_PI / 24.0f + game.time * 1.5f;
        float height = 0.3f + std::fmod(static_cast<float>(dot) * 0.37f + game.time * 0.8f, 2.2f);
        float radius = 0.9f - height * 0.25f;
        Vector3 position = centre + Vector3{std::sin(angle) * radius, height, std::cos(angle) * radius};
        AddBillboardDot(batches.glows, game.camera, position, 0.35f, Rgba(0.7f, 0.4f, 1.0f, 1.0f - height / 2.6f));
    }
}

// --- Lights

// The moving lights, each in a fixed slot so none jumps to another as the hero walks: the world's vertex program reads
// slots 0 to 2 only (the walls' third light costs more vertex time than it shows), the characters' all four. A light
// that can lose its slot fades to nothing first, so nothing pops on the walls:
//   0  the hero's lantern;
//   1  the nearest torch's flicker;
//   2  the next torch's, or the Ember Burst's flash while it burns (the torch fading back in after it);
//   3  the portal's pulse (its steady light is baked into the walls).
// A torch's weight falls to 0 as the third-nearest torch draws level with it (where they swap) and towards REACH.
void ChooseLights(const Game &game, SceneBatches &batches)
{
    constexpr float TORCH_REACH = 14.0f;
    constexpr float TORCH_REACH_FADE = 3.0f;
    constexpr float TORCH_SWAP_FADE = 2.0f;
    constexpr float PORTAL_REACH = 16.0f;
    constexpr float PORTAL_REACH_FADE = 4.0f;
    constexpr float EMBER_FLASH_SECONDS = 0.45f;
    constexpr float TORCH_RETURN_SECONDS = 0.6f;
    const DynamicLight dark{{0.0f, -100.0f, 0.0f}, {}, 1.0f};
    const Player &player = game.player;
    // The hero's lantern, held high: lit per pixel on the world and the one light that casts shadows. It breathes a
    // little, as a flame does.
    float breath = 0.94f + 0.06f * std::sin(game.time * 7.0f) * std::sin(game.time * 2.3f);
    Vector3 lantern = Vector3{0.7f, 0.5f, 0.28f} * breath;
    // The aura shield floods the hero's light with gold.
    lantern = lantern + Vector3{0.22f, 0.12f, 0.0f} * AuraStrength(player, game.time);
    batches.lights[0] = {player.position + Vector3{0.0f, 3.0f, 0.0f}, lantern, 8.0f};

    // The three torches nearest the hero.
    const Torch *nearest[3] = {nullptr, nullptr, nullptr};
    float distances[3] = {1e9f, 1e9f, 1e9f};
    for (const Torch &torch : game.world.torches) {
        float distance = DistanceXZ(torch.flame, player.position);
        for (int rank = 0; rank < 3; rank++) {
            if (distance >= distances[rank])
                continue;
            for (int later = 2; later > rank; later--) {
                distances[later] = distances[later - 1];
                nearest[later] = nearest[later - 1];
            }
            distances[rank] = distance;
            nearest[rank] = &torch;
            break;
        }
    }
    DynamicLight torchLights[2] = {dark, dark};
    for (int rank = 0; rank < 2; rank++) {
        if (nearest[rank] == nullptr)
            continue;
        float weight = Clamp((distances[2] - distances[rank]) / TORCH_SWAP_FADE, 0.0f, 1.0f) *
                       Clamp((TORCH_REACH - distances[rank]) / TORCH_REACH_FADE, 0.0f, 1.0f);
        const Torch &torch = *nearest[rank];
        float seed = torch.flame.x * 3.1f + torch.flame.z * 1.7f;
        float flicker = 0.5f * std::sin(game.time * 11.0f + seed) + 0.3f * std::sin(game.time * 23.0f + seed * 2.0f) + 0.2f * std::sin(game.time * 7.0f);
        torchLights[rank] = {torch.flame, game.world.theme->torchColor * ((0.35f + 0.25f * flicker) * weight), 6.0f};
    }
    batches.lights[1] = torchLights[0];
    if (game.emberFlash > 0.0f) {
        batches.lights[2] = {game.emberCentre + Vector3{0.0f, 1.0f, 0.0f}, Vector3{2.0f, 0.9f, 0.3f} * game.emberFlash, 9.0f};
    } else {
        // Back in slowly after a burst (its flash has died out by EMBER_FLASH_SECONDS).
        float sinceBurst = player.emberCooldown > 0.0f ? EMBER_COOLDOWN - player.emberCooldown : TORCH_RETURN_SECONDS + EMBER_FLASH_SECONDS;
        float back = Clamp((sinceBurst - EMBER_FLASH_SECONDS) / TORCH_RETURN_SECONDS, 0.0f, 1.0f);
        batches.lights[2] = torchLights[1];
        batches.lights[2].color = batches.lights[2].color * back;
    }
    batches.lights[3] = dark;
    // The ending: the cornerstone's warm light fills the arena.
    if (game.endingTime >= ENDING_RISE_START) {
        float glow = Clamp((game.endingTime - ENDING_RISE_START) / 4.0f, 0.0f, 1.0f);
        // In slot 2, which the walls read too; the flare (its burst light) adds to it.
        batches.lights[2] = {game.cornerstone + Vector3{0.0f, 1.5f, 0.0f}, Vector3{1.0f, 0.75f, 0.4f} * (0.8f * glow + 1.5f * game.emberFlash), 12.0f};
        batches.lightCount = MAX_DYNAMIC_LIGHTS;
        return;
    }
    float toExit = DistanceXZ(game.world.exit, player.position);
    if ((!game.world.bossFloor || game.bossDefeated) && toExit < PORTAL_REACH) {
        float pulse = (0.8f + 0.2f * std::sin(game.time * 3.0f)) * Clamp((PORTAL_REACH - toExit) / PORTAL_REACH_FADE, 0.0f, 1.0f);
        batches.lights[3] = {game.world.exit + Vector3{0.0f, 1.2f, 0.0f}, Vector3{0.6f, 0.25f, 1.0f} * pulse, 6.0f};
    }
    batches.lightCount = MAX_DYNAMIC_LIGHTS;
}

// The mist over the floor round the view: a grid of quads a little above the floor, each corner coloured by the light
// there (the baked light, the lantern near the hero) and given a density: none over walls or the void, so it lies only
// in rooms and corridors.
void BuildMist(const Game &game, SpriteBatch &mist)
{
    constexpr int CELLS = 26;
    constexpr float CELL = 2.0f;
    constexpr float HEIGHT = FLOOR_TOP + 0.22f;
    const World &world = game.world;
    float originX = std::floor(game.camera.target.x / CELL) * CELL - CELLS * CELL * 0.5f;
    float originZ = std::floor(game.camera.target.z / CELL) * CELL - CELLS * CELL * 0.5f;
    const Vector3 lantern = game.player.position + Vector3{0.0f, 3.0f, 0.0f};
    // Each grid corner's colour once, then the quads.
    uint32_t corners[CELLS + 1][CELLS + 1];
    bool any[CELLS + 1][CELLS + 1];
    for (int row = 0; row <= CELLS; row++) {
        for (int column = 0; column <= CELLS; column++) {
            Vector3 point{originX + static_cast<float>(column) * CELL, HEIGHT, originZ + static_cast<float>(row) * CELL};
            // Only where every cell round the corner is open floor: the corners are two cells apart, so a density at a
            // corner next to a wall would smear the mist a cell into it.
            int cornerX = static_cast<int>(std::floor(point.x + 0.5f));
            int cornerZ = static_cast<int>(std::floor(point.z + 0.5f));
            bool floor = true;
            for (int z = cornerZ - 2; z <= cornerZ + 1 && floor; z++) {
                for (int x = cornerX - 2; x <= cornerX + 1 && floor; x++)
                    floor = x >= 0 && z >= 0 && x < WORLD_SIZE && z < WORLD_SIZE && world.open[static_cast<size_t>(x + z * WORLD_SIZE)] &&
                            !world.blocked[static_cast<size_t>(x + z * WORLD_SIZE)];
            }
            any[row][column] = floor;
            // A pale, cool mist that takes the colour of the light it drifts through.
            Vector3 light = LightAt(world, point);
            float distance = xodk::math::Length(point - lantern);
            float glow = Clamp(1.0f - distance / 7.0f, 0.0f, 1.0f);
            // Kept thin: a pale veil lifts the dark and flattens the lantern's pool.
            light = light + Vector3{0.1f, 0.08f, 0.05f} * (glow * glow) + Vector3{0.03f, 0.04f, 0.06f};
            float density = floor ? 0.32f : 0.0f;
            corners[row][column] = PackColor(light.x, light.y, light.z, density);
        }
    }
    for (int row = 0; row < CELLS; row++) {
        for (int column = 0; column < CELLS; column++) {
            if (!any[row][column] && !any[row][column + 1] && !any[row + 1][column] && !any[row + 1][column + 1])
                continue;
            float x0 = originX + static_cast<float>(column) * CELL;
            float z0 = originZ + static_cast<float>(row) * CELL;
            mist.vertices.push_back({x0, HEIGHT, z0 + CELL, 0.0f, 0.0f, corners[row + 1][column]});
            mist.vertices.push_back({x0 + CELL, HEIGHT, z0 + CELL, 0.0f, 0.0f, corners[row + 1][column + 1]});
            mist.vertices.push_back({x0 + CELL, HEIGHT, z0, 0.0f, 0.0f, corners[row][column + 1]});
            mist.vertices.push_back({x0, HEIGHT, z0, 0.0f, 0.0f, corners[row][column]});
        }
    }
}

// A Cornerstone (0 Stone, 1 Nature, 2 Bone, 3 Flame): a block of its own stone bound in gold bands, glowing in its
// colour (glow 0 dull to 1 bright and beyond).
void AddCornerstone(SceneBatches &batches, const Camera &camera, const Transform &at, Vector3 centre, int stone, float glow)
{
    constexpr Tile FACES[CORNERSTONE_COUNT] = {Tile::PILLAR_SIDE, Tile::MOSSY_COBBLE, Tile::BONE, Tile::FIRE_BLADE};
    const Vector3 colours[CORNERSTONE_COUNT] = {{0.8f, 0.8f, 0.85f}, {0.4f, 1.0f, 0.4f}, {0.85f, 0.9f, 1.0f}, {1.0f, 0.55f, 0.15f}};
    Vector3 colour = colours[stone];
    BoxLook look;
    look.light = Vector3{0.8f, 0.75f, 0.65f};
    look.shine = 0.9f;
    look.glow = colour * (0.25f * glow);
    AddBox(batches.props, at, {}, {0.32f, 0.32f, 0.32f}, AllSides(FACES[stone]), look);
    BoxLook band = look;
    band.glow = Vector3{0.45f, 0.32f, 0.1f} * glow;
    AddBox(batches.props, at, {0.0f, 0.15f, 0.0f}, {0.34f, 0.05f, 0.34f}, AllSides(Tile::GOLD_TRIM), band);
    AddBox(batches.props, at, {0.0f, -0.15f, 0.0f}, {0.34f, 0.05f, 0.34f}, AllSides(Tile::GOLD_TRIM), band);
    AddBillboardDot(batches.glows, camera, centre, 0.9f + 1.4f * glow, PackColor(colour.x, colour.y, colour.z, Clamp(0.15f + 0.25f * glow, 0.0f, 0.7f)));
}

// The cracks in the walls glowing with the Ember King's fire: a thin seam of light on the wall's face, flickering, its
// glow on the wall; dim near the top of the city, fierce in the depths.
void DrawCracks(const Game &game, SceneBatches &batches)
{
    float depth = 0.3f + 0.7f * static_cast<float>(game.floorNumber - 1) / static_cast<float>(FLOOR_COUNT - 1);
    Vector3 view = game.camera.target;
    for (const EmberCrack &crack : game.world.cracks) {
        if (DistanceXZ(crack.position, view) > 17.0f)
            continue;
        float seed = crack.position.x * 1.7f + crack.position.z * 2.3f;
        float flicker = 0.7f + 0.3f * std::sin(game.time * 2.3f + seed) * std::sin(game.time * 5.1f + seed * 0.5f);
        float heat = depth * flicker * game.lavaHeat;
        BoxLook look;
        look.light = Vector3{0.6f, 0.3f, 0.1f};
        look.glow = Vector3{1.0f, 0.4f, 0.05f} * heat;
        look.shine = 0.0f;
        Vector3 half = std::fabs(crack.normal.x) > 0.5f ? Vector3{0.015f, crack.length * 0.5f, 0.035f} : Vector3{0.035f, crack.length * 0.5f, 0.015f};
        // A jag: the seam in two offset pieces.
        Vector3 jag = Vector3{crack.normal.z, 0.0f, crack.normal.x} * 0.05f;
        AddBox(batches.props, TranslationOf(crack.position + jag + Vector3{0.0f, crack.length * 0.25f, 0.0f}), {}, Vector3{half.x, half.y * 0.5f, half.z},
               AllSides(Tile::FIRE_BLADE), look);
        AddBox(batches.props, TranslationOf(crack.position - jag - Vector3{0.0f, crack.length * 0.25f, 0.0f}), {}, Vector3{half.x, half.y * 0.5f, half.z},
               AllSides(Tile::FIRE_BLADE), look);
        AddBillboardDot(batches.glows, game.camera, crack.position + crack.normal * 0.1f, 0.5f + 0.7f * depth, PackColor(1.0f, 0.35f, 0.05f, 0.35f * heat));
    }
}

// The Bone Cornerstone's skeleton: pale and ghostly, a cold glow in its eyes, drawing its bow at the hero's enemies.
void DrawAlly(const Game &game, SceneBatches &batches)
{
    const Ally &ally = game.ally;
    if (!ally.active)
        return;
    BoxLook look;
    look.light = LightAt(game.world, ally.position) + Vector3{0.2f, 0.25f, 0.35f};
    look.tint = {0.85f, 0.92f, 1.1f};
    look.glow = Vector3{0.08f, 0.12f, 0.22f} * (0.8f + 0.2f * std::sin(game.time * 2.0f));
    look.shine = 0.5f;
    Transform base = BaseTransform(ally.position, ally.yaw, 0.95f);
    Pose pose;
    WalkPose(pose, ally.walkCycle, Clamp(ally.moveSpeed / 3.0f, 0.0f, 1.0f));
    pose.leftArm = -0.5f + pose.leftArm * 0.3f;
    if (ally.drawing > 0.0f) {
        pose.leftArm = -1.57f;
        pose.rightArm = -1.57f + 0.4f * std::min(1.0f, ally.drawing / 0.45f);
        pose.rightArmOut = -0.3f;
        pose.twist = 0.2f;
    }
    RigResult rig = DrawRig(batches.enemies, SKELETON_RIG, pose, base, look);
    DrawBow(batches.enemies, rig.leftArm, HandOf(SKELETON_RIG, false), look, true);
    Vector3 eyes = rig.upper.Apply({0.0f, 1.38f, 0.24f});
    AddBillboardDot(batches.glows, game.camera, eyes, 0.6f, PackColor(0.5f, 0.75f, 1.0f, 0.6f));
    AddFloorDecal(batches.shadows, ally.position, 0.45f, PackColor(0.0f, 0.0f, 0.0f, 0.38f));
}

}  // namespace

void BuildScene(const Game &game, SceneBatches &batches)
{
    batches.hero.Clear();
    batches.enemies.Clear();
    batches.props.Clear();
    batches.shadows.Clear();
    batches.sprites.Clear();
    batches.glows.Clear();
    batches.smoke.Clear();
    batches.mist.Clear();
    BuildMist(game, batches.mist);
    // Soft contact shadows under everything; the lantern's shadow map casts the long ones.
    const uint32_t shadowColor = PackColor(0.0f, 0.0f, 0.0f, 0.38f);

    DrawHero(game, batches.hero, batches.glows);
    DrawAlly(game, batches);
    DrawCracks(game, batches);
    AddFloorDecal(batches.shadows, game.player.position, 0.5f, shadowColor);

    Vector3 view = game.camera.target;
    for (const Enemy &enemy : game.enemies) {
        // Only what can be on screen (the view reaches about 17 units from its centre).
        if (DistanceXZ(enemy.position, view) > 18.0f)
            continue;
        if (enemy.kind == EnemyKind::SLIME || enemy.kind == EnemyKind::SMALL_SLIME)
            DrawSlime(game, enemy, batches.enemies);
        else if (enemy.kind == EnemyKind::SAPPER)
            DrawSapper(game, enemy, batches.enemies, batches.glows);
        else if (enemy.kind == EnemyKind::BROOD_MOTHER)
            DrawBroodMother(game, enemy, batches.enemies, batches.glows);
        else
            DrawHumanoidEnemy(game, enemy, batches.enemies, batches.glows);
        if (enemy.burning > 0.0f && enemy.state != EnemyState::DYING) {
            float height = BodyHeight(enemy.kind);
            AddBodyFlames(batches.glows, game.camera, enemy.position + Vector3{0.0f, enemy.hop, 0.0f}, height, enemy.fire, game.time, enemy.walkCycle * 7.0f);
        }
        float radius = IsBoss(enemy.kind) ? 1.4f : (enemy.kind == EnemyKind::SMALL_SLIME ? 0.32f : 0.5f);
        if (enemy.state != EnemyState::DYING)
            AddFloorDecal(batches.shadows, enemy.position, radius * (1.0f - Clamp(enemy.hop * 0.3f, 0.0f, 0.5f)), shadowColor);
    }
    for (const Chest &chest : game.chests) {
        if (DistanceXZ(chest.position, view) > 24.0f)
            continue;
        DrawChest(game, chest, batches.props);
        AddFloorDecal(batches.shadows, chest.position, 0.55f, shadowColor);
        if (chest.opened && chest.openTime < 2.0f)
            AddBillboardDot(batches.glows, game.camera, chest.position + Vector3{0.0f, 0.8f, 0.0f}, 1.4f * (1.0f - chest.openTime * 0.5f),
                            PackColor(1.0f, 0.8f, 0.3f, 0.6f));
    }
    for (const Projectile &projectile : game.projectiles)
        DrawProjectile(game, projectile, batches.props, batches.glows);
    // The ending: the four Cornerstones rise one after another round the seal, turning slowly, brighten as it closes and
    // glow warm after; at the very end, a single ember still burns at the seal's heart.
    if (game.endingTime >= ENDING_RISE_START - 0.5f) {
        float time = game.endingTime;
        float flare = time >= ENDING_FLARE ? std::max(0.0f, 1.0f - (time - ENDING_FLARE) * 0.8f) : 0.0f;
        for (int stone = 0; stone < CORNERSTONE_COUNT; stone++) {
            float rise = Clamp((time - ENDING_RISE_START - ENDING_RISE_STEP * static_cast<float>(stone)) / 2.5f, 0.0f, 1.0f);
            rise = rise * rise * (3.0f - 2.0f * rise);
            float angle = PI * 0.25f + static_cast<float>(stone) * PI * 0.5f;
            Vector3 centre = Vector3{game.cornerstone.x + std::sin(angle) * 1.4f, FLOOR_TOP - 0.5f + rise * 1.2f, game.cornerstone.z + std::cos(angle) * 1.4f};
            Transform at = Compose(TranslationOf(centre), RotationY(time * 0.5f + static_cast<float>(stone)));
            AddCornerstone(batches, game.camera, at, centre, stone, 0.2f + 0.5f * rise + flare);
        }
        if (time >= ENDING_EMBER) {
            // The last ember, deep in the seal's heart: small, and still burning.
            float pulse = 0.7f + 0.3f * std::sin(time * 3.0f) * std::sin(time * 1.3f);
            Vector3 ember = game.cornerstone + Vector3{0.0f, FLOOR_TOP - game.cornerstone.y + 0.08f, 0.0f};
            AddBillboardDot(batches.glows, game.camera, ember, 0.35f * pulse, PackColor(1.0f, 0.45f, 0.1f, 0.9f));
            AddBillboardDot(batches.glows, game.camera, ember, 0.9f * pulse, PackColor(1.0f, 0.3f, 0.05f, 0.25f));
        }
    }
    // The Ember King's bombs: black iron, rounded, their fuses spitting.
    for (const Bomb &bomb : game.bombs) {
        BoxLook iron;
        iron.light = LightAt(game.world, bomb.position) + Vector3{0.2f, 0.15f, 0.1f};
        iron.tint = {0.5f, 0.5f, 0.56f};
        iron.shine = 0.6f;
        float burnt = Clamp(bomb.age / bomb.fuse, 0.0f, 1.0f);
        iron.glow = Vector3{0.8f, 0.15f, 0.0f} * (burnt * burnt);
        Transform at = Compose(TranslationOf(bomb.position), RotationY(bomb.age * 4.0f));
        BoxTiles shell = AllSides(Tile::BOMB);
        AddBox(batches.props, at, {}, {0.24f, 0.24f, 0.24f}, shell, iron);
        AddBox(batches.props, at, {}, {0.3f, 0.17f, 0.17f}, shell, iron);
        AddBox(batches.props, at, {}, {0.17f, 0.3f, 0.17f}, shell, iron);
        AddBox(batches.props, at, {}, {0.17f, 0.17f, 0.3f}, shell, iron);
        AddBillboardDot(batches.glows, game.camera, bomb.position + Vector3{0.0f, 0.42f, 0.0f}, 0.5f + 0.15f * std::sin(game.time * 30.0f),
                        PackColor(1.0f, 0.75f, 0.3f, 0.9f));
        AddFloorDecal(batches.shadows, {bomb.position.x, FLOOR_TOP, bomb.position.z}, 0.35f, PackColor(0.0f, 0.0f, 0.0f, 0.35f));
    }
    for (const Pickup &pickup : game.pickups) {
        float bob = 0.12f * std::sin(pickup.age * 4.0f);
        Vector3 position = pickup.position + Vector3{0.0f, bob + 0.15f, 0.0f};
        Tile tile = pickup.kind == PickupKind::GEM ? Tile::ICON_GEM : (pickup.kind == PickupKind::HEALTH ? Tile::ICON_HEART : Tile::ICON_ARROW);
        if (pickup.kind == PickupKind::CORNERSTONE) {
            // A guardian's Cornerstone, hovering where it fell, turning, glowing in its colour.
            Vector3 centre = position + Vector3{0.0f, 0.45f, 0.0f};
            Transform at = Compose(TranslationOf(centre), RotationY(pickup.age * 1.2f));
            AddCornerstone(batches, game.camera, at, centre, pickup.amount, 0.8f + 0.3f * std::sin(pickup.age * 3.0f));
            AddFloorDecal(batches.shadows, {pickup.position.x, FLOOR_TOP, pickup.position.z}, 0.4f, PackColor(0.0f, 0.0f, 0.0f, 0.4f));
            continue;
        }
        if (pickup.kind == PickupKind::AURA) {
            // The aura shield: a golden shield turning slowly in a halo, easy to spot across a room.
            float pulse = 0.75f + 0.25f * std::sin(pickup.age * 5.0f);
            AddBillboard(batches.sprites, game.camera, position + Vector3{0.0f, 0.15f, 0.0f}, 0.7f, 0xFFFFFFFF, Tile::ICON_AURA);
            AddBillboardDot(batches.glows, game.camera, position + Vector3{0.0f, 0.15f, 0.0f}, 1.6f * pulse, PackColor(1.0f, 0.8f, 0.3f, 0.45f));
            AddFloorDecal(batches.shadows, {pickup.position.x, FLOOR_TOP, pickup.position.z}, 0.25f, PackColor(0.0f, 0.0f, 0.0f, 0.35f));
            continue;
        }
        AddBillboard(batches.sprites, game.camera, position, 0.55f, 0xFFFFFFFF, tile);
        uint32_t glow = pickup.kind == PickupKind::GEM ? PackColor(0.2f, 1.0f, 0.6f, 0.32f)
                                                       : (pickup.kind == PickupKind::HEALTH ? PackColor(1.0f, 0.2f, 0.3f, 0.32f) : PackColor(0.8f, 0.8f, 0.8f, 0.2f));
        AddBillboardDot(batches.glows, game.camera, position, 1.0f, glow);
        AddFloorDecal(batches.shadows, {pickup.position.x, FLOOR_TOP, pickup.position.z}, 0.2f, PackColor(0.0f, 0.0f, 0.0f, 0.35f));
    }
    for (const Particle &particle : game.particles) {
        float fade = 1.0f - particle.age / particle.life;
        if (particle.smoke) {
            // A puff: grows as it rises, fades in quickly and thins away.
            float age = particle.age / particle.life;
            AddBillboardDot(batches.smoke, game.camera, particle.position, particle.size * (0.6f + 1.2f * age),
                            PackColor(particle.red, particle.green, particle.blue, 0.5f * fade * std::min(1.0f, age * 5.0f)));
        } else if (particle.additive) {
            AddBillboardDot(batches.glows, game.camera, particle.position, particle.size * (0.5f + 0.5f * fade),
                            PackColor(particle.red, particle.green, particle.blue, fade));
        } else {
            AddBillboard(batches.sprites, game.camera, particle.position, particle.size * std::min(1.0f, fade * 3.0f),
                         PackColor(particle.red, particle.green, particle.blue, 1.0f), Tile::WHITE);
        }
    }
    for (const Torch &torch : game.world.torches) {
        if (DistanceXZ(torch.flame, view) > 20.0f)
            continue;
        float flicker = 0.85f + 0.15f * std::sin(game.time * 13.0f + torch.flame.x * 7.0f);
        AddBillboardDot(batches.glows, game.camera, torch.flame + Vector3{0.0f, 0.05f, 0.0f}, 1.3f * flicker, PackColor(1.0f, 0.6f, 0.25f, 0.55f));
    }
    for (const Vector3 &crystal : game.world.crystals) {
        if (DistanceXZ(crystal, view) > 20.0f)
            continue;
        float pulse = 0.8f + 0.2f * std::sin(game.time * 2.0f + crystal.x * 1.3f);
        AddBillboardDot(batches.glows, game.camera, crystal + Vector3{0.0f, 0.5f, 0.0f}, 2.2f * pulse, PackColor(0.2f, 0.9f, 0.8f, 0.45f));
    }
    DrawRings(game, batches);
    DrawPortal(game, batches);
    ChooseLights(game, batches);
}

}  // namespace brick_and_mortal
