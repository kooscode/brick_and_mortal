// The NV2A's own features as Brick & Mortal uses them: render targets (framebuffer objects), a shadow map (depth texture,
// ARB_shadow), a normalization cube map, signed offset textures for the texture shaders (NV_texture_shader), and the
// register combiner set-ups (NV_register_combiners2) for per-pixel lit, bump-mapped, shadowed walls; rippled,
// reflecting water; roiling lava; and the blur and add of the bloom. Stateless helpers: the renderer owns the objects.

#pragma once

#include <GL/gl.h>
#include <GL/glext.h>

namespace brick_and_mortal {

// A texture to draw into: colour (BGRA, the GPU's order) with an optional depth buffer, or a depth texture alone.
struct RenderTarget {
    GLuint texture = 0;
    GLuint depth = 0;
    GLuint framebuffer = 0;
    int width = 0;
    int height = 0;
};

// Made at start-up (making GPU memory mid-frame stalls); false when the GL cannot draw into it.
[[nodiscard]] bool MakeColorTarget(RenderTarget &target, int width, int height, bool withDepth);
[[nodiscard]] bool MakeShadowTarget(RenderTarget &target, int size);

// A cube map whose every texel is its own direction (0.5 + 0.5 xyz): turns an unnormalized vector into a unit one per
// pixel.
GLuint MakeNormalizationCubeMap();

// Signed (ds, dt) offsets (GL_DSDT8_NV) from waves that repeat across the edges, mipmapped; waves picks the pattern.
GLuint MakeOffsetTexture(int waves);

// The world's combiners, all eight stages: N.L for the lantern (its direction scaled by its fall-off, in the secondary
// colour) times the shadow map; N.K for a low key light fixed in texture space so the bumps show everywhere; the baked
// light times that; a soft knee on the sum (light - 0.4 light^2) so bright overlaps roll off instead of clipping to
// white; the texture times that, doubled; a specular (N.H)^16 from the half vector the cube map
// normalizes, times the gloss and the lantern's light there, x2 for glints; fog in the final combiner, whose alpha is
// the primary alpha (the wall fade). lanternHalf is the lantern's colour at half scale (the stage doubles it),
// specular its highlights' colour.
void SetUpWorldCombiners(const GLfloat lanternHalf[4], const GLfloat specular[4]);

// The floor mist's: the vertex's light, its alpha two drifting noise layers multiplied, times the vertex's density.
void SetUpMistCombiners();

// One block's outline, repeating once a unit: a soft border in an alpha-only texture, clear inside.
GLuint MakeFrameTexture();

// Tiling smooth noise in an alpha-only texture, mipmapped: the mist's density.
GLuint MakeMistTexture();

// A cube map of what polished things down here mirror, by direction in the world: a dark vault, torch-lit walls with
// flames round the horizon, the floor.
GLuint MakeEnvironmentCubeMap();

// A luminance ramp read at s = a part's shine: how much of the room it mirrors (none for cloth, most for blades).
GLuint MakeShineRamp();

// The characters': texture x light, doubled; plus the highlight (primary alpha) x its colour; plus the rim light and
// the glow (secondary colour; its alpha is the fog's on the NV2A); plus the room mirrored on polished parts (the cube
// map on unit 1 x the shine ramp on unit 2 x the light there); fog in the final combiner. The light goes through a soft
// knee (light - 0.45 light^2) and, when full, the atlas's normal map on unit 3 against a key light fixed in texture
// space, as the world's. Not full: the atlas alone (units 1 to 3 free, for the reflection's clip plane).
void SetUpEntityCombiners(const GLfloat specular[4], bool full);

// The water's: the reflection (moved by the ripples) tinted, mixed by the primary alpha with the lit water texture;
// fog in the final combiner.
void SetUpWaterCombiners();

// The lava's: its texture as read through the offsets, brightened; fog in the final combiner.
void SetUpLavaCombiners();

// The texture shader's stage operations for units 0 to 3 (GL_NONE: off), unit 1 reading through unit 0's offsets by
// strength; turns the texture shaders on.
void EnableOffsetShader(const GLenum operations[4], float strength);
void DisableTextureShader();

// Blurs from into to: the mean of four taps along (stepX, stepY) texels, averaged by the combiners in one pass.
void BlurPass(const RenderTarget &from, const RenderTarget &to, const float taps[4], float stepX, float stepY);

// A tinted vignette: darkens the frame's outer eighth towards its edges (vignette: the corners' share of the light),
// tinting as it darkens, in one multiplying pass over the outer ring of an 8 x 8 grid whose vertex colours carry both:
// no texture, and the rest of the screen untouched.
void GradeFrame(const float tint[3], float vignette, int screenWidth, int screenHeight);

// Adds wideWeight x wide + coreWeight x core over the screen (weights 0 to 4) in one pass.
void AddGlow(const RenderTarget &wide, const RenderTarget &core, float wideWeight, float coreWeight, int screenWidth, int screenHeight);

}  // namespace brick_and_mortal
