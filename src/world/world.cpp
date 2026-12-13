// Generates a floor (rooms joined by corridors, or the warden's arena), decorates it by its theme, bakes coloured light
// from torches, lava and crystals into the cells, and meshes the blocks chunk by chunk with smooth light and ambient
// occlusion at each vertex.

#include "world/world.hpp"

#include <algorithm>

namespace brick_and_mortal {

namespace {

constexpr int CELLS = WORLD_SIZE * WORLD_SIZE;
constexpr int VOLUME = CELLS * WORLD_HEIGHT;
constexpr float LIQUID_SURFACE = 0.82f;

struct BlockInfo {
    Tile top;
    Tile side;
    bool opaque;
    bool emissive;
};

constexpr BlockInfo BLOCK_INFO[static_cast<int>(Block::COUNT)] = {
    {Tile::WHITE, Tile::WHITE, false, false},                    // AIR
    {Tile::STONE_FLOOR, Tile::STONE_FLOOR, true, false},         // STONE_FLOOR
    {Tile::COBBLE, Tile::COBBLE, true, false},                   // COBBLE
    {Tile::MOSSY_COBBLE, Tile::MOSSY_COBBLE, true, false},       // MOSSY_COBBLE
    {Tile::PLANKS, Tile::PLANKS, true, false},                   // PLANKS
    {Tile::DIRT, Tile::DIRT, true, false},                       // DIRT
    {Tile::COBBLE, Tile::BRICK, true, false},                    // BRICK
    {Tile::MOSSY_COBBLE, Tile::MOSSY_BRICK, true, false},        // MOSSY_BRICK
    {Tile::COBBLE, Tile::CRACKED_BRICK, true, false},            // CRACKED_BRICK
    {Tile::BASALT, Tile::DARK_BRICK, true, false},               // DARK_BRICK
    {Tile::PILLAR_TOP, Tile::PILLAR_SIDE, true, false},          // PILLAR
    {Tile::PLANKS, Tile::BOOKSHELF, true, false},                // BOOKSHELF
    {Tile::CRATE_TOP, Tile::CRATE_SIDE, true, false},            // CRATE
    {Tile::OBSIDIAN, Tile::OBSIDIAN, true, false},               // OBSIDIAN
    {Tile::BASALT, Tile::BASALT, true, false},                   // BASALT
    {Tile::GOLD_TRIM, Tile::GOLD_TRIM, true, false},             // GOLD
    {Tile::GEM_BLOCK, Tile::GEM_BLOCK, true, true},              // GEM_CRYSTAL
    {Tile::WHITE, Tile::WHITE, false, true},                     // LAVA
    {Tile::WHITE, Tile::WHITE, false, false},                    // WATER
};

// The four regions' floors, one look each (the four floors before each boss).
constexpr Theme REGION_THEMES[4] = {
    // Abandoned city ruins: worn paving, old brick, flooded cellars.
    {"THE FALLEN FOUNDATIONS", {Block::STONE_FLOOR, Block::COBBLE, Block::STONE_FLOOR}, {Block::BRICK, Block::CRACKED_BRICK, Block::COBBLE},
     Block::COBBLE, Block::WATER, {1.0f, 0.72f, 0.45f}, {0.2f, 0.2f, 0.26f}, {1.0f, 0.94f, 0.84f}},
    // An overgrown underground world: moss, earth and standing water.
    {"THE SUNKEN GARDENS", {Block::MOSSY_COBBLE, Block::DIRT, Block::MOSSY_COBBLE}, {Block::MOSSY_BRICK, Block::MOSSY_COBBLE, Block::MOSSY_BRICK},
     Block::MOSSY_COBBLE, Block::WATER, {0.9f, 0.85f, 0.5f}, {0.15f, 0.22f, 0.18f}, {0.88f, 1.0f, 0.86f}},
    // An ancient underground cemetery: old stone, cold light.
    {"THE FORGOTTEN KINGDOM", {Block::STONE_FLOOR, Block::DIRT, Block::COBBLE}, {Block::CRACKED_BRICK, Block::DARK_BRICK, Block::BRICK},
     Block::DARK_BRICK, Block::WATER, {0.7f, 0.8f, 1.0f}, {0.17f, 0.18f, 0.27f}, {0.85f, 0.9f, 1.0f}},
    // Lava-filled ancient forges.
    {"THE MOLTEN DEPTHS", {Block::BASALT, Block::COBBLE, Block::BASALT}, {Block::DARK_BRICK, Block::BASALT, Block::DARK_BRICK},
     Block::BASALT, Block::LAVA, {1.0f, 0.6f, 0.35f}, {0.22f, 0.15f, 0.15f}, {1.0f, 0.86f, 0.76f}},
};

// The bosses' arenas, one each.
constexpr Theme BOSS_THEMES[4] = {
    // A stone fortress.
    {"THE WARDEN'S KEEP", {Block::COBBLE, Block::STONE_FLOOR, Block::COBBLE}, {Block::BRICK, Block::PILLAR, Block::BRICK},
     Block::COBBLE, Block::WATER, {1.0f, 0.75f, 0.5f}, {0.2f, 0.2f, 0.24f}, {0.95f, 0.93f, 0.9f}},
    // An egg-covered slime lair.
    {"THE BROOD NEST", {Block::MOSSY_COBBLE, Block::DIRT, Block::MOSSY_COBBLE}, {Block::MOSSY_BRICK, Block::MOSSY_COBBLE, Block::MOSSY_BRICK},
     Block::MOSSY_COBBLE, Block::WATER, {0.7f, 1.0f, 0.5f}, {0.15f, 0.22f, 0.14f}, {0.86f, 1.0f, 0.82f}},
    // The skeleton king's fortress.
    {"THE BONE THRONE", {Block::STONE_FLOOR, Block::COBBLE, Block::STONE_FLOOR}, {Block::CRACKED_BRICK, Block::DARK_BRICK, Block::CRACKED_BRICK},
     Block::COBBLE, Block::WATER, {0.65f, 0.78f, 1.0f}, {0.18f, 0.2f, 0.28f}, {0.84f, 0.9f, 1.0f}},
    // The final volcanic arena.
    {"THE EMBER KING'S CITADEL", {Block::BASALT, Block::OBSIDIAN, Block::BASALT}, {Block::DARK_BRICK, Block::BASALT, Block::DARK_BRICK},
     Block::BASALT, Block::LAVA, {1.0f, 0.5f, 0.25f}, {0.26f, 0.13f, 0.1f}, {1.0f, 0.8f, 0.7f}},
};

int CellIndex(int x, int z)
{
    return x + z * WORLD_SIZE;
}

int VolumeIndex(int x, int y, int z)
{
    return x + z * WORLD_SIZE + y * CELLS;
}

bool InsideMap(int x, int z)
{
    return x >= 0 && z >= 0 && x < WORLD_SIZE && z < WORLD_SIZE;
}

void SetBlock(World &world, int x, int y, int z, Block block)
{
    if (InsideMap(x, z) && y >= 0 && y < WORLD_HEIGHT)
        world.blocks[static_cast<size_t>(VolumeIndex(x, y, z))] = block;
}

bool IsOpaque(const World &world, int x, int y, int z)
{
    return BLOCK_INFO[static_cast<int>(BlockAt(world, x, y, z))].opaque;
}

bool IsLiquid(Block block)
{
    return block == Block::LAVA || block == Block::WATER;
}

// --- Layout

bool Overlaps(const Room &a, const Room &b, int margin)
{
    return a.x - margin < b.x + b.width && b.x - margin < a.x + a.width && a.z - margin < b.z + b.depth && b.z - margin < a.z + a.depth;
}

void CarveRect(World &world, int x0, int z0, int x1, int z1, int room)
{
    for (int z = std::min(z0, z1); z <= std::max(z0, z1); z++) {
        for (int x = std::min(x0, x1); x <= std::max(x0, x1); x++) {
            if (x < 2 || z < 2 || x >= WORLD_SIZE - 2 || z >= WORLD_SIZE - 2)
                continue;
            int cell = CellIndex(x, z);
            world.open[static_cast<size_t>(cell)] = 1;
            if (room >= 0 || world.roomOf[static_cast<size_t>(cell)] < 0)
                world.roomOf[static_cast<size_t>(cell)] = static_cast<int8_t>(room);
        }
    }
}

// A corridor three cells wide from one room's centre to another's, bent once.
void CarveCorridor(World &world, Random &random, const Room &from, const Room &to)
{
    int ax = from.CentreX();
    int az = from.CentreZ();
    int bx = to.CentreX();
    int bz = to.CentreZ();
    if (random.Chance(0.5f)) {
        CarveRect(world, ax, az - 1, bx, az + 1, -1);
        CarveRect(world, bx - 1, az, bx + 1, bz, -1);
    } else {
        CarveRect(world, ax - 1, az, ax + 1, bz, -1);
        CarveRect(world, ax, bz - 1, bx, bz + 1, -1);
    }
}

void LayOutRooms(World &world, Random &random)
{
    int wanted = 10 + std::min(world.floorNumber, 4);
    for (int attempt = 0; attempt < 600 && static_cast<int>(world.rooms.size()) < wanted; attempt++) {
        Room room{0, 0, random.Range(8, 14), random.Range(8, 14)};
        room.x = random.Range(4, WORLD_SIZE - 4 - room.width);
        room.z = random.Range(4, WORLD_SIZE - 4 - room.depth);
        bool fits = true;
        for (const Room &other : world.rooms)
            fits = fits && !Overlaps(room, other, 4);
        if (fits)
            world.rooms.push_back(room);
    }
    for (size_t index = 0; index < world.rooms.size(); index++) {
        const Room &room = world.rooms[index];
        CarveRect(world, room.x, room.z, room.x + room.width - 1, room.z + room.depth - 1, static_cast<int>(index));
    }
    // A spanning tree by nearest joins (Prim), then a few loops.
    size_t count = world.rooms.size();
    std::vector<uint8_t> joined(count, 0);
    joined[0] = 1;
    for (size_t step = 1; step < count; step++) {
        int bestFrom = -1;
        int bestTo = -1;
        int bestDistance = 1 << 30;
        for (size_t a = 0; a < count; a++) {
            if (!joined[a])
                continue;
            for (size_t b = 0; b < count; b++) {
                if (joined[b])
                    continue;
                int dx = world.rooms[a].CentreX() - world.rooms[b].CentreX();
                int dz = world.rooms[a].CentreZ() - world.rooms[b].CentreZ();
                int distance = dx * dx + dz * dz;
                if (distance < bestDistance) {
                    bestDistance = distance;
                    bestFrom = static_cast<int>(a);
                    bestTo = static_cast<int>(b);
                }
            }
        }
        joined[static_cast<size_t>(bestTo)] = 1;
        CarveCorridor(world, random, world.rooms[static_cast<size_t>(bestFrom)], world.rooms[static_cast<size_t>(bestTo)]);
    }
    for (int loop = 0; loop < 3; loop++) {
        int a = random.Range(0, static_cast<int>(count) - 1);
        int b = random.Range(0, static_cast<int>(count) - 1);
        int dx = world.rooms[static_cast<size_t>(a)].CentreX() - world.rooms[static_cast<size_t>(b)].CentreX();
        int dz = world.rooms[static_cast<size_t>(a)].CentreZ() - world.rooms[static_cast<size_t>(b)].CentreZ();
        if (a != b && dx * dx + dz * dz < 36 * 36)
            CarveCorridor(world, random, world.rooms[static_cast<size_t>(a)], world.rooms[static_cast<size_t>(b)]);
    }
}

// The warden's floor: a round arena, a small hall to the south, a corridor between.
void LayOutArena(World &world)
{
    constexpr int CENTRE_X = 48;
    constexpr int CENTRE_Z = 42;
    constexpr int RADIUS = 13;
    world.rooms.push_back({44, 70, 9, 9});
    world.rooms.push_back({CENTRE_X - RADIUS, CENTRE_Z - RADIUS, RADIUS * 2 + 1, RADIUS * 2 + 1});
    CarveRect(world, 44, 70, 52, 78, 0);
    for (int z = -RADIUS; z <= RADIUS; z++) {
        for (int x = -RADIUS; x <= RADIUS; x++) {
            if (x * x + z * z <= RADIUS * RADIUS + 4)
                CarveRect(world, CENTRE_X + x, CENTRE_Z + z, CENTRE_X + x, CENTRE_Z + z, 1);
        }
    }
    CarveRect(world, 47, CENTRE_Z + RADIUS, 49, 70, -1);
}

// --- Blocks

Block PickFloor(const World &world, int x, int z)
{
    float patch = Hash3(x / 3, z / 3, world.floorNumber * 13);
    float fine = Hash3(x, z, world.floorNumber * 17);
    if (patch > 0.75f)
        return world.theme->floors[1];
    if (fine > 0.9f)
        return world.theme->floors[2];
    return world.theme->floors[0];
}

Block PickWall(const World &world, int x, int y, int z)
{
    float value = Hash3(x, y, z + world.floorNumber * 101);
    float patch = Hash3(x / 4, 7, z / 4 + world.floorNumber * 5);
    if (value > 0.93f)
        return world.theme->walls[2];
    if (patch > 0.7f || value > 0.8f)
        return world.theme->walls[1];
    return world.theme->walls[0];
}

void BuildBlocks(World &world)
{
    for (int z = 0; z < WORLD_SIZE; z++) {
        for (int x = 0; x < WORLD_SIZE; x++) {
            if (world.open[static_cast<size_t>(CellIndex(x, z))]) {
                SetBlock(world, x, 0, z, PickFloor(world, x, z));
                continue;
            }
            bool nearOpen = false;
            for (int dz = -2; dz <= 2 && !nearOpen; dz++) {
                for (int dx = -2; dx <= 2 && !nearOpen; dx++)
                    nearOpen = InsideMap(x + dx, z + dz) && world.open[static_cast<size_t>(CellIndex(x + dx, z + dz))];
            }
            if (!nearOpen)
                continue;
            SetBlock(world, x, 0, z, PickFloor(world, x, z));
            for (int y = 1; y < WALL_HEIGHT; y++)
                SetBlock(world, x, y, z, PickWall(world, x, y, z));
            SetBlock(world, x, WALL_HEIGHT, z, world.theme->wallTop);
            world.blocked[static_cast<size_t>(CellIndex(x, z))] = 1;
        }
    }
}

void PlaceColumn(World &world, int x, int z, Block block, int height)
{
    for (int y = 1; y <= height; y++)
        SetBlock(world, x, y, z, block);
    world.blocked[static_cast<size_t>(CellIndex(x, z))] = 1;
}

// Whether a cell on a room's edge is safe to fill: it and its neighbours along the wall face no corridor.
bool IsQuietEdge(const World &world, const Room &room, int x, int z)
{
    for (int dz = -1; dz <= 1; dz++) {
        for (int dx = -1; dx <= 1; dx++) {
            int nx = x + dx;
            int nz = z + dz;
            bool insideRoom = nx >= room.x && nx < room.x + room.width && nz >= room.z && nz < room.z + room.depth;
            if (!insideRoom && InsideMap(nx, nz) && world.open[static_cast<size_t>(CellIndex(nx, nz))])
                return false;
        }
    }
    return true;
}

void DecorateRoom(World &world, Random &random, int roomIndex, bool keepCentre)
{
    const Room &room = world.rooms[static_cast<size_t>(roomIndex)];
    int region = RegionOf(world.floorNumber);
    int feature = random.Range(0, 5);
    // The city ruins keep their old shelves; the cemetery its crates of the dead.
    if (feature == 3 && region != 0)
        feature = 4;
    bool large = room.width >= 10 && room.depth >= 10;
    if ((feature == 1 || (feature == 2 && keepCentre)) && room.width >= 9 && room.depth >= 9) {
        Block pillar = region == 3 ? Block::OBSIDIAN : Block::PILLAR;
        PlaceColumn(world, room.x + 2, room.z + 2, pillar, WALL_HEIGHT);
        PlaceColumn(world, room.x + room.width - 3, room.z + 2, pillar, WALL_HEIGHT);
        PlaceColumn(world, room.x + 2, room.z + room.depth - 3, pillar, WALL_HEIGHT);
        PlaceColumn(world, room.x + room.width - 3, room.z + room.depth - 3, pillar, WALL_HEIGHT);
    } else if (feature == 2 && large) {
        Block liquid = world.theme->liquid;
        bool bridgeAlongX = room.width >= room.depth;
        for (int z = room.z + 3; z < room.z + room.depth - 3; z++) {
            for (int x = room.x + 3; x < room.x + room.width - 3; x++) {
                bool bridge = liquid == Block::LAVA && (bridgeAlongX ? z == room.CentreZ() : x == room.CentreX());
                if (bridge) {
                    SetBlock(world, x, 0, z, Block::PLANKS);
                    continue;
                }
                SetBlock(world, x, 0, z, liquid);
                if (liquid == Block::LAVA)
                    world.blocked[static_cast<size_t>(CellIndex(x, z))] = 1;
            }
        }
    }
    if (feature == 3 || feature == 4) {
        // Shelves or crates along the quiet stretches of the walls.
        for (int z = room.z; z < room.z + room.depth; z++) {
            for (int x = room.x; x < room.x + room.width; x++) {
                bool edge = x == room.x || z == room.z || x == room.x + room.width - 1 || z == room.z + room.depth - 1;
                if (!edge || !IsQuietEdge(world, room, x, z) || world.blocked[static_cast<size_t>(CellIndex(x, z))])
                    continue;
                if (feature == 3 && Hash3(x, z, 3) > 0.25f)
                    PlaceColumn(world, x, z, Block::BOOKSHELF, 2);
                else if (feature == 4 && Hash3(x, z, 4) > 0.72f)
                    PlaceColumn(world, x, z, Block::CRATE, Hash3(x, z, 5) > 0.6f ? 2 : 1);
            }
        }
    }
    if (feature == 5 || (region >= 1 && random.Chance(0.3f))) {
        int corners[4][2] = {{room.x + 1, room.z + 1}, {room.x + room.width - 2, room.z + 1}, {room.x + 1, room.z + room.depth - 2},
                             {room.x + room.width - 2, room.z + room.depth - 2}};
        for (auto &corner : corners) {
            if (random.Chance(0.6f) && IsQuietEdge(world, room, corner[0], corner[1]))
                PlaceColumn(world, corner[0], corner[1], Block::GEM_CRYSTAL, random.Range(1, 2));
        }
    }
}

// Torches on the walls of rooms and, sparser, of corridors: no two closer than the spacing.
void PlaceTorches(World &world)
{
    constexpr int DIRECTIONS[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (int z = 1; z < WORLD_SIZE - 1; z++) {
        for (int x = 1; x < WORLD_SIZE - 1; x++) {
            int cell = CellIndex(x, z);
            if (!world.open[static_cast<size_t>(cell)] || world.blocked[static_cast<size_t>(cell)])
                continue;
            bool corridor = world.roomOf[static_cast<size_t>(cell)] < 0;
            if (Hash3(x, z, 91 + world.floorNumber) > (corridor ? 0.12f : 0.4f))
                continue;
            for (const auto &direction : DIRECTIONS) {
                int wallX = x + direction[0];
                int wallZ = z + direction[1];
                if (world.open[static_cast<size_t>(CellIndex(wallX, wallZ))] || !IsOpaque(world, wallX, 2, wallZ))
                    continue;
                Vector3 flame{static_cast<float>(x) + 0.5f + static_cast<float>(direction[0]) * 0.32f, 2.55f,
                              static_cast<float>(z) + 0.5f + static_cast<float>(direction[1]) * 0.32f};
                float spacing = corridor ? 9.0f : 5.0f;
                bool crowded = false;
                for (const Torch &torch : world.torches)
                    crowded = crowded || DistanceXZ(torch.flame, flame) < spacing;
                if (!crowded)
                    world.torches.push_back({flame});
                break;
            }
        }
    }
}

// Cracks glowing with the Ember King's fire in the walls: a few near the top of the city, many in the depths.
void PlaceCracks(World &world)
{
    constexpr int DIRECTIONS[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    float chance = 0.015f + 0.006f * static_cast<float>(world.floorNumber);
    for (int z = 1; z < WORLD_SIZE - 1; z++) {
        for (int x = 1; x < WORLD_SIZE - 1; x++) {
            int cell = CellIndex(x, z);
            if (!world.open[static_cast<size_t>(cell)] || world.blocked[static_cast<size_t>(cell)])
                continue;
            if (Hash3(x, z, 177 + world.floorNumber) > chance)
                continue;
            for (const auto &direction : DIRECTIONS) {
                int wallX = x + direction[0];
                int wallZ = z + direction[1];
                if (world.open[static_cast<size_t>(CellIndex(wallX, wallZ))] || !IsOpaque(world, wallX, 1, wallZ) || !IsOpaque(world, wallX, 2, wallZ))
                    continue;
                // On the wall's face, at chest height or above, running up.
                float height = 1.4f + Hash3(x, z, 5) * 1.0f;
                Vector3 position{static_cast<float>(x) + 0.5f + static_cast<float>(direction[0]) * 0.49f, height,
                                 static_cast<float>(z) + 0.5f + static_cast<float>(direction[1]) * 0.49f};
                Vector3 normal{static_cast<float>(-direction[0]), 0.0f, static_cast<float>(-direction[1])};
                world.cracks.push_back({position, normal, 0.6f + Hash3(x, z, 6) * 0.8f});
                break;
            }
        }
    }
}

// --- Light

struct LightSource {
    int x, y, z;
    Vector3 color;
    float radius;
};

// Spreads one light through the open cells it can reach, fading with the straight distance.
void SpreadLight(World &world, const LightSource &source, std::vector<uint32_t> &visited, uint32_t stamp, std::vector<int> &queue)
{
    queue.clear();
    int start = VolumeIndex(source.x, source.y, source.z);
    queue.push_back(start);
    visited[static_cast<size_t>(start)] = stamp;
    int maxSteps = static_cast<int>(source.radius * 1.4f);
    for (size_t head = 0; head < queue.size(); head++) {
        int index = queue[head];
        int y = index / CELLS;
        int z = (index % CELLS) / WORLD_SIZE;
        int x = index % WORLD_SIZE;
        float dx = static_cast<float>(x - source.x);
        float dy = static_cast<float>(y - source.y);
        float dz = static_cast<float>(z - source.z);
        float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        float fade = 1.0f - distance / source.radius;
        if (fade > 0.0f) {
            fade *= fade;
            float *cell = &world.light[static_cast<size_t>(index) * 3];
            cell[0] += source.color.x * fade;
            cell[1] += source.color.y * fade;
            cell[2] += source.color.z * fade;
        }
        int steps = std::abs(x - source.x) + std::abs(y - source.y) + std::abs(z - source.z);
        if (steps >= maxSteps || fade <= 0.0f)
            continue;
        const int neighbours[6][3] = {{x + 1, y, z}, {x - 1, y, z}, {x, y + 1, z}, {x, y - 1, z}, {x, y, z + 1}, {x, y, z - 1}};
        for (const auto &next : neighbours) {
            if (!InsideMap(next[0], next[2]) || next[1] < 0 || next[1] >= WORLD_HEIGHT)
                continue;
            int nextIndex = VolumeIndex(next[0], next[1], next[2]);
            if (visited[static_cast<size_t>(nextIndex)] == stamp || IsOpaque(world, next[0], next[1], next[2]))
                continue;
            visited[static_cast<size_t>(nextIndex)] = stamp;
            queue.push_back(nextIndex);
        }
    }
}

void BakeLight(World &world)
{
    const Vector3 ambient = world.theme->ambient;
    world.light.assign(static_cast<size_t>(VOLUME) * 3, 0.0f);
    for (int index = 0; index < VOLUME; index++) {
        world.light[static_cast<size_t>(index) * 3] = ambient.x;
        world.light[static_cast<size_t>(index) * 3 + 1] = ambient.y;
        world.light[static_cast<size_t>(index) * 3 + 2] = ambient.z;
    }
    std::vector<LightSource> sources;
    for (const Torch &torch : world.torches) {
        sources.push_back({static_cast<int>(torch.flame.x), 2, static_cast<int>(torch.flame.z), world.theme->torchColor * 1.3f, 9.0f});
    }
    for (int z = 0; z < WORLD_SIZE; z++) {
        for (int x = 0; x < WORLD_SIZE; x++) {
            Block floor = BlockAt(world, x, 0, z);
            if (floor == Block::LAVA && (x + z) % 2 == 0)
                sources.push_back({x, 1, z, {0.55f, 0.20f, 0.04f}, 5.0f});
            for (int y = 1; y <= WALL_HEIGHT; y++) {
                if (BlockAt(world, x, y, z) != Block::GEM_CRYSTAL || BlockAt(world, x, y + 1, z) == Block::GEM_CRYSTAL)
                    continue;
                world.crystals.push_back({static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.6f, static_cast<float>(z) + 0.5f});
                // The crystal's light starts in the open cell beside it.
                for (int direction = 0; direction < 4; direction++) {
                    int nx = x + (direction == 0 ? 1 : (direction == 1 ? -1 : 0));
                    int nz = z + (direction == 2 ? 1 : (direction == 3 ? -1 : 0));
                    if (InsideMap(nx, nz) && world.open[static_cast<size_t>(CellIndex(nx, nz))] && !IsOpaque(world, nx, y, nz)) {
                        sources.push_back({nx, y, nz, {0.15f, 0.7f, 0.6f}, 6.0f});
                        break;
                    }
                }
            }
        }
    }
    sources.push_back({static_cast<int>(world.exit.x), 1, static_cast<int>(world.exit.z), {0.6f, 0.25f, 1.0f}, 8.0f});
    std::vector<uint32_t> visited(static_cast<size_t>(VOLUME), 0);
    std::vector<int> queue;
    queue.reserve(4096);
    uint32_t stamp = 0;
    for (const LightSource &source : sources) {
        if (IsOpaque(world, source.x, source.y, source.z))
            continue;
        SpreadLight(world, source, visited, ++stamp, queue);
    }
}

Vector3 CellLight(const World &world, int x, int y, int z)
{
    if (!InsideMap(x, z) || y < 0 || y >= WORLD_HEIGHT)
        return world.theme->ambient;
    const float *cell = &world.light[static_cast<size_t>(VolumeIndex(x, y, z)) * 3];
    return {cell[0], cell[1], cell[2]};
}

// --- Meshing

struct Axis {
    int x, y, z;
};

struct FaceDirection {
    Axis normal;
    Axis right;
    Axis up;
    float shade;
};

// Each face's outward normal and the right and up axes a viewer facing it sees (right x up = normal: counter-clockwise).
// The camera looks from +X +Z, so those sides are lit a little more than the far ones it never sees.
constexpr FaceDirection FACES[6] = {
    {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}, 0.80f},  {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}, 0.60f}, {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}, 1.0f},
    {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}, 0.45f}, {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}, 0.68f},  {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}, 0.55f},
};

constexpr float AO_LEVELS[4] = {0.42f, 0.62f, 0.82f, 1.0f};

void AppendQuad(ChunkMesh &mesh, const WorldVertex corners[4], bool flip)
{
    uint16_t base = static_cast<uint16_t>(mesh.vertices.size());
    for (int corner = 0; corner < 4; corner++)
        mesh.vertices.push_back(corners[corner]);
    if (flip) {
        const uint16_t order[6] = {1, 2, 3, 1, 3, 0};
        for (uint16_t offset : order)
            mesh.indices.push_back(static_cast<uint16_t>(base + offset));
    } else {
        const uint16_t order[6] = {0, 1, 2, 0, 2, 3};
        for (uint16_t offset : order)
            mesh.indices.push_back(static_cast<uint16_t>(base + offset));
    }
}

void EmitBlockFace(const World &world, ChunkMesh &mesh, int x, int y, int z, const FaceDirection &face, Tile tile, bool emissive, float shadeScale)
{
    const Axis &n = face.normal;
    const Axis &r = face.right;
    const Axis &u = face.up;
    int frontX = x + n.x;
    int frontY = y + n.y;
    int frontZ = z + n.z;
    TileCoordinates tc = CoordinatesOf(tile);
    // The corners in order bottom-left, bottom-right, top-right, top-left as (right, up) signs.
    const int signs[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    const float uvs[4][2] = {{tc.u0, tc.v1}, {tc.u1, tc.v1}, {tc.u1, tc.v0}, {tc.u0, tc.v0}};
    WorldVertex corners[4];
    int occlusion[4];
    float centreX = static_cast<float>(x) + 0.5f + 0.5f * static_cast<float>(n.x);
    float centreY = static_cast<float>(y) + 0.5f + 0.5f * static_cast<float>(n.y);
    float centreZ = static_cast<float>(z) + 0.5f + 0.5f * static_cast<float>(n.z);
    for (int corner = 0; corner < 4; corner++) {
        int sr = signs[corner][0];
        int su = signs[corner][1];
        bool side1 = IsOpaque(world, frontX + r.x * sr, frontY + r.y * sr, frontZ + r.z * sr);
        bool side2 = IsOpaque(world, frontX + u.x * su, frontY + u.y * su, frontZ + u.z * su);
        bool diagonal = IsOpaque(world, frontX + r.x * sr + u.x * su, frontY + r.y * sr + u.y * su, frontZ + r.z * sr + u.z * su);
        int level = (side1 && side2) ? 0 : 3 - static_cast<int>(side1) - static_cast<int>(side2) - static_cast<int>(diagonal);
        occlusion[corner] = level;
        // Smooth light: the mean of the open cells meeting at this corner in front of the face.
        Vector3 sum = CellLight(world, frontX, frontY, frontZ);
        float weight = 1.0f;
        if (!side1) {
            sum += CellLight(world, frontX + r.x * sr, frontY + r.y * sr, frontZ + r.z * sr);
            weight += 1.0f;
        }
        if (!side2) {
            sum += CellLight(world, frontX + u.x * su, frontY + u.y * su, frontZ + u.z * su);
            weight += 1.0f;
        }
        if (!diagonal && !(side1 && side2)) {
            sum += CellLight(world, frontX + r.x * sr + u.x * su, frontY + r.y * sr + u.y * su, frontZ + r.z * sr + u.z * su);
            weight += 1.0f;
        }
        Vector3 light = sum / weight;
        float ao = AO_LEVELS[level];
        float scale = 0.5f * face.shade * shadeScale * ao;
        WorldVertex &vertex = corners[corner];
        vertex.x = centreX + 0.5f * static_cast<float>(r.x * sr + u.x * su);
        vertex.y = centreY + 0.5f * static_cast<float>(r.y * sr + u.y * su);
        vertex.z = centreZ + 0.5f * static_cast<float>(r.z * sr + u.z * su);
        vertex.normalX = static_cast<float>(n.x);
        vertex.normalY = static_cast<float>(n.y);
        vertex.normalZ = static_cast<float>(n.z);
        vertex.u = uvs[corner][0];
        vertex.v = uvs[corner][1];
        vertex.color = emissive ? PackColor(0.55f, 0.55f, 0.55f, 0.3f) : PackColor(light.x * scale, light.y * scale, light.z * scale, ao);
        vertex.tangentX = static_cast<float>(r.x);
        vertex.tangentY = static_cast<float>(r.y);
        vertex.tangentZ = static_cast<float>(r.z);
        vertex.blockX = static_cast<float>(x) + 0.5f;
        vertex.blockY = static_cast<float>(y) + 0.5f;
        vertex.blockZ = static_cast<float>(z) + 0.5f;
    }
    AppendQuad(mesh, corners, occlusion[0] + occlusion[2] < occlusion[1] + occlusion[3]);
}

// A small box (torches) into a mesh, its colour fixed, belonging to the block centred at block.
void EmitBox(ChunkMesh &mesh, Vector3 low, Vector3 high, Tile tile, uint32_t color, Vector3 block)
{
    TileCoordinates tc = CoordinatesOf(tile);
    for (const FaceDirection &face : FACES) {
        if (face.normal.y < 0 || face.normal.x < 0 || face.normal.z < 0)
            continue;
        const int signs[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        const float uvs[4][2] = {{tc.u0, tc.v1}, {tc.u1, tc.v1}, {tc.u1, tc.v0}, {tc.u0, tc.v0}};
        Vector3 centre = (low + high) * 0.5f;
        Vector3 half = (high - low) * 0.5f;
        WorldVertex corners[4];
        for (int corner = 0; corner < 4; corner++) {
            float sr = static_cast<float>(signs[corner][0]);
            float su = static_cast<float>(signs[corner][1]);
            WorldVertex &vertex = corners[corner];
            vertex.x = centre.x + half.x * (static_cast<float>(face.normal.x) + sr * static_cast<float>(face.right.x) + su * static_cast<float>(face.up.x));
            vertex.y = centre.y + half.y * (static_cast<float>(face.normal.y) + sr * static_cast<float>(face.right.y) + su * static_cast<float>(face.up.y));
            vertex.z = centre.z + half.z * (static_cast<float>(face.normal.z) + sr * static_cast<float>(face.right.z) + su * static_cast<float>(face.up.z));
            vertex.normalX = static_cast<float>(face.normal.x);
            vertex.normalY = static_cast<float>(face.normal.y);
            vertex.normalZ = static_cast<float>(face.normal.z);
            vertex.u = uvs[corner][0];
            vertex.v = uvs[corner][1];
            vertex.color = color;
            vertex.tangentX = static_cast<float>(face.right.x);
            vertex.tangentY = static_cast<float>(face.right.y);
            vertex.tangentZ = static_cast<float>(face.right.z);
            vertex.blockX = block.x;
            vertex.blockY = block.y;
            vertex.blockZ = block.z;
        }
        AppendQuad(mesh, corners, false);
    }
}

// Meshes one block's visible faces.
void MeshBlock(const World &world, ChunkMesh &mesh, int x, int y, int z)
{
    Block block = BlockAt(world, x, y, z);
    const BlockInfo &info = BLOCK_INFO[static_cast<int>(block)];
    if (!info.opaque)
        return;
    for (const FaceDirection &face : FACES) {
        // The camera always looks from +X +Z and down (the title's sways only between): faces turned
        // -X, -Z or down are never seen, so they are never sent.
        if (face.normal.y < 0 || face.normal.x < 0 || face.normal.z < 0)
            continue;
        int nx = x + face.normal.x;
        int ny = y + face.normal.y;
        int nz = z + face.normal.z;
        if (!InsideMap(nx, nz) || IsOpaque(world, nx, ny, nz))
            continue;
        // The tops of the walls are drawn darker, so the floor reads as the place to walk.
        float shade = face.normal.y > 0 && y >= WALL_HEIGHT ? 0.55f : 1.0f;
        EmitBlockFace(world, mesh, x, y, z, face, face.normal.y > 0 ? info.top : info.side, info.emissive, shade);
    }
}

void MeshChunk(World &world, int chunkX, int chunkZ)
{
    ChunkMesh &mesh = world.chunks[static_cast<size_t>(chunkX + chunkZ * CHUNKS_PER_SIDE)];
    mesh.vertices.clear();
    mesh.indices.clear();
    mesh.minX = static_cast<float>(chunkX * CHUNK_SIZE);
    mesh.minZ = static_cast<float>(chunkZ * CHUNK_SIZE);
    mesh.maxX = mesh.minX + CHUNK_SIZE;
    mesh.maxZ = mesh.minZ + CHUNK_SIZE;
    // Region by region, so each region's triangles are one run of the index list; its torches with it.
    for (int region = 0; region < REGIONS_PER_SIDE * REGIONS_PER_SIDE; region++) {
        mesh.regionStart[region] = static_cast<uint32_t>(mesh.indices.size());
        int lowX = chunkX * CHUNK_SIZE + (region % REGIONS_PER_SIDE) * REGION_SIZE;
        int lowZ = chunkZ * CHUNK_SIZE + (region / REGIONS_PER_SIDE) * REGION_SIZE;
        for (int y = 0; y < WORLD_HEIGHT; y++) {
            for (int z = lowZ; z < lowZ + REGION_SIZE; z++) {
                for (int x = lowX; x < lowX + REGION_SIZE; x++)
                    MeshBlock(world, mesh, x, y, z);
            }
        }
        for (const Torch &torch : world.torches) {
            int x = static_cast<int>(torch.flame.x);
            int z = static_cast<int>(torch.flame.z);
            if (x < lowX || x >= lowX + REGION_SIZE || z < lowZ || z >= lowZ + REGION_SIZE)
                continue;
            Vector3 flame = torch.flame;
            Vector3 wall = TorchWall(torch);
            EmitBox(mesh, flame + Vector3{-0.05f, -0.5f, -0.05f}, flame + Vector3{0.05f, -0.06f, 0.05f}, Tile::TORCH, PackColor(0.3f, 0.25f, 0.2f, 0.3f), wall);
            EmitBox(mesh, flame + Vector3{-0.08f, -0.08f, -0.08f}, flame + Vector3{0.08f, 0.1f, 0.08f}, Tile::FLAME, PackColor(0.5f, 0.5f, 0.5f, 0.0f), wall);
        }
        mesh.regionCount[region] = static_cast<uint32_t>(mesh.indices.size()) - mesh.regionStart[region];
    }
}

void MeshLiquids(World &world)
{
    for (ChunkMesh *mesh : {&world.lava, &world.water}) {
        mesh->vertices.clear();
        mesh->indices.clear();
    }
    for (int z = 0; z < WORLD_SIZE; z++) {
        for (int x = 0; x < WORLD_SIZE; x++) {
            Block block = BlockAt(world, x, 0, z);
            if (!IsLiquid(block))
                continue;
            ChunkMesh &mesh = block == Block::LAVA ? world.lava : world.water;
            Vector3 light = CellLight(world, x, 1, z);
            uint32_t color = block == Block::LAVA ? PackColor(0.5f, 0.5f, 0.5f, 1.0f) : PackColor(light.x * 0.5f, light.y * 0.5f, light.z * 0.5f, 1.0f);
            const float corners[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
            WorldVertex quad[4];
            for (int corner = 0; corner < 4; corner++) {
                WorldVertex &vertex = quad[corner];
                vertex.x = static_cast<float>(x) + corners[corner][0];
                vertex.y = LIQUID_SURFACE;
                vertex.z = static_cast<float>(z) + corners[corner][1];
                vertex.normalX = 0.0f;
                vertex.normalY = 1.0f;
                vertex.normalZ = 0.0f;
                vertex.u = vertex.x * 0.5f;
                vertex.v = vertex.z * 0.5f;
                vertex.color = color;
                vertex.tangentX = 1.0f;
                vertex.tangentY = 0.0f;
                vertex.tangentZ = 0.0f;
                vertex.blockX = static_cast<float>(x) + 0.5f;
                vertex.blockY = 0.5f;
                vertex.blockZ = static_cast<float>(z) + 0.5f;
            }
            AppendQuad(mesh, quad, false);
        }
    }
}

// --- Enemies and chests

EnemyKind PickEnemy(Random &random, int floorNumber)
{
    // Weights per region (shambler, archer, slime, brute, sapper), and a little more of the harder kinds the deeper
    // within it: the ruins' shamblers, the gardens' slimes, the kingdom's dead, the forges' brutes and Sappers.
    static constexpr int WEIGHTS[4][5] = {{62, 26, 12, 0, 0}, {26, 14, 54, 6, 0}, {38, 44, 6, 12, 0}, {18, 16, 10, 30, 26}};
    const int *weights = WEIGHTS[std::clamp(RegionOf(floorNumber), 0, 3)];
    int roll = random.Range(0, 99);
    constexpr EnemyKind KINDS[5] = {EnemyKind::SHAMBLER, EnemyKind::BONE_ARCHER, EnemyKind::SLIME, EnemyKind::BRUTE, EnemyKind::SAPPER};
    for (int kind = 0; kind < 5; kind++) {
        if (roll < weights[kind])
            return KINDS[kind];
        roll -= weights[kind];
    }
    return EnemyKind::SHAMBLER;
}

// A free cell inside a room, at least inset from its edges; false when none was found.
bool FindFreeCell(const World &world, Random &random, const Room &room, int inset, int &cellX, int &cellZ)
{
    for (int attempt = 0; attempt < 40; attempt++) {
        int x = random.Range(room.x + inset, room.x + room.width - 1 - inset);
        int z = random.Range(room.z + inset, room.z + room.depth - 1 - inset);
        int cell = CellIndex(x, z);
        if (world.open[static_cast<size_t>(cell)] && !world.blocked[static_cast<size_t>(cell)] && !IsLiquid(BlockAt(world, x, 0, z))) {
            cellX = x;
            cellZ = z;
            return true;
        }
    }
    return false;
}

void PlaceEnemiesAndChests(World &world, Random &random)
{
    for (size_t index = 0; index < world.rooms.size(); index++) {
        if (static_cast<int>(index) == world.startRoom)
            continue;
        const Room &room = world.rooms[index];
        if (world.bossFloor) {
            world.spawns.push_back({BossOfFloor(world.floorNumber), {static_cast<float>(room.CentreX()) + 0.5f, FLOOR_TOP, static_cast<float>(room.CentreZ()) + 0.5f},
                                    static_cast<int>(index)});
            continue;
        }
        int area = room.width * room.depth;
        int count = std::clamp(static_cast<int>(static_cast<float>(area) / 16.0f * (0.75f + 0.18f * static_cast<float>(world.floorNumber))), 2, 9);
        if (static_cast<int>(index) == world.exitRoom)
            count += 2;
        for (int enemy = 0; enemy < count; enemy++) {
            int x = 0;
            int z = 0;
            if (FindFreeCell(world, random, room, 1, x, z)) {
                Vector3 position{static_cast<float>(x) + 0.5f, FLOOR_TOP, static_cast<float>(z) + 0.5f};
                world.spawns.push_back({PickEnemy(random, world.floorNumber), position, static_cast<int>(index)});
            }
        }
    }
    // The warden's floor: in the hall's two corners by the way into the arena, the fire sword and the fire arrows.
    if (world.bossFloor) {
        const Room &hall = world.rooms[static_cast<size_t>(world.startRoom)];
        const int corners[2][2] = {{hall.x + 1, hall.z + 1}, {hall.x + hall.width - 2, hall.z + 1}};
        const ChestGift gifts[2] = {ChestGift::FIRE_SWORD, ChestGift::FIRE_ARROWS};
        for (int corner = 0; corner < 2; corner++) {
            int x = corners[corner][0];
            int z = corners[corner][1];
            Vector3 position{static_cast<float>(x) + 0.5f, FLOOR_TOP, static_cast<float>(z) + 0.5f};
            float yaw = YawOf(static_cast<float>(hall.CentreX()) - position.x, static_cast<float>(hall.CentreZ()) - position.z);
            yaw = std::round(yaw / (PI * 0.5f)) * (PI * 0.5f);
            world.chests.push_back({position, yaw, gifts[corner]});
            world.blocked[static_cast<size_t>(CellIndex(x, z))] = 1;
        }
        return;
    }
    int chests = random.Range(2, 3);
    for (int attempt = 0; attempt < 30 && chests > 0; attempt++) {
        int roomIndex = random.Range(0, static_cast<int>(world.rooms.size()) - 1);
        if (roomIndex == world.startRoom)
            continue;
        const Room &room = world.rooms[static_cast<size_t>(roomIndex)];
        int x = 0;
        int z = 0;
        if (!FindFreeCell(world, random, room, 2, x, z))
            continue;
        Vector3 position{static_cast<float>(x) + 0.5f, FLOOR_TOP, static_cast<float>(z) + 0.5f};
        if (DistanceXZ(position, world.exit) < 3.0f)
            continue;
        float yaw = YawOf(static_cast<float>(room.CentreX()) - position.x, static_cast<float>(room.CentreZ()) - position.z);
        yaw = std::round(yaw / (PI * 0.5f)) * (PI * 0.5f);
        world.chests.push_back({position, yaw, ChestGift::ANY});
        world.blocked[static_cast<size_t>(CellIndex(x, z))] = 1;
        chests--;
    }
}

// The rooms' distances by walking, from the start room's centre: the exit goes in the farthest.
int FarthestRoom(const World &world, int fromRoom)
{
    FlowField field;
    const Room &start = world.rooms[static_cast<size_t>(fromRoom)];
    UpdateFlowField(world, field, {static_cast<float>(start.CentreX()) + 0.5f, FLOOR_TOP, static_cast<float>(start.CentreZ()) + 0.5f});
    int best = fromRoom;
    int bestDistance = -1;
    for (size_t index = 0; index < world.rooms.size(); index++) {
        const Room &room = world.rooms[index];
        int distance = field.distance[static_cast<size_t>(CellIndex(room.CentreX(), room.CentreZ()))];
        if (distance != 0xFFFF && distance > bestDistance) {
            bestDistance = distance;
            best = static_cast<int>(index);
        }
    }
    return best;
}

void PlaceExit(World &world)
{
    const Room &room = world.rooms[static_cast<size_t>(world.exitRoom)];
    int cx = room.CentreX();
    int cz = room.CentreZ();
    // Clear the middle of the room, then four obsidian posts around a 2 x 2 pad.
    for (int z = cz - 2; z <= cz + 1; z++) {
        for (int x = cx - 2; x <= cx + 1; x++) {
            for (int y = 1; y < WORLD_HEIGHT; y++)
                SetBlock(world, x, y, z, Block::AIR);
            SetBlock(world, x, 0, z, Block::OBSIDIAN);
            world.blocked[static_cast<size_t>(CellIndex(x, z))] = 0;
        }
    }
    const int posts[4][2] = {{cx - 2, cz - 2}, {cx + 1, cz - 2}, {cx - 2, cz + 1}, {cx + 1, cz + 1}};
    for (const auto &post : posts) {
        PlaceColumn(world, post[0], post[1], Block::OBSIDIAN, 2);
        SetBlock(world, post[0], 3, post[1], Block::GEM_CRYSTAL);
    }
    world.exit = {static_cast<float>(cx), FLOOR_TOP, static_cast<float>(cz)};
}

void DecorateArena(World &world)
{
    const Room &arena = world.rooms[1];
    int cx = arena.CentreX();
    int cz = arena.CentreZ();
    for (int pillar = 0; pillar < 8; pillar++) {
        float angle = static_cast<float>(pillar) * TWO_PI / 8.0f + PI / 8.0f;
        int x = cx + static_cast<int>(std::round(std::sin(angle) * 9.0f));
        int z = cz + static_cast<int>(std::round(std::cos(angle) * 9.0f));
        PlaceColumn(world, x, z, world.theme->walls[1], WALL_HEIGHT);
        SetBlock(world, x, WALL_HEIGHT, z, Block::GEM_CRYSTAL);
    }
    // A ring of gold in the floor and lava pools between the pillars and the wall.
    for (int z = cz - 13; z <= cz + 13; z++) {
        for (int x = cx - 13; x <= cx + 13; x++) {
            float distance = std::sqrt(static_cast<float>((x - cx) * (x - cx) + (z - cz) * (z - cz)));
            if (!world.open[static_cast<size_t>(CellIndex(x, z))] || world.blocked[static_cast<size_t>(CellIndex(x, z))])
                continue;
            if (distance > 5.5f && distance < 6.5f)
                SetBlock(world, x, 0, z, Block::GOLD);
            float angle = std::atan2(static_cast<float>(x - cx), static_cast<float>(z - cz));
            bool betweenPillars = std::fabs(std::sin(angle * 4.0f)) < 0.35f;
            if (distance > 10.8f && distance < 12.6f && betweenPillars && z < cz + 9) {
                SetBlock(world, x, 0, z, world.theme->liquid);
                if (world.theme->liquid == Block::LAVA)
                    world.blocked[static_cast<size_t>(CellIndex(x, z))] = 1;
            }
        }
    }
    world.exit = {static_cast<float>(cx), FLOOR_TOP, static_cast<float>(cz)};
}

}  // namespace

Vector3 TorchWall(const Torch &torch)
{
    // The flame sits 0.32 from its cell's centre towards the wall.
    float cellX = std::floor(torch.flame.x) + 0.5f;
    float cellZ = std::floor(torch.flame.z) + 0.5f;
    return {cellX + (torch.flame.x - cellX) / 0.32f, 2.5f, cellZ + (torch.flame.z - cellZ) / 0.32f};
}

const Theme &ThemeOf(int floorNumber)
{
    floorNumber = std::clamp(floorNumber, 1, FLOOR_COUNT);
    if (IsBossFloor(floorNumber))
        return BOSS_THEMES[RegionOf(floorNumber)];
    return REGION_THEMES[RegionOf(floorNumber)];
}

Block BlockAt(const World &world, int x, int y, int z)
{
    if (!InsideMap(x, z) || y < 0 || y >= WORLD_HEIGHT)
        return Block::AIR;
    return world.blocks[static_cast<size_t>(VolumeIndex(x, y, z))];
}

void GenerateWorld(World &world, int floorNumber, uint32_t seed)
{
    Random random{seed != 0 ? seed : 1u};
    world.floorNumber = floorNumber;
    world.theme = &ThemeOf(floorNumber);
    world.bossFloor = IsBossFloor(floorNumber);
    world.blocks.assign(VOLUME, Block::AIR);
    world.blocked.assign(CELLS, 0);
    world.explored.assign(CELLS, 0);
    world.open.assign(CELLS, 0);
    world.roomOf.assign(CELLS, -1);
    world.rooms.clear();
    world.torches.clear();
    world.cracks.clear();
    world.crystals.clear();
    world.spawns.clear();
    world.chests.clear();

    if (world.bossFloor)
        LayOutArena(world);
    else
        LayOutRooms(world, random);
    BuildBlocks(world);
    if (world.bossFloor) {
        world.startRoom = 0;
        world.exitRoom = 1;
        DecorateArena(world);
    } else {
        world.startRoom = random.Range(0, static_cast<int>(world.rooms.size()) - 1);
        world.exitRoom = FarthestRoom(world, world.startRoom);
        for (size_t index = 0; index < world.rooms.size(); index++) {
            if (static_cast<int>(index) != world.startRoom)
                DecorateRoom(world, random, static_cast<int>(index), static_cast<int>(index) == world.exitRoom);
        }
        PlaceExit(world);
    }
    const Room &start = world.rooms[static_cast<size_t>(world.startRoom)];
    world.start = {static_cast<float>(start.CentreX()) + 0.5f, FLOOR_TOP, static_cast<float>(start.CentreZ()) + 0.5f};
    PlaceTorches(world);
    PlaceCracks(world);
    PlaceEnemiesAndChests(world, random);
    BakeLight(world);
    for (int chunkZ = 0; chunkZ < CHUNKS_PER_SIDE; chunkZ++) {
        for (int chunkX = 0; chunkX < CHUNKS_PER_SIDE; chunkX++)
            MeshChunk(world, chunkX, chunkZ);
    }
    MeshLiquids(world);
}

bool IsBlockedCell(const World &world, int x, int z)
{
    if (!InsideMap(x, z))
        return true;
    return world.blocked[static_cast<size_t>(CellIndex(x, z))] != 0 || !world.open[static_cast<size_t>(CellIndex(x, z))];
}

bool IsBlockedAt(const World &world, float x, float z)
{
    return IsBlockedCell(world, static_cast<int>(std::floor(x)), static_cast<int>(std::floor(z)));
}

bool IsWaterAt(const World &world, float x, float z)
{
    return BlockAt(world, static_cast<int>(std::floor(x)), 0, static_cast<int>(std::floor(z))) == Block::WATER;
}

bool IsLavaCell(const World &world, int x, int z)
{
    return BlockAt(world, x, 0, z) == Block::LAVA;
}

bool MoveCircle(const World &world, Vector3 &position, float radius, float dx, float dz)
{
    constexpr float GAP = 0.001f;
    bool stopped = false;
    float x = position.x + dx;
    int lowZ = static_cast<int>(std::floor(position.z - radius));
    int highZ = static_cast<int>(std::floor(position.z + radius - GAP));
    int lowX = static_cast<int>(std::floor(x - radius));
    int highX = static_cast<int>(std::floor(x + radius - GAP));
    for (int cellZ = lowZ; cellZ <= highZ; cellZ++) {
        for (int cellX = lowX; cellX <= highX; cellX++) {
            if (!IsBlockedCell(world, cellX, cellZ))
                continue;
            if (dx > 0.0f && static_cast<float>(cellX) >= position.x) {
                x = std::min(x, static_cast<float>(cellX) - radius - GAP);
                stopped = true;
            } else if (dx < 0.0f && static_cast<float>(cellX + 1) <= position.x) {
                x = std::max(x, static_cast<float>(cellX + 1) + radius + GAP);
                stopped = true;
            }
        }
    }
    position.x = x;
    float z = position.z + dz;
    lowX = static_cast<int>(std::floor(position.x - radius));
    highX = static_cast<int>(std::floor(position.x + radius - GAP));
    lowZ = static_cast<int>(std::floor(z - radius));
    highZ = static_cast<int>(std::floor(z + radius - GAP));
    for (int cellZ = lowZ; cellZ <= highZ; cellZ++) {
        for (int cellX = lowX; cellX <= highX; cellX++) {
            if (!IsBlockedCell(world, cellX, cellZ))
                continue;
            if (dz > 0.0f && static_cast<float>(cellZ) >= position.z) {
                z = std::min(z, static_cast<float>(cellZ) - radius - GAP);
                stopped = true;
            } else if (dz < 0.0f && static_cast<float>(cellZ + 1) <= position.z) {
                z = std::max(z, static_cast<float>(cellZ + 1) + radius + GAP);
                stopped = true;
            }
        }
    }
    position.z = z;
    return stopped;
}

bool HasLineOfSight(const World &world, Vector3 from, Vector3 to)
{
    float distance = DistanceXZ(from, to);
    int steps = static_cast<int>(distance * 4.0f) + 1;
    for (int step = 1; step < steps; step++) {
        float amount = static_cast<float>(step) / static_cast<float>(steps);
        int x = static_cast<int>(std::floor(from.x + (to.x - from.x) * amount));
        int z = static_cast<int>(std::floor(from.z + (to.z - from.z) * amount));
        if (!InsideMap(x, z) || IsOpaque(world, x, 1, z) || !world.open[static_cast<size_t>(CellIndex(x, z))])
            return false;
    }
    return true;
}

Vector3 LightAt(const World &world, Vector3 position)
{
    // Bilinear between the four nearest cells' centres at the character's chest height.
    float fx = position.x - 0.5f;
    float fz = position.z - 0.5f;
    int x0 = static_cast<int>(std::floor(fx));
    int z0 = static_cast<int>(std::floor(fz));
    float ax = fx - static_cast<float>(x0);
    float az = fz - static_cast<float>(z0);
    int y = std::clamp(static_cast<int>(position.y + 0.5f), 1, WORLD_HEIGHT - 1);
    Vector3 sum{};
    float weight = 0.0f;
    for (int corner = 0; corner < 4; corner++) {
        int x = x0 + (corner & 1);
        int z = z0 + (corner >> 1);
        if (IsOpaque(world, x, y, z))
            continue;
        float w = ((corner & 1) ? ax : 1.0f - ax) * ((corner >> 1) ? az : 1.0f - az) + 0.001f;
        sum += CellLight(world, x, y, z) * w;
        weight += w;
    }
    return weight > 0.0f ? sum / weight : world.theme->ambient;
}

void UpdateFlowField(const World &world, FlowField &field, Vector3 target)
{
    int targetX = static_cast<int>(std::floor(target.x));
    int targetZ = static_cast<int>(std::floor(target.z));
    if (field.distance.size() == static_cast<size_t>(CELLS) && targetX == field.targetX && targetZ == field.targetZ)
        return;
    field.targetX = targetX;
    field.targetZ = targetZ;
    field.distance.assign(CELLS, 0xFFFF);
    if (!InsideMap(targetX, targetZ))
        return;
    static thread_local std::vector<int> queue;
    queue.clear();
    queue.push_back(CellIndex(targetX, targetZ));
    field.distance[static_cast<size_t>(CellIndex(targetX, targetZ))] = 0;
    for (size_t head = 0; head < queue.size(); head++) {
        int cell = queue[head];
        int x = cell % WORLD_SIZE;
        int z = cell / WORLD_SIZE;
        uint16_t next = static_cast<uint16_t>(field.distance[static_cast<size_t>(cell)] + 1);
        const int neighbours[4][2] = {{x + 1, z}, {x - 1, z}, {x, z + 1}, {x, z - 1}};
        for (const auto &neighbour : neighbours) {
            if (IsBlockedCell(world, neighbour[0], neighbour[1]))
                continue;
            int index = CellIndex(neighbour[0], neighbour[1]);
            if (field.distance[static_cast<size_t>(index)] != 0xFFFF)
                continue;
            field.distance[static_cast<size_t>(index)] = next;
            queue.push_back(index);
        }
    }
}

Vector3 FlowDirection(const World &world, const FlowField &field, Vector3 position)
{
    int x = static_cast<int>(std::floor(position.x));
    int z = static_cast<int>(std::floor(position.z));
    if (!InsideMap(x, z) || field.distance.empty())
        return {};
    uint16_t best = field.distance[static_cast<size_t>(CellIndex(x, z))];
    int bestX = x;
    int bestZ = z;
    for (int dz = -1; dz <= 1; dz++) {
        for (int dx = -1; dx <= 1; dx++) {
            if ((dx == 0 && dz == 0) || IsBlockedCell(world, x + dx, z + dz))
                continue;
            // Diagonals only where both sides are open, so nothing cuts a corner.
            if (dx != 0 && dz != 0 && (IsBlockedCell(world, x + dx, z) || IsBlockedCell(world, x, z + dz)))
                continue;
            uint16_t value = field.distance[static_cast<size_t>(CellIndex(x + dx, z + dz))];
            if (value < best) {
                best = value;
                bestX = x + dx;
                bestZ = z + dz;
            }
        }
    }
    if (bestX == x && bestZ == z)
        return {};
    Vector3 direction{static_cast<float>(bestX) + 0.5f - position.x, 0.0f, static_cast<float>(bestZ) + 0.5f - position.z};
    float length = LengthXZ(direction);
    return length > 0.001f ? direction / length : Vector3{};
}

int RoomAt(const World &world, Vector3 position)
{
    int x = static_cast<int>(std::floor(position.x));
    int z = static_cast<int>(std::floor(position.z));
    if (!InsideMap(x, z))
        return -1;
    return world.roomOf[static_cast<size_t>(CellIndex(x, z))];
}

void Explore(World &world, Vector3 position, int radius)
{
    int centreX = static_cast<int>(position.x);
    int centreZ = static_cast<int>(position.z);
    for (int z = centreZ - radius; z <= centreZ + radius; z++) {
        for (int x = centreX - radius; x <= centreX + radius; x++) {
            if (InsideMap(x, z) && (x - centreX) * (x - centreX) + (z - centreZ) * (z - centreZ) <= radius * radius)
                world.explored[static_cast<size_t>(CellIndex(x, z))] = 1;
        }
    }
}

}  // namespace brick_and_mortal
