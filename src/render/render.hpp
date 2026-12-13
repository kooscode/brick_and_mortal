// Draws Brick & Mortal: the world's chunks from buffer objects (culled to the view, front to back), the characters as one
// batch of boxes built each frame, liquids, blob shadows, silhouettes of characters behind walls, particles and the HUD.
// Lighting is the baked light in the vertices plus up to four moving lights added by a vertex program, which also
// fades everything far from the player into the dark.

#pragma once

#include "maths/maths.hpp"
#include "render/textures.hpp"
#include "world/world.hpp"

#include <GL/gl.h>
#include <GL/glext.h>

#include <initializer_list>
#include <vector>

namespace brick_and_mortal {

// A rigid placement: three axes and an origin (applies scale and rotation, then moves).
struct Transform {
    Vector3 axisX{1.0f, 0.0f, 0.0f};
    Vector3 axisY{0.0f, 1.0f, 0.0f};
    Vector3 axisZ{0.0f, 0.0f, 1.0f};
    Vector3 origin{};

    Vector3 Apply(Vector3 point) const
    {
        return origin + axisX * point.x + axisY * point.y + axisZ * point.z;
    }

    Vector3 Rotate(Vector3 direction) const
    {
        return axisX * direction.x + axisY * direction.y + axisZ * direction.z;
    }
};

// a after b: the point goes through b first.
Transform Compose(const Transform &a, const Transform &b);
Transform TranslationOf(Vector3 offset);
Transform RotationY(float angle);
Transform RotationX(float angle);
Transform RotationZ(float angle);
Transform ScaleOf(float scale);
// A rotation about pivot: translate the pivot to the origin, rotate, translate back.
Transform AboutPivot(Vector3 pivot, const Transform &rotation);

// A character vertex: the world's, plus a glow added after texturing (hit flashes, wind-ups), sent as texture
// coordinate 1 (glSecondaryColorPointer takes only three components, and three bytes are converted on the CPU).
struct EntityVertex {
    float x, y, z;
    float normalX, normalY, normalZ;
    float u, v;
    uint32_t color;
    float glowRed, glowGreen, glowBlue;
    float shine;  // how strongly it catches the lantern's highlight (metal 1, cloth little)
};

// The six tiles of a box: front (+Z), back, left (-X), right (+X), top, bottom.
struct BoxTiles {
    Tile front, back, left, right, top, bottom;
};

inline BoxTiles AllSides(Tile tile)
{
    return {tile, tile, tile, tile, tile, tile};
}

inline BoxTiles Sides(Tile front, Tile side, Tile top)
{
    return {front, side, side, side, top, top};
}

struct Batch {
    std::vector<EntityVertex> vertices;
    std::vector<uint16_t> indices;

    void Clear()
    {
        vertices.clear();
        indices.clear();
    }
};

// What colours a box: the light where it stands, a tint, and a flash added on top (0 none, 1 white).
struct BoxLook {
    Vector3 light{1.0f, 1.0f, 1.0f};
    Vector3 tint{1.0f, 1.0f, 1.0f};
    Vector3 glow{};
    float shine = 0.25f;
};

// Adds a box of half-size half centred at centre (both in the transform's space).
void AddBox(Batch &batch, const Transform &transform, Vector3 centre, Vector3 half, const BoxTiles &tiles, const BoxLook &look);

// Camera-facing quads and flat decals: particles, glows, shadows.
struct SpriteVertex {
    float x, y, z;
    float u, v;
    uint32_t color;
};

struct SpriteBatch {
    std::vector<SpriteVertex> vertices;

    void Clear()
    {
        vertices.clear();
    }
};

// A light that moves: added in the vertex program.
struct DynamicLight {
    Vector3 position;
    Vector3 color;
    float radius;
};

constexpr int MAX_DYNAMIC_LIGHTS = 4;

struct Camera {
    Vector3 target{};
    float yaw = PI * 0.25f;
    float pitch = 0.92f;
    float distance = 25.0f;
    float verticalFieldOfView = 0.5f;
    Vector3 shake{};
    // Made by UpdateCamera:
    Vector3 eye{};
    Vector3 right{};
    Vector3 up{};
    Vector3 forward{};
    float viewProjection[16]{};  // column-major, GL's clip space
};

void UpdateCamera(Camera &camera);

// The wall fade: wall blocks standing between the hero and the camera turn see-through, block by block. A block fades
// when it stands at least FADE_NEARER towards the camera from the hero, measured on the floor (so walls beside or
// behind the hero never do, however tall), and its centre lies near the hero on the screen: to the faintest alpha
// inside an ellipse round the hero's chest (half-sizes in world units along the camera's right and up: the hero, about
// +-0.35 by +-0.6, plus a block's reach), easing back to solid at FADE_OUTER_SCALE times its measure.
constexpr float FADE_CHEST = 0.9f;
constexpr float FADE_HALF_WIDTH = 1.1f;
constexpr float FADE_HALF_HEIGHT = 1.4f;
constexpr float FADE_OUTER_SCALE = 2.2f;  // the ellipse's measure (squared distance) where walls are solid again
constexpr float FADE_NEARER = 0.4f;
constexpr float FADE_FAINTEST = 0.35f;

// The way from the hero to the camera, on the floor.
Vector3 FadeToward(const Camera &camera);

// Where a world point falls on the screen, in pixels from the top left; false behind the camera.
bool ProjectToScreen(const Camera &camera, Vector3 point, float &screenX, float &screenY);

[[nodiscard]] bool InitializeRenderer(const Textures &textures);

// Takes the world's meshes into buffer objects (and frees the last world's), and notes where its water is.
void UploadWorld(const World &world);

struct FrameSettings {
    const Camera *camera;
    DynamicLight lights[MAX_DYNAMIC_LIGHTS];  // [0] is the hero's lantern: per pixel and shadowed on the world
    int lightCount;
    Vector3 fogFocus;
    Vector3 fadeCentre;  // the hero, whom walls must not hide
    bool fade;
    float fogStart;
    float fogEnd;
    float time;
    float lavaHeat = 1.0f;  // how hot the lava glows: 1 molten, towards 0 cooled to dark rock
};

// A frame, in this order: SetUpFrame; the off-screen passes (the lantern's shadow map, the water's reflection); the
// scene (BeginScene, the draws, EndScene); the bloom over it; then the HUD.
void SetUpFrame(const FrameSettings &settings);
// The depths seen from the lantern, of the world near the hero and of what casts shadows.
void RenderShadowMap(std::initializer_list<const Batch *> casters);
// The scene mirrored in the water, when water is near; false (and nothing drawn) when none is.
bool RenderReflection(std::initializer_list<const Batch *> batches, const SpriteBatch &glows);
void BeginScene();
// The world's chunks in view, front to back, lit per pixel; walls faded on the hero's line of sight are left out.
void DrawWorld();
// The faded walls themselves, blended over what is behind them (after the characters, so they show through).
void DrawFadedWalls();
// Characters and props, lit per vertex, bump-mapped and with polished parts mirroring the room; reflected: for the
// water's mirror image (the atlas alone, unit 3 left to the clip plane). rim scales the cool rim light that sets
// characters off the dark (props take less: on a box's sides it reads as a blue outline).
void DrawEntities(const Batch &batch, bool reflected = false, float rim = 1.0f);
// Water (reflection rippled by a texture shader) and lava (its texture roiled by one).
void DrawLiquids();
void DrawShadows(const SpriteBatch &shadows);
// Draws the batch again where it is hidden behind walls, flat and see-through.
void DrawSilhouettes(const Batch &batch, Vector4 color);
void DrawSprites(const SpriteBatch &sprites, bool additive);
// Smoke: soft round puffs (the dot texture), alpha-blended over the scene.
void DrawSmoke(const SpriteBatch &smoke);
// The mist drifting over the floor: quads on its plane, each vertex's colour its light, its alpha the density.
void DrawMist(const SpriteBatch &mist);
void EndScene();
// The bright parts (lava, glows) gathered at a quarter of the screen, blurred and added once.
void RenderBloom(const SpriteBatch &glows);
// The floor's colour grade and a vignette, multiplied over the whole frame (before the HUD).
void RenderGrade(Vector3 tint);

// A sprite quad facing the camera, size in world units.
void AddBillboard(SpriteBatch &batch, const Camera &camera, Vector3 centre, float size, uint32_t color, Tile tile);
void AddBillboardDot(SpriteBatch &batch, const Camera &camera, Vector3 centre, float size, uint32_t color);
// A quad lying flat on the floor (shadows, rings), textured with the dot (or a ring of it).
void AddFloorDecal(SpriteBatch &batch, Vector3 centre, float radius, uint32_t color);

// --- The HUD: pixels from the top left.

struct HudVertex {
    float x, y;
    float u, v;
    uint32_t color;
};

struct HudBatch {
    std::vector<HudVertex> vertices;
};

void AddHudRect(HudBatch &batch, float x, float y, float width, float height, uint32_t color);
void AddHudTile(HudBatch &batch, float x, float y, float size, Tile tile, uint32_t color);
void DrawHud(const HudBatch &batch);

// Counts for the statistics: chunks drawn last frame and triangles.
int GetDrawnChunkCount();
int GetDrawnTriangleCount();

}  // namespace brick_and_mortal
