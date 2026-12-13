// The NV2A feature set behind Brick & Mortal's picture, after the SDK's gl_per_pixel_lighting, gl_water, gl_glow and
// gl_shadow samples: render targets, the textures the texture shaders and combiners read, and the combiner set-ups.

#include "render/nv2a_effects.hpp"

#include "maths/maths.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace brick_and_mortal {

namespace {

// -1 to 1 as 0 to 255, 0 as 128: the combiners' expand mapping (2x - 1) reads it back.
GLubyte EncodeSigned(float value)
{
    return static_cast<GLubyte>(std::lround((value * 0.5f + 0.5f) * 255.0f));
}

// --- Combiner inputs

// One input: a register, its mapping, the part read (GL_RGB, GL_ALPHA, or GL_BLUE for a dot product in an alpha portion).
struct Input {
    GLenum source;
    GLenum mapping;
    GLenum part;
};

constexpr Input ZERO_RGB{GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB};
constexpr Input ONE_RGB{GL_ZERO, GL_UNSIGNED_INVERT_NV, GL_RGB};
constexpr Input ZERO_ALPHA{GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA};
constexpr Input STAGE_CONSTANT{GL_CONSTANT_COLOR0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB};

// A stage portion whole: A x B to product, C x D to secondProduct (dot products when dots), their sum to sum, scaled,
// with the stage's constant 0 colour when colour is not null.
void SetStage(int stage, GLenum portion, Input a, Input b, Input c, Input d, GLenum product, GLenum secondProduct, GLenum sum, bool dots = false,
              const GLfloat *colour = nullptr, GLenum scale = GL_NONE, bool secondDot = false)
{
    auto combiner = static_cast<GLenum>(GL_COMBINER0_NV + stage);
    const Input inputs[4] = {a, b, c, d};
    for (int variable = 0; variable < 4; variable++) {
        glCombinerInputNV(combiner, portion, static_cast<GLenum>(GL_VARIABLE_A_NV + variable), inputs[variable].source, inputs[variable].mapping,
                          inputs[variable].part);
    }
    GLboolean dot = dots ? GL_TRUE : GL_FALSE;
    GLboolean second = dots || secondDot ? GL_TRUE : GL_FALSE;
    glCombinerOutputNV(combiner, portion, product, secondProduct, sum, scale, GL_NONE, dot, second, GL_FALSE);
    if (colour != nullptr)
        glCombinerStageParameterfvNV(combiner, GL_CONSTANT_COLOR0_NV, colour);
}

void SetIdle(int stage, GLenum portion)
{
    if (portion == GL_RGB)
        SetStage(stage, GL_RGB, ZERO_RGB, ZERO_RGB, ZERO_RGB, ZERO_RGB, GL_DISCARD_NV, GL_DISCARD_NV, GL_DISCARD_NV);
    else
        SetStage(stage, GL_ALPHA, ZERO_ALPHA, ZERO_ALPHA, ZERO_ALPHA, ZERO_ALPHA, GL_DISCARD_NV, GL_DISCARD_NV, GL_DISCARD_NV);
}

// The final combiner: fog over spare 0 (A = the fog factor, B = spare 0, C = the fog's colour), alpha 1.
void SetFinalFogged()
{
    glFinalCombinerInputNV(GL_VARIABLE_A_NV, GL_FOG, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
    glFinalCombinerInputNV(GL_VARIABLE_B_NV, GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_C_NV, GL_FOG, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_D_NV, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_E_NV, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_F_NV, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_G_NV, GL_ZERO, GL_UNSIGNED_INVERT_NV, GL_ALPHA);
}

// The final combiner passes spare 0 on, alpha 1.
void SetFinalSpare0()
{
    for (GLenum variable : {GL_VARIABLE_A_NV, GL_VARIABLE_B_NV, GL_VARIABLE_C_NV, GL_VARIABLE_E_NV, GL_VARIABLE_F_NV})
        glFinalCombinerInputNV(variable, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_D_NV, GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_G_NV, GL_ZERO, GL_UNSIGNED_INVERT_NV, GL_ALPHA);
}

// Stage's colour: scale x (a + b) into output.
void SetSum(GLenum stage, GLenum a, GLenum b, GLenum output, GLenum scale)
{
    glCombinerInputNV(stage, GL_RGB, GL_VARIABLE_A_NV, a, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glCombinerInputNV(stage, GL_RGB, GL_VARIABLE_B_NV, GL_ZERO, GL_UNSIGNED_INVERT_NV, GL_RGB);
    glCombinerInputNV(stage, GL_RGB, GL_VARIABLE_C_NV, b, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glCombinerInputNV(stage, GL_RGB, GL_VARIABLE_D_NV, GL_ZERO, GL_UNSIGNED_INVERT_NV, GL_RGB);
    glCombinerOutputNV(stage, GL_RGB, GL_DISCARD_NV, GL_DISCARD_NV, output, scale, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
    glCombinerOutputNV(stage, GL_ALPHA, GL_DISCARD_NV, GL_DISCARD_NV, GL_DISCARD_NV, GL_NONE, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
}

// --- Flat passes

void BeginFlatPass(const RenderTarget *target, int screenWidth, int screenHeight)
{
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, target != nullptr ? target->framebuffer : 0);
    glViewport(0, 0, target != nullptr ? target->width : screenWidth, target != nullptr ? target->height : screenHeight);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0.0, 1.0, 0.0, 1.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glDisable(GL_VERTEX_PROGRAM_ARB);
}

void EndFlatPass()
{
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
}

// Binds textures to units 0 up and enables 2D texturing there only.
void BindUnits(std::initializer_list<GLuint> textures)
{
    int unit = 0;
    for (GLuint texture : textures) {
        glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
        glBindTexture(GL_TEXTURE_2D, texture);
        glEnable(GL_TEXTURE_2D);
        unit++;
    }
    for (; unit < 4; unit++) {
        glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
        glDisable(GL_TEXTURE_2D);
    }
    glActiveTexture(GL_TEXTURE0);
}

// A quad over the viewport, unit u's coordinates moved by offsets[u][0..1] (0-1 units of its texture).
void DrawViewportQuad(const float offsets[4][2])
{
    constexpr float CORNERS[4][2] = {{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}};
    glBegin(GL_QUADS);
    for (const auto &corner : CORNERS) {
        for (int unit = 0; unit < 4; unit++)
            glMultiTexCoord2f(static_cast<GLenum>(GL_TEXTURE0 + unit), corner[0] + offsets[unit][0], corner[1] + offsets[unit][1]);
        glVertex2f(corner[0], corner[1]);
    }
    glEnd();
}

}  // namespace

// --- Targets and textures

bool MakeColorTarget(RenderTarget &target, int width, int height, bool withDepth)
{
    target.width = width;
    target.height = height;
    glGenTextures(1, &target.texture);
    glBindTexture(GL_TEXTURE_2D, target.texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // BGRA, the GPU's own order: given as RGBA, the first draw into it would convert it on the CPU.
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
    glGenFramebuffersEXT(1, &target.framebuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, target.framebuffer);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, target.texture, 0);
    if (withDepth) {
        glGenRenderbuffersEXT(1, &target.depth);
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, target.depth);
        glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_DEPTH24_STENCIL8_EXT, width, height);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, target.depth);
    }
    bool complete = glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT;
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    return complete;
}

bool MakeShadowTarget(RenderTarget &target, int size)
{
    target.width = size;
    target.height = size;
    glGenTextures(1, &target.texture);
    glBindTexture(GL_TEXTURE_2D, target.texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_R_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexParameteri(GL_TEXTURE_2D, GL_DEPTH_TEXTURE_MODE, GL_LUMINANCE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glGenFramebuffersEXT(1, &target.framebuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, target.framebuffer);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_TEXTURE_2D, target.texture, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    bool complete = glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT;
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    return complete;
}

GLuint MakeNormalizationCubeMap()
{
    constexpr int SIZE = 64;
    GLuint cube = 0;
    glGenTextures(1, &cube);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cube);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    std::vector<GLubyte> image(SIZE * SIZE * 4, 255);
    for (int face = 0; face < 6; face++) {
        for (int y = 0; y < SIZE; y++) {
            for (int x = 0; x < SIZE; x++) {
                float s = 2.0f * (static_cast<float>(x) + 0.5f) / SIZE - 1.0f;
                float t = 2.0f * (static_cast<float>(y) + 0.5f) / SIZE - 1.0f;
                // The GL's cube map face table: +X, -X, +Y, -Y, +Z, -Z.
                const Vector3 directions[6] = {{1.0f, -t, -s}, {-1.0f, -t, s}, {s, 1.0f, t}, {s, -1.0f, -t}, {s, -t, 1.0f}, {-s, -t, -1.0f}};
                Vector3 direction = xodk::math::Normalize(directions[face]);
                GLubyte *texel = &image[static_cast<size_t>(y * SIZE + x) * 4];
                texel[0] = EncodeSigned(direction.x);
                texel[1] = EncodeSigned(direction.y);
                texel[2] = EncodeSigned(direction.z);
            }
        }
        glTexImage2D(static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), 0, GL_RGBA8, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.data());
    }
    return cube;
}

GLuint MakeOffsetTexture(int waves)
{
    constexpr int SIZE = 64;
    auto height = [waves](float u, float v) {
        if (waves == 0)
            return std::sin(TWO_PI * (u * 3.0f + v)) + 0.5f * std::sin(TWO_PI * (v * 4.0f - u * 2.0f)) + 0.3f * std::sin(TWO_PI * (u * 7.0f + v * 5.0f));
        // Lava: slow, broad swells crossed by a finer churn.
        return std::sin(TWO_PI * (u * 2.0f + std::sin(TWO_PI * v) * 0.3f)) + 0.7f * std::sin(TWO_PI * (v * 2.0f + u)) +
               0.25f * std::sin(TWO_PI * (u * 5.0f - v * 6.0f));
    };
    std::vector<int8_t> offsets(SIZE * SIZE * 2);
    constexpr float STEP = 1.0f / SIZE;
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            float u = static_cast<float>(x) * STEP;
            float v = static_cast<float>(y) * STEP;
            size_t index = static_cast<size_t>(y * SIZE + x) * 2;
            offsets[index] = static_cast<int8_t>(std::lround(Clamp((height(u + STEP, v) - height(u - STEP, v)) * 2.0f, -1.0f, 1.0f) * 127.0f));
            offsets[index + 1] = static_cast<int8_t>(std::lround(Clamp((height(u, v + STEP) - height(u, v - STEP)) * 2.0f, -1.0f, 1.0f) * 127.0f));
        }
    }
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DSDT8_NV, SIZE, SIZE, 0, GL_DSDT_NV, GL_BYTE, offsets.data());
    return texture;
}

// --- Combiner set-ups

void SetUpWorldCombiners(const GLfloat lanternHalf[4], const GLfloat specular[4])
{
    // The key light, fixed in every face's own texture space: low, from the texture's top left, so every bevel of the
    // normal map catches it or falls into shade, wherever the lantern does not reach. Encoded 0.5 + 0.5 k.
    static const GLfloat KEY[4] = {0.5f - 0.5f * 0.55f, 0.5f - 0.5f * 0.55f, 0.5f + 0.5f * 0.63f, 1.0f};
    static const GLfloat BUMP_SPREAD[4] = {0.85f, 0.85f, 0.85f, 1.0f};
    static const GLfloat BUMP_BASE[4] = {0.3f, 0.3f, 0.3f, 1.0f};
    static const GLfloat KNEE[4] = {0.4f, 0.4f, 0.4f, 1.0f};
    const Input albedo{GL_TEXTURE0_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB};
    const Input normal{GL_TEXTURE1_ARB, GL_EXPAND_NORMAL_NV, GL_RGB};
    // The cube map's register (unit 2), read in stage 0, holds the lantern's light after.
    const Input halfVector{GL_TEXTURE2_ARB, GL_EXPAND_NORMAL_NV, GL_RGB};
    const Input lantern{GL_TEXTURE2_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB};
    const Input lanternAlpha{GL_TEXTURE2_ARB, GL_UNSIGNED_IDENTITY_NV, GL_BLUE};
    const Input lit{GL_TEXTURE3_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB};
    const Input toLantern{GL_SECONDARY_COLOR_NV, GL_EXPAND_NORMAL_NV, GL_RGB};
    const Input key{GL_CONSTANT_COLOR0_NV, GL_EXPAND_NORMAL_NV, GL_RGB};
    const Input bump{GL_SECONDARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB};
    const Input baked{GL_PRIMARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB};
    const Input spare0{GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB};
    const Input specularDot{GL_SPARE1_NV, GL_UNSIGNED_IDENTITY_NV, GL_BLUE};
    const Input specularPower{GL_SPARE1_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA};
    const Input gloss{GL_TEXTURE1_ARB, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA};
    const Input secondConstant{GL_CONSTANT_COLOR1_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB};
    glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, 8);
    glEnable(GL_PER_STAGE_CONSTANTS_NV);
    // 0: N.L' (the lantern's direction scaled by its fall-off, in the secondary colour: the dot is lit x falloff),
    //    N.H (the half vector, normalized per pixel by the cube map on unit 2).
    SetStage(0, GL_RGB, normal, toLantern, normal, halfVector, GL_SPARE0_NV, GL_SPARE1_NV, GL_DISCARD_NV, true);
    SetIdle(0, GL_ALPHA);
    // 1: lantern = N.L' x the shadow map's answer, kept in the cube map's register (its half vector is read); N.K into
    //    the secondary colour (read too).                                                  (N.H)^2
    SetStage(1, GL_RGB, spare0, lit, normal, key, GL_TEXTURE2_ARB, GL_SECONDARY_COLOR_NV, GL_DISCARD_NV, false, KEY, GL_NONE, true);
    SetStage(1, GL_ALPHA, specularDot, specularDot, ZERO_ALPHA, ZERO_ALPHA, GL_SPARE1_NV, GL_DISCARD_NV, GL_DISCARD_NV);
    // 2: bump = N.K x spread + base (the stage's two constants).                          ^4
    SetStage(2, GL_RGB, bump, STAGE_CONSTANT, secondConstant, ONE_RGB, GL_DISCARD_NV, GL_DISCARD_NV, GL_SECONDARY_COLOR_NV, false, BUMP_SPREAD);
    glCombinerStageParameterfvNV(GL_COMBINER2_NV, GL_CONSTANT_COLOR1_NV, BUMP_BASE);
    SetStage(2, GL_ALPHA, specularPower, specularPower, ZERO_ALPHA, ZERO_ALPHA, GL_SPARE1_NV, GL_DISCARD_NV, GL_DISCARD_NV);
    // 3: light = lantern x its colour + baked x bump.                                       ^8
    SetStage(3, GL_RGB, lantern, STAGE_CONSTANT, baked, bump, GL_DISCARD_NV, GL_DISCARD_NV, GL_SPARE0_NV, false, lanternHalf);
    SetStage(3, GL_ALPHA, specularPower, specularPower, ZERO_ALPHA, ZERO_ALPHA, GL_SPARE1_NV, GL_DISCARD_NV, GL_DISCARD_NV);
    // 4-5: a soft knee on the light, light - k light^2: where the lantern meets a torch's baked light the sum would
    //      pass 1 and the doubled texture clip to white (pale stone losing its colour and its joints); this rolls the
    //      highlights off and leaves shadows and midtones almost as they were. Spare 1's colour is free from here (its
    //      alpha carries the specular).                                                       ^16
    SetStage(4, GL_RGB, spare0, spare0, ZERO_RGB, ZERO_RGB, GL_SPARE1_NV, GL_DISCARD_NV, GL_DISCARD_NV);
    SetStage(4, GL_ALPHA, specularPower, specularPower, ZERO_ALPHA, ZERO_ALPHA, GL_SPARE1_NV, GL_DISCARD_NV, GL_DISCARD_NV);
    //                                                                                       x gloss
    SetStage(5, GL_RGB, spare0, ONE_RGB, {GL_SPARE1_NV, GL_SIGNED_NEGATE_NV, GL_RGB}, STAGE_CONSTANT, GL_DISCARD_NV, GL_DISCARD_NV, GL_SPARE0_NV, false,
             KNEE);
    SetStage(5, GL_ALPHA, specularPower, gloss, ZERO_ALPHA, ZERO_ALPHA, GL_SPARE1_NV, GL_DISCARD_NV, GL_DISCARD_NV);
    // 6: colour = texture x light, doubled (the light is kept at half scale for headroom).
    //                                       x the lantern's light here (fall-off, facing, shadow), x2: glints
    SetStage(6, GL_RGB, spare0, albedo, ZERO_RGB, ZERO_RGB, GL_SPARE0_NV, GL_DISCARD_NV, GL_DISCARD_NV, false, nullptr, GL_SCALE_BY_TWO_NV);
    SetStage(6, GL_ALPHA, specularPower, lanternAlpha, ZERO_ALPHA, ZERO_ALPHA, GL_SPARE1_NV, GL_DISCARD_NV, GL_DISCARD_NV, false, nullptr,
             GL_SCALE_BY_TWO_NV);
    // 7: colour + specular x its colour.
    SetStage(7, GL_RGB, {GL_SPARE1_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA}, STAGE_CONSTANT, spare0, ONE_RGB, GL_DISCARD_NV, GL_DISCARD_NV, GL_SPARE0_NV,
             false, specular);
    SetIdle(7, GL_ALPHA);
    SetFinalFogged();
    // The primary alpha is the wall fade: 1 solid, less where a wall stands between the hero and the camera.
    glFinalCombinerInputNV(GL_VARIABLE_G_NV, GL_PRIMARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
}

void SetUpEntityCombiners(const GLfloat specular[4], bool full)
{
    static const GLfloat KNEE[4] = {0.45f, 0.45f, 0.45f, 1.0f};
    // The key light fixed in each face's texture space, as the world's (0.5 + 0.5 k), its length the bumps' spread
    // (0.85): every bevel of the pixel art catches it from the top left; with BUMP_BASE, a flat texel keeps about 0.94
    // of its light.
    static const GLfloat KEY[4] = {0.5f - 0.5f * 0.47f, 0.5f - 0.5f * 0.47f, 0.5f + 0.5f * 0.54f, 1.0f};
    static const GLfloat BUMP_BASE[4] = {0.4f, 0.4f, 0.4f, 1.0f};
    const Input light{GL_PRIMARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB};
    const Input spare0{GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB};
    const Input normal{GL_TEXTURE3_ARB, GL_EXPAND_NORMAL_NV, GL_RGB};
    const Input key{GL_CONSTANT_COLOR1_NV, GL_EXPAND_NORMAL_NV, GL_RGB};
    glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, full ? 8 : 5);
    glEnable(GL_PER_STAGE_CONSTANTS_NV);
    int stage = 0;
    // spare 0 = light^2; spare 1 = N.K, the normal map against the key light (full only).
    if (full) {
        glCombinerStageParameterfvNV(GL_COMBINER0_NV, GL_CONSTANT_COLOR1_NV, KEY);
        SetStage(stage, GL_RGB, light, light, normal, key, GL_SPARE0_NV, GL_SPARE1_NV, GL_DISCARD_NV, false, nullptr, GL_NONE, true);
    } else {
        SetStage(stage, GL_RGB, light, light, ZERO_RGB, ZERO_RGB, GL_SPARE0_NV, GL_DISCARD_NV, GL_DISCARD_NV);
    }
    SetIdle(stage++, GL_ALPHA);
    // spare 0 = light - k light^2, a soft knee: a character under the lantern beside a torch gets the sum of five
    // lights, which doubled would bleach its colours to white.
    SetStage(stage, GL_RGB, light, ONE_RGB, {GL_SPARE0_NV, GL_SIGNED_NEGATE_NV, GL_RGB}, STAGE_CONSTANT, GL_DISCARD_NV, GL_DISCARD_NV, GL_SPARE0_NV, false,
             KNEE);
    SetIdle(stage++, GL_ALPHA);
    // spare 0 = spare 0 x (N.K + base): the pixel art's relief (full only).
    if (full) {
        SetStage(stage, GL_RGB, spare0, {GL_SPARE1_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, spare0, STAGE_CONSTANT, GL_DISCARD_NV, GL_DISCARD_NV, GL_SPARE0_NV,
                 false, BUMP_BASE);
        SetIdle(stage++, GL_ALPHA);
    }
    // spare 0 = texture x that, doubled (the light is at half scale).
    SetStage(stage, GL_RGB, {GL_TEXTURE0_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, spare0, ZERO_RGB, ZERO_RGB, GL_SPARE0_NV, GL_DISCARD_NV, GL_DISCARD_NV,
             false, nullptr, GL_SCALE_BY_TWO_NV);
    SetIdle(stage++, GL_ALPHA);
    // spare 0 = spare 0 + the highlight (primary alpha) x its colour.
    SetStage(stage, GL_RGB, spare0, ONE_RGB, {GL_PRIMARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA}, STAGE_CONSTANT, GL_DISCARD_NV, GL_DISCARD_NV,
             GL_SPARE0_NV, false, specular);
    SetIdle(stage++, GL_ALPHA);
    // spare 0 = spare 0 + the rim light and the glow (secondary colour).
    SetStage(stage, GL_RGB, spare0, ONE_RGB, {GL_SECONDARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, ONE_RGB, GL_DISCARD_NV, GL_DISCARD_NV,
             GL_SPARE0_NV);
    SetIdle(stage++, GL_ALPHA);
    if (full) {
        // spare 1 = the room mirrored (the cube map on unit 1, at the reflected eye ray) x the part's shine (the ramp
        // on unit 2), doubled: the light below is at half scale.
        SetStage(stage, GL_RGB, {GL_TEXTURE1_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, {GL_TEXTURE2_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, ZERO_RGB,
                 ZERO_RGB, GL_SPARE1_NV, GL_DISCARD_NV, GL_DISCARD_NV, false, nullptr, GL_SCALE_BY_TWO_NV);
        SetIdle(stage++, GL_ALPHA);
        // spare 0 = spare 0 + spare 1 x the light where the part stands (primary colour).
        SetStage(stage, GL_RGB, spare0, ONE_RGB, {GL_SPARE1_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, light, GL_DISCARD_NV, GL_DISCARD_NV, GL_SPARE0_NV);
        SetIdle(stage++, GL_ALPHA);
    }
    SetFinalFogged();
}

void SetUpMistCombiners()
{
    glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, 2);
    glDisable(GL_PER_STAGE_CONSTANTS_NV);
    // 0: colour = the vertex's light; alpha = the two drifting layers' densities multiplied, times four.
    SetStage(0, GL_RGB, {GL_PRIMARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, ONE_RGB, ZERO_RGB, ZERO_RGB, GL_SPARE0_NV, GL_DISCARD_NV, GL_DISCARD_NV);
    SetStage(0, GL_ALPHA, {GL_TEXTURE0_ARB, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA}, {GL_TEXTURE1_ARB, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA}, ZERO_ALPHA, ZERO_ALPHA,
             GL_SPARE0_NV, GL_DISCARD_NV, GL_DISCARD_NV, false, nullptr, GL_SCALE_BY_FOUR_NV);
    // 1: alpha x the vertex's density (none over walls and the void).
    SetIdle(1, GL_RGB);
    SetStage(1, GL_ALPHA, {GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA}, {GL_PRIMARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA}, ZERO_ALPHA, ZERO_ALPHA,
             GL_SPARE0_NV, GL_DISCARD_NV, GL_DISCARD_NV);
    SetFinalFogged();
    glFinalCombinerInputNV(GL_VARIABLE_G_NV, GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
}

GLuint MakeFrameTexture()
{
    constexpr int SIZE = 32;
    std::vector<GLubyte> pixels(SIZE * SIZE);
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            int edge = std::min(std::min(x, SIZE - 1 - x), std::min(y, SIZE - 1 - y));
            float alpha = edge == 0 ? 0.6f : (edge == 1 ? 0.45f : 0.0f);
            pixels[static_cast<size_t>(y * SIZE + x)] = static_cast<GLubyte>(alpha * 255.0f);
        }
    }
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    // Alpha alone (one byte a texel): a quarter of RGBA's memory and of the bytes each read fetches.
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA8, SIZE, SIZE, 0, GL_ALPHA, GL_UNSIGNED_BYTE, pixels.data());
    return texture;
}

GLuint MakeMistTexture()
{
    // Smooth value noise that wraps: four octaves of a lattice, interpolated with a smoothstep.
    constexpr int SIZE = 64;
    std::vector<GLubyte> pixels(SIZE * SIZE);
    auto lattice = [](int x, int y, int period, int salt) {
        return Hash3((x % period + period) % period, (y % period + period) % period, salt);
    };
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            float value = 0.0f;
            float weight = 0.5f;
            for (int octave = 0; octave < 4; octave++) {
                int period = 4 << octave;
                float fx = static_cast<float>(x) * static_cast<float>(period) / SIZE;
                float fy = static_cast<float>(y) * static_cast<float>(period) / SIZE;
                int ix = static_cast<int>(fx);
                int iy = static_cast<int>(fy);
                float tx = fx - static_cast<float>(ix);
                float ty = fy - static_cast<float>(iy);
                tx = tx * tx * (3.0f - 2.0f * tx);
                ty = ty * ty * (3.0f - 2.0f * ty);
                float top = lattice(ix, iy, period, octave) * (1.0f - tx) + lattice(ix + 1, iy, period, octave) * tx;
                float bottom = lattice(ix, iy + 1, period, octave) * (1.0f - tx) + lattice(ix + 1, iy + 1, period, octave) * tx;
                value += weight * (top * (1.0f - ty) + bottom * ty);
                weight *= 0.5f;
            }
            // Clumped: clear gaps between wisps.
            float density = Clamp((value - 0.38f) * 3.2f, 0.0f, 1.0f);
            pixels[static_cast<size_t>(y * SIZE + x)] = static_cast<GLubyte>(density * 255.0f);
        }
    }
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    // Alpha alone: the mist covers much of the floor and reads this twice a pixel, so its fetches stay small.
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA8, SIZE, SIZE, 0, GL_ALPHA, GL_UNSIGNED_BYTE, pixels.data());
    return texture;
}

GLuint MakeEnvironmentCubeMap()
{
    // What a polished surface down here mirrors, by direction in the world: a dark vault overhead, the torch-lit walls
    // round the horizon with brighter flames along them, the stone floor below. Smooth, so the small, minified
    // reflections on the characters do not shimmer; the vertex light scales it, so metal in the dark stays dark.
    constexpr int SIZE = 32;
    constexpr int FLAMES = 7;
    GLuint cube = 0;
    glGenTextures(1, &cube);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cube);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    std::vector<GLubyte> image(SIZE * SIZE * 4, 255);
    for (int face = 0; face < 6; face++) {
        for (int y = 0; y < SIZE; y++) {
            for (int x = 0; x < SIZE; x++) {
                float s = 2.0f * (static_cast<float>(x) + 0.5f) / SIZE - 1.0f;
                float t = 2.0f * (static_cast<float>(y) + 0.5f) / SIZE - 1.0f;
                const Vector3 directions[6] = {{1.0f, -t, -s}, {-1.0f, -t, s}, {s, 1.0f, t}, {s, -1.0f, -t}, {s, -t, 1.0f}, {-s, -t, -1.0f}};
                Vector3 direction = xodk::math::Normalize(directions[face]);
                float up = direction.y;
                // The walls' band round the horizon, fading into the vault and into the floor.
                float band = Clamp(1.0f - std::fabs(up - 0.08f) * 2.6f, 0.0f, 1.0f);
                band = band * band * (3.0f - 2.0f * band);
                float vault = Clamp(up, 0.0f, 1.0f);
                float floor = Clamp(-up, 0.0f, 1.0f);
                Vector3 colour = Vector3{0.05f, 0.05f, 0.08f} * vault + Vector3{0.2f, 0.17f, 0.14f} * floor + Vector3{0.5f, 0.32f, 0.17f} * band;
                // Flames round the horizon, soft spots a few texels wide.
                float azimuth = std::atan2(direction.z, direction.x);
                for (int flame = 0; flame < FLAMES; flame++) {
                    float centre = TWO_PI * (static_cast<float>(flame) + 0.37f * static_cast<float>(flame % 3)) / FLAMES;
                    float across = std::remainder(azimuth - centre, TWO_PI) * 3.2f;
                    float height = (up - 0.12f) * 5.0f;
                    float spot = std::exp(-(across * across + height * height) * 2.0f);
                    colour = colour + Vector3{1.0f, 0.62f, 0.28f} * spot;
                }
                GLubyte *texel = &image[static_cast<size_t>(y * SIZE + x) * 4];
                texel[0] = static_cast<GLubyte>(Clamp(colour.x, 0.0f, 1.0f) * 255.0f);
                texel[1] = static_cast<GLubyte>(Clamp(colour.y, 0.0f, 1.0f) * 255.0f);
                texel[2] = static_cast<GLubyte>(Clamp(colour.z, 0.0f, 1.0f) * 255.0f);
            }
        }
        glTexImage2D(static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), 0, GL_RGBA8, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.data());
    }
    return cube;
}

GLuint MakeShineRamp()
{
    // Cloth and skin (shine under 0.3) mirror nothing; bone a little; wet slime, armour and blades the most.
    constexpr int WIDTH = 64;
    constexpr int HEIGHT = 4;
    constexpr float STRENGTH = 0.85f;
    std::vector<GLubyte> pixels(WIDTH * HEIGHT);
    for (int x = 0; x < WIDTH; x++) {
        float shine = static_cast<float>(x) / (WIDTH - 1);
        float amount = Clamp((shine - 0.3f) / 0.7f, 0.0f, 1.0f);
        amount = amount * std::sqrt(amount) * STRENGTH;
        for (int y = 0; y < HEIGHT; y++)
            pixels[static_cast<size_t>(y * WIDTH + x)] = static_cast<GLubyte>(amount * 255.0f);
    }
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, WIDTH, HEIGHT, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, pixels.data());
    return texture;
}

void SetUpWaterCombiners()
{
    static const GLfloat TINT[4] = {0.75f, 0.9f, 1.0f, 1.0f};
    glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, 3);
    glEnable(GL_PER_STAGE_CONSTANTS_NV);
    // 0: spare 0 = the reflection x a cool tint.
    SetStage(0, GL_RGB, {GL_TEXTURE1_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, STAGE_CONSTANT, ZERO_RGB, ZERO_RGB, GL_SPARE0_NV, GL_DISCARD_NV, GL_DISCARD_NV,
             false, TINT);
    SetIdle(0, GL_ALPHA);
    // 1: spare 1 = the water's own texture x its baked light, doubled.
    SetStage(1, GL_RGB, {GL_TEXTURE2_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, {GL_PRIMARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, ZERO_RGB, ZERO_RGB,
             GL_SPARE1_NV, GL_DISCARD_NV, GL_DISCARD_NV, false, nullptr, GL_SCALE_BY_TWO_NV);
    SetIdle(1, GL_ALPHA);
    // 2: spare 0 = reflection x strength + water x (1 - strength): the strength is the primary alpha (a Fresnel term).
    SetStage(2, GL_RGB, {GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, {GL_PRIMARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA},
             {GL_SPARE1_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, {GL_PRIMARY_COLOR_NV, GL_UNSIGNED_INVERT_NV, GL_ALPHA}, GL_DISCARD_NV, GL_DISCARD_NV, GL_SPARE0_NV);
    SetIdle(2, GL_ALPHA);
    SetFinalFogged();
}

void SetUpLavaCombiners()
{
    static const GLfloat HOT[4] = {0.45f, 0.3f, 0.15f, 1.0f};
    glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, 2);
    glEnable(GL_PER_STAGE_CONSTANTS_NV);
    // spare 0 = texture + texture x hot: brighter than the texture alone, whitening its hottest parts.
    SetStage(0, GL_RGB, {GL_TEXTURE1_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, ONE_RGB, {GL_TEXTURE1_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, STAGE_CONSTANT,
             GL_DISCARD_NV, GL_DISCARD_NV, GL_SPARE0_NV, false, HOT);
    SetIdle(0, GL_ALPHA);
    // spare 0 = that x the heat (primary colour): white molten, darker as it cools.
    SetStage(1, GL_RGB, {GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, {GL_PRIMARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB}, ZERO_RGB, ZERO_RGB,
             GL_SPARE0_NV, GL_DISCARD_NV, GL_DISCARD_NV);
    SetIdle(1, GL_ALPHA);
    SetFinalFogged();
}

void EnableOffsetShader(const GLenum operations[4], float strength)
{
    for (int unit = 0; unit < 4; unit++) {
        glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
        glTexEnvi(GL_TEXTURE_SHADER_NV, GL_SHADER_OPERATION_NV, operations[unit]);
    }
    glActiveTexture(GL_TEXTURE1);
    glTexEnvi(GL_TEXTURE_SHADER_NV, GL_PREVIOUS_TEXTURE_INPUT_NV, GL_TEXTURE0_ARB);
    const GLfloat offsetMatrix[4] = {strength, 0.0f, 0.0f, strength};
    glTexEnvfv(GL_TEXTURE_SHADER_NV, GL_OFFSET_TEXTURE_MATRIX_NV, offsetMatrix);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_SHADER_NV);
}

void DisableTextureShader()
{
    glDisable(GL_TEXTURE_SHADER_NV);
}

// --- Bloom

void BlurPass(const RenderTarget &from, const RenderTarget &to, const float taps[4], float stepX, float stepY)
{
    BeginFlatPass(&to, 0, 0);
    BindUnits({from.texture, from.texture, from.texture, from.texture});
    glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, 3);
    glDisable(GL_PER_STAGE_CONSTANTS_NV);
    SetSum(GL_COMBINER0_NV, GL_TEXTURE0_ARB, GL_TEXTURE1_ARB, GL_SPARE0_NV, GL_SCALE_BY_ONE_HALF_NV);
    SetSum(GL_COMBINER1_NV, GL_TEXTURE2_ARB, GL_TEXTURE3_ARB, GL_SPARE1_NV, GL_SCALE_BY_ONE_HALF_NV);
    SetSum(GL_COMBINER2_NV, GL_SPARE0_NV, GL_SPARE1_NV, GL_SPARE0_NV, GL_SCALE_BY_ONE_HALF_NV);
    SetFinalSpare0();
    glEnable(GL_REGISTER_COMBINERS_NV);
    float offsets[4][2];
    for (int unit = 0; unit < 4; unit++) {
        offsets[unit][0] = taps[unit] * stepX / static_cast<float>(from.width);
        offsets[unit][1] = taps[unit] * stepY / static_cast<float>(from.height);
    }
    DrawViewportQuad(offsets);
    glDisable(GL_REGISTER_COMBINERS_NV);
    EndFlatPass();
}

void GradeFrame(const float tint[3], float vignette, int screenWidth, int screenHeight)
{
    constexpr int CELLS = 8;
    constexpr int RING_CELLS = 4 * (CELLS - 1);
    struct GradeVertex {
        float x, y;
        uint32_t color;
    };
    // The ring's vertices, made again only when the floor's tint or the vignette changes (each vertex sent between
    // glBegin and glEnd costs the CPU about 3 microseconds).
    static GradeVertex ring[RING_CELLS * 4];
    static float madeFor[4] = {-1.0f, -1.0f, -1.0f, -1.0f};
    if (madeFor[0] != tint[0] || madeFor[1] != tint[1] || madeFor[2] != tint[2] || madeFor[3] != vignette) {
        // The outer ring of cells only: from full light at its inner edge to vignette at the screen's edge (deepest in
        // the corners), tinting as it darkens. The fog already darkens what lies far from the hero; this frames the
        // picture for under half a full-screen blend.
        auto light = [vignette](int column, int row) {
            float u = std::fabs(static_cast<float>(column) / CELLS * 2.0f - 1.0f);
            float v = std::fabs(static_cast<float>(row) / CELLS * 2.0f - 1.0f);
            float edge = Clamp((std::max(u, v) - 0.75f) * 4.0f, 0.0f, 1.0f);
            float corner = Clamp(u * v, 0.0f, 1.0f);
            return 1.0f - (1.0f - vignette) * edge * (0.6f + 0.4f * corner);
        };
        int count = 0;
        for (int row = 0; row < CELLS; row++) {
            for (int column = 0; column < CELLS; column++) {
                if (row != 0 && row != CELLS - 1 && column != 0 && column != CELLS - 1)
                    continue;
                const int corners[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
                for (const auto &corner : corners) {
                    float shade = light(column + corner[0], row + corner[1]);
                    float amount = (1.0f - shade) / (1.0f - vignette);
                    ring[count++] = {static_cast<float>(column + corner[0]) / CELLS, static_cast<float>(row + corner[1]) / CELLS,
                                     PackColor((1.0f + (tint[0] - 1.0f) * amount) * shade, (1.0f + (tint[1] - 1.0f) * amount) * shade,
                                               (1.0f + (tint[2] - 1.0f) * amount) * shade, 1.0f)};
                }
            }
        }
        madeFor[0] = tint[0];
        madeFor[1] = tint[1];
        madeFor[2] = tint[2];
        madeFor[3] = vignette;
    }
    BeginFlatPass(nullptr, screenWidth, screenHeight);
    BindUnits({});
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ZERO, GL_SRC_COLOR);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, sizeof(GradeVertex), &ring[0].x);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(GradeVertex), &ring[0].color);
    glDrawArrays(GL_QUADS, 0, RING_CELLS * 4);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    EndFlatPass();
}

void AddGlow(const RenderTarget &wide, const RenderTarget &core, float wideWeight, float coreWeight, int screenWidth, int screenHeight)
{
    constexpr float WEIGHT_SCALE = 4.0f;
    BeginFlatPass(nullptr, screenWidth, screenHeight);
    BindUnits({wide.texture, core.texture});
    const GLfloat wideColour[4] = {wideWeight / WEIGHT_SCALE, wideWeight / WEIGHT_SCALE, wideWeight / WEIGHT_SCALE, 1.0f};
    const GLfloat coreColour[4] = {coreWeight / WEIGHT_SCALE, coreWeight / WEIGHT_SCALE, coreWeight / WEIGHT_SCALE, 1.0f};
    glDisable(GL_PER_STAGE_CONSTANTS_NV);
    glCombinerParameterfvNV(GL_CONSTANT_COLOR0_NV, wideColour);
    glCombinerParameterfvNV(GL_CONSTANT_COLOR1_NV, coreColour);
    // Spare 0 = 4 x (wide x constant 0 + core x constant 1).
    glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, 1);
    glCombinerInputNV(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_A_NV, GL_TEXTURE0_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glCombinerInputNV(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_B_NV, GL_CONSTANT_COLOR0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glCombinerInputNV(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_C_NV, GL_TEXTURE1_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glCombinerInputNV(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_D_NV, GL_CONSTANT_COLOR1_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glCombinerOutputNV(GL_COMBINER0_NV, GL_RGB, GL_DISCARD_NV, GL_DISCARD_NV, GL_SPARE0_NV, GL_SCALE_BY_FOUR_NV, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
    glCombinerOutputNV(GL_COMBINER0_NV, GL_ALPHA, GL_DISCARD_NV, GL_DISCARD_NV, GL_DISCARD_NV, GL_NONE, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
    SetFinalSpare0();
    glEnable(GL_REGISTER_COMBINERS_NV);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    const float none[4][2] = {};
    DrawViewportQuad(none);
    glDisable(GL_BLEND);
    glDisable(GL_REGISTER_COMBINERS_NV);
    BindUnits({});
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_2D);
    EndFlatPass();
}

}  // namespace brick_and_mortal
