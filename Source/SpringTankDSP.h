/*
  ==============================================================================

    SpringTankDSP.h
    Physical-modeling Multi-Tank Studio Spring Reverb DSP Engine.

    Features:
    - 3 switchable spring tank architectures:
        0: 6G15 Surf      (2-spring raw surf tank with bold initial twang/boing & surf drip)
        1: Accutronics 3  (3-spring classic amp/dub tank)
        2: BX20 Studio    (4-spring long torsional studio tank with lush diffusion)
    - Dedicated "SpringAttackTwangUnit" (short 3-4 bounce physical dispersive loop):
      models the unmistakable, punchy metallic "twang / boing / drip" when an impulse
      sets resting springs into motion (like PSP SpringBox / Fender 6G15 / dropping an amp),
      prominent during the first ~25-160 ms and seamlessly dissolving into the lush main tank.
    - Clean coherent main spring tank (ZERO LFO / chorus modulation!)
    - Asymmetric tube input stage (Dwell / Tube Drive) with level compensation
    - Stereo Pre-Delay, Width & cross-coupled dual tanks
    - Mechanical "Kick / Shake" physical impact & tension-flutter generator
    - Post-tank Tone tilt, Lo-Cut & Hi-Cut EQ
    - Unity-calibrated wet output & full -inf dB to +6 dB output trim
    - Lock-free atomic telemetry for live spring animation & stereo LED meters
    - Sub-block (64-sample) cache-friendly / SIMD-friendly allpass processing,
      cached control-rate coefficients & automatic idle silence sleep.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
 #include <emmintrin.h>
 #define SPRINGDSP_USE_SSE2 1
#else
 #define SPRINGDSP_USE_SSE2 0
#endif

#if defined(_MSC_VER)
 #define SPRINGDSP_RESTRICT __restrict
#elif defined(__GNUC__) || defined(__clang__)
 #define SPRINGDSP_RESTRICT __restrict__
#else
 #define SPRINGDSP_RESTRICT
#endif

namespace springdsp
{

static constexpr float kPi    = 3.14159265358979323846f;
static constexpr float kTwoPi = 6.28318530717958647692f;

// Fast rational Padé [5/4] tanh approximation:
// Accurate to < 1e-6 for |x| < 1.5, < 1e-3 up to |x| = 3.5, strictly bounded in [-1, 1].
static inline float fastTanh (float x) noexcept
{
    if (x >= 3.65f)  return  1.0f;
    if (x <= -3.65f) return -1.0f;
    const float x2  = x * x;
    const float num = x * (945.0f + x2 * (105.0f + x2));
    const float den = 945.0f + x2 * (420.0f + 15.0f * x2);
    return num / den;
}

//==============================================================================
enum class TankType : int
{
    Surf6G15     = 0,
    Accutronics3 = 1,
    StudioBX20   = 2
};

//==============================================================================
// Simple lock-free fast PRNG (xorshift32) for real-time audio thread use
class FastRandom
{
public:
    explicit FastRandom (uint32_t seed = 0x12345678u) : state (seed ? seed : 0x9E3779B9u) {}

    inline uint32_t nextUInt() noexcept
    {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }

    inline float nextFloat() noexcept
    {
        return static_cast<float> (nextUInt() & 0x00FFFFFFu) * (1.0f / static_cast<float> (0x01000000u));
    }

    inline float nextBipolar() noexcept
    {
        return nextFloat() * 2.0f - 1.0f;
    }

private:
    uint32_t state;
};

//==============================================================================
// Transposed Direct Form II Biquad Filter (allocation-free, real-time safe)
class BiquadFilter
{
public:
    void reset() noexcept
    {
        z1 = 0.0f;
        z2 = 0.0f;
    }

    void setLowPass (float sampleRate, float freqHz, float q = 0.7071f) noexcept
    {
        freqHz = juce::jlimit (20.0f, sampleRate * 0.45f, freqHz);
        const float w0    = kTwoPi * freqHz / sampleRate;
        const float cosW0 = std::cos (w0);
        const float sinW0 = std::sin (w0);
        const float alpha = sinW0 / (2.0f * q);
        const float a0Inv = 1.0f / (1.0f + alpha);

        b0 = ((1.0f - cosW0) * 0.5f) * a0Inv;
        b1 = (1.0f - cosW0) * a0Inv;
        b2 = b0;
        a1 = (-2.0f * cosW0) * a0Inv;
        a2 = (1.0f - alpha) * a0Inv;
    }

    void setHighPass (float sampleRate, float freqHz, float q = 0.7071f) noexcept
    {
        freqHz = juce::jlimit (15.0f, sampleRate * 0.45f, freqHz);
        const float w0    = kTwoPi * freqHz / sampleRate;
        const float cosW0 = std::cos (w0);
        const float sinW0 = std::sin (w0);
        const float alpha = sinW0 / (2.0f * q);
        const float a0Inv = 1.0f / (1.0f + alpha);

        b0 = ((1.0f + cosW0) * 0.5f) * a0Inv;
        b1 = -(1.0f + cosW0) * a0Inv;
        b2 = b0;
        a1 = (-2.0f * cosW0) * a0Inv;
        a2 = (1.0f - alpha) * a0Inv;
    }

    void setPeak (float sampleRate, float freqHz, float q, float gainDb) noexcept
    {
        freqHz = juce::jlimit (20.0f, sampleRate * 0.45f, freqHz);
        const float A     = std::pow (10.0f, gainDb / 40.0f);
        const float w0    = kTwoPi * freqHz / sampleRate;
        const float cosW0 = std::cos (w0);
        const float sinW0 = std::sin (w0);
        const float alpha = sinW0 / (2.0f * q);
        const float a0Inv = 1.0f / (1.0f + alpha / A);

        b0 = (1.0f + alpha * A) * a0Inv;
        b1 = (-2.0f * cosW0) * a0Inv;
        b2 = (1.0f - alpha * A) * a0Inv;
        a1 = b1;
        a2 = (1.0f - alpha / A) * a0Inv;
    }

    void setHighShelf (float sampleRate, float freqHz, float gainDb, float slope = 0.75f) noexcept
    {
        freqHz = juce::jlimit (40.0f, sampleRate * 0.45f, freqHz);
        const float A     = std::pow (10.0f, gainDb / 40.0f);
        const float w0    = kTwoPi * freqHz / sampleRate;
        const float cosW0 = std::cos (w0);
        const float sinW0 = std::sin (w0);
        const float alpha = sinW0 * 0.5f * std::sqrt ((A + 1.0f / A) * (1.0f / slope - 1.0f) + 2.0f);
        const float twoSqrtAAlpha = 2.0f * std::sqrt (A) * alpha;

        const float a0Inv = 1.0f / ((A + 1.0f) - (A - 1.0f) * cosW0 + twoSqrtAAlpha);
        b0 = (A * ((A + 1.0f) + (A - 1.0f) * cosW0 + twoSqrtAAlpha)) * a0Inv;
        b1 = (-2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosW0)) * a0Inv;
        b2 = (A * ((A + 1.0f) + (A - 1.0f) * cosW0 - twoSqrtAAlpha)) * a0Inv;
        a1 = (2.0f * ((A - 1.0f) - (A + 1.0f) * cosW0)) * a0Inv;
        a2 = ((A + 1.0f) - (A - 1.0f) * cosW0 - twoSqrtAAlpha) * a0Inv;
    }

    void setLowShelf (float sampleRate, float freqHz, float gainDb, float slope = 0.75f) noexcept
    {
        freqHz = juce::jlimit (20.0f, sampleRate * 0.45f, freqHz);
        const float A     = std::pow (10.0f, gainDb / 40.0f);
        const float w0    = kTwoPi * freqHz / sampleRate;
        const float cosW0 = std::cos (w0);
        const float sinW0 = std::sin (w0);
        const float alpha = sinW0 * 0.5f * std::sqrt ((A + 1.0f / A) * (1.0f / slope - 1.0f) + 2.0f);
        const float twoSqrtAAlpha = 2.0f * std::sqrt (A) * alpha;

        const float a0Inv = 1.0f / ((A + 1.0f) + (A - 1.0f) * cosW0 + twoSqrtAAlpha);
        b0 = (A * ((A + 1.0f) - (A - 1.0f) * cosW0 + twoSqrtAAlpha)) * a0Inv;
        b1 = (2.0f * A * ((A - 1.0f) - (A + 1.0f) * cosW0)) * a0Inv;
        b2 = (A * ((A + 1.0f) - (A - 1.0f) * cosW0 - twoSqrtAAlpha)) * a0Inv;
        a1 = (-2.0f * ((A - 1.0f) + (A + 1.0f) * cosW0)) * a0Inv;
        a2 = ((A + 1.0f) + (A - 1.0f) * cosW0 - twoSqrtAAlpha) * a0Inv;
    }

    inline float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    inline void processBlock (float* SPRINGDSP_RESTRICT data, int numSamples) noexcept
    {
        const float lb0 = b0, lb1 = b1, lb2 = b2;
        const float la1 = a1, la2 = a2;
        float lz1 = z1, lz2 = z2;

        for (int n = 0; n < numSamples; ++n)
        {
            const float x = data[n];
            const float y = lb0 * x + lz1;
            lz1 = lb1 * x - la1 * y + lz2;
            lz2 = lb2 * x - la2 * y;
            data[n] = y;
        }

        z1 = lz1;
        z2 = lz2;
    }

private:
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
    float a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;
};

//==============================================================================
// One-pole lowpass / DC blocker helpers
class OnePoleLP
{
public:
    void reset() noexcept { y = 0.0f; }

    void setCutoff (float sampleRate, float freqHz) noexcept
    {
        freqHz = juce::jlimit (20.0f, sampleRate * 0.48f, freqHz);
        coeff = 1.0f - std::exp (-kTwoPi * freqHz / sampleRate);
    }

    inline float process (float x) noexcept
    {
        y += coeff * (x - y);
        return y;
    }

    inline float getCoeff() const noexcept { return coeff; }
    inline float getState() const noexcept { return y; }
    inline void  setState (float v) noexcept { y = v; }

private:
    float coeff = 0.5f;
    float y     = 0.0f;
};

class DCBlocker
{
public:
    void reset() noexcept { x1 = 0.0f; y1 = 0.0f; }

    void setSampleRate (float sampleRate, float cutoffHz = 22.0f) noexcept
    {
        r = 1.0f - (kTwoPi * cutoffHz / sampleRate);
        r = juce::jlimit (0.95f, 0.9995f, r);
    }

    inline float process (float x) noexcept
    {
        const float y = x - x1 + r * y1;
        x1 = x;
        y1 = y;
        return y;
    }

private:
    float r  = 0.997f;
    float x1 = 0.0f;
    float y1 = 0.0f;
};

//==============================================================================
// Fractional Delay Line (linear interpolation, power-of-two ring buffer)
class FractionalDelayLine
{
public:
    void prepare (int maxDelaySamples)
    {
        int size = 64;
        while (size < maxDelaySamples + 8)
            size <<= 1;

        buffer.assign (static_cast<size_t> (size), 0.0f);
        mask = size - 1;
        writeIdx = 0;
    }

    void clear() noexcept
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        writeIdx = 0;
    }

    inline int getWriteIdx() const noexcept { return writeIdx; }
    inline int getMaxDelay() const noexcept { return mask - 2; }

    inline void push (float x) noexcept
    {
        buffer[static_cast<size_t> (writeIdx)] = x;
        writeIdx = (writeIdx + 1) & mask;
    }

    inline float read (float delaySamples) const noexcept
    {
        delaySamples = juce::jlimit (1.0f, static_cast<float> (mask - 2), delaySamples);
        const int   dInt = static_cast<int> (delaySamples);
        const float frac = delaySamples - static_cast<float> (dInt);

        const int idx0 = (writeIdx - dInt) & mask;
        const int idx1 = (idx0 - 1) & mask;

        const float s0 = buffer[static_cast<size_t> (idx0)];
        const float s1 = buffer[static_cast<size_t> (idx1)];
        return s0 + frac * (s1 - s0);
    }

    // Read a contiguous future sub-block matching sample-by-sample push-then-read
    // for a constant delay across the sub-block (requires delaySamples > numSamples).
    inline void readBlockFixed (float* SPRINGDSP_RESTRICT dst, int numSamples, float delaySamples) const noexcept
    {
        delaySamples = juce::jlimit (1.0f, static_cast<float> (mask - 2), delaySamples);
        const int   dInt = static_cast<int> (delaySamples);
        const float frac = delaySamples - static_cast<float> (dInt);
        const float* SPRINGDSP_RESTRICT buf = buffer.data();
        const int m = mask;
        int idx0 = (writeIdx + 1 - dInt) & m;

        for (int n = 0; n < numSamples; ++n)
        {
            const int idx1 = (idx0 - 1) & m;
            const float s0 = buf[idx0];
            const float s1 = buf[idx1];
            dst[n] = s0 + frac * (s1 - s0);
            idx0 = (idx0 + 1) & m;
        }
    }

    // Read a sub-block with per-sample modulated delay matching push-then-read.
    inline void readBlockModulated (float* SPRINGDSP_RESTRICT dst,
                                    int numSamples,
                                    float baseDelay,
                                    const float* SPRINGDSP_RESTRICT modSamples,
                                    float modScale) const noexcept
    {
        const float maxD = static_cast<float> (mask - 2);
        const float* SPRINGDSP_RESTRICT buf = buffer.data();
        const int m = mask;
        const int wBase = writeIdx + 1;

        for (int n = 0; n < numSamples; ++n)
        {
            const float dly  = juce::jlimit (1.0f, maxD, baseDelay + modSamples[n] * modScale);
            const int   dInt = static_cast<int> (dly);
            const float frac = dly - static_cast<float> (dInt);
            const int   idx0 = (wBase + n - dInt) & m;
            const int   idx1 = (idx0 - 1) & m;
            const float s0   = buf[idx0];
            const float s1   = buf[idx1];
            dst[n] = s0 + frac * (s1 - s0);
        }
    }

private:
    std::vector<float> buffer;
    int mask     = 0;
    int writeIdx = 0;
};

//==============================================================================
// Short allpass diffuser (used for studio BX20 / light Accutronics input diffusion)
class DiffuserAllpass
{
public:
    void prepare (int maxDelaySamples)
    {
        int size = 32;
        while (size < maxDelaySamples + 4)
            size <<= 1;
        buffer.assign (static_cast<size_t> (size), 0.0f);
        mask = size - 1;
        writeIdx = 0;
    }

    void clear() noexcept
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        writeIdx = 0;
    }

    inline float process (float x, int delaySamples, float g) noexcept
    {
        delaySamples = juce::jlimit (1, mask - 1, delaySamples);
        const int readIdx = (writeIdx - delaySamples) & mask;
        const float d = buffer[static_cast<size_t> (readIdx)];
        const float w = x - g * d;
        const float y = g * w + d;
        buffer[static_cast<size_t> (writeIdx)] = w;
        writeIdx = (writeIdx + 1) & mask;
        return y;
    }

    inline void processBlock (float* SPRINGDSP_RESTRICT data, int numSamples, int delaySamples, float g) noexcept
    {
        delaySamples = juce::jlimit (1, mask - 1, delaySamples);
        float* SPRINGDSP_RESTRICT buf = buffer.data();
        const int m = mask;
        int wIdx = writeIdx;

        for (int n = 0; n < numSamples; ++n)
        {
            const int rIdx = (wIdx - delaySamples) & m;
            const float d = buf[rIdx];
            const float w = data[n] - g * d;
            data[n] = g * w + d;
            buf[wIdx] = w;
            wIdx = (wIdx + 1) & m;
        }
        writeIdx = wIdx;
    }

private:
    std::vector<float> buffer;
    int mask     = 0;
    int writeIdx = 0;
};

//==============================================================================
// High-Order 1st-Order "Slinky" Down-Chirp Allpass Cascade (Transposed Direct Form II)
//   H(z) = ((a + z^-1) / (1 + a * z^-1))^M
// With a = (tan(pi * f0 / fs) - 1) / (tan(pi * f0 / fs) + 1) < 0:
//   High frequencies arrive first, mid/low frequencies sweep coherently downward!
// Uses 4-stage register-fused block processing to minimize memory traffic & hide FMA latency.
template <int MaxStages>
class FirstOrderSlinkyChain
{
public:
    void clear() noexcept
    {
        z.fill (0.0f);
    }

    static inline float coeffForFrequency (float sampleRate, float f0Hz) noexcept
    {
        f0Hz = juce::jlimit (80.0f, sampleRate * 0.40f, f0Hz);
        const float t = std::tan (kPi * f0Hz / sampleRate);
        return juce::jlimit (-0.985f, 0.0f, (t - 1.0f) / (t + 1.0f));
    }

    inline float process (float x, int numStages, float a) noexcept
    {
        const int n = juce::jlimit (0, MaxStages, numStages);
        float sig = x;
        for (int i = 0; i < n; ++i)
        {
            const float zi = z[static_cast<size_t> (i)];
            const float y  = a * sig + zi;
            z[static_cast<size_t> (i)] = sig - a * y;
            sig = y;
        }
        return sig;
    }

    void processBlock (float* SPRINGDSP_RESTRICT data, int numSamples, int numStages, float a) noexcept
    {
        const int total = juce::jlimit (0, MaxStages, numStages);
        int s = 0;

        // 4-stage fused passes: keeps 4 stage states in registers and cuts L1 reads/writes by 4x
        for (; s + 3 < total; s += 4)
        {
            float z0 = z[static_cast<size_t> (s)];
            float z1 = z[static_cast<size_t> (s + 1)];
            float z2 = z[static_cast<size_t> (s + 2)];
            float z3 = z[static_cast<size_t> (s + 3)];

            for (int n = 0; n < numSamples; ++n)
            {
                const float x0 = data[n];
                const float y0 = a * x0 + z0; z0 = x0 - a * y0;
                const float y1 = a * y0 + z1; z1 = y0 - a * y1;
                const float y2 = a * y1 + z2; z2 = y1 - a * y2;
                const float y3 = a * y2 + z3; z3 = y2 - a * y3;
                data[n] = y3;
            }

            z[static_cast<size_t> (s)]     = z0;
            z[static_cast<size_t> (s + 1)] = z1;
            z[static_cast<size_t> (s + 2)] = z2;
            z[static_cast<size_t> (s + 3)] = z3;
        }

        for (; s < total; ++s)
        {
            float zs = z[static_cast<size_t> (s)];
            for (int n = 0; n < numSamples; ++n)
            {
                const float x = data[n];
                const float y = a * x + zs;
                zs = x - a * y;
                data[n] = y;
            }
            z[static_cast<size_t> (s)] = zs;
        }
    }

    // Stereo-paired block processing: computes Left & Right slinky cascades simultaneously
    // in 8-stage register-fused SSE2 passes (portable fallback on non-SSE2 targets).
    static void processStereoPair (FirstOrderSlinkyChain& chainL, float* SPRINGDSP_RESTRICT dataL, float aL,
                                   FirstOrderSlinkyChain& chainR, float* SPRINGDSP_RESTRICT dataR, float aR,
                                   int numSamples, int numStages) noexcept
    {
       #if SPRINGDSP_USE_SSE2
        const int total = juce::jlimit (0, MaxStages, numStages);
        const __m128 va = _mm_set_ps (0.0f, 0.0f, aR, aL);
        int s = 0;

        for (; s + 7 < total; s += 8)
        {
            __m128 z0 = _mm_set_ps (0.0f, 0.0f, chainR.z[static_cast<size_t> (s + 0)], chainL.z[static_cast<size_t> (s + 0)]);
            __m128 z1 = _mm_set_ps (0.0f, 0.0f, chainR.z[static_cast<size_t> (s + 1)], chainL.z[static_cast<size_t> (s + 1)]);
            __m128 z2 = _mm_set_ps (0.0f, 0.0f, chainR.z[static_cast<size_t> (s + 2)], chainL.z[static_cast<size_t> (s + 2)]);
            __m128 z3 = _mm_set_ps (0.0f, 0.0f, chainR.z[static_cast<size_t> (s + 3)], chainL.z[static_cast<size_t> (s + 3)]);
            __m128 z4 = _mm_set_ps (0.0f, 0.0f, chainR.z[static_cast<size_t> (s + 4)], chainL.z[static_cast<size_t> (s + 4)]);
            __m128 z5 = _mm_set_ps (0.0f, 0.0f, chainR.z[static_cast<size_t> (s + 5)], chainL.z[static_cast<size_t> (s + 5)]);
            __m128 z6 = _mm_set_ps (0.0f, 0.0f, chainR.z[static_cast<size_t> (s + 6)], chainL.z[static_cast<size_t> (s + 6)]);
            __m128 z7 = _mm_set_ps (0.0f, 0.0f, chainR.z[static_cast<size_t> (s + 7)], chainL.z[static_cast<size_t> (s + 7)]);

            for (int n = 0; n < numSamples; ++n)
            {
                __m128 x  = _mm_unpacklo_ps (_mm_load_ss (dataL + n), _mm_load_ss (dataR + n));
                __m128 y0 = _mm_add_ps (_mm_mul_ps (va, x),  z0); z0 = _mm_sub_ps (x,  _mm_mul_ps (va, y0));
                __m128 y1 = _mm_add_ps (_mm_mul_ps (va, y0), z1); z1 = _mm_sub_ps (y0, _mm_mul_ps (va, y1));
                __m128 y2 = _mm_add_ps (_mm_mul_ps (va, y1), z2); z2 = _mm_sub_ps (y1, _mm_mul_ps (va, y2));
                __m128 y3 = _mm_add_ps (_mm_mul_ps (va, y2), z3); z3 = _mm_sub_ps (y2, _mm_mul_ps (va, y3));
                __m128 y4 = _mm_add_ps (_mm_mul_ps (va, y3), z4); z4 = _mm_sub_ps (y3, _mm_mul_ps (va, y4));
                __m128 y5 = _mm_add_ps (_mm_mul_ps (va, y4), z5); z5 = _mm_sub_ps (y4, _mm_mul_ps (va, y5));
                __m128 y6 = _mm_add_ps (_mm_mul_ps (va, y5), z6); z6 = _mm_sub_ps (y5, _mm_mul_ps (va, y6));
                __m128 y7 = _mm_add_ps (_mm_mul_ps (va, y6), z7); z7 = _mm_sub_ps (y6, _mm_mul_ps (va, y7));
                _mm_store_ss (dataL + n, y7);
                _mm_store_ss (dataR + n, _mm_shuffle_ps (y7, y7, _MM_SHUFFLE (1, 1, 1, 1)));
            }

            auto storePair = [&] (int idx, __m128 v)
            {
                _mm_store_ss (&chainL.z[static_cast<size_t> (idx)], v);
                _mm_store_ss (&chainR.z[static_cast<size_t> (idx)], _mm_shuffle_ps (v, v, _MM_SHUFFLE (1, 1, 1, 1)));
            };
            storePair (s + 0, z0); storePair (s + 1, z1); storePair (s + 2, z2); storePair (s + 3, z3);
            storePair (s + 4, z4); storePair (s + 5, z5); storePair (s + 6, z6); storePair (s + 7, z7);
        }

        for (; s < total; ++s)
        {
            float zL = chainL.z[static_cast<size_t> (s)];
            float zR = chainR.z[static_cast<size_t> (s)];
            for (int n = 0; n < numSamples; ++n)
            {
                const float xL = dataL[n]; const float yL = aL * xL + zL; zL = xL - aL * yL; dataL[n] = yL;
                const float xR = dataR[n]; const float yR = aR * xR + zR; zR = xR - aR * yR; dataR[n] = yR;
            }
            chainL.z[static_cast<size_t> (s)] = zL;
            chainR.z[static_cast<size_t> (s)] = zR;
        }
       #else
        chainL.processBlock (dataL, numSamples, numStages, aL);
        chainR.processBlock (dataR, numSamples, numStages, aR);
       #endif
    }

private:
    std::array<float, MaxStages> z {};
};

//==============================================================================
// Stretched Dispersive Allpass Cascade:
//   H(z) = ((a + z^-K) / (1 + a * z^-K))^M
// Produces frequency-dependent group delay peaking cleanly at fc = fs / (2 * K),
// creating the signature high-frequency watery helical-spring "drip".
// Uses tightly packed (s * k) history memory + 4-stage fused linear scratch passes
// (zero wrap-around branches, 4x less data traffic, zero store-forwarding stalls!).
template <int MaxStages, int MaxDelayK = 64>
class StretchedDispersiveChain
{
    static constexpr int kMaxChunk = 64;

public:
    void clear() noexcept
    {
        stageHist.fill (0.0f);
        lastK = 0;
    }

    void processBlock (float* SPRINGDSP_RESTRICT data, int numSamples, int numStages, int delayK, float coeffA) noexcept
    {
        const int stagesToRun = juce::jlimit (0, MaxStages, numStages);
        const int k           = juce::jlimit (1, MaxDelayK - 1, delayK);
        const float a         = juce::jlimit (-0.84f, 0.84f, coeffA);

        if (k != lastK)
        {
            stageHist.fill (0.0f);
            lastK = k;
        }

        float w0[kMaxChunk + MaxDelayK];
        float w1[kMaxChunk + MaxDelayK];
        float w2[kMaxChunk + MaxDelayK];
        float w3[kMaxChunk + MaxDelayK];

        int offset = 0;
        while (offset < numSamples)
        {
            const int N = std::min (kMaxChunk, numSamples - offset);
            float* SPRINGDSP_RESTRICT pData = data + offset;

            int s = 0;
            for (; s + 3 < stagesToRun; s += 4)
            {
                float* SPRINGDSP_RESTRICT h0 = stageHist.data() + static_cast<size_t> ((s + 0) * k);
                float* SPRINGDSP_RESTRICT h1 = stageHist.data() + static_cast<size_t> ((s + 1) * k);
                float* SPRINGDSP_RESTRICT h2 = stageHist.data() + static_cast<size_t> ((s + 2) * k);
                float* SPRINGDSP_RESTRICT h3 = stageHist.data() + static_cast<size_t> ((s + 3) * k);

                for (int i = 0; i < k; ++i)
                {
                    w0[i] = h0[i];
                    w1[i] = h1[i];
                    w2[i] = h2[i];
                    w3[i] = h3[i];
                }

                for (int n = 0; n < N; ++n)
                {
                    const float d0 = w0[n]; const float t0 = pData[n] - a * d0; w0[n + k] = t0; const float y0 = a * t0 + d0;
                    const float d1 = w1[n]; const float t1 = y0       - a * d1; w1[n + k] = t1; const float y1 = a * t1 + d1;
                    const float d2 = w2[n]; const float t2 = y1       - a * d2; w2[n + k] = t2; const float y2 = a * t2 + d2;
                    const float d3 = w3[n]; const float t3 = y2       - a * d3; w3[n + k] = t3; pData[n]       = a * t3 + d3;
                }

                for (int i = 0; i < k; ++i)
                {
                    h0[i] = w0[N + i];
                    h1[i] = w1[N + i];
                    h2[i] = w2[N + i];
                    h3[i] = w3[N + i];
                }
            }

            for (; s < stagesToRun; ++s)
            {
                float* SPRINGDSP_RESTRICT h0 = stageHist.data() + static_cast<size_t> (s * k);
                for (int i = 0; i < k; ++i)
                    w0[i] = h0[i];

                for (int n = 0; n < N; ++n)
                {
                    const float d0 = w0[n];
                    const float t0 = pData[n] - a * d0;
                    w0[n + k] = t0;
                    pData[n]  = a * t0 + d0;
                }

                for (int i = 0; i < k; ++i)
                    h0[i] = w0[N + i];
            }

            offset += N;
        }
    }

private:
    std::array<float, MaxStages * MaxDelayK> stageHist {};
    int lastK = 0;
};

//==============================================================================
// Dedicated Initial Spring "Twang / Boing / Drip" Attack Unit
// Level-independent (works identically at -30 dBFS, -18 dBFS, or 0 dBFS!).
// Combines a deep 104-stage 1st-order Slinky down-chirp (dark Softube-style
// "BOOOING!" 2.5 kHz -> 150 Hz) with a 56-stage stretched surf-drip up-chirp
// (bright PSP-SpringBox-style "DRIP-TWANG!" up to ~3.4 kHz) inside a natural
// ~550-800 ms inertial bounce loop so every impulse unmistakably shocks the
// resting helical springs into motion!
class SpringAttackTwangUnit
{
public:
    static constexpr int kMaxSlinkyStages = 112;
    static constexpr int kMaxDripStages   = 64;
    static constexpr int kMaxSubBlock     = 64;

    void prepare (float sr)
    {
        sampleRate = sr;
        const int maxDly = static_cast<int> (std::ceil (0.070f * sr)) + 32;
        delayLine.prepare (maxDly);
        dcBlocker.setSampleRate (sr, 28.0f);
        inHP.setHighPass (sr, 85.0f, 0.7071f);
        loopLP.setCutoff (sr, 4800.0f);

        // Resonant spring-coil body modes (dark Softube boing + hollow mid + wire twang)
        boingLow.setPeak (sr, 340.0f,  2.0f, 4.2f);
        boingMid.setPeak (sr, 1180.0f, 2.2f, 3.6f);
        twangHi.setPeak  (sr, 2550.0f, 1.9f, 4.6f);

        fastAtt = 1.0f - std::exp (-1.0f / (0.0010f * sr));
        fastRel = 1.0f - std::exp (-1.0f / (0.050f  * sr));
        slowC   = 1.0f - std::exp (-1.0f / (0.260f  * sr));
        reset();
    }

    void reset() noexcept
    {
        delayLine.clear();
        slinkyChain.clear();
        dripChain.clear();
        dcBlocker.reset();
        inHP.reset();
        loopLP.reset();
        boingLow.reset();
        boingMid.reset();
        twangHi.reset();
        fbSample = 0.0f;
        fastEnv  = 0.0f;
        slowEnv  = 0.0f;
    }

    void configure (float bounceDelayMs,
                    int   slinkyStages,
                    float slinkyF0Hz,
                    int   dripStages,
                    float dripFcHz,
                    float decayRatio,
                    float maxBounceFeedback,
                    float outMakeUpGain) noexcept
    {
        delaySamples    = bounceDelayMs * 0.001f * sampleRate;
        numSlinky       = juce::jlimit (8, kMaxSlinkyStages, slinkyStages);
        slinkyCoeff     = FirstOrderSlinkyChain<kMaxSlinkyStages>::coeffForFrequency (sampleRate, slinkyF0Hz);
        numDrip         = juce::jlimit (4, kMaxDripStages, dripStages);
        dripK           = juce::jlimit (2, 58, static_cast<int> (std::round (sampleRate / (2.0f * dripFcHz))));
        twangDecayRatio = juce::jlimit (0.20f, 0.78f, decayRatio);
        maxFbGain       = juce::jlimit (0.50f, 0.89f, maxBounceFeedback);
        makeUpGain      = outMakeUpGain;

        const float dispDelaySec = (static_cast<float> (numDrip * dripK) * 0.45f) / sampleRate;
        loopTimeSec  = juce::jmax (0.024f, (delaySamples / sampleRate) + dispDelaySec);
        lastDecaySec = -1.0f;
    }

    inline int getDelaySamplesInt() const noexcept { return static_cast<int> (delaySamples); }

    inline bool isQuiet() const noexcept
    {
        return std::abs (fbSample) < 1e-7f && fastEnv < 1e-7f && slowEnv < 1e-7f;
    }

    // Paired Left+Right sub-block processing: runs both 104-stage slinky cascades in parallel via SSE2!
    static void processStereoPair (SpringAttackTwangUnit& unitL,
                                   SpringAttackTwangUnit& unitR,
                                   const float* SPRINGDSP_RESTRICT inL,
                                   const float* SPRINGDSP_RESTRICT inR,
                                   float* SPRINGDSP_RESTRICT outL,
                                   float* SPRINGDSP_RESTRICT outR,
                                   const float* SPRINGDSP_RESTRICT kickMod,
                                   bool kickActive,
                                   int numSamples,
                                   float decaySec,
                                   float dripNorm) noexcept
    {
        if (dripNorm <= 0.005f)
        {
            std::memset (outL, 0, static_cast<size_t> (numSamples) * sizeof (float));
            std::memset (outR, 0, static_cast<size_t> (numSamples) * sizeof (float));
            return;
        }

        float dispBufL[kMaxSubBlock];
        float dispBufR[kMaxSubBlock];

        // 1. Read delayed bounce samples for both sides before pushing
        unitL.readDelayStage (dispBufL, kickMod, kickActive, 1.0f,  numSamples);
        unitR.readDelayStage (dispBufR, kickMod, kickActive, 1.06f, numSamples);

        // 2. Paired L+R Slinky down-chirp (8-stage SSE2 register-fused pass!)
        const float slinkyScale = juce::jmap (dripNorm, 0.50f, 1.0f);
        if (unitL.numSlinky == unitR.numSlinky)
        {
            FirstOrderSlinkyChain<kMaxSlinkyStages>::processStereoPair (
                unitL.slinkyChain, dispBufL, unitL.slinkyCoeff * slinkyScale,
                unitR.slinkyChain, dispBufR, unitR.slinkyCoeff * slinkyScale,
                numSamples, unitL.numSlinky);
        }
        else
        {
            unitL.slinkyChain.processBlock (dispBufL, numSamples, unitL.numSlinky, unitL.slinkyCoeff * slinkyScale);
            unitR.slinkyChain.processBlock (dispBufR, numSamples, unitR.numSlinky, unitR.slinkyCoeff * slinkyScale);
        }

        // 3. Stretched surf-drip + transient push + voicing for both sides
        unitL.finishBlockStage (inL, outL, dispBufL, kickMod, kickActive, 1.0f,  numSamples, decaySec, dripNorm);
        unitR.finishBlockStage (inR, outR, dispBufR, kickMod, kickActive, 1.06f, numSamples, decaySec, dripNorm);
    }

private:
    inline void readDelayStage (float* SPRINGDSP_RESTRICT dispBuf,
                                const float* SPRINGDSP_RESTRICT kickMod,
                                bool kickActive,
                                float kickScale,
                                int numSamples) const noexcept
    {
        if (kickActive)
            delayLine.readBlockModulated (dispBuf, numSamples, delaySamples, kickMod, kickScale * 1.5f * (sampleRate * 0.001f));
        else
            delayLine.readBlockFixed (dispBuf, numSamples, delaySamples);
    }

    inline void finishBlockStage (const float* SPRINGDSP_RESTRICT in,
                                  float* SPRINGDSP_RESTRICT out,
                                  float* SPRINGDSP_RESTRICT dispBuf,
                                  const float* SPRINGDSP_RESTRICT kickMod,
                                  bool kickActive,
                                  float kickScale,
                                  int numSamples,
                                  float decaySec,
                                  float dripNorm) noexcept
    {
        // Cache std::pow feedback gain across sub-blocks when Decay is steady
        if (std::abs (decaySec - lastDecaySec) > 1e-4f)
        {
            lastDecaySec = decaySec;
            const float twangRT60Sec = juce::jlimit (0.35f, 2.60f, decaySec * twangDecayRatio);
            cachedDynFbGain = juce::jlimit (0.42f, maxFbGain, std::pow (10.0f, -3.0f * loopTimeSec / twangRT60Sec));
        }
        const float dynFbGain = cachedDynFbGain;

        // Stretched surf-drip up-chirp (4-stage fused linear pass)
        const float dripA = juce::jmap (dripNorm, 0.14f, 0.78f);
        dripChain.processBlock (dispBuf, numSamples, numDrip, dripK, dripA);

        // Input transient detection + feedback push + loop damping + output voicing
        const float gain       = makeUpGain * dripNorm * 0.78f;
        constexpr float inv072 = 1.0f / 0.72f;
        constexpr float inv078 = 1.0f / 0.78f;

        float lFastEnv = fastEnv;
        float lSlowEnv = slowEnv;
        float lFb      = fbSample;

        for (int n = 0; n < numSamples; ++n)
        {
            const float cleaned = inHP.process (in[n]);
            const float ax      = std::abs (cleaned);
            lFastEnv += ((ax > lFastEnv) ? fastAtt : fastRel) * (ax - lFastEnv);
            lSlowEnv += slowC * (ax - lSlowEnv);

            const float relDelta   = std::max (0.0f, lFastEnv - lSlowEnv * 0.82f) / (lSlowEnv + 1e-4f);
            const float kMod       = kickActive ? (kickMod[n] * kickScale * 0.65f) : 0.0f;
            const float transBoost = 1.0f + juce::jlimit (0.0f, 1.55f, relDelta * 0.72f) + kMod;

            // Push input + previous sample's feedback (exact sample-by-sample ordering)
            delayLine.push (cleaned * transBoost + lFb * dynFbGain);

            // Progressive mechanical damping across bounces
            const float afterDrip = dispBuf[n];
            const float damped    = dcBlocker.process (afterDrip * 0.44f + loopLP.process (afterDrip) * 0.56f);
            lFb = fastTanh (damped * 0.72f) * inv072;
            dispBuf[n] = lFb;
        }

        fastEnv  = lFastEnv;
        slowEnv  = lSlowEnv;
        fbSample = lFb;

        // Post-loop metallic spring-coil resonances (block-processed biquads)
        boingLow.processBlock (dispBuf, numSamples);
        boingMid.processBlock (dispBuf, numSamples);
        twangHi.processBlock  (dispBuf, numSamples);

        for (int n = 0; n < numSamples; ++n)
            out[n] = fastTanh (dispBuf[n] * gain) * inv078;
    }
    float sampleRate      = 48000.0f;
    float delaySamples    = 1400.0f;
    float loopTimeSec     = 0.030f;
    int   numSlinky       = 104;
    float slinkyCoeff     = -0.92f;
    int   numDrip         = 56;
    int   dripK           = 7;
    float twangDecayRatio = 0.68f;
    float maxFbGain       = 0.87f;
    float makeUpGain      = 1.15f;

    float lastDecaySec    = -1.0f;
    float cachedDynFbGain = 0.70f;

    float fbSample = 0.0f;
    float fastEnv  = 0.0f;
    float slowEnv  = 0.0f;
    float fastAtt  = 0.02f;
    float fastRel  = 0.001f;
    float slowC    = 0.0002f;

    FractionalDelayLine                          delayLine;
    FirstOrderSlinkyChain<kMaxSlinkyStages>      slinkyChain;
    StretchedDispersiveChain<kMaxDripStages, 64> dripChain;
    DCBlocker    dcBlocker;
    BiquadFilter inHP;
    OnePoleLP    loopLP;
    BiquadFilter boingLow;
    BiquadFilter boingMid;
    BiquadFilter twangHi;
};

//==============================================================================
// Asymmetric Vacuum Tube Input / Transducer Driver Stage (Dwell / Drive)
class TubeDriveStage
{
public:
    void prepare (float sampleRate) noexcept
    {
        dcBlocker.setSampleRate (sampleRate, 18.0f);
        preEmphasis.setHighShelf (sampleRate, 1400.0f, 2.5f);
        warmthLP.setCutoff (sampleRate, 8500.0f);
        reset();
    }

    void reset() noexcept
    {
        dcBlocker.reset();
        preEmphasis.reset();
        warmthLP.reset();
    }

    inline void processBlock (const float* SPRINGDSP_RESTRICT in,
                              float* SPRINGDSP_RESTRICT out,
                              int numSamples,
                              float driveNorm) noexcept
    {
        if (driveNorm <= 0.001f)
        {
            if (out != in)
                std::memcpy (out, in, static_cast<size_t> (numSamples) * sizeof (float));
            return;
        }

        const float preEmphMix = driveNorm * 0.35f;
        const float preGain    = 1.0f + driveNorm * driveNorm * 6.5f;
        const float bias       = 0.14f * driveNorm;
        const float tanhBias   = fastTanh (bias);
        const float warmthMix  = driveNorm * 0.45f;
        const float outScale   = (1.0f + driveNorm * 0.28f) / (1.0f + driveNorm * 1.55f);
        constexpr float inv088 = 1.0f / 0.88f;

        for (int n = 0; n < numSamples; ++n)
        {
            const float x          = in[n];
            const float emphasized = x + preEmphMix * (preEmphasis.process (x) - x);
            const float driven     = emphasized * preGain + bias;

            // Compute only the active asymmetric tanh branch (instead of both!)
            const float shaped = (driven >= 0.0f)
                                     ? fastTanh (driven)
                                     : (fastTanh (driven * 0.88f) * inv088);

            const float clean  = dcBlocker.process (shaped - tanhBias);
            const float warmed = clean + warmthMix * (warmthLP.process (clean) - clean);
            out[n] = warmed * outScale;
        }
    }

private:
    DCBlocker    dcBlocker;
    BiquadFilter preEmphasis;
    OnePoleLP    warmthLP;
};

//==============================================================================
// Mechanical "Kick / Shake" Spring-Box Impact Synthesizer
// Produces realistic chassis thud + multi-bounce metallic spring rattle + physical tension jolt
class MechanicalKickGenerator
{
public:
    void prepare (float sr) noexcept
    {
        sampleRate     = sr;
        invSampleRate  = 1.0f / sr;
        thudDecay      = std::exp (-1.0f / (0.042f * sr));
        burstDecay     = std::exp (-1.0f / (0.009f * sr));
        tensionDecay   = std::exp (-1.0f / (0.38f  * sr));
        wobblePhaseInc = kTwoPi * 9.5f / sr;

        thudBP.setPeak (sr, 105.0f, 1.4f, 9.0f);
        thudLP.setCutoff (sr, 260.0f);
        clatterHP.setHighPass (sr, 520.0f, 0.707f);
        clatterLP.setLowPass (sr, 5800.0f, 0.9f);
        reset();
    }

    void reset() noexcept
    {
        active = false;
        elapsedSamples = 0;
        thudEnv = 0.0f;
        tensionJolt = 0.0f;
        thudPhase = 0.0f;
        wobblePhase = 0.0f;
        thudBP.reset();
        thudLP.reset();
        clatterHP.reset();
        clatterLP.reset();
        for (auto& b : bursts)
            b.triggered = true;
    }

    inline bool isActive() const noexcept { return active; }

    void trigger (float intensity = 1.0f) noexcept
    {
        intensity = juce::jlimit (0.15f, 1.5f, intensity);
        active = true;
        elapsedSamples = 0;
        thudEnv = 0.90f * intensity;
        thudFreq = 115.0f + rng.nextBipolar() * 22.0f;
        thudPhase = 0.0f;
        wobblePhase = 0.0f;
        tensionJolt = 1.0f * intensity;

        const float baseTimesMs[kNumBursts] = { 0.0f, 18.0f, 43.0f, 76.0f, 118.0f };
        const float baseAmps[kNumBursts]    = { 1.25f, 0.82f, 0.60f, 0.42f, 0.26f };

        for (int i = 0; i < kNumBursts; ++i)
        {
            const float jitterMs = (i == 0) ? 0.0f : rng.nextBipolar() * 7.5f;
            bursts[i].triggerSample = std::max (0, static_cast<int> ((baseTimesMs[i] + jitterMs) * 0.001f * sampleRate));
            bursts[i].amp           = baseAmps[i] * intensity * (0.85f + 0.3f * rng.nextFloat());
            bursts[i].pan           = rng.nextBipolar() * 0.75f;
            bursts[i].env           = 0.0f;
            bursts[i].triggered     = false;
        }
    }

    struct SampleOut
    {
        float left       = 0.0f;
        float right      = 0.0f;
        float tensionMod = 0.0f;
    };

    inline SampleOut process() noexcept
    {
        SampleOut out;
        if (! active)
            return out;

        thudEnv *= thudDecay;
        const float instFreq = thudFreq * (0.55f + 0.45f * thudEnv);
        thudPhase += kTwoPi * instFreq * invSampleRate;
        if (thudPhase > kTwoPi) thudPhase -= kTwoPi;

        const float thudSig = thudLP.process (std::sin (thudPhase) * thudEnv * 0.65f);

        float clatL = 0.0f;
        float clatR = 0.0f;
        bool anyAlive = (thudEnv > 1e-4f) || (tensionJolt > 1e-4f);

        for (int i = 0; i < kNumBursts; ++i)
        {
            auto& b = bursts[i];
            if (! b.triggered)
            {
                anyAlive = true;
                if (elapsedSamples >= b.triggerSample)
                {
                    b.triggered = true;
                    b.env = b.amp;
                    const float spike = (0.75f + 0.25f * rng.nextFloat()) * b.amp * 1.55f;
                    clatL += spike * (0.6f - 0.3f * b.pan);
                    clatR += spike * (0.6f + 0.3f * b.pan);
                }
            }
            if (b.env > 1e-4f)
            {
                anyAlive = true;
                const float n = rng.nextBipolar() * b.env * 0.68f;
                clatL += n * (0.65f - 0.35f * b.pan);
                clatR += n * (0.65f + 0.35f * b.pan);
                b.env *= burstDecay;
            }
        }

        const float clatMono = clatterLP.process (clatterHP.process ((clatL + clatR) * 0.5f));
        const float clatDiff = (clatL - clatR) * 0.45f;

        tensionJolt *= tensionDecay;
        const float wobbleOsc = std::sin (wobblePhase);
        wobblePhase += wobblePhaseInc;
        if (wobblePhase > kTwoPi) wobblePhase -= kTwoPi;
        out.tensionMod = tensionJolt * (0.65f + 0.35f * wobbleOsc);

        out.left  = (thudSig + clatMono + clatDiff) * 0.92f;
        out.right = (thudSig + clatMono - clatDiff) * 0.92f;

        ++elapsedSamples;
        if (! anyAlive)
            active = false;

        return out;
    }

private:
    static constexpr int kNumBursts = 5;

    struct Burst
    {
        int   triggerSample = 0;
        float amp           = 0.0f;
        float pan           = 0.0f;
        float env           = 0.0f;
        bool  triggered     = true;
    };

    float sampleRate     = 48000.0f;
    float invSampleRate  = 1.0f / 48000.0f;
    float thudDecay      = 0.9995f;
    float burstDecay     = 0.9977f;
    float tensionDecay   = 0.9999f;
    float wobblePhaseInc = 0.0012f;

    bool  active         = false;
    int   elapsedSamples = 0;
    float thudEnv        = 0.0f;
    float thudFreq       = 115.0f;
    float thudPhase      = 0.0f;
    float wobblePhase    = 0.0f;
    float tensionJolt    = 0.0f;

    std::array<Burst, kNumBursts> bursts {};
    FastRandom   rng { 0x5B19C0DEu };
    BiquadFilter thudBP;
    OnePoleLP    thudLP;
    BiquadFilter clatterHP;
    BiquadFilter clatterLP;
};

//==============================================================================
// Single Helical Spring Physical Model for the main tail (ZERO LFO / Chorus!)
class SingleSpringLine
{
public:
    static constexpr int kMaxDispStages = 48;
    static constexpr int kMaxSubBlock   = 64;

    void prepare (float sr, float maxDelayMs = 110.0f)
    {
        sampleRate = sr;
        const int maxSamples = static_cast<int> (std::ceil (maxDelayMs * 0.001f * sr)) + 64;
        mainDelay.prepare (maxSamples);
        hfDelay.prepare (maxSamples / 2 + 32);

        dcBlocker.setSampleRate (sr, 28.0f);
        clear();
    }

    void clear() noexcept
    {
        mainDelay.clear();
        hfDelay.clear();
        dispChain.clear();
        hfDispChain.clear();
        rippleHP.reset();
        dampLP.reset();
        dcBlocker.reset();
        feedbackSample = 0.0f;
        envFollower    = 0.0f;
    }

    void configure (float delayMs,
                    float transitionHz,
                    int   dispStages) noexcept
    {
        baseDelaySamples = delayMs * 0.001f * sampleRate;
        hfDelaySamples   = delayMs * 0.34f * 0.001f * sampleRate;
        numDispStages    = juce::jlimit (2, kMaxDispStages, dispStages);
        fcHz             = transitionHz;

        dispK = juce::jlimit (2, 60, static_cast<int> (std::round (sampleRate / (2.0f * fcHz))));
        rippleHP.setCutoff (sampleRate, fcHz * 0.85f);

        const float dispGroupDelaySec = (static_cast<float> (numDispStages * dispK) * 0.50f) / sampleRate;
        loopTimeSec = juce::jmax (0.015f, (baseDelaySamples / sampleRate) + dispGroupDelaySec);

        lastDecaySec   = -1.0f;
        lastDampFreqHz = -1.0f;
    }

    inline int getMinDelaySamplesInt() const noexcept
    {
        return static_cast<int> (hfDelaySamples);
    }

    inline float getCachedFbGain (float decaySec) noexcept
    {
        if (std::abs (decaySec - lastDecaySec) > 1e-4f)
        {
            lastDecaySec = decaySec;
            const float safeDecay = juce::jlimit (0.18f, 9.5f, decaySec);
            cachedFbGain = juce::jlimit (0.05f, 0.985f, std::pow (10.0f, -3.0f * loopTimeSec / safeDecay));
        }
        return cachedFbGain;
    }

    // Phase 1 of sub-block: read both delay lines (samples from > 400 samples ago),
    // run SIMD-friendly block dispersion & damping, produce outSig and outFb.
    inline void processReadPhase (float* SPRINGDSP_RESTRICT outSig,
                                  float* SPRINGDSP_RESTRICT outFb,
                                  const float* SPRINGDSP_RESTRICT kickMod,
                                  bool kickActive,
                                  float kickScale,
                                  int numSamples,
                                  float dispCoeff,
                                  float dampFreqHz,
                                  float hfRippleGain) noexcept
    {
        if (std::abs (dampFreqHz - lastDampFreqHz) > 0.5f)
        {
            lastDampFreqHz = dampFreqHz;
            dampLP.setCutoff (sampleRate, dampFreqHz);
        }

        // Purely physical signal-driven spring tension sag (NO LFO / NO chorus!)
        const float envSagSamples = envFollower * 0.14f * (sampleRate * 0.001f);
        if (kickActive)
            mainDelay.readBlockModulated (outFb, numSamples, baseDelaySamples + envSagSamples, kickMod, kickScale * 1.75f * (sampleRate * 0.001f));
        else
            mainDelay.readBlockFixed (outFb, numSamples, baseDelaySamples + envSagSamples);

        // Main dispersive allpass chain (stage-outer, SIMD-friendly)
        dispChain.processBlock (outFb, numSamples, numDispStages, dispK, dispCoeff);

        // In-loop damping + DC blocker + soft saturation + envelope follower
        constexpr float inv068 = 1.0f / 0.68f;
        float lEnv = envFollower;
        for (int n = 0; n < numSamples; ++n)
        {
            const float dispSig = outFb[n];
            const float lpOut   = dampLP.process (dispSig);
            const float damped  = dcBlocker.process (dispSig * 0.24f + lpOut * 0.76f);
            const float fb      = fastTanh (damped * 0.68f) * inv068;
            outFb[n] = fb;

            const float af = std::abs (fb);
            const float c  = (af > lEnv) ? 0.018f : 0.00045f;
            lEnv += c * (af - lEnv);
        }
        envFollower = lEnv;

        // HF ripple path (fast-travelling upper harmonics)
        const float hfGain = juce::jlimit (0.0f, 0.45f, hfRippleGain);
        float hfBuf[kMaxSubBlock];
        hfDelay.readBlockFixed (hfBuf, numSamples, hfDelaySamples);
        for (int n = 0; n < numSamples; ++n)
            hfBuf[n] = hfBuf[n] - rippleHP.process (hfBuf[n]);
        hfDispChain.processBlock (hfBuf, numSamples, 4, 2, -0.52f);

        for (int n = 0; n < numSamples; ++n)
            outSig[n] = outFb[n] + hfBuf[n] * hfGain;
    }

    // Phase 2 of sub-block: push sample into both delay lines with exact sample-by-sample feedback.
    inline void pushSample (float feedIn, float newFbSample, float fbGain) noexcept
    {
        const float fb = feedbackSample * fbGain;
        mainDelay.push (feedIn + fb);
        hfDelay.push   (feedIn + fb * 0.32f);
        feedbackSample = newFbSample;
    }

    inline float getActivityLevel() const noexcept { return envFollower; }
    inline bool  isQuiet() const noexcept          { return envFollower < 1e-7f && std::abs (feedbackSample) < 1e-7f; }

private:
    float sampleRate       = 48000.0f;
    float baseDelaySamples = 1100.0f;
    float hfDelaySamples   = 400.0f;
    float loopTimeSec      = 0.035f;
    float fcHz             = 3500.0f;
    int   numDispStages    = 40;
    int   dispK            = 7;

    float lastDecaySec     = -1.0f;
    float cachedFbGain     = 0.85f;
    float lastDampFreqHz   = -1.0f;

    float feedbackSample   = 0.0f;
    float envFollower      = 0.0f;

    FractionalDelayLine mainDelay;
    FractionalDelayLine hfDelay;
    StretchedDispersiveChain<kMaxDispStages, 64> dispChain;
    StretchedDispersiveChain<4, 8>               hfDispChain;

    OnePoleLP rippleHP;
    OnePoleLP dampLP;
    DCBlocker dcBlocker;
};

//==============================================================================
// Complete Multi-Tank Stereo Studio Spring Reverb Engine
class StudioSpringReverbEngine
{
public:
    static constexpr int kMaxSpringsPerSide = 4;
    static constexpr int kMaxSubBlock       = 64;

    struct Parameters
    {
        TankType tankType   = TankType::Surf6G15;
        float    drive      = 0.28f;   // 0..1 (Tube Dwell / Drive)
        float    preDelayMs = 4.0f;    // 0..120 ms
        float    decaySec   = 2.6f;    // 0.2..8.0 s
        float    drip       = 0.76f;   // 0..1 (Initial Twang/Boing + Surf Drip dispersion)
        float    tone       = 0.0f;    // -1..+1 (Dark .. Bright)
        float    loCutHz    = 95.0f;   // 20..400 Hz
        float    hiCutHz    = 6800.0f; // 1500..16000 Hz
        float    width      = 0.70f;   // 0..1 (Mono tank .. Stereo dual tank)
        float    mix        = 0.35f;   // 0..1 (Dry .. Wet)
        float    outputDb   = 0.0f;    // -60 (-inf) .. +6 dB
        bool     killDry    = false;
    };

    void prepare (double sr, int /*maxBlockSize*/)
    {
        sampleRate = static_cast<float> (sr);

        const int maxPreDelaySamples = static_cast<int> (std::ceil (0.135f * sampleRate)) + 16;
        preDelayL.prepare (maxPreDelaySamples);
        preDelayR.prepare (maxPreDelaySamples);

        tubeL.prepare (sampleRate);
        tubeR.prepare (sampleRate);

        attackTwangL.prepare (sampleRate);
        attackTwangR.prepare (sampleRate);

        const int maxDiffSamples = static_cast<int> (std::ceil (0.012f * sampleRate)) + 16;
        for (int i = 0; i < 2; ++i)
        {
            diffuserL[i].prepare (maxDiffSamples);
            diffuserR[i].prepare (maxDiffSamples);
        }
        diffDelaySamplesL[0] = static_cast<int> (0.0023f * sampleRate);
        diffDelaySamplesL[1] = static_cast<int> (0.0041f * sampleRate);
        diffDelaySamplesR[0] = static_cast<int> (0.0027f * sampleRate);
        diffDelaySamplesR[1] = static_cast<int> (0.0047f * sampleRate);

        for (int i = 0; i < kMaxSpringsPerSide; ++i)
        {
            springsL[i].prepare (sampleRate, 115.0f);
            springsR[i].prepare (sampleRate, 115.0f);
        }

        kickGen.prepare (sampleRate);

        const double smoothSec = 0.025;
        smDrive.reset (sr, smoothSec);
        smPreDelaySamples.reset (sr, 0.045);
        smDecay.reset (sr, smoothSec);
        smDrip.reset (sr, smoothSec);
        smTone.reset (sr, smoothSec);
        smWidth.reset (sr, smoothSec);
        smMix.reset (sr, smoothSec);
        smOutputGain.reset (sr, smoothSec);
        smTankSwitchGain.reset (sr, 0.015);
        smTankSwitchGain.setCurrentAndTargetValue (1.0f);

        sleepThresholdSamples = static_cast<int> (0.35f * sampleRate);
        currentTank = TankType::Surf6G15;
        targetTank  = TankType::Surf6G15;
        applyTankConfiguration (currentTank);
        updateFilters (95.0f, 6800.0f, 0.0f, 0.76f, currentTank);

        reset();
    }

    void reset() noexcept
    {
        preDelayL.clear();
        preDelayR.clear();
        tubeL.reset();
        tubeR.reset();
        attackTwangL.reset();
        attackTwangR.reset();
        for (int i = 0; i < 2; ++i)
        {
            diffuserL[i].clear();
            diffuserR[i].clear();
        }
        for (int i = 0; i < kMaxSpringsPerSide; ++i)
        {
            springsL[i].clear();
            springsR[i].clear();
            springEnergyAtomic[i].store (0.0f, std::memory_order_relaxed);
        }
        crossFeedbackL = 0.0f;
        crossFeedbackR = 0.0f;

        preTankHPL.reset(); preTankHPR.reset();
        preTwangL.reset();  preTwangR.reset();
        loCutL.reset();     loCutR.reset();
        hiCutL.reset();     hiCutR.reset();
        toneLowL.reset();   toneLowR.reset();
        toneHighL.reset();  toneHighR.reset();
        bodyPeakL.reset();  bodyPeakR.reset();
        kickGen.reset();

        silentSampleCounter = 0;
        isSleeping          = false;

        inMeterL.store (0.0f, std::memory_order_relaxed);
        inMeterR.store (0.0f, std::memory_order_relaxed);
        outMeterL.store (0.0f, std::memory_order_relaxed);
        outMeterR.store (0.0f, std::memory_order_relaxed);
    }

    void triggerKick (float intensity = 1.0f) noexcept
    {
        pendingKickIntensity.store (juce::jlimit (0.2f, 1.5f, intensity), std::memory_order_relaxed);
        pendingKickFlag.store (true, std::memory_order_release);
    }

    void processBlock (juce::AudioBuffer<float>& buffer, const Parameters& params) noexcept
    {
        const int numSamples  = buffer.getNumSamples();
        const int numChannels = buffer.getNumChannels();
        if (numSamples <= 0 || numChannels <= 0)
            return;

        if (pendingKickFlag.exchange (false, std::memory_order_acq_rel))
        {
            const float intensity = pendingKickIntensity.load (std::memory_order_relaxed);
            kickGen.trigger (intensity);
            kickVisualCounter.fetch_add (1, std::memory_order_relaxed);
            kickVisualIntensity.store (intensity, std::memory_order_relaxed);
            isSleeping = false;
            silentSampleCounter = 0;
        }

        if (params.tankType != targetTank)
        {
            targetTank = params.tankType;
            smTankSwitchGain.setTargetValue (0.0f);
            isSleeping = false;
            silentSampleCounter = 0;
        }

        smDrive.setTargetValue (juce::jlimit (0.0f, 1.0f, params.drive));
        smPreDelaySamples.setTargetValue (juce::jlimit (0.0f, 120.0f, params.preDelayMs) * 0.001f * sampleRate);
        smDecay.setTargetValue (juce::jlimit (0.2f, 8.0f, params.decaySec));
        smDrip.setTargetValue (juce::jlimit (0.0f, 1.0f, params.drip));
        smTone.setTargetValue (juce::jlimit (-1.0f, 1.0f, params.tone));
        smWidth.setTargetValue (juce::jlimit (0.0f, 1.0f, params.width));
        smMix.setTargetValue (juce::jlimit (0.0f, 1.0f, params.mix));

        const float targetOutGain = (params.outputDb <= -59.5f)
                                        ? 0.0f
                                        : juce::Decibels::decibelsToGain (juce::jlimit (-60.0f, 6.0f, params.outputDb));
        smOutputGain.setTargetValue (targetOutGain);

        if (std::abs (params.loCutHz - lastLoCutHz) > 0.25f
            || std::abs (params.hiCutHz - lastHiCutHz) > 1.0f
            || std::abs (params.tone - lastTone) > 0.003f
            || std::abs (params.drip - lastDrip) > 0.005f
            || currentTank != lastFilterTank)
        {
            updateFilters (params.loCutHz, params.hiCutHz, params.tone, params.drip, currentTank);
        }

        float* leftData  = buffer.getWritePointer (0);
        float* rightData = (numChannels > 1) ? buffer.getWritePointer (1) : nullptr;

        // Scan block input peak for metering & idle wake-up
        float blockInPeakL = 0.0f;
        float blockInPeakR = 0.0f;
        if (rightData != nullptr)
        {
            for (int n = 0; n < numSamples; ++n)
            {
                blockInPeakL = std::max (blockInPeakL, std::abs (leftData[n]));
                blockInPeakR = std::max (blockInPeakR, std::abs (rightData[n]));
            }
        }
        else
        {
            for (int n = 0; n < numSamples; ++n)
                blockInPeakL = std::max (blockInPeakL, std::abs (leftData[n]));
            blockInPeakR = blockInPeakL;
        }

        const float maxInPeak = std::max (blockInPeakL, blockInPeakR);

        // Automatic idle sleep: skip all DSP when input & tail are silent (< -140 dB)
        if (isSleeping)
        {
            if (maxInPeak < 1e-7f && ! kickGen.isActive() && currentTank == targetTank)
            {
                smDrive.skip (numSamples);
                smPreDelaySamples.skip (numSamples);
                smDecay.skip (numSamples);
                smDrip.skip (numSamples);
                smTone.skip (numSamples);
                smWidth.skip (numSamples);
                smMix.skip (numSamples);
                smOutputGain.skip (numSamples);
                smTankSwitchGain.skip (numSamples);

                std::memset (leftData, 0, static_cast<size_t> (numSamples) * sizeof (float));
                if (rightData != nullptr)
                    std::memset (rightData, 0, static_cast<size_t> (numSamples) * sizeof (float));

                updatePeakAtomic (inMeterL,  0.0f);
                updatePeakAtomic (inMeterR,  0.0f);
                updatePeakAtomic (outMeterL, 0.0f);
                updatePeakAtomic (outMeterR, 0.0f);
                for (int i = 0; i < kMaxSpringsPerSide; ++i)
                    springEnergyAtomic[i].store (0.0f, std::memory_order_relaxed);
                return;
            }
            isSleeping = false;
            silentSampleCounter = 0;
        }

        float blockOutPeakL = 0.0f;
        float blockOutPeakR = 0.0f;
        std::array<float, kMaxSpringsPerSide> blockSpringEnergy { 0.0f, 0.0f, 0.0f, 0.0f };

        // Scratch buffers (stack-allocated, ~6 KB -> stays 100% hot in L1d cache!)
        float dryBufL[kMaxSubBlock], dryBufR[kMaxSubBlock];
        float pdBufL[kMaxSubBlock],  pdBufR[kMaxSubBlock];
        float drvBufL[kMaxSubBlock], drvBufR[kMaxSubBlock];
        float kickModBuf[kMaxSubBlock];
        float twangBufL[kMaxSubBlock], twangBufR[kMaxSubBlock];
        float tankDrvL[kMaxSubBlock],  tankDrvR[kMaxSubBlock];
        float sumBufL[kMaxSubBlock],   sumBufR[kMaxSubBlock];
        float wetBufL[kMaxSubBlock],   wetBufR[kMaxSubBlock];
        float spSigL[kMaxSubBlock],    spSigR[kMaxSubBlock];
        float spFbL[kMaxSpringsPerSide][kMaxSubBlock];
        float spFbR[kMaxSpringsPerSide][kMaxSubBlock];
        float tankGainBuf[kMaxSubBlock];

        int pos = 0;
        while (pos < numSamples)
        {
            const int N = std::min (safeMaxSubBlock, numSamples - pos);

            // Copy dry block
            std::memcpy (dryBufL, leftData + pos, static_cast<size_t> (N) * sizeof (float));
            if (rightData != nullptr)
                std::memcpy (dryBufR, rightData + pos, static_cast<size_t> (N) * sizeof (float));
            else
                std::memcpy (dryBufR, dryBufL, static_cast<size_t> (N) * sizeof (float));

            // Tank-switch fade handling (per-sample smooth mute/unmute)
            if (currentTank != targetTank || smTankSwitchGain.isSmoothing())
            {
                for (int n = 0; n < N; ++n)
                {
                    float g = smTankSwitchGain.getNextValue();
                    if (currentTank != targetTank && g <= 0.002f)
                    {
                        currentTank = targetTank;
                        applyTankConfiguration (currentTank);
                        updateFilters (params.loCutHz, params.hiCutHz, params.tone, params.drip, currentTank);
                        smTankSwitchGain.setTargetValue (1.0f);
                    }
                    tankGainBuf[n] = g;
                }
            }
            else
            {
                const float g = smTankSwitchGain.getCurrentValue();
                for (int n = 0; n < N; ++n)
                    tankGainBuf[n] = g;
            }

            // Control-rate parameter values for this sub-block (N <= 64 samples ~ 1.3 ms)
            // Fast-changing gain/mix/preDelay still smooth smoothly; slow coeffs evaluated once per sub-block!
            const float driveStart = smDrive.getCurrentValue();
            if (smDrive.isSmoothing()) smDrive.skip (N);
            const float drive = 0.5f * (driveStart + smDrive.getCurrentValue());

            const float decayStart = smDecay.getCurrentValue();
            if (smDecay.isSmoothing()) smDecay.skip (N);
            const float decay = 0.5f * (decayStart + smDecay.getCurrentValue());

            const float dripStart = smDrip.getCurrentValue();
            if (smDrip.isSmoothing()) smDrip.skip (N);
            const float drip = 0.5f * (dripStart + smDrip.getCurrentValue());

            const float toneStart = smTone.getCurrentValue();
            if (smTone.isSmoothing()) smTone.skip (N);
            const float tone = 0.5f * (toneStart + smTone.getCurrentValue());

            const float widthStart = smWidth.getCurrentValue();
            if (smWidth.isSmoothing()) smWidth.skip (N);
            const float width = 0.5f * (widthStart + smWidth.getCurrentValue());

            // 1. Stereo / Mono input blending + 2. Pre-Delay
            if (smPreDelaySamples.isSmoothing())
            {
                for (int n = 0; n < N; ++n)
                {
                    const float monoIn  = 0.5f * (dryBufL[n] + dryBufR[n]);
                    const float tankInL = monoIn + width * (dryBufL[n] - monoIn);
                    const float tankInR = monoIn + width * (dryBufR[n] - monoIn);
                    const float pd      = smPreDelaySamples.getNextValue();
                    preDelayL.push (tankInL);
                    preDelayR.push (tankInR);
                    pdBufL[n] = (pd > 1.0f) ? preDelayL.read (pd) : tankInL;
                    pdBufR[n] = (pd > 1.0f) ? preDelayR.read (pd) : tankInR;
                }
            }
            else
            {
                const float pd = smPreDelaySamples.getCurrentValue();
                if (pd > 1.0f)
                {
                    for (int n = 0; n < N; ++n)
                    {
                        const float monoIn  = 0.5f * (dryBufL[n] + dryBufR[n]);
                        const float tankInL = monoIn + width * (dryBufL[n] - monoIn);
                        const float tankInR = monoIn + width * (dryBufR[n] - monoIn);
                        preDelayL.push (tankInL);
                        preDelayR.push (tankInR);
                        pdBufL[n] = preDelayL.read (pd);
                        pdBufR[n] = preDelayR.read (pd);
                    }
                }
                else
                {
                    for (int n = 0; n < N; ++n)
                    {
                        const float monoIn  = 0.5f * (dryBufL[n] + dryBufR[n]);
                        const float tankInL = monoIn + width * (dryBufL[n] - monoIn);
                        const float tankInR = monoIn + width * (dryBufR[n] - monoIn);
                        preDelayL.push (tankInL);
                        preDelayR.push (tankInR);
                        pdBufL[n] = tankInL;
                        pdBufR[n] = tankInR;
                    }
                }
            }

            // 3. Input Tube Driver / Dwell Saturation
            tubeL.processBlock (pdBufL, drvBufL, N, drive);
            tubeR.processBlock (pdBufR, drvBufR, N, drive);

            // 4. Mechanical Kick Injection (skipped entirely when inactive!)
            const bool kickActive = kickGen.isActive();
            if (kickActive)
            {
                for (int n = 0; n < N; ++n)
                {
                    const auto kick = kickGen.process();
                    drvBufL[n]    += kick.left;
                    drvBufR[n]    += kick.right;
                    kickModBuf[n]  = kick.tensionMod;
                }
            }

            // 5. Dedicated Initial Spring "Twang / Boing / Drip" Attack Unit!
            SpringAttackTwangUnit::processStereoPair (attackTwangL, attackTwangR,
                                                      drvBufL, drvBufR,
                                                      twangBufL, twangBufR,
                                                      kickModBuf, kickActive,
                                                      N, decay, drip);

            // 6. Tank Pre-Emphasis + optional Studio Input Diffusion for the main tail
            std::memcpy (tankDrvL, drvBufL, static_cast<size_t> (N) * sizeof (float));
            std::memcpy (tankDrvR, drvBufR, static_cast<size_t> (N) * sizeof (float));
            preTankHPL.processBlock (tankDrvL, N);
            preTankHPR.processBlock (tankDrvR, N);
            preTwangL.processBlock  (tankDrvL, N);
            preTwangR.processBlock  (tankDrvR, N);

            if (tankVoicing.diffCoeff > 0.001f)
            {
                diffuserL[0].processBlock (tankDrvL, N, diffDelaySamplesL[0], tankVoicing.diffCoeff);
                diffuserR[0].processBlock (tankDrvR, N, diffDelaySamplesR[0], tankVoicing.diffCoeff);
                if (tankVoicing.numDiffusers > 1)
                {
                    diffuserL[1].processBlock (tankDrvL, N, diffDelaySamplesL[1], tankVoicing.diffCoeff * 0.85f);
                    diffuserR[1].processBlock (tankDrvR, N, diffDelaySamplesR[1], tankVoicing.diffCoeff * 0.85f);
                }
            }

            // 7. In-loop main spring tank physics (cached per sub-block!)
            const float dispCoeff = juce::jmap (drip, tankVoicing.minDispCoeff, tankVoicing.maxDispCoeff);
            if (std::abs (tone - lastToneForDamp) > 1e-4f || currentTank != lastDampTank)
            {
                lastToneForDamp = tone;
                lastDampTank    = currentTank;
                cachedDampFreq  = tankVoicing.baseDampHz * std::pow (2.35f, tone);
            }
            const float dampFreq = cachedDampFreq;
            const float hfRipple = tankVoicing.hfRippleGain
                                   * juce::jmap (drip, 0.15f, 1.35f)
                                   * juce::jmap (tone, -1.0f, 1.0f, 0.55f, 1.25f);

            std::memset (sumBufL, 0, static_cast<size_t> (N) * sizeof (float));
            std::memset (sumBufR, 0, static_cast<size_t> (N) * sizeof (float));

            const int nSprings = tankVoicing.numSprings;
            float fbGainsL[kMaxSpringsPerSide];
            float fbGainsR[kMaxSpringsPerSide];

            // Phase 1: Read & disperse all springs (no dependency on current sub-block push!)
            for (int i = 0; i < nSprings; ++i)
            {
                const float polarity  = (i % 2 == 0) ? 1.0f : -0.92f;
                const float kickScale = 0.82f + 0.14f * static_cast<float> (i);

                fbGainsL[i] = springsL[i].getCachedFbGain (decay);
                fbGainsR[i] = springsR[i].getCachedFbGain (decay);

                springsL[i].processReadPhase (spSigL, spFbL[i], kickModBuf, kickActive, kickScale,         N, dispCoeff, dampFreq, hfRipple);
                springsR[i].processReadPhase (spSigR, spFbR[i], kickModBuf, kickActive, kickScale * 1.08f, N, dispCoeff, dampFreq, hfRipple);

                float peakEnergy = blockSpringEnergy[static_cast<size_t> (i)];
                for (int n = 0; n < N; ++n)
                {
                    sumBufL[n] += spSigL[n] * polarity;
                    sumBufR[n] += spSigR[n] * polarity;

                    const float amp = 0.5f * (std::abs (spSigL[n]) + std::abs (spSigR[n]))
                                      + 0.25f * (std::abs (twangBufL[n]) + std::abs (twangBufR[n]));
                    if (amp > peakEnergy) peakEnergy = amp;
                }
                blockSpringEnergy[static_cast<size_t> (i)] = peakEnergy;
            }

            // Phase 2: Exact sample-by-sample cross-feedback & delay push
            const float normScale    = cachedNormScale;
            const float crossCoeff   = tankVoicing.crossCoupling * width;
            const float inScale      = tankVoicing.inputScale;
            const float twangMix     = tankVoicing.twangMix;
            const float sideWidthMul = width * 1.15f;

            float lCrossL = crossFeedbackL;
            float lCrossR = crossFeedbackR;

            for (int n = 0; n < N; ++n)
            {
                const float feedL = (tankDrvL[n] + lCrossR * crossCoeff) * inScale;
                const float feedR = (tankDrvR[n] + lCrossL * crossCoeff) * inScale;

                for (int i = 0; i < nSprings; ++i)
                {
                    const float polarity = (i % 2 == 0) ? 1.0f : -0.92f;
                    springsL[i].pushSample (feedL * polarity, spFbL[i][n], fbGainsL[i]);
                    springsR[i].pushSample (feedR * polarity, spFbR[i][n], fbGainsR[i]);
                }

                const float tailL = sumBufL[n] * normScale;
                const float tailR = sumBufR[n] * normScale;

                lCrossL = tailL * 0.25f;
                lCrossR = tailR * 0.25f;

                const float wL = (tailL + twangBufL[n] * twangMix) * tankGainBuf[n];
                const float wR = (tailR + twangBufR[n] * twangMix) * tankGainBuf[n];

                // 8. Stereo Width control on wet return
                const float wetMid  = 0.5f * (wL + wR);
                const float wetSide = 0.5f * (wL - wR);
                wetBufL[n] = wetMid + wetSide * sideWidthMul;
                wetBufR[n] = wetMid - wetSide * sideWidthMul;
            }

            crossFeedbackL = lCrossL;
            crossFeedbackR = lCrossR;

            // 9. Post-Tank Characteristic Pickup Resonance + Tone Tilt + Lo-Cut / Hi-Cut
            bodyPeakL.processBlock (wetBufL, N);
            toneLowL.processBlock  (wetBufL, N);
            toneHighL.processBlock (wetBufL, N);
            loCutL.processBlock    (wetBufL, N);
            hiCutL.processBlock    (wetBufL, N);

            bodyPeakR.processBlock (wetBufR, N);
            toneLowR.processBlock  (wetBufR, N);
            toneHighR.processBlock (wetBufR, N);
            loCutR.processBlock    (wetBufR, N);
            hiCutR.processBlock    (wetBufR, N);

            // 10. Balanced Dry/Wet Mix + Output Trim (with full -inf dB silence!)
            const bool smoothMixOut = smMix.isSmoothing() || smOutputGain.isSmoothing();
            if (params.killDry)
            {
                smMix.skip (N);
                if (smOutputGain.isSmoothing())
                {
                    for (int n = 0; n < N; ++n)
                    {
                        const float g    = smOutputGain.getNextValue();
                        const float outL = softSafetyClip (wetBufL[n] * g);
                        const float outR = softSafetyClip (wetBufR[n] * g);
                        leftData[pos + n] = outL;
                        if (rightData != nullptr) rightData[pos + n] = outR;
                        blockOutPeakL = std::max (blockOutPeakL, std::abs (outL));
                        blockOutPeakR = std::max (blockOutPeakR, std::abs (outR));
                    }
                }
                else
                {
                    const float g = smOutputGain.getCurrentValue();
                    for (int n = 0; n < N; ++n)
                    {
                        const float outL = softSafetyClip (wetBufL[n] * g);
                        const float outR = softSafetyClip (wetBufR[n] * g);
                        leftData[pos + n] = outL;
                        if (rightData != nullptr) rightData[pos + n] = outR;
                        blockOutPeakL = std::max (blockOutPeakL, std::abs (outL));
                        blockOutPeakR = std::max (blockOutPeakR, std::abs (outR));
                    }
                }
            }
            else if (smoothMixOut)
            {
                // Interpolate dryGain smoothly across the sub-block without per-sample std::cos
                const float mix0 = smMix.getCurrentValue();
                const float dry0 = std::cos (mix0 * (kPi * 0.5f));

                // Compute start/end mix values for exact cos endpoints
                float mixVals[kMaxSubBlock];
                for (int n = 0; n < N; ++n)
                    mixVals[n] = smMix.getNextValue();
                const float dryEnd  = std::cos (mixVals[N - 1] * (kPi * 0.5f));
                const float invNm1  = (N > 1) ? (1.0f / static_cast<float> (N - 1)) : 0.0f;

                for (int n = 0; n < N; ++n)
                {
                    const float mix     = mixVals[n];
                    const float dryGain = dry0 + (dryEnd - dry0) * (static_cast<float> (n) * invNm1);
                    const float outGain = smOutputGain.getNextValue();
                    const float outL    = softSafetyClip ((dryBufL[n] * dryGain + wetBufL[n] * mix) * outGain);
                    const float outR    = softSafetyClip ((dryBufR[n] * dryGain + wetBufR[n] * mix) * outGain);
                    leftData[pos + n]   = outL;
                    if (rightData != nullptr) rightData[pos + n] = outR;
                    blockOutPeakL = std::max (blockOutPeakL, std::abs (outL));
                    blockOutPeakR = std::max (blockOutPeakR, std::abs (outR));
                }
                lastMixForDry = mixVals[N - 1];
                cachedDryGain = dryEnd;
            }
            else
            {
                const float mix = smMix.getCurrentValue();
                if (std::abs (mix - lastMixForDry) > 1e-6f)
                {
                    lastMixForDry = mix;
                    cachedDryGain = std::cos (mix * (kPi * 0.5f));
                }
                const float outGain = smOutputGain.getCurrentValue();
                const float dryMul  = cachedDryGain * outGain;
                const float wetMul  = mix * outGain;

                for (int n = 0; n < N; ++n)
                {
                    const float outL  = softSafetyClip (dryBufL[n] * dryMul + wetBufL[n] * wetMul);
                    const float outR  = softSafetyClip (dryBufR[n] * dryMul + wetBufR[n] * wetMul);
                    leftData[pos + n] = outL;
                    if (rightData != nullptr) rightData[pos + n] = outR;
                    blockOutPeakL = std::max (blockOutPeakL, std::abs (outL));
                    blockOutPeakR = std::max (blockOutPeakR, std::abs (outR));
                }
            }

            pos += N;
        }

        // Check idle sleep condition (all input, output & internal states < -140 dB for 350 ms)
        if (maxInPeak < 1e-7f && blockOutPeakL < 1e-7f && blockOutPeakR < 1e-7f
            && ! kickGen.isActive() && currentTank == targetTank && ! smTankSwitchGain.isSmoothing())
        {
            bool allQuiet = attackTwangL.isQuiet() && attackTwangR.isQuiet()
                            && std::abs (crossFeedbackL) < 1e-7f && std::abs (crossFeedbackR) < 1e-7f;
            if (allQuiet)
            {
                for (int i = 0; i < tankVoicing.numSprings; ++i)
                {
                    if (! springsL[i].isQuiet() || ! springsR[i].isQuiet())
                    {
                        allQuiet = false;
                        break;
                    }
                }
            }

            if (allQuiet)
            {
                silentSampleCounter += numSamples;
                if (silentSampleCounter >= sleepThresholdSamples)
                    isSleeping = true;
            }
            else
            {
                silentSampleCounter = 0;
            }
        }
        else
        {
            silentSampleCounter = 0;
        }

        updatePeakAtomic (inMeterL,  blockInPeakL);
        updatePeakAtomic (inMeterR,  blockInPeakR);
        updatePeakAtomic (outMeterL, blockOutPeakL);
        updatePeakAtomic (outMeterR, blockOutPeakR);

        for (int i = 0; i < kMaxSpringsPerSide; ++i)
        {
            const float prev = springEnergyAtomic[i].load (std::memory_order_relaxed);
            const float next = (blockSpringEnergy[static_cast<size_t> (i)] > prev)
                                   ? blockSpringEnergy[static_cast<size_t> (i)]
                                   : prev * 0.86f + blockSpringEnergy[static_cast<size_t> (i)] * 0.14f;
            springEnergyAtomic[i].store (next, std::memory_order_relaxed);
        }
    }

    float getInputLevelL() const noexcept  { return inMeterL.load (std::memory_order_relaxed); }
    float getInputLevelR() const noexcept  { return inMeterR.load (std::memory_order_relaxed); }
    float getOutputLevelL() const noexcept { return outMeterL.load (std::memory_order_relaxed); }
    float getOutputLevelR() const noexcept { return outMeterR.load (std::memory_order_relaxed); }

    float getSpringEnergy (int idx) const noexcept
    {
        if (idx < 0 || idx >= kMaxSpringsPerSide) return 0.0f;
        return springEnergyAtomic[static_cast<size_t> (idx)].load (std::memory_order_relaxed);
    }

    uint32_t getKickVisualCounter() const noexcept   { return kickVisualCounter.load (std::memory_order_relaxed); }
    float    getKickVisualIntensity() const noexcept { return kickVisualIntensity.load (std::memory_order_relaxed); }
    int      getActiveSpringCount() const noexcept   { return activeSpringCountAtomic.load (std::memory_order_relaxed); }

private:
    struct TankVoicing
    {
        int   numSprings    = 2;
        float twangMix      = 0.72f;
        float minDispCoeff  = 0.04f;
        float maxDispCoeff  = 0.74f;
        float baseDampHz    = 5400.0f;
        float hfRippleGain  = 0.36f;
        float diffCoeff     = 0.0f;
        int   numDiffusers  = 0;
        float crossCoupling = 0.10f;
        float inputScale    = 0.74f;
        float outputScale   = 0.56f;
        float preTankHpHz   = 150.0f;
        float preTwangHz    = 2250.0f;
        float preTwangMaxDb = 4.2f;
        float bodyPeakHz    = 2450.0f;
        float bodyPeakQ     = 1.25f;
        float bodyPeakDb    = 2.6f;
    };

    static inline float softSafetyClip (float x) noexcept
    {
        constexpr float kThresh = 1.6f;
        if (std::abs (x) <= kThresh)
            return x;
        return kThresh * fastTanh (x * (1.0f / kThresh));
    }

    static inline void updatePeakAtomic (std::atomic<float>& atom, float blockPeak) noexcept
    {
        const float prev = atom.load (std::memory_order_relaxed);
        const float val  = (blockPeak > prev) ? blockPeak : prev * 0.78f + blockPeak * 0.22f;
        atom.store (val, std::memory_order_relaxed);
    }

    void applyTankConfiguration (TankType type) noexcept
    {
        attackTwangL.reset();
        attackTwangR.reset();

        for (int i = 0; i < kMaxSpringsPerSide; ++i)
        {
            springsL[i].clear();
            springsR[i].clear();
        }
        crossFeedbackL = 0.0f;
        crossFeedbackR = 0.0f;

        switch (type)
        {
            case TankType::Surf6G15:
            {
                tankVoicing = {
                    2,       // numSprings (2-spring Fender 6G15 surf tank)
                    0.72f,   // twangMix (bold, punchy level-independent initial spring twang!)
                    0.04f,   // minDispCoeff
                    0.75f,   // maxDispCoeff
                    5500.0f, // baseDampHz
                    0.36f,   // hfRippleGain
                    0.0f,    // diffCoeff
                    0,       // numDiffusers
                    0.10f,   // crossCoupling
                    0.74f,   // inputScale
                    0.50f,   // outputScale
                    145.0f,  // preTankHpHz
                    2200.0f, // preTwangHz
                    4.2f,    // preTwangMaxDb
                    2450.0f, // bodyPeakHz
                    1.30f,   // bodyPeakQ
                    2.6f     // bodyPeakDb
                };

                // Level-independent massive dual-chirp spring onset (104 Slinky + 56 Drip stages per bounce!)
                attackTwangL.configure (28.5f, 104, 620.0f, 56, 3380.0f, 0.70f, 0.87f, 0.92f);
                attackTwangR.configure (32.8f, 104, 660.0f, 56, 3220.0f, 0.70f, 0.87f, 0.92f);

                springsL[0].configure (28.5f, 3550.0f, 42);
                springsL[1].configure (37.8f, 3050.0f, 42);
                springsR[0].configure (30.9f, 3420.0f, 42);
                springsR[1].configure (35.4f, 3180.0f, 42);
                break;
            }

            case TankType::Accutronics3:
            {
                tankVoicing = {
                    3,       // numSprings (classic 3-spring Accutronics tank)
                    0.72f,   // twangMix (full intensity, darker/fatter Softube & amp-style boing!)
                    0.04f,   // minDispCoeff
                    0.73f,   // maxDispCoeff
                    4500.0f, // baseDampHz
                    0.30f,   // hfRippleGain
                    0.18f,   // diffCoeff
                    1,       // numDiffusers
                    0.16f,   // crossCoupling
                    0.72f,   // inputScale
                    0.68f,   // outputScale (level-matched to 6G15)
                    100.0f,  // preTankHpHz
                    1850.0f, // preTwangHz
                    3.2f,    // preTwangMaxDb
                    1750.0f, // bodyPeakHz
                    1.00f,   // bodyPeakQ
                    1.8f     // bodyPeakDb
                };

                // Full-intensity darker/fatter amp & Softube-style spring boing (104 Slinky @ 510 Hz + 52 Drip @ 2.68 kHz!)
                attackTwangL.configure (33.5f, 104, 510.0f, 52, 2680.0f, 0.68f, 0.87f, 0.92f);
                attackTwangR.configure (38.0f, 104, 545.0f, 52, 2540.0f, 0.68f, 0.87f, 0.92f);

                springsL[0].configure (27.3f, 3360.0f, 28);
                springsL[1].configure (36.9f, 2980.0f, 28);
                springsL[2].configure (47.7f, 2680.0f, 28);

                springsR[0].configure (29.5f, 3240.0f, 28);
                springsR[1].configure (35.1f, 3080.0f, 28);
                springsR[2].configure (50.4f, 2590.0f, 28);
                break;
            }

            case TankType::StudioBX20:
            {
                tankVoicing = {
                    4,       // numSprings (long lush 4-spring torsional studio tank)
                    0.68f,   // twangMix (full intensity long, deep, wide torsional studio spring twang!)
                    0.03f,   // minDispCoeff
                    0.68f,   // maxDispCoeff
                    4000.0f, // baseDampHz
                    0.22f,   // hfRippleGain
                    0.42f,   // diffCoeff (lush studio input diffusion)
                    2,       // numDiffusers
                    0.22f,   // crossCoupling
                    0.70f,   // inputScale
                    0.88f,   // outputScale (level-matched to 6G15 & Accutronics 3)
                    55.0f,   // preTankHpHz
                    1450.0f, // preTwangHz
                    2.2f,    // preTwangMaxDb
                    1180.0f, // bodyPeakHz
                    0.75f,   // bodyPeakQ
                    1.0f     // bodyPeakDb
                };

                // Full-intensity long wide torsional studio spring onset (96 Slinky @ 460 Hz + 48 Drip @ 2.32 kHz!)
                attackTwangL.configure (41.5f, 96, 460.0f, 48, 2320.0f, 0.68f, 0.87f, 0.90f);
                attackTwangR.configure (47.2f, 96, 495.0f, 48, 2180.0f, 0.68f, 0.87f, 0.90f);

                springsL[0].configure (37.3f, 2950.0f, 16);
                springsL[1].configure (48.7f, 2680.0f, 16);
                springsL[2].configure (59.1f, 2450.0f, 16);
                springsL[3].configure (70.3f, 2240.0f, 16);

                springsR[0].configure (40.8f, 2860.0f, 16);
                springsR[1].configure (45.9f, 2760.0f, 16);
                springsR[2].configure (63.2f, 2380.0f, 16);
                springsR[3].configure (67.1f, 2300.0f, 16);
                break;
            }
        }

        // Precompute constant tank normalization & safe sub-block size
        cachedNormScale = tankVoicing.outputScale / std::sqrt (static_cast<float> (tankVoicing.numSprings));
        lastToneForDamp = -99.0f;

        int minDly = std::min (attackTwangL.getDelaySamplesInt(), attackTwangR.getDelaySamplesInt());
        for (int i = 0; i < tankVoicing.numSprings; ++i)
        {
            minDly = std::min (minDly, springsL[i].getMinDelaySamplesInt());
            minDly = std::min (minDly, springsR[i].getMinDelaySamplesInt());
        }
        safeMaxSubBlock = juce::jlimit (1, kMaxSubBlock, minDly - 16);

        activeSpringCountAtomic.store (tankVoicing.numSprings, std::memory_order_relaxed);
    }

    void updateFilters (float loCutHz, float hiCutHz, float tone, float drip, TankType tank) noexcept
    {
        lastLoCutHz    = loCutHz;
        lastHiCutHz    = hiCutHz;
        lastTone       = tone;
        lastDrip       = drip;
        lastFilterTank = tank;

        preTankHPL.setHighPass (sampleRate, tankVoicing.preTankHpHz, 0.7071f);
        preTankHPR.setHighPass (sampleRate, tankVoicing.preTankHpHz, 0.7071f);

        const float twangBoostDb = tankVoicing.preTwangMaxDb * drip;
        preTwangL.setPeak (sampleRate, tankVoicing.preTwangHz, 1.25f, twangBoostDb);
        preTwangR.setPeak (sampleRate, tankVoicing.preTwangHz, 1.25f, twangBoostDb);

        loCutL.setHighPass (sampleRate, loCutHz, 0.7071f);
        loCutR.setHighPass (sampleRate, loCutHz, 0.7071f);

        hiCutL.setLowPass (sampleRate, hiCutHz, 0.7071f);
        hiCutR.setLowPass (sampleRate, hiCutHz, 0.7071f);

        const float tiltDb = tone * 5.0f;
        toneLowL.setLowShelf   (sampleRate, 420.0f, -tiltDb * 0.65f, 0.7f);
        toneLowR.setLowShelf   (sampleRate, 420.0f, -tiltDb * 0.65f, 0.7f);
        toneHighL.setHighShelf (sampleRate, 2400.0f, tiltDb, 0.7f);
        toneHighR.setHighShelf (sampleRate, 2400.0f, tiltDb, 0.7f);

        bodyPeakL.setPeak (sampleRate, tankVoicing.bodyPeakHz, tankVoicing.bodyPeakQ, tankVoicing.bodyPeakDb);
        bodyPeakR.setPeak (sampleRate, tankVoicing.bodyPeakHz, tankVoicing.bodyPeakQ, tankVoicing.bodyPeakDb);
    }

    float sampleRate      = 48000.0f;
    int   safeMaxSubBlock = kMaxSubBlock;

    TankType    currentTank = TankType::Surf6G15;
    TankType    targetTank  = TankType::Surf6G15;
    TankVoicing tankVoicing;

    float    cachedNormScale = 0.3535f;
    float    lastToneForDamp = -99.0f;
    TankType lastDampTank    = TankType::Surf6G15;
    float    cachedDampFreq  = 5500.0f;
    float    lastMixForDry   = -1.0f;
    float    cachedDryGain   = 1.0f;

    int  silentSampleCounter   = 0;
    int  sleepThresholdSamples = 16800;
    bool isSleeping            = false;

    FractionalDelayLine   preDelayL, preDelayR;
    TubeDriveStage        tubeL, tubeR;
    SpringAttackTwangUnit attackTwangL, attackTwangR;

    std::array<DiffuserAllpass, 2> diffuserL, diffuserR;
    std::array<int, 2>             diffDelaySamplesL { 110, 197 };
    std::array<int, 2>             diffDelaySamplesR { 130, 226 };

    std::array<SingleSpringLine, kMaxSpringsPerSide> springsL, springsR;
    float crossFeedbackL = 0.0f;
    float crossFeedbackR = 0.0f;

    MechanicalKickGenerator kickGen;

    BiquadFilter preTankHPL, preTankHPR;
    BiquadFilter preTwangL,  preTwangR;
    BiquadFilter loCutL, loCutR;
    BiquadFilter hiCutL, hiCutR;
    BiquadFilter toneLowL, toneLowR;
    BiquadFilter toneHighL, toneHighR;
    BiquadFilter bodyPeakL, bodyPeakR;

    float    lastLoCutHz    = -1.0f;
    float    lastHiCutHz    = -1.0f;
    float    lastTone       = -99.0f;
    float    lastDrip       = -99.0f;
    TankType lastFilterTank = TankType::Surf6G15;

    juce::SmoothedValue<float> smDrive;
    juce::SmoothedValue<float> smPreDelaySamples;
    juce::SmoothedValue<float> smDecay;
    juce::SmoothedValue<float> smDrip;
    juce::SmoothedValue<float> smTone;
    juce::SmoothedValue<float> smWidth;
    juce::SmoothedValue<float> smMix;
    juce::SmoothedValue<float> smOutputGain;
    juce::SmoothedValue<float> smTankSwitchGain;

    std::atomic<bool>     pendingKickFlag { false };
    std::atomic<float>    pendingKickIntensity { 1.0f };
    std::atomic<uint32_t> kickVisualCounter { 0 };
    std::atomic<float>    kickVisualIntensity { 1.0f };
    std::atomic<int>      activeSpringCountAtomic { 2 };

    std::atomic<float> inMeterL  { 0.0f };
    std::atomic<float> inMeterR  { 0.0f };
    std::atomic<float> outMeterL { 0.0f };
    std::atomic<float> outMeterR { 0.0f };
    std::array<std::atomic<float>, kMaxSpringsPerSide> springEnergyAtomic {};
};

} // namespace springdsp
