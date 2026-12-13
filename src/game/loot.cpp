// Loot: what slain enemies drop, pickups drawn to the hero and taken, and chests that open as the hero walks up.

#include "console/console.hpp"
#include "game/play.hpp"

#include <algorithm>

namespace brick_and_mortal {

namespace {

void DropPickup(Game &game, PickupKind kind, Vector3 position, int amount)
{
    Vector3 velocity{game.random.Between(-2.2f, 2.2f), game.random.Between(3.5f, 5.5f), game.random.Between(-2.2f, 2.2f)};
    game.pickups.push_back({kind, position + Vector3{0.0f, 0.6f, 0.0f}, velocity, 0.0f, amount});
}

}  // namespace

void DropLoot(Game &game, const Enemy &enemy)
{
    int gems = StatsOf(enemy.kind).gems;
    for (int gem = 0; gem < gems + (game.random.Chance(0.4f) ? 1 : 0); gem++)
        DropPickup(game, PickupKind::GEM, enemy.position, 1);
    if (game.random.Chance(0.14f))
        DropPickup(game, PickupKind::HEALTH, enemy.position, 20);
    if (game.random.Chance(0.08f))
        DropPickup(game, PickupKind::ARROWS, enemy.position, 3);
    if (enemy.kind != EnemyKind::SMALL_SLIME && game.random.Chance(AURA_DROP_CHANCE))
        DropPickup(game, PickupKind::AURA, enemy.position, 1);
}

void UpdatePickups(Game &game, float seconds)
{
    Player &player = game.player;
    for (Pickup &pickup : game.pickups) {
        pickup.age += seconds;
        pickup.velocity.y -= 16.0f * seconds;
        Vector3 position = pickup.position;
        MoveCircle(game.world, position, 0.15f, pickup.velocity.x * seconds, pickup.velocity.z * seconds);
        pickup.position.x = position.x;
        pickup.position.z = position.z;
        pickup.position.y += pickup.velocity.y * seconds;
        if (pickup.position.y < FLOOR_TOP + 0.3f) {
            pickup.position.y = FLOOR_TOP + 0.3f;
            pickup.velocity.y = std::fabs(pickup.velocity.y) * 0.35f;
            pickup.velocity.x *= 0.6f;
            pickup.velocity.z *= 0.6f;
        }
        if (!player.alive || pickup.age < 0.45f)
            continue;
        float distance = DistanceXZ(pickup.position, player.position);
        // Loot is drawn to the hero once close.
        if (distance < 2.6f) {
            Vector3 pull = NormalizeXZ(player.position - pickup.position) * (9.0f * seconds);
            pickup.position = pickup.position + pull;
        }
        if (distance < 0.6f) {
            switch (pickup.kind) {
            case PickupKind::GEM:
                player.gems += pickup.amount;
                PlaySoundAt(game, Sound::GEM, player.position, 0.6f, 1.0f + 0.05f * static_cast<float>(player.gems % 8));
                Burst(game, pickup.position, 5, 0.3f, 1.0f, 0.7f, 1.5f, true, 0.25f);
                break;
            case PickupKind::HEALTH:
                player.health = std::min(player.maxHealth, player.health + static_cast<float>(pickup.amount));
                PlaySoundAt(game, Sound::HEAL, player.position, 0.6f, 1.3f);
                AddText(game, player.position + Vector3{0.0f, 2.2f, 0.0f}, 0xFF60FF60, 2.5f, "+%d", pickup.amount);
                break;
            case PickupKind::ARROWS:
                player.arrows += pickup.amount;
                PlaySoundAt(game, Sound::GEM, player.position, 0.5f, 0.7f);
                AddText(game, player.position + Vector3{0.0f, 2.2f, 0.0f}, 0xFFE0E0E0, 2.5f, "+%d ARROWS", pickup.amount);
                break;
            case PickupKind::CORNERSTONE:
                TakeCornerstone(game, pickup.amount);
                break;
            case PickupKind::AURA:
                player.aura = AURA_SECONDS;
                Log("brick_and_mortal: aura shield\n");
                PlaySoundAt(game, Sound::AURA, player.position);
                Burst(game, player.position + Vector3{0.0f, 1.0f, 0.0f}, 30, 1.0f, 0.82f, 0.3f, 4.0f, true, 0.4f);
                game.rings.push_back({player.position, 2.2f, 0.0f, 0.5f, 1.0f, 0.8f, 0.3f, false});
                ShowBanner(game, "AURA SHIELD", "7 SECONDS: NOTHING CAN HURT YOU");
                Rumble(game, 0.2f, 0.5f, 0.2f);
                break;
            }
            pickup.age = -1000.0f;
        }
    }
    std::erase_if(game.pickups, [](const Pickup &pickup) {
        return pickup.age < -100.0f || (pickup.age > 60.0f && pickup.kind != PickupKind::CORNERSTONE);
    });
}

// Opens a chest the hero walks up to: gems and one piece of gear.
void UpdateChests(Game &game, float seconds)
{
    Player &player = game.player;
    for (Chest &chest : game.chests) {
        if (chest.opened) {
            chest.openTime += seconds;
            continue;
        }
        if (!player.alive || DistanceXZ(chest.position, player.position) > 1.25f)
            continue;
        chest.opened = true;
        chest.openTime = 0.0f;
        PlaySoundAt(game, Sound::CHEST, chest.position);
        Burst(game, chest.position + Vector3{0.0f, 0.8f, 0.0f}, 30, 1.0f, 0.85f, 0.3f, 3.5f, true, 0.4f);
        for (int gem = 0; gem < 6 + game.floorNumber * 2; gem++)
            DropPickup(game, PickupKind::GEM, chest.position, 1);
        int reward = game.random.Range(0, 2);
        if (player.swordLevel >= 15)
            reward = reward == 0 ? 1 : reward;
        // The fire sword and the fire arrows, for a while: from the second floor down the first chest of each floor
        // always gives one, taking turns; any other chest now and then.
        bool fireGift = (game.floorNumber >= 2 && !game.fireGiftOnFloor) || game.random.Chance(0.2f);
        if (fireGift) {
            reward = game.lastGiftSword ? 4 : 3;
            game.lastGiftSword = !game.lastGiftSword;
            game.fireGiftOnFloor = true;
        }
        // A chest with a set gift gives it.
        if (chest.gift == ChestGift::FIRE_SWORD)
            reward = 3;
        else if (chest.gift == ChestGift::FIRE_ARROWS)
            reward = 4;
        switch (reward) {
        case 4:
            player.fireArrowsSeconds = FIRE_ARROWS_SECONDS;
            player.arrows += 8;
            ShowBanner(game, "FIRE ARROWS", "45 SECONDS, +8 ARROWS: SHOTS SET FOES ON FIRE");
            Log("brick_and_mortal: fire arrows\n");
            Burst(game, player.position + Vector3{0.0f, 1.0f, 0.0f}, 30, 1.0f, 0.5f, 0.1f, 4.0f, true, 0.4f);
            break;
        case 3:
            player.fireSwordSeconds = FIRE_SWORD_SECONDS;
            Log("brick_and_mortal: fire sword\n");
            ShowBanner(game, "FIRE SWORD", "40 SECONDS: BLOWS SET FOES ON FIRE");
            Burst(game, player.position + Vector3{0.0f, 1.0f, 0.0f}, 30, 1.0f, 0.5f, 0.1f, 4.0f, true, 0.4f);
            break;
        case 0:
            player.swordLevel++;
            ShowBanner(game, "SHARPER BLADE", "YOUR SWORD STRIKES HARDER");
            break;
        case 1:
            player.armorLevel = std::min(player.armorLevel + 1, 6);
            player.maxHealth += 20.0f;
            player.health = player.maxHealth;
            ShowBanner(game, "STURDIER ARMOUR", "MORE HEALTH, LESS HARM");
            break;
        default:
            player.bowLevel++;
            player.arrows += 8;
            ShowBanner(game, "HUNTER'S QUIVER", "+8 ARROWS, STRONGER SHOTS");
            break;
        }
        PlaySoundAt(game, Sound::UPGRADE, player.position);
        Rumble(game, 0.2f, 0.5f, 0.2f);
    }
}

}  // namespace brick_and_mortal
