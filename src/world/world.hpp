// A floor of the dungeon: its blocks, rooms, torches, baked light and the meshes made from them, built on a worker
// thread by GenerateWorld; and the questions the title asks it while playing (collision, line of sight, the way to the
// player).

#pragma once

#include "maths/maths.hpp"
#include "render/textures.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace brick_and_mortal {

constexpr int WORLD_SIZE = 96;     // cells along X and Z
constexpr int WORLD_HEIGHT = 6;    // layers: 0 is the floor, 1 to 3 the walls, 4 and 5 air above them
constexpr int WALL_HEIGHT = 3;
constexpr float FLOOR_TOP = 1.0f;  // the height characters stand at
constexpr int CHUNK_SIZE = 16;
constexpr int CHUNKS_PER_SIDE = WORLD_SIZE / CHUNK_SIZE;
constexpr int FLOOR_COUNT = 20;    // every fifth floor is a boss's arena; the twentieth's is the last
constexpr int BOSS_EVERY = 5;

// Which of the four regions a floor lies in (0 to 3): floors 1-5, 6-10, 11-15, 16-20, each ending in its boss's arena.
inline int RegionOf(int floorNumber)
{
    return (floorNumber - 1) / BOSS_EVERY;
}

enum class Block : uint8_t {
    AIR,
    STONE_FLOOR,
    COBBLE,
    MOSSY_COBBLE,
    PLANKS,
    DIRT,
    BRICK,
    MOSSY_BRICK,
    CRACKED_BRICK,
    DARK_BRICK,
    PILLAR,
    BOOKSHELF,
    CRATE,
    OBSIDIAN,
    BASALT,
    GOLD,
    GEM_CRYSTAL,
    LAVA,
    WATER,
    COUNT,
};

// One vertex of the world's meshes: 60 bytes, every attribute read in place by the NV2A.
struct WorldVertex {
    float x, y, z;
    float normalX, normalY, normalZ;
    float u, v;
    uint32_t color;  // baked light at half scale (the texture stage doubles it), alpha the ambient occlusion
    float tangentX, tangentY, tangentZ;  // the way the texture's u grows on the face (the bump map's frame)
    float blockX, blockY, blockZ;  // the centre of its block: a wall in the way fades block by block
};

constexpr int REGION_SIZE = 4;  // a chunk's index list runs region by region, 4 x 4 cells each
constexpr int REGIONS_PER_SIDE = CHUNK_SIZE / REGION_SIZE;

struct ChunkMesh {
    std::vector<WorldVertex> vertices;
    std::vector<uint16_t> indices;
    float minX, minZ, maxX, maxZ;
    // Where each region's triangles lie in indices (x + z * REGIONS_PER_SIDE): a pass that needs only a few cells
    // (the wall fade) draws only their regions.
    uint32_t regionStart[REGIONS_PER_SIDE * REGIONS_PER_SIDE] = {};
    uint32_t regionCount[REGIONS_PER_SIDE * REGIONS_PER_SIDE] = {};
};

struct Room {
    int x, z, width, depth;

    int CentreX() const
    {
        return x + width / 2;
    }

    int CentreZ() const
    {
        return z + depth / 2;
    }
};

struct Torch {
    Vector3 flame;  // where the flame burns
};

// A crack in a wall glowing with the Ember King's fire, brighter the deeper the floor.
struct EmberCrack {
    Vector3 position;  // on the wall's face
    Vector3 normal;    // out of the wall, into the floor's open space
    float length;      // how tall it runs
};

enum class EnemyKind : uint8_t {
    SHAMBLER,
    BONE_ARCHER,
    SLIME,
    SMALL_SLIME,
    BRUTE,
    WARDEN,        // the fifth floor's boss: slams, charges, dazes itself on walls, calls help
    SAPPER,        // a goblin carrying a bomb: rushes the hero, lights its fuse, bursts (the deeper floors only)
    BROOD_MOTHER,  // the tenth floor's boss: a giant slime that leaps and lands in shockwaves, spawning slimes
    BONE_LORD,     // the fifteenth floor's boss: a giant skeleton loosing fans of arrows and rings of bone, calling archers
    EMBER_KING,    // the twentieth floor's boss: lobs bombs, slams rings of fire, calls Sappers
};

inline bool IsBoss(EnemyKind kind)
{
    return kind == EnemyKind::WARDEN || kind == EnemyKind::BROOD_MOTHER || kind == EnemyKind::BONE_LORD || kind == EnemyKind::EMBER_KING;
}

inline bool IsBossFloor(int floorNumber)
{
    return floorNumber % BOSS_EVERY == 0;
}

// The boss whose arena a floor is (on boss floors).
inline EnemyKind BossOfFloor(int floorNumber)
{
    switch (floorNumber / BOSS_EVERY) {
    case 1:
        return EnemyKind::WARDEN;
    case 2:
        return EnemyKind::BROOD_MOTHER;
    case 3:
        return EnemyKind::BONE_LORD;
    default:
        return EnemyKind::EMBER_KING;
    }
}

struct Spawn {
    EnemyKind kind;
    Vector3 position;
    int room;
};

// What a chest holds: an upgrade by chance, or a set fire gift (the warden's hall has one of each).
enum class ChestGift : uint8_t {
    ANY,
    FIRE_SWORD,
    FIRE_ARROWS,
};

struct ChestPlacement {
    Vector3 position;
    float yaw;
    ChestGift gift;
};

// The look and name of a floor.
struct Theme {
    const char *name;
    Block floors[3];
    Block walls[3];
    Block wallTop;
    Block liquid;
    Vector3 torchColor;
    Vector3 ambient;
    Vector3 grade;  // the picture's tint for the floor, multiplied over the frame (each part 1 or less)
};

struct World {
    int floorNumber = 1;
    const Theme *theme = nullptr;
    std::vector<Block> blocks;      // x + z * WORLD_SIZE + y * WORLD_SIZE * WORLD_SIZE
    std::vector<float> light;       // three floats a cell, same order
    std::vector<uint8_t> blocked;   // a cell characters cannot enter (walls, lava, chests, props)
    std::vector<uint8_t> explored;  // seen by the player, for the map
    std::vector<uint8_t> open;      // a floor cell of a room or corridor (x + z * WORLD_SIZE)
    std::vector<int8_t> roomOf;     // the room of each cell, -1 for corridors and walls
    std::vector<Room> rooms;
    std::vector<Torch> torches;
    std::vector<EmberCrack> cracks;
    std::vector<Vector3> crystals;  // the glowing tops of the crystal columns
    std::vector<Spawn> spawns;
    std::vector<ChestPlacement> chests;
    Vector3 start{};
    Vector3 exit{};
    int startRoom = 0;
    int exitRoom = 0;
    bool bossFloor = false;

    // The meshes, made with the world (on the worker), uploaded by the renderer.
    std::array<ChunkMesh, CHUNKS_PER_SIDE * CHUNKS_PER_SIDE> chunks;
    ChunkMesh lava;
    ChunkMesh water;
};

const Theme &ThemeOf(int floorNumber);

// The centre of the wall block a torch hangs on (so it fades with its wall).
Vector3 TorchWall(const Torch &torch);

// Makes a floor: rooms and corridors, decoration, torches, light, the meshes, the enemies' and chests' places.
void GenerateWorld(World &world, int floorNumber, uint32_t seed);

Block BlockAt(const World &world, int x, int y, int z);

// Whether a character may stand in the cell holding (x, z).
bool IsBlockedAt(const World &world, float x, float z);
bool IsBlockedCell(const World &world, int x, int z);
bool IsWaterAt(const World &world, float x, float z);
bool IsLavaCell(const World &world, int x, int z);

// Moves a circle of radius at position by (dx, dz), sliding along walls. Returns whether a wall stopped it.
bool MoveCircle(const World &world, Vector3 &position, float radius, float dx, float dz);

// Whether nothing blocks the straight line between two points (walls block it, lava and water do not).
bool HasLineOfSight(const World &world, Vector3 from, Vector3 to);

// The baked light at a point, in the same units as the vertices (before the texture stage doubles it).
Vector3 LightAt(const World &world, Vector3 position);

// The way to the player: a breadth-first distance from the player's cell over walkable cells.
struct FlowField {
    std::vector<uint16_t> distance;
    int targetX = -1;
    int targetZ = -1;
};

void UpdateFlowField(const World &world, FlowField &field, Vector3 target);

// The direction (unit, on XZ) that leads from position towards the field's target; zero when there is no way.
Vector3 FlowDirection(const World &world, const FlowField &field, Vector3 position);

// The room the point is in, or -1 in a corridor.
int RoomAt(const World &world, Vector3 position);

// Marks the cells within radius of position as explored.
void Explore(World &world, Vector3 position, int radius);

}  // namespace brick_and_mortal
