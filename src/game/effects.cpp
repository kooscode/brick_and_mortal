// The feel of the play: particles, smoke, sounds placed in the room, rumble, floating numbers, banners, and the
// floor's ambient sparks and motes.

#include "game/play.hpp"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

namespace brick_and_mortal {

void PlaySoundAt(Game &game, Sound sound, Vector3 position, float gain, float pitch)
{
    float pan = Clamp(xodk::math::Dot(position - game.camera.target, game.camera.right) / 12.0f, -0.8f, 0.8f);
    float variation = 1.0f + (game.random.Unit() - 0.5f) * 0.08f;
    game.sounds.push_back({sound, gain, pitch * variation, pan});
}

void Rumble(Game &game, float low, float high, float seconds)
{
    game.rumbleLow = std::max(game.rumbleLow, low);
    game.rumbleHigh = std::max(game.rumbleHigh, high);
    game.rumbleSeconds = std::max(game.rumbleSeconds, seconds);
}

void AddParticle(Game &game, Vector3 position, Vector3 velocity, float red, float green, float blue, float life, float size, float gravity, bool additive)
{
    if (game.particles.size() >= 900)
        return;
    game.particles.push_back({position, velocity, red, green, blue, 0.0f, life, size, gravity, additive});
}

// A puff of smoke: soft and round, drifting up, growing and thinning as it goes.
void AddSmoke(Game &game, Vector3 position, Vector3 velocity, float grey, float life, float size)
{
    if (game.particles.size() >= 900)
        return;
    game.particles.push_back({position, velocity, grey, grey * 0.95f, grey * 0.92f, 0.0f, life, size, -0.4f, false, true});
}

// Smoke billowing out from a point: count puffs, rising and spreading.
void SmokeCloud(Game &game, Vector3 position, int count, float grey, float spread)
{
    for (int puff = 0; puff < count; puff++) {
        Vector3 velocity{game.random.Between(-1.0f, 1.0f) * spread, game.random.Between(0.6f, 1.6f), game.random.Between(-1.0f, 1.0f) * spread};
        AddSmoke(game, position + velocity * 0.2f, velocity, grey * game.random.Between(0.8f, 1.2f), game.random.Between(1.2f, 2.2f),
                 game.random.Between(0.7f, 1.2f));
    }
}

void Burst(Game &game, Vector3 position, int count, float red, float green, float blue, float speed, bool additive, float size)
{
    for (int index = 0; index < count; index++) {
        Vector3 velocity{game.random.Between(-1.0f, 1.0f), game.random.Between(0.3f, 1.4f), game.random.Between(-1.0f, 1.0f)};
        float shade = game.random.Between(0.75f, 1.15f);
        AddParticle(game, position, velocity * speed, red * shade, green * shade, blue * shade, game.random.Between(0.35f, 0.8f),
                    size * game.random.Between(0.7f, 1.3f), additive ? 0.0f : 14.0f, additive);
    }
}

void AddText(Game &game, Vector3 position, uint32_t color, float scale, const char *format, ...)
{
    if (game.texts.size() >= 40)
        game.texts.erase(game.texts.begin());
    FloatingText text{};
    // A little scatter, so numbers from a flurry of blows do not pile up.
    text.position = position + Vector3{game.random.Between(-0.35f, 0.35f), game.random.Between(0.0f, 0.3f), game.random.Between(-0.35f, 0.35f)};
    text.color = color;
    text.scale = scale;
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text.text, sizeof(text.text), format, arguments);
    va_end(arguments);
    game.texts.push_back(text);
}

void ShowBanner(Game &game, const char *title, const char *subtitle)
{
    std::snprintf(game.bannerTitle, sizeof(game.bannerTitle), "%s", title);
    std::snprintf(game.bannerSubtitle, sizeof(game.bannerSubtitle), "%s", subtitle);
    game.bannerTime = 0.0f;
}

void UpdateEffects(Game &game, float seconds)
{
    for (Particle &particle : game.particles) {
        particle.age += seconds;
        particle.velocity.y -= particle.gravity * seconds;
        particle.position += particle.velocity * seconds;
        if (!particle.additive && !particle.smoke && particle.position.y < FLOOR_TOP + particle.size * 0.5f) {
            particle.position.y = FLOOR_TOP + particle.size * 0.5f;
            particle.velocity = {particle.velocity.x * 0.5f, -particle.velocity.y * 0.3f, particle.velocity.z * 0.5f};
        }
        if (particle.additive)
            particle.velocity = particle.velocity * std::max(0.0f, 1.0f - seconds * 3.0f);
        else if (particle.smoke)
            particle.velocity = particle.velocity * std::max(0.0f, 1.0f - seconds * 1.2f);
    }
    std::erase_if(game.particles, [](const Particle &particle) {
        return particle.age >= particle.life;
    });
    for (FloatingText &text : game.texts) {
        text.age += seconds;
        text.position.y += seconds * 1.4f;
    }
    std::erase_if(game.texts, [](const FloatingText &text) {
        return text.age > 0.9f;
    });
    for (Ring &ring : game.rings)
        ring.age += seconds;
    std::erase_if(game.rings, [](const Ring &ring) {
        return ring.age >= ring.life;
    });
}

// Ambient motes: embers from torches and lava, sparkles around the exit.
void EmitAmbience(Game &game, float seconds)
{
    const Player &player = game.player;
    for (const Torch &torch : game.world.torches) {
        if (DistanceXZ(torch.flame, player.position) > 16.0f || !game.random.Chance(seconds * 3.0f))
            continue;
        AddParticle(game, torch.flame + Vector3{game.random.Between(-0.05f, 0.05f), 0.1f, game.random.Between(-0.05f, 0.05f)},
                    {game.random.Between(-0.1f, 0.1f), game.random.Between(0.5f, 1.1f), game.random.Between(-0.1f, 0.1f)}, 1.0f, 0.55f, 0.15f,
                    game.random.Between(0.5f, 1.0f), 0.18f, 0.0f, true);
    }
    if (DistanceXZ(game.world.exit, player.position) < 18.0f && (!game.world.bossFloor || game.bossDefeated)) {
        for (int mote = 0; mote < 2; mote++) {
            float angle = game.random.Between(0.0f, TWO_PI);
            float radius = game.random.Between(0.2f, 1.0f);
            AddParticle(game, game.world.exit + Vector3{std::sin(angle) * radius, 0.1f, std::cos(angle) * radius}, {0.0f, game.random.Between(1.0f, 2.5f), 0.0f},
                        0.7f, 0.35f, 1.0f, 1.2f, 0.3f, 0.0f, true);
        }
    }
    // Dust drifting in the light round the hero.
    if (game.random.Chance(seconds * 7.0f)) {
        Vector3 position = player.position + Vector3{game.random.Between(-7.0f, 7.0f), game.random.Between(0.3f, 3.0f), game.random.Between(-7.0f, 7.0f)};
        Vector3 light = LightAt(game.world, position);
        float bright = std::min(1.0f, (light.x + light.y + light.z) * 0.35f);
        if (bright > 0.2f && !IsBlockedAt(game.world, position.x, position.z))
            AddParticle(game, position, {game.random.Between(-0.15f, 0.15f), game.random.Between(-0.05f, 0.12f), game.random.Between(-0.15f, 0.15f)},
                        light.x * 0.5f, light.y * 0.45f, light.z * 0.4f, game.random.Between(2.5f, 4.5f), 0.09f, 0.0f, true);
    }
    if (game.world.floorNumber >= 4 && game.random.Chance(seconds * 8.0f)) {
        Vector3 position = player.position + Vector3{game.random.Between(-10.0f, 10.0f), 0.0f, game.random.Between(-8.0f, 8.0f)};
        if (IsLavaCell(game.world, static_cast<int>(position.x), static_cast<int>(position.z)))
            AddParticle(game, {position.x, 0.9f, position.z}, {0.0f, game.random.Between(1.0f, 2.0f), 0.0f}, 1.0f, 0.5f, 0.1f, 1.2f, 0.2f, 0.0f, true);
    }
}

}  // namespace brick_and_mortal
