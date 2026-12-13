// Paints Brick & Mortal's pixel art: block tiles from noise and patterns, faces and icons from little character maps, and
// uploads them as nearest-filtered textures (each texel covers about three screen pixels at 720p, so no mipmaps are
// needed and the pixel art stays crisp).

#include "render/textures.hpp"

#include "console/console.hpp"
#include "maths/maths.hpp"

#include <cstring>

namespace brick_and_mortal {

namespace {

struct Rgb {
    float red;
    float green;
    float blue;
};

constexpr Rgb HexColor(uint32_t hex)
{
    return {static_cast<float>((hex >> 16) & 0xFF) / 255.0f, static_cast<float>((hex >> 8) & 0xFF) / 255.0f,
            static_cast<float>(hex & 0xFF) / 255.0f};
}

Rgb Scale(Rgb color, float factor)
{
    return {color.red * factor, color.green * factor, color.blue * factor};
}

Rgb Mix(Rgb a, Rgb b, float amount)
{
    return {a.red + (b.red - a.red) * amount, a.green + (b.green - a.green) * amount, a.blue + (b.blue - a.blue) * amount};
}

// --- Painting into a tile

// A 16 x 16 square of the atlas being painted; its seed keeps each tile's noise its own.
struct Canvas {
    std::vector<uint32_t> *pixels;
    int width;
    int originX;
    int originY;
    int seed;

    void Set(int x, int y, Rgb color, float alpha = 1.0f) const
    {
        (*pixels)[static_cast<size_t>((originY + y) * width + originX + x)] = PackColor(color.red, color.green, color.blue, alpha);
    }

    // A value 0..1 that stays the same for this tile and pixel.
    float Noise(int x, int y, int salt = 0) const
    {
        return Hash3(x + seed * 31, y + salt * 57, seed * 7 + salt);
    }

    // color varied by up to amount (as a fraction) per pixel.
    Rgb Jitter(int x, int y, Rgb color, float amount, int salt = 0) const
    {
        return Scale(color, 1.0f + amount * (Noise(x, y, salt) - 0.5f) * 2.0f);
    }
};

Canvas TileCanvas(std::vector<uint32_t> &atlas, Tile tile)
{
    int index = static_cast<int>(tile);
    return {&atlas, ATLAS_SIZE, (index % TILES_PER_ROW) * TILE_SIZE, (index / TILES_PER_ROW) * TILE_SIZE, index + 1};
}

// A palette entry for the character maps: '.' (transparent) or a letter and its colour.
struct PaletteEntry {
    char key;
    Rgb color;
};

// Paints a 16-line map of palette letters; '.' is fully transparent. A line of the wrong length is logged and skipped.
void PaintMap(const Canvas &canvas, const char *const lines[TILE_SIZE], std::initializer_list<PaletteEntry> palette, float jitter)
{
    for (int y = 0; y < TILE_SIZE; y++) {
        if (std::strlen(lines[y]) != TILE_SIZE) {
            Log("brick_and_mortal: texture map line %d of tile at %d,%d is %zu long\n", y, canvas.originX, canvas.originY, std::strlen(lines[y]));
            continue;
        }
        for (int x = 0; x < TILE_SIZE; x++) {
            char key = lines[y][x];
            if (key == '.') {
                canvas.Set(x, y, {0.0f, 0.0f, 0.0f}, 0.0f);
                continue;
            }
            Rgb color = {1.0f, 0.0f, 1.0f};
            for (const PaletteEntry &entry : palette) {
                if (entry.key == key)
                    color = entry.color;
            }
            canvas.Set(x, y, canvas.Jitter(x, y, color, jitter));
        }
    }
}

// --- Blocks

void PaintStoneFloor(const Canvas &canvas)
{
    const Rgb stone = HexColor(0x8A8A8E);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            // Four slabs, offset in the lower half, with dark seams.
            int slabX = y < 8 ? x : (x + 4) % TILE_SIZE;
            bool seam = (y % 8 == 7) || (slabX % 8 == 7);
            bool edgeLight = (y % 8 == 0) || (slabX % 8 == 0);
            Rgb color = canvas.Jitter(x, y, stone, 0.08f);
            if (seam)
                color = Scale(color, 0.62f);
            else if (edgeLight)
                color = Scale(color, 1.1f);
            if (canvas.Noise(x, y, 3) > 0.93f)
                color = Scale(color, 0.8f);
            canvas.Set(x, y, color);
        }
    }
}

// Rounded stones of random greys between dark mortar: cells around 3 x 3 jittered centres (wrapping, so the tile
// repeats), each stone lit from the top left and shaded at its bottom right.
void PaintCobble(const Canvas &canvas, Rgb base, Rgb moss, float mossAmount)
{
    constexpr int CELLS = 3;
    constexpr float CELL = static_cast<float>(TILE_SIZE) / CELLS;
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            float nearest = 100.0f;
            float second = 100.0f;
            int nearestCell = 0;
            float nearestDx = 0.0f;
            float nearestDy = 0.0f;
            for (int cellY = -1; cellY <= CELLS; cellY++) {
                for (int cellX = -1; cellX <= CELLS; cellX++) {
                    int wrappedX = (cellX + CELLS) % CELLS;
                    int wrappedY = (cellY + CELLS) % CELLS;
                    float centreX = (static_cast<float>(cellX) + 0.3f + 0.4f * canvas.Noise(wrappedX, wrappedY, 11)) * CELL;
                    float centreY = (static_cast<float>(cellY) + 0.3f + 0.4f * canvas.Noise(wrappedX, wrappedY, 12)) * CELL;
                    float dx = static_cast<float>(x) + 0.5f - centreX;
                    float dy = static_cast<float>(y) + 0.5f - centreY;
                    float distance = std::sqrt(dx * dx + dy * dy);
                    if (distance < nearest) {
                        second = nearest;
                        nearest = distance;
                        nearestCell = wrappedY * CELLS + wrappedX;
                        nearestDx = dx;
                        nearestDy = dy;
                    } else if (distance < second) {
                        second = distance;
                    }
                }
            }
            float shade = 0.85f + 0.3f * Hash3(nearestCell, canvas.seed, 5);
            Rgb color = canvas.Jitter(x, y, Scale(base, shade), 0.06f);
            float edge = second - nearest;
            if (edge < 1.0f) {
                color = Scale(base, 0.42f);
            } else if (edge < 2.0f) {
                // The stone's rim: lit towards the top left, shadowed towards the bottom right.
                color = Scale(color, (nearestDx + nearestDy) < 0.0f ? 1.18f : 0.78f);
            }
            if (mossAmount > 0.0f && edge >= 1.0f && canvas.Noise(x / 2, y / 2, 21) < mossAmount)
                color = canvas.Jitter(x, y, moss, 0.15f, 2);
            canvas.Set(x, y, color);
        }
    }
}

void PaintPlanks(const Canvas &canvas, Rgb wood)
{
    for (int y = 0; y < TILE_SIZE; y++) {
        int plank = y / 4;
        for (int x = 0; x < TILE_SIZE; x++) {
            int joint = (plank * 7 + 3) % TILE_SIZE;
            Rgb color = Scale(wood, 0.9f + 0.15f * Hash3(plank, canvas.seed, 1));
            float grain = canvas.Noise(x / 3, y, 4);
            color = Scale(color, 0.92f + 0.12f * grain);
            if (y % 4 == 3)
                color = Scale(wood, 0.5f);
            else if (x == joint)
                color = Scale(wood, 0.6f);
            else if (y % 4 == 0)
                color = Scale(color, 1.08f);
            canvas.Set(x, y, color);
        }
    }
}

void PaintDirt(const Canvas &canvas)
{
    const Rgb dirt = HexColor(0x6B4A30);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = canvas.Jitter(x, y, dirt, 0.18f);
            if (canvas.Noise(x, y, 9) > 0.9f)
                color = HexColor(0x857565);
            canvas.Set(x, y, color);
        }
    }
}

// Bricks four pixels high, eight long, each row offset by half, with recessed mortar; moss and cracks optional.
void PaintBrick(const Canvas &canvas, Rgb brick, Rgb mortar, float mossAmount, bool cracked)
{
    const Rgb moss = HexColor(0x4E7A2E);
    for (int y = 0; y < TILE_SIZE; y++) {
        int row = y / 4;
        for (int x = 0; x < TILE_SIZE; x++) {
            int shifted = (x + (row % 2) * 4) % TILE_SIZE;
            int brickIndex = row * 4 + shifted / 8;
            Rgb color = Scale(brick, 0.85f + 0.25f * Hash3(brickIndex, canvas.seed, 3));
            color = canvas.Jitter(x, y, color, 0.07f);
            if (y % 4 == 3 || shifted % 8 == 7)
                color = canvas.Jitter(x, y, mortar, 0.1f);
            else if (y % 4 == 0)
                color = Scale(color, 1.1f);
            if (cracked && ((x == y / 2 + 4 && y < 12) || (x == 11 - y / 3 && y > 6)))
                color = Scale(mortar, 0.5f);
            float mossNoise = canvas.Noise(x / 2, y / 2, 17) * 0.7f + (1.0f - static_cast<float>(y) / TILE_SIZE) * 0.3f;
            if (mossAmount > 0.0f && mossNoise < mossAmount)
                color = canvas.Jitter(x, y, moss, 0.2f, 5);
            canvas.Set(x, y, color);
        }
    }
}

void PaintPillarSide(const Canvas &canvas)
{
    const Rgb stone = HexColor(0xB8B2A2);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = canvas.Jitter(x, y, stone, 0.05f);
            int flute = x % 4;
            if (flute == 0)
                color = Scale(color, 0.72f);
            else if (flute == 1)
                color = Scale(color, 1.08f);
            if (y < 2 || y > 13)
                color = canvas.Jitter(x, y, Scale(stone, y < 2 ? 1.1f : 0.85f), 0.04f);
            canvas.Set(x, y, color);
        }
    }
}

void PaintPillarTop(const Canvas &canvas)
{
    const Rgb stone = HexColor(0xB8B2A2);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = canvas.Jitter(x, y, stone, 0.06f);
            bool ring = x == 1 || x == 14 || y == 1 || y == 14;
            if (ring)
                color = Scale(color, 0.78f);
            canvas.Set(x, y, color);
        }
    }
}

void PaintBookshelf(const Canvas &canvas)
{
    const Rgb wood = HexColor(0x8A5E34);
    const Rgb bookColors[] = {HexColor(0x8C2A2A), HexColor(0x2E4E8C), HexColor(0x3A7A3A), HexColor(0x7A6A2A), HexColor(0x5A2E6E),
                              HexColor(0x9A6030)};
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color;
            if (y < 2 || y == 7 || y == 8 || y > 13) {
                color = canvas.Jitter(x, y, wood, 0.08f);
                if (y == 1 || y == 8 || y == 15)
                    color = Scale(color, 0.7f);
            } else {
                int shelf = y < 8 ? 0 : 1;
                int book = x / 2 + shelf * 8;
                float height = Hash3(book, canvas.seed, 2);
                int top = (shelf == 0 ? 2 : 9) + (height > 0.6f ? 1 : 0);
                color = bookColors[static_cast<int>(Hash3(book, canvas.seed, 4) * 6.0f) % 6];
                if (y < top || Hash3(book, canvas.seed, 8) > 0.88f)
                    color = HexColor(0x2A1A10);
                else if (x % 2 == 1)
                    color = Scale(color, 0.75f);
                else if (y == top + 1)
                    color = Mix(color, HexColor(0xE0D0A0), 0.5f);
            }
            canvas.Set(x, y, color);
        }
    }
}

void PaintCrate(const Canvas &canvas, bool top)
{
    const Rgb wood = HexColor(0xA87A44);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = canvas.Jitter(x, y, Scale(wood, 0.95f + 0.1f * canvas.Noise(x / 4, y, 2)), 0.06f);
            bool frame = x < 2 || x > 13 || y < 2 || y > 13;
            bool brace = !top && (x == y || x == y + 1);
            if (frame || brace)
                color = canvas.Jitter(x, y, HexColor(0x6E4A26), 0.08f);
            if (top && !frame && y % 4 == 1)
                color = Scale(color, 0.7f);
            if (frame && (x == 0 || x == 15 || y == 0 || y == 15))
                color = Scale(color, 0.7f);
            canvas.Set(x, y, color);
        }
    }
}

void PaintObsidian(const Canvas &canvas)
{
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = canvas.Jitter(x, y, HexColor(0x1A1428), 0.3f);
            if (canvas.Noise(x, y, 3) > 0.92f)
                color = HexColor(0x4A3A6A);
            canvas.Set(x, y, color);
        }
    }
}

void PaintBasalt(const Canvas &canvas)
{
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = canvas.Jitter(x, y, HexColor(0x3A3434), 0.15f);
            if ((x + (y / 5) * 3) % 6 == 0)
                color = Scale(color, 0.7f);
            if (canvas.Noise(x, y, 7) > 0.95f)
                color = HexColor(0xA03A10);
            canvas.Set(x, y, color);
        }
    }
}

// A purple swirl: the angle around the centre plus the distance, banded.
void PaintPortal(const Canvas &canvas)
{
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            float dx = static_cast<float>(x) - 7.5f;
            float dy = static_cast<float>(y) - 7.5f;
            float angle = std::atan2(dy, dx);
            float radius = std::sqrt(dx * dx + dy * dy);
            float band = 0.5f + 0.5f * std::sin(angle * 2.0f + radius * 0.9f);
            Rgb color = Mix(HexColor(0x3A1070), HexColor(0xC070FF), band);
            if (canvas.Noise(x, y, 1) > 0.9f)
                color = HexColor(0xF0D0FF);
            canvas.Set(x, y, color);
        }
    }
}

void PaintChest(const Canvas &canvas, int face)
{
    const Rgb wood = HexColor(0x9A6A30);
    const Rgb band = HexColor(0x4A4A52);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = canvas.Jitter(x, y, wood, 0.08f);
            if (face != 1 && y % 5 == 4)
                color = Scale(wood, 0.65f);
            bool edge = x < 1 || x > 14 || y < 1 || y > 14;
            if (edge || (face != 1 && (y == 5 || y == 6)))
                color = canvas.Jitter(x, y, band, 0.1f);
            if (face == 2 && x >= 6 && x <= 9 && y >= 4 && y <= 8)
                color = (x == 7 || x == 8) && y == 7 ? HexColor(0x202020) : HexColor(0xE0C040);
            canvas.Set(x, y, color);
        }
    }
}

void PaintTorch(const Canvas &canvas)
{
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++)
            canvas.Set(x, y, canvas.Jitter(x, y, HexColor(0x6A4A2A), 0.15f));
    }
}

void PaintFlame(const Canvas &canvas)
{
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            float heat = 1.0f - static_cast<float>(y) / TILE_SIZE + 0.3f * canvas.Noise(x, y);
            Rgb color = heat > 0.9f ? HexColor(0xFFF0A0) : (heat > 0.55f ? HexColor(0xFFB030) : HexColor(0xE05010));
            canvas.Set(x, y, color);
        }
    }
}

void PaintSolid(const Canvas &canvas, Rgb color, float jitter)
{
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++)
            canvas.Set(x, y, canvas.Jitter(x, y, color, jitter));
    }
}

void PaintGoldTrim(const Canvas &canvas)
{
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = canvas.Jitter(x, y, HexColor(0xE0B030), 0.12f);
            if ((x + y) % 8 == 0)
                color = HexColor(0xFFF0A0);
            if (y < 2 || y > 13)
                color = HexColor(0x9A7010);
            canvas.Set(x, y, color);
        }
    }
}

void PaintGemBlock(const Canvas &canvas)
{
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            float facet = std::fabs(static_cast<float>(x) - 7.5f) + std::fabs(static_cast<float>(y) - 7.5f);
            Rgb color = Mix(HexColor(0x50FFC0), HexColor(0x10806A), facet / 15.0f);
            if (x + y < 8 && x > 2)
                color = HexColor(0xD0FFF0);
            canvas.Set(x, y, color);
        }
    }
}

// --- Characters

void PaintHero(std::vector<uint32_t> &atlas)
{
    const Rgb skin = HexColor(0xD8A27A);
    const Rgb skinShade = HexColor(0xB8805A);
    const Rgb hair = HexColor(0x4A2E1A);
    const Rgb hairLight = HexColor(0x6A462A);
    static const char *const FACE[TILE_SIZE] = {
        "hhhhhhhhhhhhhhhh", "hhhhhhhhhhhhhhhh", "hhHhhhhhhhhhHhhh", "hssssshhhhssssss", "ssssssssssssssss", "ssbbbsssssbbbsss",
        "ssswessssssewsss", "ssswessssssewsss", "ssssssSnnSssssss", "sssssssnnsssssss", "ssssssssssssssss", "sssssmmmmmmsssss",
        "SssssssssssssssS", "SSssssssssssssSS", "SSSssssssssssSSS", "SSSSSSSSSSSSSSSS",
    };
    PaintMap(TileCanvas(atlas, Tile::HERO_FACE), FACE,
             {{'h', hair}, {'H', hairLight}, {'s', skin}, {'S', skinShade}, {'b', HexColor(0x3A2414)}, {'w', HexColor(0xF0F0F0)},
              {'e', HexColor(0x2A5AC0)}, {'n', HexColor(0xA87050)}, {'m', HexColor(0x8A4A3A)}},
             0.04f);
    Canvas hairTop = TileCanvas(atlas, Tile::HERO_HAIR);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++)
            hairTop.Set(x, y, hairTop.Jitter(x, y, (x + y) % 5 == 0 ? hairLight : hair, 0.1f));
    }
    Canvas back = TileCanvas(atlas, Tile::HERO_BACK);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++)
            back.Set(x, y, back.Jitter(x, y, y > 12 ? skinShade : ((x * 3 + y) % 7 == 0 ? hairLight : hair), 0.08f));
    }
    // A teal tunic with a leather belt and a brass buckle, a lighter collar.
    Canvas tunic = TileCanvas(atlas, Tile::HERO_TUNIC);
    const Rgb cloth = HexColor(0x2A7A8A);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = tunic.Jitter(x, y, cloth, 0.08f);
            if (y < 2 && x > 4 && x < 11)
                color = skin;
            else if (y < 3)
                color = HexColor(0x3A9AAA);
            if (y == 10 || y == 11)
                color = (x >= 7 && x <= 8) ? HexColor(0xE0C040) : HexColor(0x5A3A1A);
            if (x == 0 || x == 15)
                color = Scale(color, 0.8f);
            tunic.Set(x, y, color);
        }
    }
    Canvas arm = TileCanvas(atlas, Tile::HERO_ARM);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++)
            arm.Set(x, y, arm.Jitter(x, y, y < 9 ? cloth : (y < 11 ? HexColor(0x5A3A1A) : skin), 0.07f));
    }
    Canvas legs = TileCanvas(atlas, Tile::HERO_LEGS);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++)
            legs.Set(x, y, legs.Jitter(x, y, y < 11 ? HexColor(0x4A3A6A) : HexColor(0x3A2414), 0.08f));
    }
}

void PaintShambler(std::vector<uint32_t> &atlas)
{
    const Rgb skin = HexColor(0x6A8A4A);
    const Rgb skinDark = HexColor(0x4A6A34);
    static const char *const FACE[TILE_SIZE] = {
        "gggGgggggggGgggg", "ggggggGgggggggGg", "gGgggggggGgggggg", "gggggggggggggggg", "ggddddggggddddgg", "ggddrdggggdrddgg",
        "ggddddggggddddgg", "gggggggGGggggggg", "ggggggGddGgggggg", "gggggggggggggggg", "ggmmmmmmmmmmmmgg", "ggmtmmtmmtmmtmgg",
        "gggmmmmmmmmmmggg", "GggggggggggggggG", "GGgggggggggggGGG", "GGGGGGGGGGGGGGGG",
    };
    PaintMap(TileCanvas(atlas, Tile::SHAMBLER_FACE), FACE,
             {{'g', skin}, {'G', skinDark}, {'d', HexColor(0x1A2010)}, {'r', HexColor(0xFF3020)}, {'m', HexColor(0x2A1A14)},
              {'t', HexColor(0xD0C8A0)}},
             0.08f);
    PaintSolid(TileCanvas(atlas, Tile::SHAMBLER_SKIN), skin, 0.12f);
    Canvas shirt = TileCanvas(atlas, Tile::SHAMBLER_SHIRT);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = shirt.Jitter(x, y, HexColor(0x5A5A7A), 0.1f);
            if (shirt.Noise(x / 2, y / 2, 4) > 0.82f || (y > 12 && shirt.Noise(x, 0, 6) > 0.5f))
                color = skinDark;
            shirt.Set(x, y, color);
        }
    }
    PaintSolid(TileCanvas(atlas, Tile::SHAMBLER_PANTS), HexColor(0x3A2E4A), 0.12f);
}

void PaintSkeleton(std::vector<uint32_t> &atlas)
{
    const Rgb bone = HexColor(0xD8D4C0);
    const Rgb boneShade = HexColor(0xA8A490);
    static const char *const FACE[TILE_SIZE] = {
        "bbbbbbbbbbbbbbbb", "bbbbbBbbbbbbbbbb", "bbbbbcbbbbbbbbbb", "bbbbbbcbbbbbbbbb", "bbdddddbbdddddbb", "bbdddddbbdddddbb",
        "bbddddBbbBddddbb", "bbbddbbbbbbddbbb", "bbbbbbbddbbbbbbb", "bbbbbbddddbbbbbb", "BbbbbbbbbbbbbbbB", "BBbdbdbdbdbdbbBB",
        "BBbdbdbdbdbdbbBB", "BBBbbbbbbbbbbBBB", "dBBBBBBBBBBBBBBd", "dddddddddddddddd",
    };
    PaintMap(TileCanvas(atlas, Tile::SKULL_FACE), FACE, {{'b', bone}, {'B', boneShade}, {'d', HexColor(0x201C18)}, {'c', HexColor(0x6A6658)}},
             0.05f);
    Canvas boneCanvas = TileCanvas(atlas, Tile::BONE);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++)
            boneCanvas.Set(x, y, boneCanvas.Jitter(x, y, (x == 0 || x == 15) ? boneShade : bone, 0.06f));
    }
    Canvas ribs = TileCanvas(atlas, Tile::RIBS);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            bool rib = (y % 3 != 2 && y < 12) || (x >= 7 && x <= 8);
            ribs.Set(x, y, rib ? ribs.Jitter(x, y, bone, 0.06f) : HexColor(0x241E1A));
        }
    }
}

void PaintSlime(std::vector<uint32_t> &atlas)
{
    const Rgb light = HexColor(0x9AE070);
    const Rgb middle = HexColor(0x5AB040);
    const Rgb dark = HexColor(0x2A6A20);
    static const char *const FACE[TILE_SIZE] = {
        "LLLLLLLLLLLLLLLL", "LlLLLLLLLLLLLLlL", "LLLLLLLLLLLLLLLL", "LLLLLLLLLLLLLLLL", "LLLDDDLLLLDDDLLL", "LLLDDlLLLLDDlLLL",
        "LLLDDDLLLLDDDLLL", "LLLLLLLLLLLLLLLL", "LLLLLLLLLLLLLLLL", "LLLLLLDDDDLLLLLL", "LLLLLLLDDLLLLLLL", "LLLLLLLLLLLLLLLL",
        "LLLLLLLLLLLLLLLL", "LlLLLLLLLLLLLLlL", "LLLLLLLLLLLLLLLL", "DDDDDDDDDDDDDDDD",
    };
    PaintMap(TileCanvas(atlas, Tile::SLIME_FACE), FACE, {{'L', middle}, {'l', light}, {'D', dark}}, 0.06f);
    Canvas side = TileCanvas(atlas, Tile::SLIME_SIDE);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = side.Jitter(x, y, middle, 0.08f);
            if (side.Noise(x, y, 3) > 0.9f)
                color = light;
            if (y == 15)
                color = dark;
            side.Set(x, y, color);
        }
    }
}

void PaintWarden(std::vector<uint32_t> &atlas)
{
    const Rgb metal = HexColor(0x3A3C48);
    const Rgb metalLight = HexColor(0x6A6E80);
    static const char *const FACE[TILE_SIZE] = {
        "KKKKKKKKKKKKKKKK", "KkkkkkkkkkkkkkkK", "Kkkkkkkkkkkkkkkk", "kkkkkkkKKkkkkkkk", "kkkkkkkKKkkkkkkk", "kxxxxxxKKxxxxxxk",
        "kxoOOoxKKxoOOoxk", "kxxxxxxKKxxxxxxk", "kkkkkkkKKkkkkkkk", "kkKkkkkKKkkkkKkk", "kkkxkxkKKkxkxkkk", "kkkxkxkKKkxkxkkk",
        "kkkkkkkKKkkkkkkk", "kkkkkkkkkkkkkkkk", "KkkkkkkkkkkkkkkK", "KKKKKKKKKKKKKKKK",
    };
    PaintMap(TileCanvas(atlas, Tile::WARDEN_FACE), FACE,
             {{'k', metal}, {'K', metalLight}, {'x', HexColor(0x0A0A0E)}, {'o', HexColor(0xFF6010)}, {'O', HexColor(0xFFE060)}}, 0.05f);
    Canvas armor = TileCanvas(atlas, Tile::WARDEN_ARMOR);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = armor.Jitter(x, y, metal, 0.08f);
            if (y % 8 == 0)
                color = metalLight;
            if (y % 8 == 7)
                color = Scale(metal, 0.6f);
            if ((x == 2 || x == 13) && y % 8 == 3)
                color = HexColor(0xC0A040);
            armor.Set(x, y, color);
        }
    }
    PaintSolid(TileCanvas(atlas, Tile::WARDEN_CLOTH), HexColor(0x5A1A20), 0.12f);
    // The brute: a rusty iron helm over a shambler's skin.
    static const char *const BRUTE[TILE_SIZE] = {
        "RRRRRRRRRRRRRRRR", "RrrrrrrrrrrrrrrR", "RrrrrrrrrrrrrrrR", "RRRRRRRRRRRRRRRR", "ggddddggggddddgg", "ggddedggggdeddgg",
        "ggddddggggddddgg", "gggggggGGggggggg", "ggggggGddGgggggg", "gggggggggggggggg", "ggmmmmmmmmmmmmgg", "ggmtmtmtmtmtmmgg",
        "ggmmmmmmmmmmmmgg", "GggggggggggggggG", "GGgggggggggggGGG", "GGGGGGGGGGGGGGGG",
    };
    PaintMap(TileCanvas(atlas, Tile::BRUTE_FACE), BRUTE,
             {{'R', HexColor(0x7A4A30)}, {'r', HexColor(0x9A6A40)}, {'g', HexColor(0x5A7A3A)}, {'G', HexColor(0x3A5A2A)},
              {'d', HexColor(0x101808)}, {'e', HexColor(0xFFA020)}, {'m', HexColor(0x2A1A14)}, {'t', HexColor(0xD0C8A0)}},
             0.08f);
    Canvas bruteArmor = TileCanvas(atlas, Tile::BRUTE_ARMOR);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = bruteArmor.Jitter(x, y, HexColor(0x7A5A40), 0.15f);
            if (bruteArmor.Noise(x / 2, y / 2, 3) > 0.75f)
                color = HexColor(0x9A4A20);
            if (y % 5 == 0)
                color = HexColor(0x4A3A2A);
            bruteArmor.Set(x, y, color);
        }
    }
}

// The Sapper: a hunched goblin in a leather cap and amber goggles, a bandolier of powder charges across its coat, and
// the riveted iron bomb it carries.
void PaintSapper(std::vector<uint32_t> &atlas)
{
    static const char *const FACE[TILE_SIZE] = {
        "cccccccccccccccc", "cCccccccccccccCc", "cccccccccccccccc", "mmmmmmmmmmmmmmmm", "gmyYmggggggmYymg", "gmYYmggggggmYYmg",
        "gmmmmggggggmmmmg", "gggggggGGggggggg", "ggggggGggGgggggg", "gggggggggggggggg", "ggdtdtdtdtdtddgg", "gggddddddddddggg",
        "gggggggggggggggg", "GggggggggggggggG", "GGggggggggggggGG", "GGGGGGGGGGGGGGGG",
    };
    PaintMap(TileCanvas(atlas, Tile::SAPPER_FACE), FACE,
             {{'c', HexColor(0x5A3A22)}, {'C', HexColor(0x3A2414)}, {'m', HexColor(0x8A8A92)}, {'y', HexColor(0xFFD060)}, {'Y', HexColor(0xFF8010)},
              {'g', HexColor(0x6A8A4A)}, {'G', HexColor(0x4A6A32)}, {'d', HexColor(0x1A0A08)}, {'t', HexColor(0xE0D8B0)}},
             0.07f);
    PaintSolid(TileCanvas(atlas, Tile::SAPPER_SKIN), HexColor(0x6A8A4A), 0.12f);
    // The coat: worn leather, a strap across it from shoulder to hip carrying red charges, a belt with a brass buckle.
    Canvas coat = TileCanvas(atlas, Tile::SAPPER_COAT);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            Rgb color = coat.Jitter(x, y, HexColor(0x6A4A2A), 0.14f);
            int strap = x - (TILE_SIZE - 1 - y);
            if (strap >= -1 && strap <= 1)
                color = (y % 3 == 0 && strap == 0) ? HexColor(0xC83018) : HexColor(0x2A1C10);
            if (y == 13 || y == 14)
                color = (x >= 6 && x <= 9) ? HexColor(0xD0A030) : HexColor(0x2A1C10);
            coat.Set(x, y, color);
        }
    }
    // The bomb: black iron with a shine at its top left, a riveted band round its middle.
    Canvas bomb = TileCanvas(atlas, Tile::BOMB);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            float shine = 1.0f - std::sqrt(static_cast<float>((x - 4) * (x - 4) + (y - 4) * (y - 4))) / 6.0f;
            Rgb color = Mix(bomb.Jitter(x, y, HexColor(0x24242A), 0.12f), HexColor(0x8A8A98), Clamp(shine, 0.0f, 1.0f) * 0.7f);
            if (y == 7 || y == 8)
                color = (x % 4 == 1) ? HexColor(0xA0A0A8) : HexColor(0x44444C);
            bomb.Set(x, y, color);
        }
    }
}

// --- Items and icons

void PaintItems(std::vector<uint32_t> &atlas)
{
    Canvas blade = TileCanvas(atlas, Tile::BLADE);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++)
            blade.Set(x, y, blade.Jitter(x, y, x < 5 ? HexColor(0xF0F4FF) : (x > 11 ? HexColor(0x8A90A0) : HexColor(0xC0C8D8)), 0.04f));
    }
    // The fire sword's blade: steel glowing from the edge in, white-hot to deep orange, with darker temper waves.
    Canvas fireBlade = TileCanvas(atlas, Tile::FIRE_BLADE);
    for (int y = 0; y < TILE_SIZE; y++) {
        for (int x = 0; x < TILE_SIZE; x++) {
            float heat = 1.0f - std::fabs(static_cast<float>(x) - 3.0f) / 12.0f + 0.25f * fireBlade.Noise(x, y / 2, 3);
            Rgb color = heat > 0.85f ? HexColor(0xFFF0B0) : (heat > 0.6f ? HexColor(0xFFA030) : (heat > 0.4f ? HexColor(0xE05010) : HexColor(0x8A2008)));
            if ((x + y * 2) % 9 == 0)
                color = Scale(color, 0.75f);
            fireBlade.Set(x, y, color);
        }
    }
    PaintSolid(TileCanvas(atlas, Tile::WOOD_HANDLE), HexColor(0x5A3A1A), 0.12f);
    PaintSolid(TileCanvas(atlas, Tile::BOW_WOOD), HexColor(0x9A6A3A), 0.12f);

    static const char *const HEART[TILE_SIZE] = {
        "................", "..RRRR....RRRR..", ".RrrrrR..RrrrrR.", "RrwwrrrRRrrrrrrR", "RrwrrrrrrrrrrrrR", "RrrrrrrrrrrrrrrR",
        "RrrrrrrrrrrrrrrR", ".RrrrrrrrrrrrrR.", "..RrrrrrrrrrrR..", "...RrrrrrrrrR...", "....RrrrrrrR....", ".....RrrrrR.....",
        "......RrrR......", ".......RR.......", "................", "................",
    };
    PaintMap(TileCanvas(atlas, Tile::ICON_HEART), HEART, {{'R', HexColor(0x801018)}, {'r', HexColor(0xE02838)}, {'w', HexColor(0xFFC0C0)}},
             0.03f);
    static const char *const POTION[TILE_SIZE] = {
        "................", "......cccc......", "......cccc......", ".......gg.......", ".......gg.......", ".....gggggg.....",
        "....gwpppppg....", "...gwpppppppg...", "...gwpppppppg...", "...gppppppppg...", "...gppppppPPg...", "...gpppppPPPg...",
        "....gPPPPPPg....", ".....gggggg.....", "................", "................",
    };
    PaintMap(TileCanvas(atlas, Tile::ICON_POTION), POTION,
             {{'c', HexColor(0x8A5A2A)}, {'g', HexColor(0xA0C0D0)}, {'w', HexColor(0xFFE0E8)}, {'p', HexColor(0xE0305A)}, {'P', HexColor(0x902040)}},
             0.03f);
    static const char *const ARROW[TILE_SIZE] = {
        "................", "...........mmm..", "..........mmmm..", ".........wmm....", "........w.......", ".......w........",
        "......w.........", ".....w..........", "....w...........", "..fwf...........", ".ffwf...........", ".fff............",
        "..f.............", "................", "................", "................",
    };
    PaintMap(TileCanvas(atlas, Tile::ICON_ARROW), ARROW, {{'m', HexColor(0xC0C8D0)}, {'w', HexColor(0x9A6A3A)}, {'f', HexColor(0xF0F0F0)}}, 0.03f);
    static const char *const GEM[TILE_SIZE] = {
        "................", "................", ".....eeeeee.....", "....ewweeeee....", "...ewweeeeeeE...", "..ewweeeeeeeeE..",
        "..eweeeeeeeeeE..", "..eeeeeeeeeeeE..", "...eeeeeeeeeE...", "....eeeeeeeE....", ".....eeeeeE.....", "......eeeE......",
        ".......EE.......", "................", "................", "................",
    };
    PaintMap(TileCanvas(atlas, Tile::ICON_GEM), GEM, {{'e', HexColor(0x30D090)}, {'E', HexColor(0x107050)}, {'w', HexColor(0xD0FFF0)}}, 0.04f);
    static const char *const EMBER[TILE_SIZE] = {
        "................", ".......r........", "......rr........", "......ror.......", ".....roor...r...", "....rooor..rr...",
        "...rrooyorroor..", "...roooyyoooor..", "..rooyyyyyoooor.", "..rooyyyyyyooor.", "..rooyyyyyyooor.", "...rooyyyyoorr..",
        "....rrooooorr...", "......rrrrr.....", "................", "................",
    };
    static const char *const AURA[TILE_SIZE] = {
        "................", "..gggggggggggg..", "..gyyyyyyyyyyg..", "..gywwyyyyyyyg..", "..gywyyyoyyyyg..", "..gyyyyoooyyyg..",
        "..gyyyooooyyyg..", "..gyyoooooyyyg..", "...gyyooooyyg...", "...gyyyooyyyg...", "....gyyyyyyg....", ".....gyyyyg.....",
        "......gyyg......", ".......gg.......", "................", "................",
    };
    PaintMap(TileCanvas(atlas, Tile::ICON_AURA), AURA, {{'g', HexColor(0x8A6010)}, {'y', HexColor(0xF0C840)}, {'o', HexColor(0xFFF0A0)}, {'w', HexColor(0xFFFFF0)}},
             0.03f);
    static const char *const FIRE_SWORD[TILE_SIZE] = {
        "...........o.y..", "..........oyo.o.", ".........oyWWy..", "........oyWWyo..", ".......oyWWyo...", "......oyWWyo....",
        ".....oyWWyo.....", "....r.WWyo......", "...r.WWo........", "..gGWWr.........", "...gGg..........", "..hgGg..........",
        ".h..g...........", "h...............", "................", "................",
    };
    PaintMap(TileCanvas(atlas, Tile::ICON_FIRE_SWORD), FIRE_SWORD,
             {{'W', HexColor(0xFFF0C0)}, {'y', HexColor(0xFFD040)}, {'o', HexColor(0xFF8020)}, {'r', HexColor(0xC02810)}, {'g', HexColor(0xE0B030)},
              {'G', HexColor(0x9A7010)}, {'h', HexColor(0x5A3A1A)}},
             0.03f);
    PaintMap(TileCanvas(atlas, Tile::ICON_EMBER), EMBER, {{'r', HexColor(0xC02810)}, {'o', HexColor(0xFF8020)}, {'y', HexColor(0xFFE070)}},
             0.03f);
}

// --- The scrolling tiles and the dot

void PaintLava(std::vector<uint32_t> &pixels)
{
    constexpr int SIZE = 32;
    pixels.assign(SIZE * SIZE, 0);
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            // Two wrapped sine fields give blobs of hot and cooler crust.
            float fx = static_cast<float>(x) / SIZE * TWO_PI;
            float fy = static_cast<float>(y) / SIZE * TWO_PI;
            float heat = 0.5f + 0.25f * std::sin(fx * 2.0f + std::sin(fy) * 1.5f) + 0.25f * std::sin(fy * 3.0f + std::cos(fx * 2.0f));
            heat += 0.12f * (Hash3(x, y, 77) - 0.5f);
            Rgb color = heat > 0.72f ? Mix(HexColor(0xFFA020), HexColor(0xFFF080), (heat - 0.72f) * 3.0f)
                                     : Mix(HexColor(0x902008), HexColor(0xFF6010), Clamp(heat / 0.72f, 0.0f, 1.0f));
            pixels[static_cast<size_t>(y * SIZE + x)] = PackColor(color.red, color.green, color.blue, 1.0f);
        }
    }
}

void PaintWater(std::vector<uint32_t> &pixels)
{
    constexpr int SIZE = 32;
    pixels.assign(SIZE * SIZE, 0);
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            float fx = static_cast<float>(x) / SIZE * TWO_PI;
            float fy = static_cast<float>(y) / SIZE * TWO_PI;
            float wave = 0.5f + 0.25f * std::sin(fx * 2.0f + std::sin(fy * 2.0f)) + 0.25f * std::sin(fy * 3.0f + fx);
            Rgb color = Mix(HexColor(0x1A3A8A), HexColor(0x4A8AE0), wave);
            if (wave > 0.85f)
                color = HexColor(0xA0D0FF);
            pixels[static_cast<size_t>(y * SIZE + x)] = PackColor(color.red, color.green, color.blue, 0.7f);
        }
    }
}

void PaintDot(std::vector<uint32_t> &pixels)
{
    constexpr int SIZE = 64;
    pixels.assign(SIZE * SIZE, 0);
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            float dx = (static_cast<float>(x) + 0.5f) / (SIZE / 2) - 1.0f;
            float dy = (static_cast<float>(y) + 0.5f) / (SIZE / 2) - 1.0f;
            float edge = Clamp(1.0f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
            pixels[static_cast<size_t>(y * SIZE + x)] = PackColor(1.0f, 1.0f, 1.0f, edge * edge * (3.0f - 2.0f * edge));
        }
    }
}

// The atlas's normal map: each tile's brightness taken as height (mortar, cracks and seams sink, stone faces stand
// proud), its slopes as the normal in the tile's own space (x along u, y along v, z out of the face), wrapping inside
// the tile. Brighter texels are glossier: polished stone shines, grout does not.
void PaintNormals(const std::vector<uint32_t> &atlas, std::vector<uint32_t> &normals)
{
    constexpr float STRENGTH = 5.0f;
    normals.assign(ATLAS_SIZE * ATLAS_SIZE, 0);
    auto height = [&atlas](int x, int y) {
        uint32_t pixel = atlas[static_cast<size_t>(y * ATLAS_SIZE + x)];
        float red = static_cast<float>(pixel & 0xFF);
        float green = static_cast<float>((pixel >> 8) & 0xFF);
        float blue = static_cast<float>((pixel >> 16) & 0xFF);
        return (red * 0.3f + green * 0.55f + blue * 0.15f) / 255.0f;
    };
    for (int y = 0; y < ATLAS_SIZE; y++) {
        for (int x = 0; x < ATLAS_SIZE; x++) {
            int tileX = x - x % TILE_SIZE;
            int tileY = y - y % TILE_SIZE;
            int left = tileX + (x - tileX + TILE_SIZE - 1) % TILE_SIZE;
            int right = tileX + (x - tileX + 1) % TILE_SIZE;
            int up = tileY + (y - tileY + TILE_SIZE - 1) % TILE_SIZE;
            int down = tileY + (y - tileY + 1) % TILE_SIZE;
            float dx = (height(right, y) - height(left, y)) * STRENGTH;
            float dy = (height(x, down) - height(x, up)) * STRENGTH;
            float length = std::sqrt(dx * dx + dy * dy + 1.0f);
            float gloss = Clamp(0.2f + height(x, y) * 1.2f, 0.0f, 1.0f);
            normals[static_cast<size_t>(y * ATLAS_SIZE + x)] = PackColor(0.5f - 0.5f * dx / length, 0.5f - 0.5f * dy / length, 0.5f + 0.5f / length, gloss);
        }
    }
}

GLuint MakeTexture(const std::vector<uint32_t> &pixels, int size, GLint filter, GLint wrap)
{
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    return texture;
}

}  // namespace

void PaintTextures(TexturePixels &pixels)
{
    std::vector<uint32_t> &atlas = pixels.atlas;
    atlas.assign(ATLAS_SIZE * ATLAS_SIZE, PackColor(1.0f, 0.0f, 1.0f, 1.0f));
    PaintStoneFloor(TileCanvas(atlas, Tile::STONE_FLOOR));
    PaintCobble(TileCanvas(atlas, Tile::COBBLE), HexColor(0x80807C), {}, 0.0f);
    PaintCobble(TileCanvas(atlas, Tile::MOSSY_COBBLE), HexColor(0x7A7C74), HexColor(0x4E7A2E), 0.35f);
    PaintPlanks(TileCanvas(atlas, Tile::PLANKS), HexColor(0x9A7040));
    PaintDirt(TileCanvas(atlas, Tile::DIRT));
    PaintBrick(TileCanvas(atlas, Tile::BRICK), HexColor(0x7A7670), HexColor(0x4A4640), 0.0f, false);
    PaintBrick(TileCanvas(atlas, Tile::MOSSY_BRICK), HexColor(0x76786C), HexColor(0x464A3C), 0.3f, false);
    PaintBrick(TileCanvas(atlas, Tile::CRACKED_BRICK), HexColor(0x7A7670), HexColor(0x4A4640), 0.0f, true);
    PaintBrick(TileCanvas(atlas, Tile::DARK_BRICK), HexColor(0x4A3E44), HexColor(0x2A2226), 0.0f, false);
    PaintPillarSide(TileCanvas(atlas, Tile::PILLAR_SIDE));
    PaintPillarTop(TileCanvas(atlas, Tile::PILLAR_TOP));
    PaintBookshelf(TileCanvas(atlas, Tile::BOOKSHELF));
    PaintCrate(TileCanvas(atlas, Tile::CRATE_SIDE), false);
    PaintCrate(TileCanvas(atlas, Tile::CRATE_TOP), true);
    PaintObsidian(TileCanvas(atlas, Tile::OBSIDIAN));
    PaintPortal(TileCanvas(atlas, Tile::PORTAL));
    PaintChest(TileCanvas(atlas, Tile::CHEST_SIDE), 0);
    PaintChest(TileCanvas(atlas, Tile::CHEST_TOP), 1);
    PaintChest(TileCanvas(atlas, Tile::CHEST_FRONT), 2);
    PaintTorch(TileCanvas(atlas, Tile::TORCH));
    PaintFlame(TileCanvas(atlas, Tile::FLAME));
    PaintBasalt(TileCanvas(atlas, Tile::BASALT));
    PaintGoldTrim(TileCanvas(atlas, Tile::GOLD_TRIM));
    PaintSolid(TileCanvas(atlas, Tile::WHITE), {1.0f, 1.0f, 1.0f}, 0.0f);
    PaintGemBlock(TileCanvas(atlas, Tile::GEM_BLOCK));
    PaintHero(atlas);
    PaintShambler(atlas);
    PaintSkeleton(atlas);
    PaintSlime(atlas);
    PaintWarden(atlas);
    PaintSapper(atlas);
    PaintItems(atlas);
    PaintNormals(atlas, pixels.normals);
    PaintLava(pixels.lava);
    PaintWater(pixels.water);
    PaintDot(pixels.dot);
}

Textures UploadTextures(const TexturePixels &pixels)
{
    Textures textures{};
    textures.atlas = MakeTexture(pixels.atlas, ATLAS_SIZE, GL_NEAREST, GL_CLAMP_TO_EDGE);
    textures.normals = MakeTexture(pixels.normals, ATLAS_SIZE, GL_NEAREST, GL_CLAMP_TO_EDGE);
    textures.lava = MakeTexture(pixels.lava, 32, GL_NEAREST, GL_REPEAT);
    textures.water = MakeTexture(pixels.water, 32, GL_NEAREST, GL_REPEAT);
    textures.dot = MakeTexture(pixels.dot, 64, GL_LINEAR, GL_CLAMP_TO_EDGE);
    return textures;
}

}  // namespace brick_and_mortal
