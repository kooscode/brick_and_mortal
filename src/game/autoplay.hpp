// A bot that plays Brick & Mortal (built in with `make BRICK_AND_MORTAL_AUTOPLAY=yes`), for testing a whole run with nobody at
// the pad: it walks to the nearest enemy or chest along the floor, fights, rolls out of telegraphed blows, drinks when
// hurt, and heads for the portal once the floor is quiet.

#pragma once

#include "game/game.hpp"

namespace brick_and_mortal {

Input AutoplayInput(const Game &game, float seconds);

}  // namespace brick_and_mortal
