// The scene of the play: the blocky characters on their rig, props, particles and moving lights, gathered into batches
// for the renderer each frame.

#pragma once

#include "game/game.hpp"

namespace brick_and_mortal {

// What the renderer draws for the play: the hero, enemies, everything else, the shadows, the sprites and the lights.
struct SceneBatches {
    Batch hero;
    Batch enemies;
    Batch props;
    SpriteBatch shadows;
    SpriteBatch sprites;   // alpha-blended pixels and icons from the atlas
    SpriteBatch glows;     // additive soft dots
    SpriteBatch smoke;     // soft round puffs, alpha-blended
    SpriteBatch mist;      // the floor mist's quads
    DynamicLight lights[MAX_DYNAMIC_LIGHTS];
    int lightCount = 0;
};

// Builds the frame's batches from the play.
void BuildScene(const Game &game, SceneBatches &batches);

}  // namespace brick_and_mortal
