// Brick & Mortal's sound: every effect and both music loops are synthesised at start-up (on the loading thread), then
// played on the APU's hardware voices: effects on a pool, music looped on a voice of its own.

#pragma once

#include "game/game.hpp"

#include <cstdint>
#include <vector>

namespace brick_and_mortal {

enum class Music : uint8_t {
    NONE,
    DUNGEON,
    BOSS,
};

// Every sample made by SynthesizeAudio: 16-bit mono at 22050 Hz, each normalised to the same peak.
struct AudioData {
    std::vector<int16_t> effects[static_cast<int>(Sound::COUNT)];
    std::vector<int16_t> dungeonMusic;
    std::vector<int16_t> bossMusic;
};

// Makes every sound (no APU: safe on any thread). progress goes from 0 to 1.
void SynthesizeAudio(AudioData &data, float *progress);

// Starts the APU and the voices; false (and logged) when it cannot, and the title runs silent.
[[nodiscard]] bool InitializeAudio(const AudioData &data);

void PlayEffect(const SoundEvent &event);

// Changes the music, fading the old out and the new in.
void PlayMusic(Music music);

// Fades the music each frame; gain 0 to 1 scales it (lower while paused).
void UpdateAudio(float seconds, float musicGain);

}  // namespace brick_and_mortal
