// The title's pictures, all painted in code at start-up: one 256 x 256 atlas of 16 x 16 pixel-art tiles (blocks,
// characters, items, icons) with its normal map for per-pixel lighting, the lava and water tiles that scroll on their
// own, and a soft round dot for glows and shadows.

#pragma once

#include <GL/gl.h>

#include <cstdint>
#include <vector>

namespace brick_and_mortal {

// Each tile of the atlas, in its order (tile t sits at column t % 16, row t / 16).
enum class Tile : uint8_t {
    STONE_FLOOR,
    COBBLE,
    MOSSY_COBBLE,
    PLANKS,
    DIRT,
    BRICK,
    MOSSY_BRICK,
    CRACKED_BRICK,
    DARK_BRICK,
    PILLAR_SIDE,
    PILLAR_TOP,
    BOOKSHELF,
    CRATE_SIDE,
    CRATE_TOP,
    OBSIDIAN,
    PORTAL,
    CHEST_SIDE,
    CHEST_TOP,
    CHEST_FRONT,
    TORCH,
    FLAME,
    BASALT,
    GOLD_TRIM,
    WHITE,
    HERO_FACE,
    HERO_HAIR,
    HERO_BACK,
    HERO_TUNIC,
    HERO_ARM,
    HERO_LEGS,
    SHAMBLER_FACE,
    SHAMBLER_SKIN,
    SHAMBLER_SHIRT,
    SHAMBLER_PANTS,
    SKULL_FACE,
    BONE,
    RIBS,
    SLIME_FACE,
    SLIME_SIDE,
    WARDEN_FACE,
    WARDEN_ARMOR,
    WARDEN_CLOTH,
    BLADE,
    WOOD_HANDLE,
    BOW_WOOD,
    ICON_HEART,
    ICON_POTION,
    ICON_ARROW,
    ICON_GEM,
    ICON_EMBER,
    GEM_BLOCK,
    BRUTE_FACE,
    BRUTE_ARMOR,
    SAPPER_COAT,
    BOMB,
    SAPPER_FACE,
    SAPPER_SKIN,
    FIRE_BLADE,
    ICON_AURA,
    ICON_FIRE_SWORD,
    COUNT,
};

constexpr int ATLAS_SIZE = 256;
constexpr int TILE_SIZE = 16;
constexpr int TILES_PER_ROW = ATLAS_SIZE / TILE_SIZE;

// A tile's corner in the atlas, in texture coordinates.
struct TileCoordinates {
    float u0;
    float v0;
    float u1;
    float v1;
};

inline TileCoordinates CoordinatesOf(Tile tile)
{
    int index = static_cast<int>(tile);
    float u0 = static_cast<float>(index % TILES_PER_ROW) / TILES_PER_ROW;
    float v0 = static_cast<float>(index / TILES_PER_ROW) / TILES_PER_ROW;
    return {u0, v0, u0 + 1.0f / TILES_PER_ROW, v0 + 1.0f / TILES_PER_ROW};
}

// The pixels the build of the pictures makes (on a worker thread), then turned into GL textures on the main thread.
struct TexturePixels {
    std::vector<uint32_t> atlas;  // ATLAS_SIZE squared, R G B A bytes in memory order
    std::vector<uint32_t> normals;  // the atlas's normal map: (0.5 + 0.5 n) in R G B, gloss in A
    std::vector<uint32_t> lava;   // 32 x 32
    std::vector<uint32_t> water;  // 32 x 32
    std::vector<uint32_t> dot;    // 64 x 64, white with a soft round alpha
};

struct Textures {
    GLuint atlas;
    GLuint normals;
    GLuint lava;
    GLuint water;
    GLuint dot;
};

// Paints every picture (no GL: safe on any thread).
void PaintTextures(TexturePixels &pixels);

// Makes the GL textures from the painted pixels (the GL thread).
[[nodiscard]] Textures UploadTextures(const TexturePixels &pixels);

}  // namespace brick_and_mortal
