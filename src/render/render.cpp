// Brick & Mortal's drawing on the NV2A through OpenGL 1.5, using the GPU's own features for the look: ARB vertex programs
// (the lighting's set-up, the cutaway, the fade to dark), all eight register combiner stages (bump-mapped, per-pixel
// lit, shadow-mapped walls and floors with specular), texture shaders (water rippling its reflection, lava churning),
// framebuffer objects (the lantern's shadow map, the water's mirror image, the bloom gathered small and added once).
// The world comes from buffer objects culled per chunk and drawn front to back; what moves, from client arrays.

#include "render/render.hpp"

#include "console/console.hpp"
#include "render/nv2a_effects.hpp"

#include <algorithm>
#include <cstring>
#include <string>

namespace brick_and_mortal {

namespace {

// --- Tuning

constexpr int SHADOW_MAP_SIZE = 256;
constexpr int REFLECTION_WIDTH = 512;
constexpr int REFLECTION_HEIGHT = 256;
constexpr float WATER_SURFACE = 0.82f;  // the world's LIQUID_SURFACE
constexpr float REFLECTION_REACH = 22.0f;  // water this near the hero is mirrored
constexpr float RIPPLE_STRENGTH = 0.03f;
constexpr float LAVA_CHURN = 0.07f;
constexpr float BLOOM_WIDE = 1.0f;
constexpr float BLOOM_CORE = 0.6f;
// The fixed key light the bump maps catch everywhere (from above, on the camera's side).
constexpr Vector3 KEY_DIRECTION = {0.42f, 0.78f, 0.46f};
constexpr GLfloat LANTERN_SPECULAR[4] = {0.38f, 0.3f, 0.2f, 1.0f};
// The characters' rim light (cool, round the silhouette) and their highlights' colour.
constexpr Vector3 ENTITY_RIM = {0.2f, 0.27f, 0.42f};
constexpr GLfloat ENTITY_SPECULAR[4] = {0.55f, 0.45f, 0.3f, 1.0f};

// --- Vertex programs

// Every program's start: its parameters (env[0..7] the four moving lights' places and colours, [0] the lantern; [8]
// the fog's focus; [9] the constants (0, 1, 0.5, 0); [13..16] the shadow map's matrix rows; [18] and [20] the
// liquids' motion; [21] the eye; [22..24] the mist; [25] the characters' rim light; [26..30] the wall fade), and the
// transform. Every program puts the projection last (state.matrix.mvp), so XODK can clip them by glClipPlane.
std::string ProgramHead()
{
    return R"(!!ARBvp1.0
PARAM mvp[4] = { state.matrix.mvp };
PARAM lights[8] = { program.env[0..7] };
PARAM focus = program.env[8];
PARAM constants = program.env[9];
PARAM shadow[4] = { program.env[13..16] };
PARAM liquid = program.env[18];
PARAM scroll = program.env[20];
PARAM eye = program.env[21];
PARAM mist = program.env[22];
PARAM rim = program.env[25];
PARAM fadeOrigin = program.env[26];
PARAM fogMask = { 1, 0, 1, 0 };
ATTRIB position = vertex.position;
ATTRIB normal = vertex.normal;
TEMP toLight, scalars, total, offset, tangent, bitangent, clip, work;
DP4 clip.x, mvp[0], position;
DP4 clip.y, mvp[1], position;
DP4 clip.z, mvp[2], position;
DP4 clip.w, mvp[3], position;
MOV result.position, clip;
MOV result.texcoord[0], vertex.texcoord[0];
)";
}

// One moving light: a squared fall-off to its radius, times a half-Lambert term so faces turned away still catch a little.
std::string LightTerm(int index)
{
    std::string position = "lights[" + std::to_string(index) + "]";
    std::string color = "lights[" + std::to_string(index + 4) + "]";
    return "SUB toLight, " + position + ", position;\n"
           "DP3 scalars.x, toLight, toLight;\n"
           "MAD scalars.y, -scalars.x, " + position + ".w, constants.y;\n"
           "MAX scalars.y, scalars.y, constants.x;\n"
           "MUL scalars.y, scalars.y, scalars.y;\n"
           "RSQ scalars.z, scalars.x;\n"
           "MUL toLight.xyz, toLight, scalars.z;\n"
           "DP3 scalars.w, normal, toLight;\n"
           "MAD scalars.w, scalars.w, constants.z, constants.z;\n"
           "MUL scalars.y, scalars.y, scalars.w;\n"
           "MAD total, " + color + ", scalars.y, total;\n";
}

// The fog coordinate: the distance on the floor from the hero, so the dungeon fades to dark around them.
constexpr const char *FOG_TAIL = R"(SUB offset, position, focus;
MUL offset, offset, offset;
DP3 scalars.x, offset, fogMask;
RSQ scalars.y, scalars.x;
MUL result.fogcoord.x, scalars.x, scalars.y;
END
)";

// The world lit at its vertices, for the reflection: the baked light and the lantern only (the mirror image is small
// and rippled). The water's clip plane cuts it.
std::string ReflectedWorldProgram()
{
    std::string text = ProgramHead();
    text += "MOV total, constants.x;\n";
    text += LightTerm(0);
    text += "MUL total, total, vertex.color.w;\n";
    text += "ADD result.color.primary.xyz, vertex.color, total;\n";
    text += "MOV result.color.primary.w, constants.y;\n";
    text += "MOV result.color.secondary, constants.x;\n";
    text += FOG_TAIL;
    return text;
}

// The wall fade, by block: from its block's centre (texture coordinate 3's xyz; env[26] the hero's chest), along the
// camera's right and up, each divided by the size of the space round the hero that walls must leave clear on the
// screen (env[27], env[28]), it gives e, 1 at that space's edge. A wall block (above the floor, env[30].w) standing
// nearer the camera than the hero on the floor (env[29]: the way to the camera on the floor, w how much nearer) fades
// to the faintest alpha (env[30].z) inside it, back to solid at e = 1 + 1 / k (env[30]: k, -k). Every vertex of a
// block gets the same alpha, so walls turn see-through block by block, softly across the blocks round the hero, and
// walls beside or behind the hero stay solid. Into scalars.y the fade amount (1 - alpha, 0 to 1); work is used.
constexpr const char *BLOCK_FADE = R"(PARAM fadeRight = program.env[27];
PARAM fadeUp = program.env[28];
PARAM fadeToward = program.env[29];
PARAM fadeShape = program.env[30];
ATTRIB block = vertex.texcoord[3];
SUB work, block, fadeOrigin;
DP3 scalars.x, work, fadeRight;
DP3 scalars.y, work, fadeUp;
DP3 scalars.z, work, fadeToward;
MUL scalars.x, scalars.x, scalars.x;
MAD scalars.x, scalars.y, scalars.y, scalars.x;
MAD scalars.y, scalars.x, fadeShape.x, fadeShape.y;
MIN scalars.y, scalars.y, constants.y;
MAX scalars.y, scalars.y, fadeShape.z;
SUB scalars.y, constants.y, scalars.y;
SGE scalars.z, scalars.z, fadeToward.w;
SGE scalars.w, block.y, fadeShape.w;
MUL scalars.z, scalars.z, scalars.w;
MUL scalars.y, scalars.y, scalars.z;
)";

// The world lit per pixel. Units 0 and 1 read the colours and the normal map; unit 2 a normalization cube map of the
// half vector between the lantern and the eye, in the face's tangent space (the tangent, the way u grows, comes as
// texture coordinate 2; T x N is the way v grows); unit 3 the shadow map, at the lantern's projection of the vertex.
// The primary colour is the baked light plus two of the other moving lights, its alpha the block's wall fade (1
// solid); the secondary colour the lantern's direction in tangent space scaled by its fall-off and the corner's
// occlusion (0.5 + 0.5 f L), so the combiners' dot product is the lit amount at once.
std::string BumpWorldProgram()
{
    std::string text = ProgramHead();
    text += R"(MOV result.texcoord[1], vertex.texcoord[0];
MOV tangent, vertex.texcoord[2];
XPD bitangent, tangent, normal;
SUB toLight, lights[0], position;
DP3 scalars.x, toLight, toLight;
MAD scalars.y, -scalars.x, lights[0].w, constants.y;
MAX scalars.y, scalars.y, constants.x;
MUL scalars.y, scalars.y, scalars.y;
MUL scalars.y, scalars.y, vertex.color.w;
RSQ scalars.z, scalars.x;
MUL toLight.xyz, toLight, scalars.z;
DP3 work.x, tangent, toLight;
DP3 work.y, bitangent, toLight;
DP3 work.z, normal, toLight;
MUL work.xyz, work, scalars.y;
MAD result.color.secondary.xyz, work, constants.z, constants.z;
MOV result.color.secondary.w, constants.y;
SUB offset, eye, position;
DP3 scalars.w, offset, offset;
RSQ scalars.w, scalars.w;
MAD offset.xyz, offset, scalars.w, toLight;
DP3 result.texcoord[2].x, tangent, offset;
DP3 result.texcoord[2].y, bitangent, offset;
DP3 result.texcoord[2].z, normal, offset;
MOV result.texcoord[2].w, constants.y;
DP4 result.texcoord[3].x, shadow[0], position;
DP4 result.texcoord[3].y, shadow[1], position;
DP4 result.texcoord[3].z, shadow[2], position;
DP4 result.texcoord[3].w, shadow[3], position;
)";
    text += BLOCK_FADE;
    text += "SUB result.color.primary.w, constants.y, scalars.y;\n";
    // Two of the other moving lights per vertex (flashes, the portal, the nearest torch's flicker): the third costs
    // more vertex time than it shows on walls already lit by the baked light and the lantern.
    text += "MOV total, constants.x;\n";
    for (int light = 1; light < MAX_DYNAMIC_LIGHTS - 1; light++)
        text += LightTerm(light);
    text += "MUL total, total, vertex.color.w;\n";
    text += "ADD result.color.primary.xyz, vertex.color, total;\n";
    text += FOG_TAIL;
    return text;
}

// The see-through walls' outlines: texture coordinate 0 the vertex's place across its face in world units (along the
// tangent and T x N), so the frame texture outlines every block; the primary alpha how far its block has faded, so the
// outlines show on see-through walls alone.
std::string FrameProgram()
{
    std::string text = ProgramHead();
    text += R"(MOV tangent, vertex.texcoord[2];
XPD bitangent, tangent, normal;
DP3 result.texcoord[0].x, position, tangent;
DP3 result.texcoord[0].y, position, bitangent;
MOV result.texcoord[0].zw, constants.xxxy;
)";
    text += BLOCK_FADE;
    text += R"(MOV result.color.primary.w, scalars.y;
MOV result.color.primary.xyz, constants.y;
MOV result.color.secondary, constants.x;
)";
    text += FOG_TAIL;
    return text;
}

// The floor mist: two layers of noise on the floor's plane, each its own scale and drift (env[22]: the scales, env[23]
// and env[24]: the drifts); the vertex colour is its light and density.
std::string MistProgram()
{
    std::string text = ProgramHead();
    text += R"(PARAM driftA = program.env[23];
PARAM driftB = program.env[24];
MAD result.texcoord[0].xy, position.xzzz, mist.x, driftA.xyyy;
MOV result.texcoord[0].zw, constants.xxxy;
MAD result.texcoord[1].xy, position.zxxx, mist.y, driftB.xyyy;
MOV result.texcoord[1].zw, constants.xxxy;
MOV result.color.primary, vertex.color;
MOV result.color.secondary, constants.x;
)";
    text += FOG_TAIL;
    return text;
}

// Characters: lit at their vertices by the baked light and all four moving lights (primary colour); in the primary
// alpha the lantern's highlight (N.H)^16 times its fall-off and the part's shine (texture coordinate 1's w); in the
// secondary colour their glow (texture coordinate 1's xyz) plus the rim light (env[25]) times (1 - N.V)^2. The
// secondary colour's alpha is not used: on the NV2A it carries the fog. Out to texture coordinate 1 the eye's ray
// reflected about the normal, 2 (N.V) N - V, for the room's cube map in world space; to 2 the shine as s, for its ramp
// (64 texels: s = shine x 63/64 + 1/128 reads the first to the last texel's centre); to 3 the atlas's coordinates
// again, for its normal map. The combiners put them together.
std::string EntityProgram()
{
    std::string text = ProgramHead();
    text += "PARAM shineRamp = { 0.984375, 0.0078125, 0, 0 };\n";
    text += "MOV total, constants.x;\n";
    for (int light = 0; light < MAX_DYNAMIC_LIGHTS; light++)
        text += LightTerm(light);
    text += "MUL total, total, vertex.color.w;\n";
    text += "ADD result.color.primary.xyz, vertex.color, total;\n";
    text += R"(SUB offset, eye, position;
DP3 scalars.x, offset, offset;
RSQ scalars.x, scalars.x;
MUL offset.xyz, offset, scalars.x;
DP3 scalars.y, normal, offset;
MUL work.xyz, normal, scalars.y;
ADD work.xyz, work, work;
SUB result.texcoord[1].xyz, work, offset;
MOV result.texcoord[1].w, constants.y;
MAX scalars.y, scalars.y, constants.x;
SUB scalars.y, constants.y, scalars.y;
MUL scalars.y, scalars.y, scalars.y;
MOV total, vertex.texcoord[1];
MAD result.color.secondary.xyz, rim, scalars.y, total;
MOV result.color.secondary.w, constants.y;
SUB toLight, lights[0], position;
DP3 scalars.x, toLight, toLight;
RSQ scalars.z, scalars.x;
MUL toLight.xyz, toLight, scalars.z;
ADD toLight.xyz, toLight, offset;
DP3 scalars.w, toLight, toLight;
RSQ scalars.w, scalars.w;
MUL toLight.xyz, toLight, scalars.w;
DP3 scalars.w, normal, toLight;
MAX scalars.w, scalars.w, constants.x;
MUL scalars.w, scalars.w, scalars.w;
MUL scalars.w, scalars.w, scalars.w;
MUL scalars.w, scalars.w, scalars.w;
MUL scalars.w, scalars.w, scalars.w;
MAD scalars.x, -scalars.x, lights[0].w, constants.y;
MAX scalars.x, scalars.x, constants.x;
MUL scalars.w, scalars.w, scalars.x;
MUL result.color.primary.w, scalars.w, total.w;
MAD result.texcoord[2].x, total.w, shineRamp.x, shineRamp.y;
MOV result.texcoord[2].yzw, constants.zzzy;
MOV result.texcoord[3], vertex.texcoord[0];
)";
    text += FOG_TAIL;
    return text;
}

std::string UnlitProgram()
{
    std::string text = ProgramHead();
    text += "MOV result.color.primary, vertex.color;\n";
    text += "MOV result.color.secondary, constants.x;\n";
    text += FOG_TAIL;
    return text;
}

// Water: unit 0 the ripples' offsets (scrolling, env[18]: s, t, scale, and the reflection's strength), unit 1 the
// reflection at the pixel's place on the screen (clip position over w at each vertex: the NV2A has no projective
// offset read), unit 2 the water's own texture (scrolling by env[20]), lit by the baked light.
std::string WaterProgram()
{
    std::string text = ProgramHead();
    text += R"(MAD result.texcoord[0].xy, position.xzzz, liquid.z, liquid.xyyy;
MOV result.texcoord[0].zw, constants.xxxy;
RCP scalars.w, clip.w;
MUL scalars.xy, clip, scalars.w;
MAD result.texcoord[1].xy, scalars, constants.z, constants.z;
MOV result.texcoord[1].zw, constants.xxxy;
ADD result.texcoord[2].xy, vertex.texcoord[0], scroll;
MOV result.texcoord[2].zw, constants.xxxy;
MOV result.color.primary.xyz, vertex.color;
MOV result.color.primary.w, liquid.w;
MOV result.color.secondary, constants.x;
)";
    text += FOG_TAIL;
    return text;
}

// Lava: unit 0 slow broad offsets, unit 1 the lava's texture read through them (both scrolling); the primary colour
// its heat (env[31]: white molten, darker as it cools).
std::string LavaProgram()
{
    std::string text = ProgramHead();
    text += R"(MAD result.texcoord[0].xy, position.xzzz, liquid.z, liquid.xyyy;
MOV result.texcoord[0].zw, constants.xxxy;
ADD result.texcoord[1].xy, vertex.texcoord[0], scroll;
MOV result.texcoord[1].zw, constants.xxxy;
MOV result.color.primary, program.env[31];
MOV result.color.secondary, constants.x;
)";
    text += FOG_TAIL;
    return text;
}

// The world's depth alone (the bloom's occluders), with the cutaway so it matches what the screen shows.
std::string DepthWorldProgram()
{
    std::string text = ProgramHead();
    text += "MOV result.color.primary, constants.x;\n";
    text += "MOV result.color.secondary, constants.x;\n";
    text += "MOV result.fogcoord.x, constants.x;\n";
    text += "END\n";
    return text;
}

constexpr const char *SOLID_PROGRAM = R"(!!ARBvp1.0
PARAM mvp[4] = { state.matrix.mvp };
PARAM color = program.env[10];
PARAM constants = program.env[9];
DP4 result.position.x, mvp[0], vertex.position;
DP4 result.position.y, mvp[1], vertex.position;
DP4 result.position.z, mvp[2], vertex.position;
DP4 result.position.w, mvp[3], vertex.position;
MOV result.color.primary, color;
MOV result.color.secondary, constants.x;
MOV result.fogcoord.x, constants.x;
END
)";

enum class Program : uint8_t {
    REFLECTED_WORLD,
    FRAME,
    DEPTH_WORLD,
    BUMP_WORLD,
    ENTITY,
    UNLIT,
    SOLID,
    WATER,
    LAVA,
    MIST,
    COUNT,
};

// --- State

struct ChunkBuffers {
    GLuint vertexBuffer;
    GLuint indexBuffer;
    GLsizei indexCount;
    GLuint vertexCount;
    float minX, minZ, maxX, maxZ;
    uint32_t regionStart[REGIONS_PER_SIDE * REGIONS_PER_SIDE];
    uint32_t regionCount[REGIONS_PER_SIDE * REGIONS_PER_SIDE];
};

// The GL objects the renderer owns, and what this frame draws with.
struct RendererState {
    GLuint programs[static_cast<int>(Program::COUNT)];
    Textures textures;
    GLuint normalizationCube;
    GLuint environmentCube;
    GLuint shineRamp;
    GLuint waterOffsets;
    GLuint lavaOffsets;
    GLuint mistTexture;
    GLuint frameTexture;
    RenderTarget shadowMap;
    RenderTarget reflection;
    RenderTarget glow;
    RenderTarget glowAcross;
    RenderTarget glowBlurred;
    bool targetsReady;
    ChunkBuffers chunks[CHUNKS_PER_SIDE * CHUNKS_PER_SIDE];
    ChunkBuffers lava;
    ChunkBuffers water;
    std::vector<Vector3> waterCells;
    FrameSettings settings;
    float projection[16];
    float view[16];
    float lightProjection[16];
    float lightView[16];
    int visible[CHUNKS_PER_SIDE * CHUNKS_PER_SIDE];
    int visibleCount;
    int drawnChunks;
    int triangles;
};
RendererState state{};

bool LoadProgram(GLuint program, const char *name, const std::string &text)
{
    glBindProgramARB(GL_VERTEX_PROGRAM_ARB, program);
    glProgramStringARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, static_cast<GLsizei>(text.size()), text.c_str());
    GLint errorPosition = -1;
    glGetIntegerv(GL_PROGRAM_ERROR_POSITION_ARB, &errorPosition);
    if (errorPosition == -1)
        return true;
    Log("brick_and_mortal: vertex program %s at %d: %s\n", name, errorPosition, reinterpret_cast<const char *>(glGetString(GL_PROGRAM_ERROR_STRING_ARB)));
    return false;
}

void UseProgram(Program program)
{
    glEnable(GL_VERTEX_PROGRAM_ARB);
    glBindProgramARB(GL_VERTEX_PROGRAM_ARB, state.programs[static_cast<int>(program)]);
}

// The texture stage: the texture times the vertex colour, doubled for the baked light's headroom (overbright torches).
void SetDoubledModulate()
{
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 2.0f);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_ALPHA, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_ALPHA, GL_SRC_ALPHA);
    glTexEnvf(GL_TEXTURE_ENV, GL_ALPHA_SCALE, 1.0f);
}

void SetPlainModulate()
{
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
}

// Units 1 to 3 off (2D and cube), unit 0 on and active: the state every single-texture draw expects.
void ResetUnits()
{
    for (int unit = 3; unit >= 1; unit--) {
        glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_TEXTURE_CUBE_MAP);
    }
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_2D);
}

void BindUnit(int unit, GLenum target, GLuint texture)
{
    glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
    glBindTexture(target, texture);
    glEnable(target);
}

void FreeBuffers(ChunkBuffers &buffers)
{
    if (buffers.vertexBuffer != 0)
        glDeleteBuffers(1, &buffers.vertexBuffer);
    if (buffers.indexBuffer != 0)
        glDeleteBuffers(1, &buffers.indexBuffer);
    buffers = {};
}

void UploadMesh(ChunkBuffers &buffers, const ChunkMesh &mesh)
{
    FreeBuffers(buffers);
    buffers.minX = mesh.minX;
    buffers.minZ = mesh.minZ;
    buffers.maxX = mesh.maxX;
    buffers.maxZ = mesh.maxZ;
    std::memcpy(buffers.regionStart, mesh.regionStart, sizeof(buffers.regionStart));
    std::memcpy(buffers.regionCount, mesh.regionCount, sizeof(buffers.regionCount));
    if (mesh.indices.empty())
        return;
    glGenBuffers(1, &buffers.vertexBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffers.vertexBuffer);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(WorldVertex)), mesh.vertices.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &buffers.indexBuffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers.indexBuffer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(uint16_t)), mesh.indices.data(), GL_STATIC_DRAW);
    buffers.indexCount = static_cast<GLsizei>(mesh.indices.size());
    buffers.vertexCount = static_cast<GLuint>(mesh.vertices.size());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

// Points the arrays at a mesh's buffers: positions, normals, colours, texture coordinates 0 (the atlas) and, with
// tangents, 2 (the bump map's frame) and 3 (the block's centre, for the wall fade).
void BindBuffers(const ChunkBuffers &buffers, bool tangents)
{
    glBindBuffer(GL_ARRAY_BUFFER, buffers.vertexBuffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers.indexBuffer);
    glVertexPointer(3, GL_FLOAT, sizeof(WorldVertex), reinterpret_cast<const void *>(offsetof(WorldVertex, x)));
    glNormalPointer(GL_FLOAT, sizeof(WorldVertex), reinterpret_cast<const void *>(offsetof(WorldVertex, normalX)));
    glTexCoordPointer(2, GL_FLOAT, sizeof(WorldVertex), reinterpret_cast<const void *>(offsetof(WorldVertex, u)));
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(WorldVertex), reinterpret_cast<const void *>(offsetof(WorldVertex, color)));
    if (tangents) {
        glClientActiveTexture(GL_TEXTURE2);
        glTexCoordPointer(3, GL_FLOAT, sizeof(WorldVertex), reinterpret_cast<const void *>(offsetof(WorldVertex, tangentX)));
        glClientActiveTexture(GL_TEXTURE3);
        glTexCoordPointer(3, GL_FLOAT, sizeof(WorldVertex), reinterpret_cast<const void *>(offsetof(WorldVertex, blockX)));
    }
    glClientActiveTexture(GL_TEXTURE0);
}

void DrawBuffers(const ChunkBuffers &buffers, bool tangents)
{
    if (buffers.indexCount == 0)
        return;
    BindBuffers(buffers, tangents);
    glDrawRangeElements(GL_TRIANGLES, 0, buffers.vertexCount - 1, buffers.indexCount, GL_UNSIGNED_SHORT, nullptr);
    state.triangles += buffers.indexCount / 3;
}

void EnableWorldArrays(bool tangents)
{
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    if (tangents) {
        for (GLenum unit : {GL_TEXTURE2, GL_TEXTURE3}) {
            glClientActiveTexture(unit);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        }
    }
    glClientActiveTexture(GL_TEXTURE0);
}

void DisableArrays()
{
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    for (GLenum unit : {GL_TEXTURE1, GL_TEXTURE2, GL_TEXTURE3}) {
        glClientActiveTexture(unit);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    glClientActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

// Whether a box lies wholly outside one of the view's clip planes.
bool IsOutsideView(const float *m, float minX, float minY, float minZ, float maxX, float maxY, float maxZ)
{
    int outside[6] = {};
    for (int corner = 0; corner < 8; corner++) {
        float x = (corner & 1) ? maxX : minX;
        float y = (corner & 2) ? maxY : minY;
        float z = (corner & 4) ? maxZ : minZ;
        float cx = m[0] * x + m[4] * y + m[8] * z + m[12];
        float cy = m[1] * x + m[5] * y + m[9] * z + m[13];
        float cz = m[2] * x + m[6] * y + m[10] * z + m[14];
        float cw = m[3] * x + m[7] * y + m[11] * z + m[15];
        outside[0] += cx < -cw;
        outside[1] += cx > cw;
        outside[2] += cy < -cw;
        outside[3] += cy > cw;
        outside[4] += cz < -cw;
        outside[5] += cz > cw;
    }
    for (int plane = 0; plane < 6; plane++) {
        if (outside[plane] == 8)
            return true;
    }
    return false;
}

void Multiply4(const float *a, const float *b, float *out)
{
    for (int column = 0; column < 4; column++) {
        for (int row = 0; row < 4; row++) {
            float sum = 0.0f;
            for (int k = 0; k < 4; k++)
                sum += a[k * 4 + row] * b[column * 4 + k];
            out[column * 4 + row] = sum;
        }
    }
}

// A GL perspective projection (clip depth -1 to 1), symmetric, its half-extents at the near plane.
void FrustumMatrix(float halfWidth, float halfHeight, float nearDistance, float farDistance, float *out)
{
    std::memset(out, 0, 16 * sizeof(float));
    out[0] = nearDistance / halfWidth;
    out[5] = nearDistance / halfHeight;
    out[10] = -(farDistance + nearDistance) / (farDistance - nearDistance);
    out[11] = -1.0f;
    out[14] = -2.0f * farDistance * nearDistance / (farDistance - nearDistance);
}

void ProjectionMatrix(const Camera &camera, float *out)
{
    float aspect = static_cast<float>(screen.width) / static_cast<float>(screen.height);
    constexpr float NEAR = 10.0f;
    constexpr float FAR = 60.0f;
    float top = NEAR * std::tan(camera.verticalFieldOfView * 0.5f);
    FrustumMatrix(top * aspect, top, NEAR, FAR, out);
}

// A view from eye along its right, up and back axes.
void LookMatrix(Vector3 eye, Vector3 right, Vector3 up, Vector3 back, float *out)
{
    float matrix[16] = {right.x, up.x, back.x, 0.0f, right.y, up.y, back.y, 0.0f, right.z, up.z, back.z, 0.0f,
                        -xodk::math::Dot(right, eye), -xodk::math::Dot(up, eye), -xodk::math::Dot(back, eye), 1.0f};
    std::memcpy(out, matrix, sizeof(matrix));
}

void ViewMatrix(const Camera &camera, float *out)
{
    LookMatrix(camera.eye, camera.right, camera.up, -camera.forward, out);
}

void LoadCameraMatrices()
{
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(state.projection);
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(state.view);
}

// The chunks the camera sees, nearest first (front to back, so Z-cull rejects what nearer chunks hide).
void FindVisibleChunks()
{
    const Camera &camera = *state.settings.camera;
    struct Visible {
        int index;
        float distance;
    };
    Visible visible[CHUNKS_PER_SIDE * CHUNKS_PER_SIDE];
    int count = 0;
    for (int index = 0; index < CHUNKS_PER_SIDE * CHUNKS_PER_SIDE; index++) {
        const ChunkBuffers &chunk = state.chunks[index];
        if (chunk.indexCount == 0)
            continue;
        if (IsOutsideView(camera.viewProjection, chunk.minX, 0.0f, chunk.minZ, chunk.maxX, static_cast<float>(WALL_HEIGHT + 1), chunk.maxZ))
            continue;
        Vector3 centre{(chunk.minX + chunk.maxX) * 0.5f, 1.0f, (chunk.minZ + chunk.maxZ) * 0.5f};
        Vector3 offset = centre - camera.eye;
        visible[count++] = {index, xodk::math::Dot(offset, offset)};
    }
    std::sort(visible, visible + count, [](const Visible &a, const Visible &b) {
        return a.distance < b.distance;
    });
    for (int index = 0; index < count; index++)
        state.visible[index] = visible[index].index;
    state.visibleCount = count;
}

// Whether a chunk lies within reach of a point on the floor.
bool IsChunkNear(const ChunkBuffers &chunk, Vector3 point, float reach)
{
    return chunk.indexCount > 0 && chunk.maxX > point.x - reach && chunk.minX < point.x + reach && chunk.maxZ > point.z - reach &&
           chunk.minZ < point.z + reach;
}

void DrawBatchArrays(const Batch &batch)
{
    glDrawRangeElements(GL_TRIANGLES, 0, static_cast<GLuint>(batch.vertices.size() - 1), static_cast<GLsizei>(batch.indices.size()), GL_UNSIGNED_SHORT,
                        batch.indices.data());
    state.triangles += static_cast<int>(batch.indices.size() / 3);
}

void DrawSpriteArrays(const SpriteBatch &sprites)
{
    const SpriteVertex *vertices = sprites.vertices.data();
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(SpriteVertex), &vertices->x);
    glTexCoordPointer(2, GL_FLOAT, sizeof(SpriteVertex), &vertices->u);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(SpriteVertex), &vertices->color);
    glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(sprites.vertices.size()));
    state.triangles += static_cast<int>(sprites.vertices.size() / 2);
    DisableArrays();
}

// The lava: its texture read through slowly drifting offsets (a texture shader), brightened by the combiners.
void DrawLava()
{
    if (state.lava.indexCount == 0)
        return;
    float time = state.settings.time;
    UseProgram(Program::LAVA);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 18, time * 0.021f, time * 0.013f, 0.16f, 0.0f);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 20, time * 0.025f, time * 0.04f, 0.0f, 0.0f);
    BindUnit(0, GL_TEXTURE_2D, state.lavaOffsets);
    BindUnit(1, GL_TEXTURE_2D, state.textures.lava);
    const GLenum operations[4] = {GL_TEXTURE_2D, GL_OFFSET_TEXTURE_2D_NV, GL_NONE, GL_NONE};
    EnableOffsetShader(operations, LAVA_CHURN);
    SetUpLavaCombiners();
    glEnable(GL_REGISTER_COMBINERS_NV);
    EnableWorldArrays(false);
    DrawBuffers(state.lava, false);
    DisableArrays();
    glDisable(GL_REGISTER_COMBINERS_NV);
    DisableTextureShader();
    ResetUnits();
}

}  // namespace

// --- Transforms

Transform Compose(const Transform &a, const Transform &b)
{
    Transform result;
    result.axisX = a.Rotate(b.axisX);
    result.axisY = a.Rotate(b.axisY);
    result.axisZ = a.Rotate(b.axisZ);
    result.origin = a.Apply(b.origin);
    return result;
}

Transform TranslationOf(Vector3 offset)
{
    Transform result;
    result.origin = offset;
    return result;
}

Transform RotationY(float angle)
{
    float s = std::sin(angle);
    float c = std::cos(angle);
    Transform result;
    result.axisX = {c, 0.0f, -s};
    result.axisZ = {s, 0.0f, c};
    return result;
}

Transform RotationX(float angle)
{
    float s = std::sin(angle);
    float c = std::cos(angle);
    Transform result;
    result.axisY = {0.0f, c, s};
    result.axisZ = {0.0f, -s, c};
    return result;
}

Transform RotationZ(float angle)
{
    float s = std::sin(angle);
    float c = std::cos(angle);
    Transform result;
    result.axisX = {c, s, 0.0f};
    result.axisY = {-s, c, 0.0f};
    return result;
}

Transform ScaleOf(float scale)
{
    Transform result;
    result.axisX = {scale, 0.0f, 0.0f};
    result.axisY = {0.0f, scale, 0.0f};
    result.axisZ = {0.0f, 0.0f, scale};
    return result;
}

Transform AboutPivot(Vector3 pivot, const Transform &rotation)
{
    return Compose(TranslationOf(pivot), Compose(rotation, TranslationOf(-pivot)));
}

// --- Boxes

void AddBox(Batch &batch, const Transform &transform, Vector3 centre, Vector3 half, const BoxTiles &tiles, const BoxLook &look)
{
    struct BoxFace {
        Vector3 normal, right, up;
    };
    static constexpr BoxFace FACES[6] = {
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}}, {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
        {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}, {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},  {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
    };
    const Tile faceTiles[6] = {tiles.front, tiles.back, tiles.left, tiles.right, tiles.top, tiles.bottom};
    if (batch.vertices.size() + 24 > 65535)
        return;
    for (int face = 0; face < 6; face++) {
        const BoxFace &definition = FACES[face];
        Vector3 worldNormal = transform.Rotate(definition.normal);
        float length = xodk::math::Length(worldNormal);
        if (length > 0.0001f)
            worldNormal = worldNormal / length;
        // Faces turned up or towards the camera (+X +Z) read brighter, as the world's do.
        float shade = Clamp(0.62f + 0.38f * worldNormal.y + 0.1f * worldNormal.x + 0.06f * worldNormal.z, 0.4f, 1.0f);
        Vector3 color{look.light.x * look.tint.x * shade * 0.5f, look.light.y * look.tint.y * shade * 0.5f, look.light.z * look.tint.z * shade * 0.5f};
        uint32_t packed = PackColor(color.x, color.y, color.z, 1.0f);
        TileCoordinates tc = CoordinatesOf(faceTiles[face]);
        const float signs[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        const float uvs[4][2] = {{tc.u0, tc.v1}, {tc.u1, tc.v1}, {tc.u1, tc.v0}, {tc.u0, tc.v0}};
        uint16_t base = static_cast<uint16_t>(batch.vertices.size());
        for (int corner = 0; corner < 4; corner++) {
            Vector3 local{centre.x + half.x * (definition.normal.x + signs[corner][0] * definition.right.x + signs[corner][1] * definition.up.x),
                          centre.y + half.y * (definition.normal.y + signs[corner][0] * definition.right.y + signs[corner][1] * definition.up.y),
                          centre.z + half.z * (definition.normal.z + signs[corner][0] * definition.right.z + signs[corner][1] * definition.up.z)};
            Vector3 position = transform.Apply(local);
            batch.vertices.push_back({position.x, position.y, position.z, worldNormal.x, worldNormal.y, worldNormal.z, uvs[corner][0], uvs[corner][1],
                                      packed, look.glow.x, look.glow.y, look.glow.z, look.shine});
        }
        const uint16_t order[6] = {0, 1, 2, 0, 2, 3};
        for (uint16_t offset : order)
            batch.indices.push_back(static_cast<uint16_t>(base + offset));
    }
}

// --- Camera

Vector3 FadeToward(const Camera &camera)
{
    Vector3 toward{-camera.forward.x, 0.0f, -camera.forward.z};
    float length = LengthXZ(toward);
    return length > 0.001f ? toward / length : Vector3{1.0f, 0.0f, 0.0f};
}

void UpdateCamera(Camera &camera)
{
    Vector3 offset{std::sin(camera.yaw) * std::cos(camera.pitch), std::sin(camera.pitch), std::cos(camera.yaw) * std::cos(camera.pitch)};
    camera.eye = camera.target + camera.shake + offset * camera.distance;
    camera.forward = -offset;
    camera.right = xodk::math::Normalize(xodk::math::Cross(camera.forward, {0.0f, 1.0f, 0.0f}));
    camera.up = xodk::math::Cross(camera.right, camera.forward);
    float projection[16];
    float view[16];
    ProjectionMatrix(camera, projection);
    ViewMatrix(camera, view);
    Multiply4(projection, view, camera.viewProjection);
}

bool ProjectToScreen(const Camera &camera, Vector3 point, float &screenX, float &screenY)
{
    const float *m = camera.viewProjection;
    float cx = m[0] * point.x + m[4] * point.y + m[8] * point.z + m[12];
    float cy = m[1] * point.x + m[5] * point.y + m[9] * point.z + m[13];
    float cw = m[3] * point.x + m[7] * point.y + m[11] * point.z + m[15];
    if (cw <= 0.01f)
        return false;
    screenX = (cx / cw * 0.5f + 0.5f) * static_cast<float>(screen.width);
    screenY = (0.5f - cy / cw * 0.5f) * static_cast<float>(screen.height);
    return true;
}

// --- Set-up

bool InitializeRenderer(const Textures &textures)
{
    state.textures = textures;
    glGenProgramsARB(static_cast<GLsizei>(Program::COUNT), state.programs);
    struct Source {
        Program program;
        const char *name;
        std::string text;
    };
    const Source sources[] = {
        {Program::REFLECTED_WORLD, "reflected world", ReflectedWorldProgram()},
        {Program::FRAME, "wall outlines", FrameProgram()},
        {Program::DEPTH_WORLD, "depth of the world", DepthWorldProgram()},
        {Program::BUMP_WORLD, "bump world", BumpWorldProgram()},
        {Program::ENTITY, "entity", EntityProgram()},
        {Program::UNLIT, "unlit", UnlitProgram()},
        {Program::SOLID, "solid", SOLID_PROGRAM},
        {Program::WATER, "water", WaterProgram()},
        {Program::LAVA, "lava", LavaProgram()},
        {Program::MIST, "mist", MistProgram()},
    };
    bool loaded = true;
    for (const Source &source : sources)
        loaded = LoadProgram(state.programs[static_cast<int>(source.program)], source.name, source.text) && loaded;
    glDisable(GL_VERTEX_PROGRAM_ARB);

    // Every texture and target the effects use, made now: GPU memory made mid-frame stalls the frame.
    state.normalizationCube = MakeNormalizationCubeMap();
    state.environmentCube = MakeEnvironmentCubeMap();
    state.shineRamp = MakeShineRamp();
    state.waterOffsets = MakeOffsetTexture(0);
    state.lavaOffsets = MakeOffsetTexture(1);
    state.mistTexture = MakeMistTexture();
    state.frameTexture = MakeFrameTexture();
    bool targets = MakeShadowTarget(state.shadowMap, SHADOW_MAP_SIZE);
    targets = MakeColorTarget(state.reflection, REFLECTION_WIDTH, REFLECTION_HEIGHT, true) && targets;
    targets = MakeColorTarget(state.glow, screen.width / 4, screen.height / 4, true) && targets;
    targets = MakeColorTarget(state.glowAcross, screen.width / 8, screen.height / 8, false) && targets;
    targets = MakeColorTarget(state.glowBlurred, screen.width / 8, screen.height / 8, false) && targets;
    state.targetsReady = targets;
    if (!targets)
        Log("brick_and_mortal: a render target could not be made: no shadows, reflections or bloom\n");

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    const GLfloat black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    glFogfv(GL_FOG_COLOR, black);
    glAlphaFunc(GL_GREATER, 0.5f);
    glSecondaryColor3f(0.0f, 0.0f, 0.0f);
    return loaded;
}

void UploadWorld(const World &world)
{
    for (int index = 0; index < CHUNKS_PER_SIDE * CHUNKS_PER_SIDE; index++)
        UploadMesh(state.chunks[index], world.chunks[static_cast<size_t>(index)]);
    UploadMesh(state.lava, world.lava);
    UploadMesh(state.water, world.water);
    state.waterCells.clear();
    for (size_t vertex = 0; vertex < world.water.vertices.size(); vertex += 4) {
        const WorldVertex &corner = world.water.vertices[vertex];
        state.waterCells.push_back({corner.x + 0.5f, corner.y, corner.z - 0.5f});
    }
}

// --- The frame

void SetUpFrame(const FrameSettings &settings)
{
    state.settings = settings;
    state.drawnChunks = 0;
    state.triangles = 0;
    const Camera &camera = *settings.camera;
    ProjectionMatrix(camera, state.projection);
    ViewMatrix(camera, state.view);
    for (int light = 0; light < MAX_DYNAMIC_LIGHTS; light++) {
        if (light < settings.lightCount) {
            const DynamicLight &dynamic = settings.lights[light];
            glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, static_cast<GLuint>(light), dynamic.position.x, dynamic.position.y, dynamic.position.z,
                                       1.0f / (dynamic.radius * dynamic.radius));
            glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, static_cast<GLuint>(light + 4), dynamic.color.x * 0.5f, dynamic.color.y * 0.5f,
                                       dynamic.color.z * 0.5f, 0.0f);
        } else {
            glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, static_cast<GLuint>(light), 0.0f, -100.0f, 0.0f, 1.0f);
            glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, static_cast<GLuint>(light + 4), 0.0f, 0.0f, 0.0f, 0.0f);
        }
    }
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 8, settings.fogFocus.x, 0.0f, settings.fogFocus.z, 0.0f);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 9, 0.0f, 1.0f, 0.5f, 0.0f);
    // The wall fade: the hero's chest; the camera's right and up over the clear space's half-size on the screen; the
    // way to the camera on the floor. Off (no block is ever that much nearer) without a hero to see.
    Vector3 chest = settings.fadeCentre + Vector3{0.0f, FADE_CHEST, 0.0f};
    Vector3 fadeRight = camera.right / FADE_HALF_WIDTH;
    Vector3 fadeUp = camera.up / FADE_HALF_HEIGHT;
    Vector3 toward = FadeToward(camera);
    float sharpness = 1.0f / (FADE_OUTER_SCALE - 1.0f);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 26, chest.x, chest.y, chest.z, 0.0f);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 27, fadeRight.x, fadeRight.y, fadeRight.z, 0.0f);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 28, fadeUp.x, fadeUp.y, fadeUp.z, 0.0f);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 29, toward.x, 0.0f, toward.z, settings.fade ? FADE_NEARER : 1000.0f);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 30, sharpness, -sharpness, FADE_FAINTEST, FLOOR_TOP + 0.1f);
    Vector3 key = xodk::math::Normalize(KEY_DIRECTION);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 17, key.x, key.y, key.z, 0.0f);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 21, camera.eye.x, camera.eye.y, camera.eye.z, 1.0f);
    // The lava's heat: cooled, it darkens towards rock, its glow (and its share of the bloom) fading.
    float heat = Clamp(settings.lavaHeat, 0.0f, 1.0f);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 31, 0.2f + 0.8f * heat, 0.16f + 0.84f * heat, 0.15f + 0.85f * heat, 1.0f);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 22, 0.11f, 0.07f, 0.0f, 0.0f);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 23, settings.time * 0.031f, settings.time * 0.012f, 0.0f, 0.0f);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 24, -settings.time * 0.018f, settings.time * 0.026f, 0.0f, 0.0f);

    // The lantern's shadow map: a wide cone straight down from above the hero's head, reaching the lantern's radius
    // on the floor; its matrix takes a world point to the map's (s, t, depth, q).
    const DynamicLight &lantern = settings.lights[0];
    float height = std::max(1.0f, lantern.position.y - FLOOR_TOP);
    float spread = lantern.radius / height;
    constexpr float LIGHT_NEAR = 0.3f;
    float lightFar = height + 1.0f;
    float lightProjection[16];
    float lightView[16];
    FrustumMatrix(spread * LIGHT_NEAR, spread * LIGHT_NEAR, LIGHT_NEAR, lightFar, lightProjection);
    LookMatrix(lantern.position, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}, lightView);
    const float bias[16] = {0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.5f, 0.5f, 0.5f, 1.0f};
    float biasedProjection[16];
    float shadowMatrix[16];
    Multiply4(bias, lightProjection, biasedProjection);
    Multiply4(biasedProjection, lightView, shadowMatrix);
    for (int row = 0; row < 4; row++) {
        glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, static_cast<GLuint>(13 + row), shadowMatrix[row], shadowMatrix[4 + row], shadowMatrix[8 + row],
                                   shadowMatrix[12 + row]);
    }
    std::memcpy(state.lightProjection, lightProjection, sizeof(lightProjection));
    std::memcpy(state.lightView, lightView, sizeof(lightView));
    glFogf(GL_FOG_START, settings.fogStart);
    glFogf(GL_FOG_END, settings.fogEnd);
    FindVisibleChunks();
}

void RenderShadowMap(std::initializer_list<const Batch *> casters)
{
    if (!state.targetsReady)
        return;
    const DynamicLight &lantern = state.settings.lights[0];
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, state.shadowMap.framebuffer);
    glViewport(0, 0, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(state.lightProjection);
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(state.lightView);
    UseProgram(Program::SOLID);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);
    // Pushed back a little, so a surface does not shadow itself where its depth and the map's agree.
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);
    glEnableClientState(GL_VERTEX_ARRAY);
    for (const ChunkBuffers &chunk : state.chunks) {
        if (!IsChunkNear(chunk, lantern.position, lantern.radius + 1.0f))
            continue;
        glBindBuffer(GL_ARRAY_BUFFER, chunk.vertexBuffer);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, chunk.indexBuffer);
        glVertexPointer(3, GL_FLOAT, sizeof(WorldVertex), reinterpret_cast<const void *>(offsetof(WorldVertex, x)));
        glDrawRangeElements(GL_TRIANGLES, 0, chunk.vertexCount - 1, chunk.indexCount, GL_UNSIGNED_SHORT, nullptr);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    for (const Batch *batch : casters) {
        if (batch->indices.empty())
            continue;
        glVertexPointer(3, GL_FLOAT, sizeof(EntityVertex), &batch->vertices.data()->x);
        DrawBatchArrays(*batch);
    }
    DisableArrays();
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_2D);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
}

bool RenderReflection(std::initializer_list<const Batch *> batches, const SpriteBatch &glows)
{
    if (!state.targetsReady)
        return false;
    // The water near the hero, and its bounds: only the chunks round it can show in it.
    Vector3 hero = state.settings.fadeCentre;
    float low[2] = {1e9f, 1e9f};
    float high[2] = {-1e9f, -1e9f};
    for (const Vector3 &cell : state.waterCells) {
        if (DistanceXZ(cell, hero) >= REFLECTION_REACH)
            continue;
        low[0] = std::min(low[0], cell.x);
        low[1] = std::min(low[1], cell.z);
        high[0] = std::max(high[0], cell.x);
        high[1] = std::max(high[1], cell.z);
    }
    if (low[0] > high[0])
        return false;
    constexpr float MIRRORED_REACH = 4.0f;
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, state.reflection.framebuffer);
    glViewport(0, 0, REFLECTION_WIDTH, REFLECTION_HEIGHT);
    glClearColor(0.02f, 0.03f, 0.05f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    // The camera's view of the world mirrored in the water's plane: y becomes 2h - y. Mirroring turns every triangle's
    // winding round. A clip plane keeps only what stands above the water, the characters and glows as well as the
    // world: XODK clips ARB programs that put the projection last, through a texture stage from unit 3 down (this
    // pass's draws use units 0 to 2).
    const float mirror[16] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 2.0f * WATER_SURFACE, 0.0f, 1.0f};
    float mirrored[16];
    Multiply4(state.view, mirror, mirrored);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(state.projection);
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(mirrored);
    // In the space of the matrix loaded now, the world's: y above the water.
    const GLdouble aboveWater[4] = {0.0, 1.0, 0.0, -static_cast<GLdouble>(WATER_SURFACE)};
    glClipPlane(GL_CLIP_PLANE0, aboveWater);
    glEnable(GL_CLIP_PLANE0);
    glFrontFace(GL_CW);
    glEnable(GL_FOG);
    UseProgram(Program::REFLECTED_WORLD);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, state.textures.atlas);
    SetDoubledModulate();
    EnableWorldArrays(false);
    // Region by region: only the cells round the water can stand in its mirror image.
    for (const ChunkBuffers &chunk : state.chunks) {
        bool overWater = chunk.indexCount > 0 && chunk.maxX > low[0] - MIRRORED_REACH && chunk.minX < high[0] + MIRRORED_REACH &&
                         chunk.maxZ > low[1] - MIRRORED_REACH && chunk.minZ < high[1] + MIRRORED_REACH;
        if (!overWater)
            continue;
        BindBuffers(chunk, false);
        for (int region = 0; region < REGIONS_PER_SIDE * REGIONS_PER_SIDE; region++) {
            float regionX = chunk.minX + static_cast<float>((region % REGIONS_PER_SIDE) * REGION_SIZE);
            float regionZ = chunk.minZ + static_cast<float>((region / REGIONS_PER_SIDE) * REGION_SIZE);
            bool near = regionX + REGION_SIZE > low[0] - MIRRORED_REACH && regionX < high[0] + MIRRORED_REACH &&
                        regionZ + REGION_SIZE > low[1] - MIRRORED_REACH && regionZ < high[1] + MIRRORED_REACH;
            if (!near || chunk.regionCount[region] == 0)
                continue;
            glDrawRangeElements(GL_TRIANGLES, 0, chunk.vertexCount - 1, static_cast<GLsizei>(chunk.regionCount[region]), GL_UNSIGNED_SHORT,
                                reinterpret_cast<const void *>(static_cast<uintptr_t>(chunk.regionStart[region]) * sizeof(uint16_t)));
        }
    }
    DisableArrays();
    for (const Batch *batch : batches)
        DrawEntities(*batch, true);
    DrawSprites(glows, true);
    glDisable(GL_CLIP_PLANE0);
    glFrontFace(GL_CCW);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    return true;
}

void BeginScene()
{
    glViewport(0, 0, screen.width, screen.height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    LoadCameraMatrices();
    glEnable(GL_FOG);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_2D);
}

// Binds the per-pixel lighting's four units and combiners for the world.
void BeginLitWorld()
{
    UseProgram(Program::BUMP_WORLD);
    BindUnit(0, GL_TEXTURE_2D, state.textures.atlas);
    BindUnit(1, GL_TEXTURE_2D, state.textures.normals);
    BindUnit(2, GL_TEXTURE_CUBE_MAP, state.normalizationCube);
    BindUnit(3, GL_TEXTURE_2D, state.shadowMap.texture);
    glActiveTexture(GL_TEXTURE0);
    const DynamicLight &lantern = state.settings.lights[0];
    const GLfloat lanternHalf[4] = {lantern.color.x * 0.5f, lantern.color.y * 0.5f, lantern.color.z * 0.5f, 1.0f};
    SetUpWorldCombiners(lanternHalf, LANTERN_SPECULAR);
    glEnable(GL_REGISTER_COMBINERS_NV);
    EnableWorldArrays(true);
}

void EndLitWorld()
{
    DisableArrays();
    glDisable(GL_REGISTER_COMBINERS_NV);
    glDisable(GL_PER_STAGE_CONSTANTS_NV);
    glDisable(GL_ALPHA_TEST);
    ResetUnits();
}

// Whether a chunk lies near enough to the hero to hold walls the fade touches.
bool CanFade(const ChunkBuffers &chunk)
{
    // Nothing farther than this from the hero can cover them on the screen.
    return state.settings.fade && IsChunkNear(chunk, state.settings.fadeCentre, 7.0f);
}

// Draws a chunk's regions the camera sees, consecutive ones in one draw (their triangles lie in one run).
void DrawVisibleRegions(const ChunkBuffers &chunk)
{
    const float *view = state.settings.camera->viewProjection;
    constexpr float TOP = static_cast<float>(WALL_HEIGHT + 1);
    uint32_t runStart = 0;
    uint32_t runCount = 0;
    auto flush = [&chunk, &runStart, &runCount]() {
        if (runCount == 0)
            return;
        glDrawRangeElements(GL_TRIANGLES, 0, chunk.vertexCount - 1, static_cast<GLsizei>(runCount), GL_UNSIGNED_SHORT,
                            reinterpret_cast<const void *>(static_cast<uintptr_t>(runStart) * sizeof(uint16_t)));
        state.triangles += static_cast<int>(runCount / 3);
        runCount = 0;
    };
    for (int region = 0; region < REGIONS_PER_SIDE * REGIONS_PER_SIDE; region++) {
        if (chunk.regionCount[region] == 0)
            continue;
        float lowX = chunk.minX + static_cast<float>((region % REGIONS_PER_SIDE) * REGION_SIZE);
        float lowZ = chunk.minZ + static_cast<float>((region / REGIONS_PER_SIDE) * REGION_SIZE);
        if (IsOutsideView(view, lowX, 0.0f, lowZ, lowX + REGION_SIZE, TOP, lowZ + REGION_SIZE)) {
            flush();
            continue;
        }
        if (runCount == 0)
            runStart = chunk.regionStart[region];
        if (runStart + runCount != chunk.regionStart[region]) {
            flush();
            runStart = chunk.regionStart[region];
        }
        runCount += chunk.regionCount[region];
    }
    flush();
}

void DrawWorld()
{
    BeginLitWorld();
    // Solid everywhere; near the hero, the alpha test leaves out what the fade made see-through (drawn later). Only
    // the regions in view: a chunk at the screen's edge is mostly off it, and the world's vertex program is long.
    for (int index = 0; index < state.visibleCount; index++) {
        const ChunkBuffers &chunk = state.chunks[state.visible[index]];
        if (CanFade(chunk)) {
            glAlphaFunc(GL_GREATER, 0.98f);
            glEnable(GL_ALPHA_TEST);
        } else {
            glDisable(GL_ALPHA_TEST);
        }
        BindBuffers(chunk, true);
        DrawVisibleRegions(chunk);
    }
    state.drawnChunks = state.visibleCount;
    EndLitWorld();
}

// Draws the regions of the chunks near the hero that hold blocks the fade may reach: those the solid pass left out.
// A region is drawn when the box its block centres span, seen on the screen (along the camera's right and up, from
// the hero's chest), meets the fade's outer ellipse, and some of its blocks stand far enough towards the camera: the
// vertex program's own test on each block, so every block left out is drawn here. Far to near, so they blend in order.
void DrawFadeRegions()
{
    const Camera &camera = *state.settings.camera;
    Vector3 chest = state.settings.fadeCentre + Vector3{0.0f, FADE_CHEST, 0.0f};
    Vector3 toward = FadeToward(camera);
    float reachX = FADE_HALF_WIDTH * std::sqrt(FADE_OUTER_SCALE);
    float reachY = FADE_HALF_HEIGHT * std::sqrt(FADE_OUTER_SCALE);
    for (int index = state.visibleCount - 1; index >= 0; index--) {
        const ChunkBuffers &chunk = state.chunks[state.visible[index]];
        if (!CanFade(chunk))
            continue;
        BindBuffers(chunk, true);
        for (int region = REGIONS_PER_SIDE * REGIONS_PER_SIDE - 1; region >= 0; region--) {
            if (chunk.regionCount[region] == 0)
                continue;
            float lowX = chunk.minX + static_cast<float>((region % REGIONS_PER_SIDE) * REGION_SIZE) + 0.5f;
            float lowZ = chunk.minZ + static_cast<float>((region / REGIONS_PER_SIDE) * REGION_SIZE) + 0.5f;
            constexpr float SPAN = REGION_SIZE - 1.0f;
            float minRight = 1e9f;
            float maxRight = -1e9f;
            float minUp = 1e9f;
            float maxUp = -1e9f;
            float maxToward = -1e9f;
            for (int corner = 0; corner < 8; corner++) {
                Vector3 centre{lowX + ((corner & 1) ? SPAN : 0.0f), (corner & 2) ? static_cast<float>(WALL_HEIGHT) + 0.5f : 1.5f,
                               lowZ + ((corner & 4) ? SPAN : 0.0f)};
                Vector3 offset = centre - chest;
                float along = xodk::math::Dot(offset, camera.right);
                float upward = xodk::math::Dot(offset, camera.up);
                minRight = std::min(minRight, along);
                maxRight = std::max(maxRight, along);
                minUp = std::min(minUp, upward);
                maxUp = std::max(maxUp, upward);
                maxToward = std::max(maxToward, offset.x * toward.x + offset.z * toward.z);
            }
            bool meets = minRight < reachX && maxRight > -reachX && minUp < reachY && maxUp > -reachY && maxToward >= FADE_NEARER;
            if (!meets)
                continue;
            glDrawRangeElements(GL_TRIANGLES, 0, chunk.vertexCount - 1, static_cast<GLsizei>(chunk.regionCount[region]), GL_UNSIGNED_SHORT,
                                reinterpret_cast<const void *>(static_cast<uintptr_t>(chunk.regionStart[region]) * sizeof(uint16_t)));
            state.triangles += static_cast<int>(chunk.regionCount[region] / 3);
        }
    }
}

void DrawFadedWalls()
{
    if (!state.settings.fade)
        return;
    // What the solid pass left out has no depth of its own: GL_LESS rejects every solid pixel (its depth equal)
    // before it is shaded, through Z-cull, so these passes cost the left-out pixels alone.
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_LESS);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // The faded blocks, lit per pixel as the rest of the world, their alpha the fade.
    BeginLitWorld();
    glAlphaFunc(GL_LEQUAL, 0.98f);
    glEnable(GL_ALPHA_TEST);
    DrawFadeRegions();
    glDisable(GL_REGISTER_COMBINERS_NV);
    glDisable(GL_PER_STAGE_CONSTANTS_NV);
    glDisable(GL_ALPHA_TEST);
    ResetUnits();

    // Each faded block's outline in a light grey, as strong as its fade: the walls' places stay plain.
    UseProgram(Program::FRAME);
    BindUnit(0, GL_TEXTURE_2D, state.frameTexture);
    static const GLfloat FRAME_GREY[4] = {0.72f, 0.74f, 0.8f, 1.0f};
    glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, FRAME_GREY);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_REPLACE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_CONSTANT);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 1.0f);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_ALPHA, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_ALPHA, GL_SRC_ALPHA);
    glTexEnvf(GL_TEXTURE_ENV, GL_ALPHA_SCALE, 2.0f);
    glDepthFunc(GL_LEQUAL);
    DrawFadeRegions();
    DisableArrays();
    ResetUnits();
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glAlphaFunc(GL_GREATER, 0.5f);
}

void DrawEntities(const Batch &batch, bool reflected, float rim)
{
    if (batch.indices.empty())
        return;
    UseProgram(Program::ENTITY);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 25, ENTITY_RIM.x * rim, ENTITY_RIM.y * rim, ENTITY_RIM.z * rim, 0.0f);
    // In the mirror image the clip plane needs unit 3: the atlas alone there (the reflection is small and rippled).
    if (!reflected) {
        BindUnit(1, GL_TEXTURE_CUBE_MAP, state.environmentCube);
        BindUnit(2, GL_TEXTURE_2D, state.shineRamp);
        BindUnit(3, GL_TEXTURE_2D, state.textures.normals);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, state.textures.atlas);
    SetDoubledModulate();
    const EntityVertex *vertices = batch.vertices.data();
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(EntityVertex), &vertices->x);
    glNormalPointer(GL_FLOAT, sizeof(EntityVertex), &vertices->normalX);
    glTexCoordPointer(2, GL_FLOAT, sizeof(EntityVertex), &vertices->u);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(EntityVertex), &vertices->color);
    glClientActiveTexture(GL_TEXTURE1);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, sizeof(EntityVertex), &vertices->glowRed);
    glClientActiveTexture(GL_TEXTURE0);
    SetUpEntityCombiners(ENTITY_SPECULAR, !reflected);
    glEnable(GL_REGISTER_COMBINERS_NV);
    DrawBatchArrays(batch);
    glDisable(GL_REGISTER_COMBINERS_NV);
    glDisable(GL_PER_STAGE_CONSTANTS_NV);
    DisableArrays();
    ResetUnits();
}

void DrawLiquids()
{
    DrawLava();
    if (state.water.indexCount == 0)
        return;
    // Water: the reflection read through the ripples (a texture shader's offset read), mixed with the lit water.
    float time = state.settings.time;
    UseProgram(Program::WATER);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 18, time * 0.03f, time * 0.02f, 0.22f, 0.6f);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 20, time * 0.04f, -time * 0.025f, 0.0f, 0.0f);
    BindUnit(0, GL_TEXTURE_2D, state.waterOffsets);
    BindUnit(1, GL_TEXTURE_2D, state.reflection.texture);
    BindUnit(2, GL_TEXTURE_2D, state.textures.water);
    const GLenum operations[4] = {GL_TEXTURE_2D, GL_OFFSET_TEXTURE_2D_NV, GL_TEXTURE_2D, GL_NONE};
    EnableOffsetShader(operations, RIPPLE_STRENGTH);
    SetUpWaterCombiners();
    glEnable(GL_REGISTER_COMBINERS_NV);
    EnableWorldArrays(false);
    DrawBuffers(state.water, false);
    DisableArrays();
    glDisable(GL_REGISTER_COMBINERS_NV);
    glDisable(GL_PER_STAGE_CONSTANTS_NV);
    DisableTextureShader();
    ResetUnits();
}

void DrawShadows(const SpriteBatch &shadows)
{
    if (shadows.vertices.empty())
        return;
    UseProgram(Program::UNLIT);
    glBindTexture(GL_TEXTURE_2D, state.textures.dot);
    SetPlainModulate();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -2.0f);
    glDisable(GL_CULL_FACE);
    DrawSpriteArrays(shadows);
    glEnable(GL_CULL_FACE);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void DrawSilhouettes(const Batch &batch, Vector4 color)
{
    if (batch.indices.empty())
        return;
    UseProgram(Program::SOLID);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 10, color.x, color.y, color.z, color.w);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_FOG);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_GREATER);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(EntityVertex), &batch.vertices.data()->x);
    DrawBatchArrays(batch);
    DisableArrays();
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_FOG);
    glEnable(GL_TEXTURE_2D);
}

void DrawSprites(const SpriteBatch &sprites, bool additive)
{
    if (sprites.vertices.empty())
        return;
    UseProgram(Program::UNLIT);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, additive ? state.textures.dot : state.textures.atlas);
    SetPlainModulate();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    DrawSpriteArrays(sprites);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void DrawSmoke(const SpriteBatch &smoke)
{
    if (smoke.vertices.empty())
        return;
    UseProgram(Program::UNLIT);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, state.textures.dot);
    SetPlainModulate();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    DrawSpriteArrays(smoke);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void DrawMist(const SpriteBatch &mist)
{
    if (mist.vertices.empty())
        return;
    UseProgram(Program::MIST);
    BindUnit(0, GL_TEXTURE_2D, state.mistTexture);
    BindUnit(1, GL_TEXTURE_2D, state.mistTexture);
    glActiveTexture(GL_TEXTURE0);
    SetUpMistCombiners();
    glEnable(GL_REGISTER_COMBINERS_NV);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    DrawSpriteArrays(mist);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_REGISTER_COMBINERS_NV);
    ResetUnits();
}

void EndScene()
{
    glDisable(GL_VERTEX_PROGRAM_ARB);
    glDisable(GL_FOG);
}

void RenderGrade(Vector3 tint)
{
    constexpr float VIGNETTE = 0.45f;
    const float colour[3] = {tint.x, tint.y, tint.z};
    GradeFrame(colour, VIGNETTE, screen.width, screen.height);
    glViewport(0, 0, screen.width, screen.height);
}

void RenderBloom(const SpriteBatch &glows)
{
    if (!state.targetsReady)
        return;
    // Gather what shines at a quarter of the screen: the world first as depth alone (it hides what is behind it),
    // then the lava and every glow, in a 32-bit target (faint light added in layers to 16-bit colour rounds away).
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, state.glow.framebuffer);
    glViewport(0, 0, state.glow.width, state.glow.height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    LoadCameraMatrices();
    glEnable(GL_FOG);
    glEnable(GL_TEXTURE_2D);
    DrawLava();
    DrawSprites(glows, true);
    glDisable(GL_VERTEX_PROGRAM_ARB);
    glDisable(GL_FOG);
    // Blur across into an eighth of the screen, then down, four bilinear taps a pass; add it and the core once.
    static const float ACROSS_TAPS[4] = {-3.0f, -1.0f, 1.0f, 3.0f};
    static const float DOWN_TAPS[4] = {-2.5f, -0.5f, 0.5f, 2.5f};
    BlurPass(state.glow, state.glowAcross, ACROSS_TAPS, 1.0f, 0.0f);
    BlurPass(state.glowAcross, state.glowBlurred, DOWN_TAPS, 0.0f, 1.0f);
    AddGlow(state.glowBlurred, state.glow, BLOOM_WIDE, BLOOM_CORE, screen.width, screen.height);
    glViewport(0, 0, screen.width, screen.height);
}

// --- Sprites

void AddBillboard(SpriteBatch &batch, const Camera &camera, Vector3 centre, float size, uint32_t color, Tile tile)
{
    TileCoordinates tc = CoordinatesOf(tile);
    // A little inside the tile, so neighbouring tiles never bleed in.
    float inset = 0.5f / ATLAS_SIZE;
    Vector3 right = camera.right * (size * 0.5f);
    Vector3 up = camera.up * (size * 0.5f);
    Vector3 a = centre - right - up;
    Vector3 b = centre + right - up;
    Vector3 c = centre + right + up;
    Vector3 d = centre - right + up;
    batch.vertices.push_back({a.x, a.y, a.z, tc.u0 + inset, tc.v1 - inset, color});
    batch.vertices.push_back({b.x, b.y, b.z, tc.u1 - inset, tc.v1 - inset, color});
    batch.vertices.push_back({c.x, c.y, c.z, tc.u1 - inset, tc.v0 + inset, color});
    batch.vertices.push_back({d.x, d.y, d.z, tc.u0 + inset, tc.v0 + inset, color});
}

void AddBillboardDot(SpriteBatch &batch, const Camera &camera, Vector3 centre, float size, uint32_t color)
{
    Vector3 right = camera.right * (size * 0.5f);
    Vector3 up = camera.up * (size * 0.5f);
    Vector3 a = centre - right - up;
    Vector3 b = centre + right - up;
    Vector3 c = centre + right + up;
    Vector3 d = centre - right + up;
    batch.vertices.push_back({a.x, a.y, a.z, 0.0f, 1.0f, color});
    batch.vertices.push_back({b.x, b.y, b.z, 1.0f, 1.0f, color});
    batch.vertices.push_back({c.x, c.y, c.z, 1.0f, 0.0f, color});
    batch.vertices.push_back({d.x, d.y, d.z, 0.0f, 0.0f, color});
}

void AddFloorDecal(SpriteBatch &batch, Vector3 centre, float radius, uint32_t color)
{
    float y = centre.y + 0.02f;
    batch.vertices.push_back({centre.x - radius, y, centre.z + radius, 0.0f, 1.0f, color});
    batch.vertices.push_back({centre.x + radius, y, centre.z + radius, 1.0f, 1.0f, color});
    batch.vertices.push_back({centre.x + radius, y, centre.z - radius, 1.0f, 0.0f, color});
    batch.vertices.push_back({centre.x - radius, y, centre.z - radius, 0.0f, 0.0f, color});
}

// --- HUD

void AddHudRect(HudBatch &batch, float x, float y, float width, float height, uint32_t color)
{
    TileCoordinates tc = CoordinatesOf(Tile::WHITE);
    float u = (tc.u0 + tc.u1) * 0.5f;
    float v = (tc.v0 + tc.v1) * 0.5f;
    batch.vertices.push_back({x, y, u, v, color});
    batch.vertices.push_back({x, y + height, u, v, color});
    batch.vertices.push_back({x + width, y + height, u, v, color});
    batch.vertices.push_back({x + width, y, u, v, color});
}

void AddHudTile(HudBatch &batch, float x, float y, float size, Tile tile, uint32_t color)
{
    TileCoordinates tc = CoordinatesOf(tile);
    batch.vertices.push_back({x, y, tc.u0, tc.v0, color});
    batch.vertices.push_back({x, y + size, tc.u0, tc.v1, color});
    batch.vertices.push_back({x + size, y + size, tc.u1, tc.v1, color});
    batch.vertices.push_back({x + size, y, tc.u1, tc.v0, color});
}

void DrawHud(const HudBatch &batch)
{
    if (batch.vertices.empty())
        return;
    glDisable(GL_VERTEX_PROGRAM_ARB);
    glDisable(GL_FOG);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, static_cast<double>(screen.width), static_cast<double>(screen.height), 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, state.textures.atlas);
    SetPlainModulate();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const HudVertex *vertices = batch.vertices.data();
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, sizeof(HudVertex), &vertices->x);
    glTexCoordPointer(2, GL_FLOAT, sizeof(HudVertex), &vertices->u);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(HudVertex), &vertices->color);
    glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(batch.vertices.size()));
    DisableArrays();
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

int GetDrawnChunkCount()
{
    return state.drawnChunks;
}

int GetDrawnTriangleCount()
{
    return state.triangles;
}

}  // namespace brick_and_mortal
