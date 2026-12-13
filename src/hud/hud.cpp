// Draws Brick & Mortal's HUD and screens: quads from the atlas in one draw, text with XODK's built-in pixel font (it
// suits the blocky look), and a map texture refreshed a few times a second from what the hero has explored.

#include "hud/hud.hpp"

#include "console/console.hpp"
#include "story/story.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

namespace brick_and_mortal {

namespace gl = xodk::graphics::gl;

namespace {

constexpr int MAP_TEXTURE_SIZE = 128;

// The HUD's own state: its font, the map, and the health shown (it trails the real value).
struct HudState {
    gl::TextFont *font;
    GLuint mapTexture;
    std::vector<uint32_t> mapPixels;
    float mapTimer;
    float shownHealth;
    float trailingHealth;
    float shownBossHealth;
};
HudState hud{};

float Ui()
{
    return static_cast<float>(screen.height) / 720.0f;
}

// Whole-number text scales keep the pixel font sharp.
float TextScale(float scaleAt720)
{
    return std::max(1.0f, std::round(scaleAt720 * Ui()));
}

uint32_t Argb(float red, float green, float blue, float alpha)
{
    auto byte = [](float value) {
        return static_cast<uint32_t>(Clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return (byte(alpha) << 24) | (byte(red) << 16) | (byte(green) << 8) | byte(blue);
}

void Text(float x, float y, float scale, uint32_t color, const char *text)
{
    gl::DrawString(hud.font, x, y, text, {.scale = scale, .color = color, .outlineColor = (color & 0xFF000000) | 0x00100810});
}

// text broken into lines of at most characters, at spaces.
std::string Wrap(const char *text, size_t characters)
{
    std::string result;
    std::string line;
    std::string word;
    auto flushWord = [&]() {
        if (word.empty())
            return;
        if (!line.empty() && line.size() + 1 + word.size() > characters) {
            result += (result.empty() ? "" : "\n") + line;
            line.clear();
        }
        line += (line.empty() ? "" : " ") + word;
        word.clear();
    };
    for (const char *c = text; *c != '\0'; c++) {
        if (*c == ' ')
            flushWord();
        else
            word += *c;
    }
    flushWord();
    if (!line.empty())
        result += (result.empty() ? "" : "\n") + line;
    return result;
}

void CentredText(float centreX, float y, float scale, uint32_t color, const char *text)
{
    gl::TextSize size = gl::MeasureString(text, scale);
    Text(std::round(centreX - size.width * 0.5f), y, scale, color, text);
}

// Lines (split at "\n") each centred on centreX, a line every 11 pixels of scale.
void CentredLines(float centreX, float y, float scale, uint32_t color, const std::string &text)
{
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(start, end - start);
        CentredText(centreX, y, scale, color, line.c_str());
        y += 11.0f * scale;
        start = end + 1;
    }
}

void RightText(float right, float y, float scale, uint32_t color, const char *text)
{
    gl::TextSize size = gl::MeasureString(text, scale);
    Text(std::round(right - size.width), y, scale, color, text);
}

// --- The map

void RefreshMap(const Game &game)
{
    const World &world = game.world;
    hud.mapPixels.assign(MAP_TEXTURE_SIZE * MAP_TEXTURE_SIZE, 0);
    for (int z = 0; z < WORLD_SIZE; z++) {
        for (int x = 0; x < WORLD_SIZE; x++) {
            size_t cell = static_cast<size_t>(x + z * WORLD_SIZE);
            if (!world.explored[cell])
                continue;
            uint32_t color = 0;
            if (world.open[cell]) {
                Block floor = BlockAt(world, x, 0, z);
                if (floor == Block::LAVA)
                    color = PackColor(0.9f, 0.35f, 0.1f, 0.85f);
                else if (floor == Block::WATER)
                    color = PackColor(0.2f, 0.4f, 0.8f, 0.85f);
                else if (world.blocked[cell])
                    color = PackColor(0.35f, 0.33f, 0.3f, 0.85f);
                else
                    color = PackColor(0.55f, 0.55f, 0.6f, 0.75f);
            } else if (BlockAt(world, x, 1, z) != Block::AIR) {
                color = PackColor(0.12f, 0.12f, 0.15f, 0.9f);
            }
            hud.mapPixels[static_cast<size_t>(x + z * MAP_TEXTURE_SIZE)] = color;
        }
    }
    glBindTexture(GL_TEXTURE_2D, hud.mapTexture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, MAP_TEXTURE_SIZE, MAP_TEXTURE_SIZE, GL_RGBA, GL_UNSIGNED_BYTE, hud.mapPixels.data());
}

struct MapFrame {
    float centreX, centreY, size, angle;

    // A world point on the screen: the map turned so the camera's forward is up.
    Vector2 Place(float x, float z) const
    {
        float u = (x / WORLD_SIZE - 0.5f) * size;
        float v = (z / WORLD_SIZE - 0.5f) * size;
        float c = std::cos(angle);
        float s = std::sin(angle);
        return {centreX + u * c - v * s, centreY + u * s + v * c};
    }
};

void DrawMap(const Game &game, const MapFrame &frame)
{
    float extent = static_cast<float>(WORLD_SIZE) / MAP_TEXTURE_SIZE;
    Vector2 corners[4] = {frame.Place(0, 0), frame.Place(WORLD_SIZE, 0), frame.Place(WORLD_SIZE, WORLD_SIZE), frame.Place(0, WORLD_SIZE)};
    const float uvs[4][2] = {{0, 0}, {extent, 0}, {extent, extent}, {0, extent}};
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, hud.mapTexture);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glBegin(GL_QUADS);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    for (int corner = 0; corner < 4; corner++) {
        glTexCoord2f(uvs[corner][0], uvs[corner][1]);
        glVertex2f(corners[corner].x, corners[corner].y);
    }
    glEnd();
    (void)game;
}

// --- Pieces

void AddBar(HudBatch &batch, float x, float y, float width, float height, float fraction, float trailing, uint32_t fill, uint32_t trail)
{
    float border = std::max(2.0f, std::round(2.0f * Ui()));
    AddHudRect(batch, x - border, y - border, width + border * 2.0f, height + border * 2.0f, PackColor(0.05f, 0.04f, 0.06f, 0.9f));
    AddHudRect(batch, x, y, width, height, PackColor(0.18f, 0.12f, 0.14f, 0.9f));
    AddHudRect(batch, x, y, width * Clamp(trailing, 0.0f, 1.0f), height, trail);
    AddHudRect(batch, x, y, width * Clamp(fraction, 0.0f, 1.0f), height, fill);
    AddHudRect(batch, x, y, width * Clamp(fraction, 0.0f, 1.0f), height * 0.3f, PackColor(1.0f, 1.0f, 1.0f, 0.25f));
}

// An ability's square: its icon, darkened from the top as it recharges, and its button's letter.
void AddSlot(HudBatch &batch, float x, float y, float size, Tile icon, float recharge, bool usable)
{
    float border = std::max(2.0f, std::round(2.0f * Ui()));
    AddHudRect(batch, x - border, y - border, size + border * 2.0f, size + border * 2.0f, PackColor(0.05f, 0.04f, 0.06f, 0.9f));
    AddHudRect(batch, x, y, size, size, PackColor(0.22f, 0.2f, 0.26f, 0.9f));
    float pad = size * 0.12f;
    AddHudTile(batch, x + pad, y + pad, size - pad * 2.0f, icon, usable ? 0xFFFFFFFF : PackColor(0.4f, 0.4f, 0.4f, 1.0f));
    if (recharge > 0.0f)
        AddHudRect(batch, x, y, size, size * Clamp(recharge, 0.0f, 1.0f), PackColor(0.0f, 0.0f, 0.0f, 0.6f));
}

// A border of fire round a slot that burns down like a stopwatch: full (remaining 1) it rings the whole slot; as the
// time runs out the fire is eaten clockwise from the top, a bright spark at its burning end, until none is left. The
// flames flicker and lick outwards, each bit of the ring its own phase.
void AddFireBorder(HudBatch &batch, float x, float y, float size, float remaining, float time)
{
    if (remaining <= 0.0f)
        return;
    constexpr int PIECES = 56;
    float ui = Ui();
    float gap = std::round(5.0f * ui);
    float side = size + gap * 2.0f;
    float left = x - gap;
    float top = y - gap;
    float band = std::max(3.0f, std::round(4.0f * ui));
    // A point at distance d along the ring, clockwise from the top's middle, and the way out of the slot there.
    struct RingPoint {
        float x, y;        // on the ring
        float outX, outY;  // out of the slot there
    };
    auto place = [left, top, side](float distance) {
        float half = side * 0.5f;
        if (distance < half)
            return RingPoint{left + half + distance, top, 0.0f, -1.0f};
        if (distance < half + side)
            return RingPoint{left + side, top + distance - half, 1.0f, 0.0f};
        if (distance < half + side * 2.0f)
            return RingPoint{left + side - (distance - half - side), top + side, 0.0f, 1.0f};
        if (distance < half + side * 3.0f)
            return RingPoint{left, top + side - (distance - half - side * 2.0f), -1.0f, 0.0f};
        return RingPoint{left + distance - half - side * 3.0f, top, 0.0f, -1.0f};
    };
    float perimeter = side * 4.0f;
    float burnt = 1.0f - Clamp(remaining, 0.0f, 1.0f);
    for (int piece = 0; piece < PIECES; piece++) {
        float along = (static_cast<float>(piece) + 0.5f) / PIECES;
        if (along < burnt)
            continue;
        RingPoint point = place(along * perimeter);
        float flicker = 0.5f + 0.5f * std::sin(time * (9.0f + 5.0f * Hash3(piece, 3, 1)) + static_cast<float>(piece) * 1.7f);
        // The band itself: deep orange to yellow.
        float thick = band * (0.8f + 0.4f * flicker);
        AddHudRect(batch, point.x - thick * 0.5f, point.y - thick * 0.5f, thick, thick, PackColor(1.0f, 0.35f + 0.4f * flicker, 0.05f, 0.95f));
        // A tongue licking outwards, fading as it reaches.
        float reach = band * (0.6f + 1.4f * flicker);
        float tongue = band * 0.7f;
        AddHudRect(batch, point.x + point.outX * reach - tongue * 0.5f, point.y + point.outY * reach - tongue * 0.5f, tongue, tongue, PackColor(1.0f, 0.75f, 0.2f, 0.35f + 0.4f * flicker));
    }
    // The burning end: a bright spark where the fire is eating the ring.
    RingPoint end = place(burnt * perimeter);
    float spark = band * (1.8f + 0.6f * std::sin(time * 23.0f));
    AddHudRect(batch, end.x - spark * 0.5f, end.y - spark * 0.5f, spark, spark, PackColor(1.0f, 0.95f, 0.7f, 1.0f));
}

void AddVignette(HudBatch &batch, float strength, float red, float green, float blue)
{
    if (strength <= 0.01f)
        return;
    float w = static_cast<float>(screen.width);
    float h = static_cast<float>(screen.height);
    float band = h * 0.22f;
    uint32_t edge = PackColor(red, green, blue, strength);
    uint32_t clear = PackColor(red, green, blue, 0.0f);
    TileCoordinates tc = CoordinatesOf(Tile::WHITE);
    float u = (tc.u0 + tc.u1) * 0.5f;
    float v = (tc.v0 + tc.v1) * 0.5f;
    auto quad = [&](float x0, float y0, uint32_t c0, float x1, float y1, uint32_t c1, float x2, float y2, uint32_t c2, float x3, float y3, uint32_t c3) {
        batch.vertices.push_back({x0, y0, u, v, c0});
        batch.vertices.push_back({x1, y1, u, v, c1});
        batch.vertices.push_back({x2, y2, u, v, c2});
        batch.vertices.push_back({x3, y3, u, v, c3});
    };
    quad(0, 0, edge, 0, band, clear, w, band, clear, w, 0, edge);
    quad(0, h - band, clear, 0, h, edge, w, h, edge, w, h - band, clear);
    quad(0, 0, edge, 0, h, edge, band, h, clear, band, 0, clear);
    quad(w - band, 0, clear, w - band, h, clear, w, h, edge, w, 0, edge);
}

}  // namespace

bool InitializeHud()
{
    hud.font = gl::CreateTextFont();
    glGenTextures(1, &hud.mapTexture);
    glBindTexture(GL_TEXTURE_2D, hud.mapTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    hud.mapPixels.assign(MAP_TEXTURE_SIZE * MAP_TEXTURE_SIZE, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, MAP_TEXTURE_SIZE, MAP_TEXTURE_SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, hud.mapPixels.data());
    hud.shownHealth = -1.0f;
    return hud.font != nullptr;
}

void DrawGameHud(const Game &game, float seconds)
{
    const Player &player = game.player;
    float ui = Ui();
    float w = static_cast<float>(screen.width);
    float h = static_cast<float>(screen.height);
    HudBatch batch;
    batch.vertices.reserve(512);

    AddVignette(batch, game.damageVignette * 0.55f, 0.8f, 0.0f, 0.0f);
    if (player.alive && player.health < player.maxHealth * 0.3f)
        AddVignette(batch, 0.25f + 0.15f * std::sin(game.time * 5.0f), 0.6f, 0.0f, 0.0f);
    AddVignette(batch, game.emberFlash * 0.35f, 1.0f, 0.5f, 0.1f);

    // Health: the bar fills at once, the pale part behind it drains slowly.
    float fraction = player.health / player.maxHealth;
    if (hud.shownHealth < 0.0f)
        hud.trailingHealth = fraction;
    hud.shownHealth = fraction;
    hud.trailingHealth = std::max(fraction, hud.trailingHealth - seconds * 0.4f);
    float barWidth = std::round(380.0f * ui);
    float barHeight = std::round(22.0f * ui);
    float barX = std::round(w * 0.5f - barWidth * 0.5f);
    float barY = std::round(h - 74.0f * ui);
    AddHudTile(batch, barX - 46.0f * ui, barY - 12.0f * ui, 44.0f * ui, Tile::ICON_HEART, 0xFFFFFFFF);
    AddBar(batch, barX, barY, barWidth, barHeight, fraction, hud.trailingHealth, PackColor(0.85f, 0.12f, 0.15f, 1.0f), PackColor(1.0f, 0.85f, 0.8f, 0.9f));
    // The aura shield's time left, a thin gold bar over the health, with its icon.
    if (player.aura > 0.0f) {
        float auraHeight = std::max(4.0f, std::round(7.0f * ui));
        float auraY = barY - auraHeight - std::round(6.0f * ui);
        bool warning = player.aura < AURA_WARNING_SECONDS && std::fmod(game.time, 0.24f) < 0.1f;
        AddBar(batch, barX, auraY, barWidth, auraHeight, player.aura / AURA_SECONDS, player.aura / AURA_SECONDS,
               warning ? PackColor(1.0f, 1.0f, 0.85f, 1.0f) : PackColor(1.0f, 0.78f, 0.2f, 1.0f), PackColor(1.0f, 0.95f, 0.7f, 0.9f));
        AddHudTile(batch, barX + barWidth + 4.0f * ui, auraY - 10.0f * ui, 26.0f * ui, Tile::ICON_AURA, 0xFFFFFFFF);
    }

    // The abilities beside it: potion (Y), arrows (X), the Ember Burst (RT).
    float slot = std::round(56.0f * ui);
    float slotY = std::round(h - 96.0f * ui);
    float slotsX = barX + barWidth + 26.0f * ui;
    AddSlot(batch, slotsX, slotY, slot, Tile::ICON_POTION, player.potionCooldown / 14.0f, player.potionCooldown <= 0.0f);
    AddSlot(batch, slotsX + slot + 14.0f * ui, slotY, slot, Tile::ICON_ARROW, 0.0f, player.arrows > 0);
    AddSlot(batch, slotsX + (slot + 14.0f * ui) * 2.0f, slotY, slot, Tile::ICON_EMBER, player.emberCooldown / EMBER_COOLDOWN, player.emberCooldown <= 0.0f);
    // The fire gifts' time left: a ring of fire burning down round the arrows, and the fire sword's own slot while it lasts.
    AddFireBorder(batch, slotsX + slot + 14.0f * ui, slotY, slot, player.fireArrowsSeconds / FIRE_ARROWS_SECONDS, game.time);
    if (player.fireSwordSeconds > 0.0f) {
        float swordX = slotsX + (slot + 14.0f * ui) * 3.0f + 8.0f * ui;
        AddSlot(batch, swordX, slotY, slot, Tile::ICON_FIRE_SWORD, 0.0f, true);
        AddFireBorder(batch, swordX, slotY, slot, player.fireSwordSeconds / FIRE_SWORD_SECONDS, game.time + 0.5f);
    }

    // Gems at the top left.
    AddHudTile(batch, 24.0f * ui, 20.0f * ui, 40.0f * ui, Tile::ICON_GEM, 0xFFFFFFFF);
    // The four Cornerstones under the floor's name, each in its own stone: bright when held, dim until then.
    constexpr Tile STONES[CORNERSTONE_COUNT] = {Tile::PILLAR_SIDE, Tile::MOSSY_COBBLE, Tile::BONE, Tile::FIRE_BLADE};
    float mark = std::round(18.0f * ui);
    for (int stone = 0; stone < CORNERSTONE_COUNT; stone++) {
        float x = 24.0f * ui + static_cast<float>(stone) * (mark + 6.0f * ui);
        float y = 100.0f * ui;
        bool held = HasCornerstone(game, stone);
        AddHudRect(batch, x - 2.0f, y - 2.0f, mark + 4.0f, mark + 4.0f, held ? PackColor(0.9f, 0.7f, 0.25f, 0.9f) : PackColor(0.0f, 0.0f, 0.0f, 0.7f));
        AddHudTile(batch, x, y, mark, STONES[stone], held ? 0xFFFFFFFF : PackColor(0.22f, 0.2f, 0.18f, 0.8f));
    }

    // A small bar over each wounded enemy.
    for (const Enemy &enemy : game.enemies) {
        if (IsBoss(enemy.kind) || enemy.state == EnemyState::DYING || enemy.health >= enemy.maxHealth)
            continue;
        float height = enemy.kind == EnemyKind::SLIME ? 1.3f : (enemy.kind == EnemyKind::SMALL_SLIME ? 0.8f : (enemy.kind == EnemyKind::BRUTE ? 2.6f : 2.0f));
        if (enemy.kind == EnemyKind::SAPPER)
            height = 1.5f;
        float x = 0.0f;
        float y = 0.0f;
        if (!ProjectToScreen(game.camera, enemy.position + Vector3{0.0f, height + enemy.hop, 0.0f}, x, y))
            continue;
        float width = std::round(54.0f * ui);
        float tall = std::max(4.0f, std::round(6.0f * ui));
        AddHudRect(batch, x - width * 0.5f - 1.0f, y - 1.0f, width + 2.0f, tall + 2.0f, PackColor(0.0f, 0.0f, 0.0f, 0.8f));
        AddHudRect(batch, x - width * 0.5f, y, width * Clamp(enemy.health / enemy.maxHealth, 0.0f, 1.0f), tall, PackColor(0.95f, 0.25f, 0.2f, 1.0f));
    }

    // The warden's health across the top.
    bool bossShown = game.bossIndex >= 0 && game.enemies[static_cast<size_t>(game.bossIndex)].awake;
    if (bossShown) {
        const Enemy &boss = game.enemies[static_cast<size_t>(game.bossIndex)];
        float bossFraction = boss.health / boss.maxHealth;
        hud.shownBossHealth = std::max(bossFraction, hud.shownBossHealth - seconds * 0.3f);
        // Low on the screen, above the hero's own bar: the top's corner holds the floor's name and the Cornerstones.
        float bossWidth = std::round(560.0f * ui);
        AddBar(batch, std::round(w * 0.5f - bossWidth * 0.5f), std::round(h - 128.0f * ui), bossWidth, std::round(14.0f * ui), bossFraction, hud.shownBossHealth,
               PackColor(0.75f, 0.25f, 0.95f, 1.0f), PackColor(1.0f, 0.9f, 1.0f, 0.8f));
    } else {
        hud.shownBossHealth = 1.0f;
    }
    DrawHud(batch);

    // The map, refreshed a few times a second.
    hud.mapTimer -= seconds;
    if (hud.mapTimer <= 0.0f) {
        RefreshMap(game);
        hud.mapTimer = 0.3f;
    }
    MapFrame frame{w - 150.0f * ui, 150.0f * ui, 190.0f * ui, game.camera.yaw};
    DrawMap(game, frame);
    HudBatch markers;
    Vector2 hero = frame.Place(player.position.x, player.position.z);
    float dot = std::round(7.0f * ui);
    AddHudRect(markers, hero.x - dot * 0.5f - 1.0f, hero.y - dot * 0.5f - 1.0f, dot + 2.0f, dot + 2.0f, PackColor(0.0f, 0.0f, 0.0f, 1.0f));
    AddHudRect(markers, hero.x - dot * 0.5f, hero.y - dot * 0.5f, dot, dot, PackColor(0.3f, 1.0f, 1.0f, 1.0f));
    const World &world = game.world;
    int exitCell = static_cast<int>(world.exit.x) + static_cast<int>(world.exit.z) * WORLD_SIZE;
    if ((!world.bossFloor || game.bossDefeated) && world.explored[static_cast<size_t>(exitCell)]) {
        Vector2 exit = frame.Place(world.exit.x, world.exit.z);
        float pulse = dot * (1.2f + 0.3f * std::sin(game.time * 4.0f));
        AddHudRect(markers, exit.x - pulse * 0.5f, exit.y - pulse * 0.5f, pulse, pulse, PackColor(0.8f, 0.4f, 1.0f, 1.0f));
    }
    for (const Chest &chest : game.chests) {
        int cell = static_cast<int>(chest.position.x) + static_cast<int>(chest.position.z) * WORLD_SIZE;
        if (chest.opened || !world.explored[static_cast<size_t>(cell)])
            continue;
        Vector2 place = frame.Place(chest.position.x, chest.position.z);
        AddHudRect(markers, place.x - dot * 0.4f, place.y - dot * 0.4f, dot * 0.8f, dot * 0.8f, PackColor(1.0f, 0.8f, 0.2f, 1.0f));
    }
    DrawHud(markers);

    // Words and numbers.
    float small = TextScale(2.0f);
    float medium = TextScale(3.0f);
    char text[96];
    std::snprintf(text, sizeof(text), "%d", player.gems);
    Text(72.0f * ui, 28.0f * ui, medium, 0xFFB0FFD8, text);
    std::snprintf(text, sizeof(text), "FLOOR %d  %s", game.floorNumber, world.theme->name);
    Text(24.0f * ui, 72.0f * ui, small, 0xFFC8C0B0, text);
    std::snprintf(text, sizeof(text), "%d / %d", static_cast<int>(player.health + 0.5f), static_cast<int>(player.maxHealth + 0.5f));
    CentredText(w * 0.5f, barY + barHeight * 0.5f - 7.0f * small * 0.5f, small, 0xFFFFFFFF, text);
    float labelY = slotY + slot + 6.0f * ui;
    CentredText(slotsX + slot * 0.5f, labelY, small, 0xFFFFE040, "Y");
    std::snprintf(text, sizeof(text), "X %d", player.arrows);
    CentredText(slotsX + slot * 1.5f + 14.0f * ui, labelY, small, player.fireArrowsSeconds > 0.0f ? 0xFFFF9030 : 0xFF70A0FF, text);
    CentredText(slotsX + slot * 2.5f + 28.0f * ui, labelY, small, 0xFFFFFFFF, "RT");
    if (player.fireSwordSeconds > 0.0f)
        CentredText(slotsX + slot * 3.5f + 50.0f * ui, labelY, small, 0xFFFF9030, "A");
    std::snprintf(text, sizeof(text), "%s %d  ARMOUR %d  BOW %d", player.fireSwordSeconds > 0.0f ? "FIRE SWORD" : "SWORD", player.swordLevel, player.armorLevel, player.bowLevel);
    Text(barX - 46.0f * ui, barY + barHeight + 10.0f * ui, small, 0xFF908878, text);
    if (bossShown)
        CentredText(w * 0.5f, h - 160.0f * ui, medium, 0xFFE0B0FF, BossName(game.enemies[static_cast<size_t>(game.bossIndex)].kind));

    // The Ember King's voice: his words across the upper screen in ember red, flickering like a flame, fading in and out.
    VoiceShown voice = GetEmberVoice(game);
    if (voice.line != nullptr && voice.progress >= 0.0f && voice.progress <= 1.0f) {
        float fade = std::min(1.0f, voice.progress * 6.0f) * std::min(1.0f, (1.0f - voice.progress) * 4.0f);
        float flicker = 0.8f + 0.2f * std::sin(game.time * 23.0f) * std::sin(game.time * 7.0f);
        uint32_t a = static_cast<uint32_t>(Clamp(fade * flicker, 0.0f, 1.0f) * 255.0f) << 24;
        CentredLines(w * 0.5f, h * 0.33f, TextScale(3.0f), a | 0x00FF6A28, Wrap(voice.line, 40));
    }

    // Damage numbers rise and fade over the fight.
    for (const FloatingText &floating : game.texts) {
        float x = 0.0f;
        float y = 0.0f;
        if (!ProjectToScreen(game.camera, floating.position, x, y))
            continue;
        float alpha = Clamp((0.9f - floating.age) * 3.0f, 0.0f, 1.0f);
        float pop = floating.age < 0.1f ? 1.0f + (0.1f - floating.age) * 5.0f : 1.0f;
        uint32_t color = (static_cast<uint32_t>(alpha * 255.0f) << 24) | (floating.color & 0x00FFFFFF);
        CentredText(x, y, TextScale(floating.scale * pop), color, floating.text);
    }

    // The banner: a floor's name, a piece of gear, the warden.
    if (game.bannerTime < 3.5f && game.bannerTitle[0] != '\0') {
        float alpha = Clamp(std::min(game.bannerTime * 3.0f, (3.5f - game.bannerTime) * 2.0f), 0.0f, 1.0f);
        uint32_t a = static_cast<uint32_t>(alpha * 255.0f) << 24;
        CentredText(w * 0.5f, h * 0.2f, TextScale(5.0f), a | 0x00FFE8B0, game.bannerTitle);
        CentredText(w * 0.5f, h * 0.2f + 56.0f * ui, small, a | 0x00C8C0B0, game.bannerSubtitle);
    }
    // Only where the portal is open: on a guardian's floor once its Cornerstone is taken; the last floor has none.
    bool portalOpen = !world.bossFloor || (game.cornerstoneTaken && game.floorNumber < FLOOR_COUNT);
    if (portalOpen && DistanceXZ(player.position, world.exit) < 5.0f && player.alive)
        CentredText(w * 0.5f, h * 0.62f, small, 0xFFE0C0FF, "STEP INTO THE PORTAL TO DESCEND");
}

void DrawTitleScreen(float time, float fade, bool pressStart)
{
    float ui = Ui();
    float w = static_cast<float>(screen.width);
    float h = static_cast<float>(screen.height);
    HudBatch batch;
    AddVignette(batch, 0.85f, 0.0f, 0.0f, 0.0f);
    AddHudRect(batch, 0.0f, h * 0.12f, w, h * 0.26f, PackColor(0.0f, 0.0f, 0.0f, 0.45f));
    float gem = 56.0f * ui;
    AddHudTile(batch, w * 0.5f - gem * 0.5f, h * 0.12f - gem * 0.6f + std::sin(time * 2.0f) * 6.0f * ui, gem, Tile::ICON_GEM, 0xFFFFFFFF);
    DrawHud(batch);
    uint32_t alpha = static_cast<uint32_t>(Clamp(fade, 0.0f, 1.0f) * 255.0f) << 24;
    CentredText(w * 0.5f, h * 0.17f, TextScale(9.0f), alpha | 0x00FFD890, "BRICK & MORTAL");
    CentredText(w * 0.5f, h * 0.17f + 96.0f * ui, TextScale(2.0f), alpha | 0x00C0B8A8, TitleSubtitle());
    if (pressStart && std::fmod(time, 1.2f) < 0.85f)
        CentredText(w * 0.5f, h * 0.62f, TextScale(4.0f), alpha | 0x00FFFFFF, "PRESS START");
}

std::string DescribeRecords(const Records &records)
{
    if (records.deepestFloor <= 0)
        return {};
    char line[128];
    if (records.victories > 0)
        std::snprintf(line, sizeof(line), "VICTORIES %d   BEST TIME %d:%02d   MOST GEMS %d", records.victories, static_cast<int>(records.fastestVictory) / 60,
                      static_cast<int>(records.fastestVictory) % 60, records.mostGems);
    else
        std::snprintf(line, sizeof(line), "DEEPEST FLOOR %d   MOST GEMS %d", records.deepestFloor, records.mostGems);
    return line;
}

void DrawDefeatScreen(const Game &game, float time)
{
    float w = static_cast<float>(screen.width);
    float h = static_cast<float>(screen.height);
    float alpha = Clamp(time * 1.5f, 0.0f, 1.0f);
    HudBatch batch;
    AddHudRect(batch, 0.0f, 0.0f, w, h, PackColor(0.12f, 0.0f, 0.0f, 0.65f * alpha));
    DrawHud(batch);
    uint32_t a = static_cast<uint32_t>(alpha * 255.0f) << 24;
    CentredText(w * 0.5f, h * 0.2f, TextScale(9.0f), a | 0x00FF6050, "YOU FELL");
    char lines[256];
    int seconds = static_cast<int>(game.runSeconds);
    std::snprintf(lines, sizeof(lines), "FLOOR REACHED  %d\nFOES DEFEATED  %d\nGEMS GATHERED  %d\nTIME           %d:%02d", game.floorNumber, game.kills,
                  game.player.gems, seconds / 60, seconds % 60);
    CentredText(w * 0.5f, h * 0.42f, TextScale(3.0f), a | 0x00E0D8C8, lines);
    if (time > 1.5f && std::fmod(time, 1.2f) < 0.85f)
        CentredText(w * 0.5f, h * 0.76f, TextScale(3.0f), 0xFFFFFFFF, "PRESS START");
}

void DrawLoadingScreen(float progress, const char *title, const char *subtitle, float time, const char *note)
{
    float ui = Ui();
    float w = static_cast<float>(screen.width);
    float h = static_cast<float>(screen.height);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    HudBatch batch;
    float barWidth = 420.0f * ui;
    AddBar(batch, w * 0.5f - barWidth * 0.5f, h * 0.62f, barWidth, 10.0f * ui, progress, progress, PackColor(0.6f, 0.35f, 1.0f, 1.0f),
           PackColor(0.6f, 0.35f, 1.0f, 1.0f));
    // A little gem turning (its width wobbling) above the bar.
    float gem = 48.0f * ui;
    float squeeze = std::fabs(std::cos(time * 3.0f));
    TileCoordinates tc = CoordinatesOf(Tile::ICON_GEM);
    float cx = w * 0.5f;
    float cy = h * 0.5f;
    float half = gem * 0.5f;
    float halfWidth = half * std::max(0.1f, squeeze);
    batch.vertices.push_back({cx - halfWidth, cy - half, tc.u0, tc.v0, 0xFFFFFFFF});
    batch.vertices.push_back({cx - halfWidth, cy + half, tc.u0, tc.v1, 0xFFFFFFFF});
    batch.vertices.push_back({cx + halfWidth, cy + half, tc.u1, tc.v1, 0xFFFFFFFF});
    batch.vertices.push_back({cx + halfWidth, cy - half, tc.u1, tc.v0, 0xFFFFFFFF});
    DrawHud(batch);
    CentredText(w * 0.5f, h * 0.3f, TextScale(5.0f), 0xFFFFE8B0, title);
    CentredText(w * 0.5f, h * 0.3f + 60.0f * ui, TextScale(2.0f), 0xFFA8A098, subtitle);
    if (note != nullptr)
        CentredLines(w * 0.5f, h * 0.72f, TextScale(2.0f), 0xFFC8B898, Wrap(note, 56));
}

void DrawStoryCard(const char *text, float alpha)
{
    float ui = Ui();
    float w = static_cast<float>(screen.width);
    float h = static_cast<float>(screen.height);
    HudBatch batch;
    AddHudRect(batch, 0.0f, 0.0f, w, h, PackColor(0.0f, 0.0f, 0.0f, 0.6f));
    AddHudRect(batch, 0.0f, 0.0f, w, h * 0.12f, PackColor(0.0f, 0.0f, 0.0f, 1.0f));
    AddHudRect(batch, 0.0f, h * 0.88f, w, h * 0.12f, PackColor(0.0f, 0.0f, 0.0f, 1.0f));
    DrawHud(batch);
    std::string wrapped = Wrap(text, 38);
    int lines = 1 + static_cast<int>(std::count(wrapped.begin(), wrapped.end(), '\n'));
    float scale = TextScale(3.0f);
    float lineHeight = 11.0f * scale;
    uint32_t a = static_cast<uint32_t>(Clamp(alpha, 0.0f, 1.0f) * 255.0f) << 24;
    CentredLines(w * 0.5f, h * 0.5f - lineHeight * static_cast<float>(lines) * 0.5f, scale, a | 0x00F0E4CC, wrapped);
    CentredText(w * 0.5f, h * 0.92f, TextScale(1.5f), 0xFF807868, "A  NEXT        START  SKIP");
    static_cast<void>(ui);
}

void DrawCaption(const char *caption, float captionAlpha, float bars)
{
    float w = static_cast<float>(screen.width);
    float h = static_cast<float>(screen.height);
    float bar = h * 0.13f * Clamp(bars, 0.0f, 1.0f);
    HudBatch batch;
    AddHudRect(batch, 0.0f, 0.0f, w, bar, PackColor(0.0f, 0.0f, 0.0f, 1.0f));
    AddHudRect(batch, 0.0f, h - bar, w, bar, PackColor(0.0f, 0.0f, 0.0f, 1.0f));
    DrawHud(batch);
    if (caption == nullptr || captionAlpha <= 0.01f)
        return;
    uint32_t a = static_cast<uint32_t>(Clamp(captionAlpha, 0.0f, 1.0f) * 255.0f) << 24;
    // At most about 50 characters a line: 2x text at 720p is 16 pixels a character, well inside the screen.
    CentredLines(w * 0.5f, h - bar + bar * 0.24f, TextScale(2.0f), a | 0x00F0E4CC, Wrap(caption, 50));
}

void DrawEpilogue(const char *const *lines, int lineCount, const char *numbers, const char *end, float scroll, bool done)
{
    float ui = Ui();
    float w = static_cast<float>(screen.width);
    float h = static_cast<float>(screen.height);
    HudBatch batch;
    AddHudRect(batch, 0.0f, 0.0f, w, h, PackColor(0.0f, 0.0f, 0.0f, 1.0f));
    DrawHud(batch);
    // Everything rolls up at a steady pace, then stops with the name in the middle of the screen.
    float scale = TextScale(2.5f);
    float lineHeight = 12.0f * scale;
    float numbersGap = lineHeight * 2.0f;
    float endGap = lineHeight * 3.0f;
    float total = lineHeight * static_cast<float>(lineCount) + numbersGap + lineHeight * 4.0f + endGap;
    float y = h - scroll * 42.0f * ui;
    y = std::max(y, h * 0.42f - total);
    for (int index = 0; index < lineCount; index++) {
        float lineY = y + lineHeight * static_cast<float>(index);
        if (lineY > -lineHeight && lineY < h)
            CentredText(w * 0.5f, lineY, scale, 0xFFE8DCC4, lines[index]);
    }
    float numbersY = y + lineHeight * static_cast<float>(lineCount) + numbersGap;
    CentredText(w * 0.5f, numbersY, TextScale(2.0f), 0xFF9AC8B0, numbers);
    float endY = numbersY + lineHeight * 4.0f + endGap;
    CentredText(w * 0.5f, endY, TextScale(3.0f), 0xFFB8B0A0, end);
    CentredText(w * 0.5f, endY + 50.0f * ui, TextScale(8.0f), 0xFFFFD890, "BRICK & MORTAL");
    if (done)
        CentredText(w * 0.5f, h - 50.0f * ui, TextScale(2.0f), 0xFFFFFFFF, "PRESS A");
}

void DrawDemoBanner(float time)
{
    float w = static_cast<float>(screen.width);
    float h = static_cast<float>(screen.height);
    // Low on the screen, between the fight and the health bar.
    float top = h - 185.0f * Ui();
    HudBatch batch;
    AddHudRect(batch, 0.0f, top, w, 70.0f * Ui(), PackColor(0.0f, 0.0f, 0.0f, 0.45f));
    DrawHud(batch);
    CentredText(w * 0.5f, top + 8.0f * Ui(), TextScale(4.0f), 0xFFFFD890, "DEMO");
    if (std::fmod(time, 1.2f) < 0.85f)
        CentredText(w * 0.5f, top + 46.0f * Ui(), TextScale(2.0f), 0xFFFFFFFF, "PRESS START TO PLAY");
}

void DrawFade(float alpha)
{
    if (alpha <= 0.001f)
        return;
    HudBatch batch;
    AddHudRect(batch, 0.0f, 0.0f, static_cast<float>(screen.width), static_cast<float>(screen.height), PackColor(0.0f, 0.0f, 0.0f, Clamp(alpha, 0.0f, 1.0f)));
    DrawHud(batch);
}

void DrawStatistics(const char *line)
{
    gl::DrawString(hud.font, 8.0f, static_cast<float>(screen.height) - 20.0f, line, {.scale = 1.0f, .color = 0xFFFFFF80, .shadowColor = 0xC0000000});
}

}  // namespace brick_and_mortal
