// 音の処理で共通に使う小さな部品
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace bota
{

inline constexpr float kPi    = 3.14159265358979f;
inline constexpr float kTwoPi = 6.28318530717959f;

inline float clampf (float v, float lo, float hi) { return std::min (hi, std::max (lo, v)); }
inline float lerp (float a, float b, float t)     { return a + (b - a) * t; }
inline float wrap01 (float p)                     { return p - std::floor (p); }

// 小さすぎる値を 0 にする(CPU負荷が急に上がるのを防ぐ)
inline float flush (float v) { return std::fabs (v) < 1.0e-15f ? 0.0f : v; }

// なめらかな頭打ち(出力は必ず -1〜1)
inline float softClip (float x)
{
    x = clampf (x, -3.0f, 3.0f);
    return clampf (x * (27.0f + x * x) / (27.0f + 9.0f * x * x), -1.0f, 1.0f);
}

struct Random
{
    std::uint32_t state = 0x12345678u;

    float next01()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float> (state >> 8) * (1.0f / 16777216.0f);
    }

    float nextBipolar() { return next01() * 2.0f - 1.0f; }
};

// つまみを回したときのノイズを防ぐための追従器
struct Smooth
{
    float value = 0.0f, target = 0.0f, coeff = 1.0f;

    void setTime (float seconds, float sampleRate) { coeff = 1.0f - std::exp (-1.0f / (seconds * sampleRate)); }
    void snap (float v)  { value = target = v; }
    float next()         { value += coeff * (target - value); return value; }
};

struct OnePoleLP
{
    float z = 0.0f, a = 1.0f;

    void setCutoff (float hz, float sampleRate) { a = 1.0f - std::exp (-kTwoPi * std::min (hz, sampleRate * 0.45f) / sampleRate); }
    float process (float x) { z = flush (z + a * (x - z)); return z; }
    void reset() { z = 0.0f; }
};

struct DelayLine
{
    std::vector<float> buffer;
    int writePos = 0;

    void prepare (int maxSamples) { buffer.assign (static_cast<size_t> (maxSamples + 4), 0.0f); writePos = 0; }
    void reset() { std::fill (buffer.begin(), buffer.end(), 0.0f); }

    void push (float x)
    {
        buffer[static_cast<size_t> (writePos)] = x;
        if (++writePos >= static_cast<int> (buffer.size())) writePos = 0;
    }

    // delay = 1 で直前に push した値
    float read (float delay) const
    {
        const int size = static_cast<int> (buffer.size());
        delay = clampf (delay, 1.0f, static_cast<float> (size - 2));
        const int whole = static_cast<int> (delay);
        const float frac = delay - static_cast<float> (whole);
        int i0 = writePos - whole;
        if (i0 < 0) i0 += size;
        int i1 = i0 - 1;
        if (i1 < 0) i1 += size;
        return lerp (buffer[static_cast<size_t> (i0)], buffer[static_cast<size_t> (i1)], frac);
    }
};

} // namespace bota
