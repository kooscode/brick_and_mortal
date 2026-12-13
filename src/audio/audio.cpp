// Synthesises Brick & Mortal's sound effects and music from oscillators, noise and plucked strings (Karplus-Strong), with a
// sine table instead of libm in the sample loops, and plays them on APU voices.

#include "audio/audio.hpp"

#include "console/console.hpp"

#include <algorithm>

namespace brick_and_mortal {

namespace apu = xodk::audio::apu;

namespace {

constexpr int RATE = 22050;
constexpr int SINE_TABLE_SIZE = 4096;
constexpr float PEAK = 0.89f;  // about -1 dBFS

// The table every oscillator reads.
float sineTable[SINE_TABLE_SIZE];

void FillSineTable()
{
    for (int index = 0; index < SINE_TABLE_SIZE; index++)
        sineTable[index] = std::sin(static_cast<float>(index) * TWO_PI / SINE_TABLE_SIZE);
}

// sin(2 pi phase), phase in cycles.
float Sine(float phase)
{
    float wrapped = phase - std::floor(phase);
    return sineTable[static_cast<int>(wrapped * SINE_TABLE_SIZE) & (SINE_TABLE_SIZE - 1)];
}

// A buffer being mixed in floats.
struct Mix {
    std::vector<float> samples;

    explicit Mix(float seconds) : samples(static_cast<size_t>(seconds * RATE), 0.0f)
    {
    }
};

int SampleCount(float seconds)
{
    return static_cast<int>(seconds * RATE);
}

std::vector<int16_t> Finish(const std::vector<float> &samples)
{
    float peak = 0.0001f;
    for (float sample : samples)
        peak = std::max(peak, std::fabs(sample));
    float scale = PEAK / peak * 32767.0f;
    std::vector<int16_t> result(samples.size());
    for (size_t index = 0; index < samples.size(); index++)
        result[index] = static_cast<int16_t>(Clamp(samples[index] * scale, -32767.0f, 32767.0f));
    return result;
}

// --- Building blocks

// A tone gliding from one frequency to another, with an attack and an exponential decay.
void AddTone(std::vector<float> &out, float start, float seconds, float fromHz, float toHz, float gain, float attack, float decay, int harmonics = 1)
{
    int first = SampleCount(start);
    int count = SampleCount(seconds);
    float phase = 0.0f;
    float envelopeDecay = std::exp(-1.0f / (decay * RATE));
    float envelope = 1.0f;
    for (int index = 0; index < count && first + index < static_cast<int>(out.size()); index++) {
        float t = static_cast<float>(index) / static_cast<float>(count);
        float hz = fromHz + (toHz - fromHz) * t;
        phase += hz / RATE;
        float attackGain = attack > 0.0f ? std::min(1.0f, static_cast<float>(index) / (attack * RATE)) : 1.0f;
        float value = Sine(phase);
        for (int harmonic = 2; harmonic <= harmonics; harmonic++)
            value += Sine(phase * static_cast<float>(harmonic)) / static_cast<float>(harmonic * harmonic) * 1.5f;
        out[static_cast<size_t>(first + index)] += value * gain * envelope * attackGain;
        envelope *= envelopeDecay;
    }
}

// Noise through a one-pole low-pass whose cut-off sweeps, with an attack and a decay.
void AddNoise(std::vector<float> &out, Random &random, float start, float seconds, float fromCutoff, float toCutoff, float gain, float attack, float decay)
{
    int first = SampleCount(start);
    int count = SampleCount(seconds);
    float low = 0.0f;
    float envelopeDecay = std::exp(-1.0f / (decay * RATE));
    float envelope = 1.0f;
    for (int index = 0; index < count && first + index < static_cast<int>(out.size()); index++) {
        float t = static_cast<float>(index) / static_cast<float>(count);
        float cutoff = fromCutoff + (toCutoff - fromCutoff) * t;
        float coefficient = Clamp(cutoff / RATE * TWO_PI, 0.001f, 1.0f);
        low += (random.Between(-1.0f, 1.0f) - low) * coefficient;
        float attackGain = attack > 0.0f ? std::min(1.0f, static_cast<float>(index) / (attack * RATE)) : 1.0f;
        out[static_cast<size_t>(first + index)] += low * gain * envelope * attackGain;
        envelope *= envelopeDecay;
    }
}

// A plucked string (Karplus-Strong): a burst of noise circulating in a delay line, softened each pass.
void AddPluck(std::vector<float> &out, Random &random, float start, float hz, float gain, float seconds, float brightness, bool wrap)
{
    int length = std::max(2, static_cast<int>(static_cast<float>(RATE) / hz));
    std::vector<float> line(static_cast<size_t>(length));
    for (float &value : line)
        value = random.Between(-1.0f, 1.0f);
    int first = SampleCount(start);
    int count = SampleCount(seconds);
    int size = static_cast<int>(out.size());
    float previous = 0.0f;
    for (int index = 0; index < count; index++) {
        int position = first + index;
        if (position >= size) {
            if (!wrap)
                break;
            position -= size;
        }
        size_t slot = static_cast<size_t>(index % length);
        float value = line[slot];
        float next = line[(slot + 1) % static_cast<size_t>(length)];
        line[slot] = (value * brightness + next * (1.0f - brightness)) * 0.996f;
        previous = value;
        out[static_cast<size_t>(position)] += previous * gain;
    }
}

float NoteHz(int semitonesFromA4)
{
    return 440.0f * std::pow(2.0f, static_cast<float>(semitonesFromA4) / 12.0f);
}

// --- Effects

std::vector<int16_t> MakeEffect(Sound sound, Random &random)
{
    switch (sound) {
    case Sound::SWING: {
        Mix mix(0.22f);
        AddNoise(mix.samples, random, 0.0f, 0.22f, 600.0f, 3500.0f, 1.0f, 0.06f, 0.07f);
        return Finish(mix.samples);
    }
    case Sound::HIT: {
        Mix mix(0.2f);
        AddTone(mix.samples, 0.0f, 0.18f, 190.0f, 70.0f, 1.0f, 0.0f, 0.05f, 2);
        AddNoise(mix.samples, random, 0.0f, 0.06f, 4000.0f, 1500.0f, 0.8f, 0.0f, 0.02f);
        return Finish(mix.samples);
    }
    case Sound::HEAVY_HIT: {
        Mix mix(0.35f);
        AddTone(mix.samples, 0.0f, 0.32f, 150.0f, 45.0f, 1.0f, 0.0f, 0.1f, 3);
        AddNoise(mix.samples, random, 0.0f, 0.12f, 5000.0f, 800.0f, 0.9f, 0.0f, 0.04f);
        AddTone(mix.samples, 0.0f, 0.2f, 1200.0f, 900.0f, 0.15f, 0.0f, 0.05f);
        return Finish(mix.samples);
    }
    case Sound::ENEMY_DEATH: {
        Mix mix(0.45f);
        AddNoise(mix.samples, random, 0.0f, 0.4f, 3000.0f, 300.0f, 1.0f, 0.0f, 0.12f);
        AddTone(mix.samples, 0.0f, 0.3f, 300.0f, 80.0f, 0.6f, 0.0f, 0.1f, 2);
        return Finish(mix.samples);
    }
    case Sound::PLAYER_HURT: {
        Mix mix(0.3f);
        AddTone(mix.samples, 0.0f, 0.28f, 220.0f, 110.0f, 1.0f, 0.0f, 0.1f, 4);
        AddNoise(mix.samples, random, 0.0f, 0.1f, 2000.0f, 600.0f, 0.5f, 0.0f, 0.04f);
        return Finish(mix.samples);
    }
    case Sound::BOW: {
        Mix mix(0.3f);
        AddPluck(mix.samples, random, 0.0f, 196.0f, 0.8f, 0.3f, 0.3f, false);
        AddNoise(mix.samples, random, 0.0f, 0.15f, 2500.0f, 5000.0f, 0.4f, 0.03f, 0.05f);
        return Finish(mix.samples);
    }
    case Sound::ARROW_HIT: {
        Mix mix(0.12f);
        AddTone(mix.samples, 0.0f, 0.1f, 900.0f, 400.0f, 0.6f, 0.0f, 0.03f);
        AddNoise(mix.samples, random, 0.0f, 0.08f, 3000.0f, 1000.0f, 0.6f, 0.0f, 0.02f);
        return Finish(mix.samples);
    }
    case Sound::ROLL: {
        Mix mix(0.3f);
        AddNoise(mix.samples, random, 0.0f, 0.3f, 400.0f, 1200.0f, 1.0f, 0.05f, 0.1f);
        return Finish(mix.samples);
    }
    case Sound::GEM: {
        Mix mix(0.35f);
        AddTone(mix.samples, 0.0f, 0.12f, 1568.0f, 1568.0f, 0.6f, 0.002f, 0.06f, 2);
        AddTone(mix.samples, 0.07f, 0.25f, 2093.0f, 2093.0f, 0.6f, 0.002f, 0.08f, 2);
        return Finish(mix.samples);
    }
    case Sound::HEAL: {
        Mix mix(0.7f);
        for (int note = 0; note < 5; note++)
            AddTone(mix.samples, static_cast<float>(note) * 0.08f, 0.3f, NoteHz(3 + note * 3), NoteHz(3 + note * 3), 0.4f, 0.01f, 0.12f, 2);
        AddNoise(mix.samples, random, 0.0f, 0.5f, 800.0f, 2000.0f, 0.15f, 0.1f, 0.2f);
        return Finish(mix.samples);
    }
    case Sound::CHEST: {
        Mix mix(1.0f);
        AddNoise(mix.samples, random, 0.0f, 0.25f, 300.0f, 900.0f, 0.5f, 0.05f, 0.1f);
        const int notes[4] = {0, 4, 7, 12};
        for (int note = 0; note < 4; note++)
            AddPluck(mix.samples, random, 0.2f + static_cast<float>(note) * 0.09f, NoteHz(notes[note] + 3), 0.5f, 0.7f, 0.6f, false);
        return Finish(mix.samples);
    }
    case Sound::EMBER: {
        Mix mix(0.9f);
        AddTone(mix.samples, 0.0f, 0.6f, 120.0f, 40.0f, 1.0f, 0.0f, 0.25f, 3);
        AddNoise(mix.samples, random, 0.0f, 0.9f, 6000.0f, 400.0f, 0.9f, 0.01f, 0.3f);
        return Finish(mix.samples);
    }
    case Sound::PORTAL: {
        Mix mix(1.4f);
        for (int voice = 0; voice < 3; voice++)
            AddTone(mix.samples, 0.0f, 1.4f, 200.0f + static_cast<float>(voice) * 101.0f, 900.0f + static_cast<float>(voice) * 303.0f, 0.4f, 0.3f, 0.6f, 2);
        AddNoise(mix.samples, random, 0.0f, 1.4f, 500.0f, 6000.0f, 0.2f, 0.5f, 0.5f);
        return Finish(mix.samples);
    }
    case Sound::SLAM: {
        Mix mix(0.9f);
        AddTone(mix.samples, 0.0f, 0.8f, 80.0f, 30.0f, 1.0f, 0.0f, 0.3f, 3);
        AddNoise(mix.samples, random, 0.0f, 0.6f, 2000.0f, 150.0f, 1.0f, 0.0f, 0.2f);
        return Finish(mix.samples);
    }
    case Sound::CHARGE: {
        Mix mix(0.6f);
        AddTone(mix.samples, 0.0f, 0.6f, 70.0f, 140.0f, 0.8f, 0.05f, 0.4f, 5);
        AddNoise(mix.samples, random, 0.0f, 0.6f, 300.0f, 1500.0f, 0.6f, 0.05f, 0.3f);
        return Finish(mix.samples);
    }
    case Sound::SLIME_HOP: {
        Mix mix(0.2f);
        AddTone(mix.samples, 0.0f, 0.18f, 180.0f, 420.0f, 1.0f, 0.0f, 0.06f, 2);
        return Finish(mix.samples);
    }
    case Sound::UPGRADE: {
        Mix mix(1.2f);
        const int notes[6] = {0, 4, 7, 12, 16, 19};
        for (int note = 0; note < 6; note++)
            AddTone(mix.samples, static_cast<float>(note) * 0.07f, 0.6f, NoteHz(notes[note]), NoteHz(notes[note]), 0.4f, 0.005f, 0.2f, 3);
        return Finish(mix.samples);
    }
    case Sound::MENU_MOVE: {
        Mix mix(0.08f);
        AddTone(mix.samples, 0.0f, 0.08f, 880.0f, 880.0f, 1.0f, 0.002f, 0.025f, 2);
        return Finish(mix.samples);
    }
    case Sound::MENU_SELECT: {
        Mix mix(0.3f);
        AddTone(mix.samples, 0.0f, 0.1f, 660.0f, 660.0f, 0.8f, 0.002f, 0.04f, 2);
        AddTone(mix.samples, 0.08f, 0.2f, 990.0f, 990.0f, 0.8f, 0.002f, 0.06f, 2);
        return Finish(mix.samples);
    }
    case Sound::DEFEAT: {
        Mix mix(2.0f);
        const int notes[4] = {0, -2, -5, -9};
        for (int note = 0; note < 4; note++)
            AddTone(mix.samples, static_cast<float>(note) * 0.35f, 0.9f, NoteHz(notes[note] - 12), NoteHz(notes[note] - 12), 0.5f, 0.02f, 0.4f, 4);
        return Finish(mix.samples);
    }
    case Sound::VICTORY: {
        Mix mix(2.4f);
        const int notes[7] = {0, 4, 7, 12, 7, 12, 16};
        const float times[7] = {0.0f, 0.15f, 0.3f, 0.45f, 0.75f, 0.9f, 1.05f};
        for (int note = 0; note < 7; note++)
            AddTone(mix.samples, times[note], 1.2f, NoteHz(notes[note]), NoteHz(notes[note]), 0.4f, 0.005f, 0.35f, 4);
        return Finish(mix.samples);
    }
    case Sound::ROAR: {
        Mix mix(1.2f);
        AddTone(mix.samples, 0.0f, 1.1f, 90.0f, 60.0f, 0.8f, 0.15f, 0.5f, 6);
        AddTone(mix.samples, 0.0f, 1.1f, 93.0f, 58.0f, 0.6f, 0.15f, 0.5f, 6);
        AddNoise(mix.samples, random, 0.0f, 1.1f, 600.0f, 300.0f, 0.8f, 0.15f, 0.5f);
        return Finish(mix.samples);
    }
    case Sound::HISS: {
        // A fuse: bright noise, swelling as it burns down, crackling on top.
        Mix mix(SAPPER_FUSE_SECONDS);
        AddNoise(mix.samples, random, 0.0f, SAPPER_FUSE_SECONDS, 5000.0f, 7000.0f, 0.35f, 0.9f, 4.0f);
        AddNoise(mix.samples, random, 0.0f, SAPPER_FUSE_SECONDS, 2500.0f, 4000.0f, 0.25f, 0.05f, 4.0f);
        for (int crackle = 0; crackle < 14; crackle++)
            AddNoise(mix.samples, random, random.Between(0.0f, SAPPER_FUSE_SECONDS - 0.05f), 0.03f, 6000.0f, 2000.0f, 0.6f, 0.0f, 0.01f);
        return Finish(mix.samples);
    }
    case Sound::BOOM: {
        Mix mix(1.6f);
        AddTone(mix.samples, 0.0f, 1.2f, 70.0f, 24.0f, 1.0f, 0.0f, 0.4f, 4);
        AddNoise(mix.samples, random, 0.0f, 1.5f, 3500.0f, 120.0f, 1.2f, 0.0f, 0.35f);
        AddNoise(mix.samples, random, 0.05f, 0.6f, 800.0f, 200.0f, 0.6f, 0.0f, 0.15f);
        return Finish(mix.samples);
    }
    case Sound::AURA: {
        // A rising chord of bright tones over a shimmer.
        Mix mix(1.4f);
        const int notes[4] = {0, 4, 7, 12};
        for (int note = 0; note < 4; note++)
            AddTone(mix.samples, static_cast<float>(note) * 0.06f, 1.2f, NoteHz(notes[note] + 3), NoteHz(notes[note] + 3) * 1.01f, 0.35f, 0.05f, 0.5f, 2);
        AddNoise(mix.samples, random, 0.0f, 1.2f, 6000.0f, 9000.0f, 0.12f, 0.2f, 0.5f);
        return Finish(mix.samples);
    }
    case Sound::COUNT:
        break;
    }
    return {};
}

// --- Music

// The dungeon: A minor at 92 beats a minute, plucked arpeggios over a slow drone and soft pads, a heartbeat drum.
std::vector<int16_t> MakeDungeonMusic(Random &random, float *progress)
{
    constexpr float BEAT = 60.0f / 92.0f;
    constexpr int BARS = 8;
    float length = BEAT * 4.0f * BARS;
    Mix mix(length);
    // Chord roots per bar (semitones from A4) and their minor or major thirds.
    const int roots[BARS] = {-12, -12, -16, -16, -19, -19, -17, -17};  // A A F F D D E E
    const int thirds[BARS] = {3, 3, 4, 4, 3, 3, 4, 4};
    const int pattern[8] = {0, 2, 1, 2, 3, 2, 1, 2};  // which chord tone each eighth note plays
    for (int bar = 0; bar < BARS; bar++) {
        float barStart = static_cast<float>(bar) * BEAT * 4.0f;
        int tones[4] = {roots[bar], roots[bar] + thirds[bar], roots[bar] + 7, roots[bar] + 12};
        for (int eighth = 0; eighth < 8; eighth++) {
            float time = barStart + static_cast<float>(eighth) * BEAT * 0.5f;
            int tone = tones[pattern[eighth]] + (bar % 4 == 3 && eighth >= 6 ? 12 : 0);
            AddPluck(mix.samples, random, time, NoteHz(tone), 0.32f, BEAT * 3.0f, 0.5f, true);
        }
        // A soft pad on the chord, swelling in.
        for (int tone = 0; tone < 3; tone++)
            AddTone(mix.samples, barStart, BEAT * 4.0f, NoteHz(tones[tone] - 12), NoteHz(tones[tone] - 12), 0.05f, BEAT * 1.5f, 6.0f, 3);
        // The heartbeat drum on beats one and three.
        for (int beat = 0; beat < 4; beat += 2) {
            AddTone(mix.samples, barStart + static_cast<float>(beat) * BEAT, 0.4f, 90.0f, 40.0f, 0.5f, 0.0f, 0.12f);
            AddTone(mix.samples, barStart + static_cast<float>(beat) * BEAT + 0.22f, 0.3f, 80.0f, 40.0f, 0.3f, 0.0f, 0.1f);
        }
        // A distant drip now and then.
        if (bar % 3 == 1)
            AddTone(mix.samples, barStart + BEAT * 2.5f, 0.3f, 1400.0f, 2200.0f, 0.06f, 0.0f, 0.05f);
        if (progress != nullptr)
            *progress = 0.4f + 0.3f * static_cast<float>(bar + 1) / BARS;
    }
    // The drone under everything: A and E, slowly breathing.
    int count = static_cast<int>(mix.samples.size());
    for (int index = 0; index < count; index++) {
        float time = static_cast<float>(index) / RATE;
        float breathe = 0.7f + 0.3f * Sine(time / length * 2.0f);
        mix.samples[static_cast<size_t>(index)] += (Sine(time * 55.0f) * 0.12f + Sine(time * 82.41f) * 0.06f + Sine(time * 110.0f) * 0.03f) * breathe;
    }
    return Finish(mix.samples);
}

// The warden: D minor at 140, a driving plucked bass in eighths, toms and a stabbing lead.
std::vector<int16_t> MakeBossMusic(Random &random, float *progress)
{
    constexpr float BEAT = 60.0f / 140.0f;
    constexpr int BARS = 8;
    float length = BEAT * 4.0f * BARS;
    Mix mix(length);
    const int roots[BARS] = {-19, -19, -14, -14, -16, -16, -12, -11};  // D D G G F F A A#
    for (int bar = 0; bar < BARS; bar++) {
        float barStart = static_cast<float>(bar) * BEAT * 4.0f;
        for (int eighth = 0; eighth < 8; eighth++) {
            float time = barStart + static_cast<float>(eighth) * BEAT * 0.5f;
            int octave = eighth % 2 == 1 ? 12 : 0;
            AddPluck(mix.samples, random, time, NoteHz(roots[bar] - 12 + octave), 0.45f, BEAT, 0.3f, true);
        }
        for (int beat = 0; beat < 4; beat++) {
            float time = barStart + static_cast<float>(beat) * BEAT;
            AddTone(mix.samples, time, 0.3f, 110.0f, 45.0f, 0.6f, 0.0f, 0.08f);
            if (beat % 2 == 1)
                AddNoise(mix.samples, random, time, 0.2f, 5000.0f, 2000.0f, 0.25f, 0.0f, 0.05f);
            AddNoise(mix.samples, random, time + BEAT * 0.5f, 0.05f, 9000.0f, 9000.0f, 0.06f, 0.0f, 0.015f);
        }
        if (bar % 2 == 1) {
            const int lead[4] = {12, 10, 7, 5};
            for (int note = 0; note < 4; note++)
                AddTone(mix.samples, barStart + static_cast<float>(note) * BEAT, BEAT * 0.9f, NoteHz(roots[bar] + lead[note]), NoteHz(roots[bar] + lead[note]), 0.08f,
                        0.01f, 0.25f, 5);
        }
        if (progress != nullptr)
            *progress = 0.7f + 0.3f * static_cast<float>(bar + 1) / BARS;
    }
    return Finish(mix.samples);
}

// --- Playback

struct AudioState {
    apu::VoicePool *effects;
    apu::VoicePool *music;
    apu::Sound sounds[static_cast<int>(Sound::COUNT)];
    apu::Sound tracks[3];
    Music playing;
    uint32_t voice;
    float fade;  // 0 to 1, the current track's level
    Music wanted;
    bool ready;
    bool reported;
};
AudioState audio{};

apu::Sound MakeSound(const std::vector<int16_t> &samples)
{
    return {{samples.data(), static_cast<uint32_t>(samples.size() * sizeof(int16_t))},
            {static_cast<uint32_t>(RATE), 1, 2, apu::Codec::PCM, apu::VoiceType::STATIC_2D}};
}

// The mix: effects louder than the music, one gain a sound (in Sound's order).
constexpr float EFFECT_GAINS[] = {
    0.45f, 0.8f, 0.95f, 0.7f, 0.9f, 0.6f, 0.45f, 0.4f, 0.45f, 0.6f, 0.8f, 0.9f, 0.8f, 1.0f, 0.8f, 0.45f, 0.75f, 0.4f, 0.55f, 0.8f, 0.85f, 0.9f,
    0.6f, 1.0f, 0.75f,  // hiss, boom, aura
};
static_assert(sizeof(EFFECT_GAINS) / sizeof(EFFECT_GAINS[0]) == static_cast<size_t>(Sound::COUNT));
constexpr float MUSIC_GAIN = 0.42f;

}  // namespace

void SynthesizeAudio(AudioData &data, float *progress)
{
    FillSineTable();
    Random random{0xB10C0DEu};
    for (int sound = 0; sound < static_cast<int>(Sound::COUNT); sound++) {
        data.effects[sound] = MakeEffect(static_cast<Sound>(sound), random);
        if (progress != nullptr)
            *progress = 0.4f * static_cast<float>(sound + 1) / static_cast<float>(Sound::COUNT);
    }
    data.dungeonMusic = MakeDungeonMusic(random, progress);
    data.bossMusic = MakeBossMusic(random, progress);
}

bool InitializeAudio(const AudioData &data)
{
    apu::Result started = apu::Initialize();
    if (started != apu::Result::SUCCESS) {
        Log("brick_and_mortal: no sound: %s\n", apu::DescribeResult(started));
        return false;
    }
    apu::Result result = apu::Result::SUCCESS;
    audio.effects = apu::CreateVoicePool(24, apu::WhenPoolFull::STOP_OLDEST, &result);
    audio.music = apu::CreateVoicePool(2, apu::WhenPoolFull::STOP_OLDEST, &result);
    if (audio.effects == nullptr || audio.music == nullptr) {
        Log("brick_and_mortal: no voices: %s\n", apu::DescribeResult(result));
        return false;
    }
    for (int sound = 0; sound < static_cast<int>(Sound::COUNT); sound++)
        audio.sounds[sound] = MakeSound(data.effects[sound]);
    audio.tracks[static_cast<int>(Music::DUNGEON)] = MakeSound(data.dungeonMusic);
    audio.tracks[static_cast<int>(Music::BOSS)] = MakeSound(data.bossMusic);
    audio.voice = apu::NO_POOL_VOICE;
    audio.ready = true;
    return true;
}

void PlayEffect(const SoundEvent &event)
{
    if (!audio.ready)
        return;
    int index = static_cast<int>(event.sound);
    apu::PlayParameters parameters;
    parameters.gain = Clamp(event.gain * EFFECT_GAINS[index], 0.0f, 1.5f);
    parameters.pitch = std::max(0.1f, event.pitch);
    parameters.pan = event.pan;
    apu::Result result = apu::PlaySound(audio.effects, audio.sounds[index], parameters);
    if (result != apu::Result::SUCCESS)
        Log("brick_and_mortal: sound %d: %s\n", index, apu::DescribeResult(result));
}

void PlayMusic(Music music)
{
    audio.wanted = music;
}

void UpdateAudio(float seconds, float musicGain)
{
    if (!audio.ready)
        return;
    // Fade the playing track out before starting the one wanted.
    if (audio.playing != audio.wanted) {
        audio.fade -= seconds * 1.5f;
        if (audio.fade <= 0.0f || audio.playing == Music::NONE) {
            if (audio.voice != apu::NO_POOL_VOICE) {
                apu::Voice *voice = apu::GetPoolVoice(audio.music, audio.voice);
                if (voice != nullptr)
                    static_cast<void>(apu::StopVoice(*voice));
            }
            audio.voice = apu::NO_POOL_VOICE;
            audio.playing = audio.wanted;
            audio.fade = 0.0f;
            audio.reported = false;
            if (audio.playing != Music::NONE) {
                apu::PlayParameters parameters;
                parameters.gain = 0.0f;
                parameters.looping = true;
                apu::Result result = apu::PlaySound(audio.music, audio.tracks[static_cast<int>(audio.playing)], parameters, &audio.voice);
                if (result != apu::Result::SUCCESS)
                    Log("brick_and_mortal: music: %s\n", apu::DescribeResult(result));
            }
        }
    } else {
        audio.fade = std::min(1.0f, audio.fade + seconds * 0.8f);
    }
    if (audio.voice != apu::NO_POOL_VOICE) {
        apu::Voice *voice = apu::GetPoolVoice(audio.music, audio.voice);
        if (voice != nullptr) {
            static_cast<void>(apu::SetMasterGain(*voice, MUSIC_GAIN * audio.fade * musicGain));
            // Once, when a track has faded in: proof in the log that the APU plays it.
            if (audio.fade >= 1.0f && !audio.reported) {
                audio.reported = true;
                Log("brick_and_mortal: music %d %s, %u effect voices busy\n", static_cast<int>(audio.playing),
                    apu::GetVoiceState(*voice) == apu::VoiceState::PLAYING ? "playing" : "not playing", apu::CountBusyPoolVoices(audio.effects));
            }
        }
    }
}

}  // namespace brick_and_mortal
