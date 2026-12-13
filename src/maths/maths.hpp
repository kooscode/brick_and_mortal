// Brick & Mortal's maths: vector shorthands, a small fast random generator, hashing, angles and colour packing.

#pragma once

#include <xodk.hpp>

#include <cmath>
#include <cstdint>

namespace brick_and_mortal {

using xodk::math::Vector2;
using xodk::math::Vector3;
using xodk::math::Vector4;

constexpr float PI = 3.14159265f;
constexpr float TWO_PI = 2.0f * PI;

// A fast generator (xorshift32): enough randomness for levels, loot and particles.
struct Random {
    uint32_t state = 0x9E3779B9u;

    uint32_t Next()
    {
        uint32_t value = state;
        value ^= value << 13;
        value ^= value >> 17;
        value ^= value << 5;
        state = value;
        return value;
    }

    // 0 to 1, excluding 1.
    float Unit()
    {
        return static_cast<float>(Next() >> 8) * (1.0f / 16777216.0f);
    }

    float Between(float low, float high)
    {
        return low + (high - low) * Unit();
    }

    // low to high, both included.
    int Range(int low, int high)
    {
        return low + static_cast<int>(Next() % static_cast<uint32_t>(high - low + 1));
    }

    bool Chance(float probability)
    {
        return Unit() < probability;
    }
};

// A hash of three integers to 0..1, for textures and decoration that must look random but stay the same.
inline float Hash3(int x, int y, int z)
{
    uint32_t value = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + static_cast<uint32_t>(z) * 2246822519u;
    value = (value ^ (value >> 13)) * 1274126177u;
    value ^= value >> 16;
    return static_cast<float>(value & 0xFFFFFF) * (1.0f / 16777216.0f);
}

inline float Clamp(float value, float low, float high)
{
    return value < low ? low : (value > high ? high : value);
}

inline float Approach(float value, float target, float step)
{
    if (value < target)
        return value + step < target ? value + step : target;
    return value - step > target ? value - step : target;
}

inline float LengthXZ(Vector3 vector)
{
    return std::sqrt(vector.x * vector.x + vector.z * vector.z);
}

inline float DistanceXZ(Vector3 a, Vector3 b)
{
    float dx = a.x - b.x;
    float dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

// The angle (radians, about Y) a character faces to look along (dx, dz); 0 faces +Z.
inline float YawOf(float dx, float dz)
{
    return std::atan2(dx, dz);
}

// The shortest turn from one angle to another, -PI to PI.
inline float AngleDifference(float from, float to)
{
    float difference = std::fmod(to - from + PI, TWO_PI);
    if (difference < 0.0f)
        difference += TWO_PI;
    return difference - PI;
}

// A colour packed as the GPU reads a 4-byte vertex colour (GL_UNSIGNED_BYTE, in memory R, G, B, A).
inline uint32_t PackColor(float red, float green, float blue, float alpha)
{
    auto byte = [](float value) {
        return static_cast<uint32_t>(Clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return byte(red) | (byte(green) << 8) | (byte(blue) << 16) | (byte(alpha) << 24);
}

}  // namespace brick_and_mortal
