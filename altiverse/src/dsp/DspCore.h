// Multiverse by ECHOSCAPE — portable DSP building blocks.
// No JUCE or OS dependencies: this compiles for desktop and the MPC's ARM Linux.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace mv {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float dbToGain(float db) { return std::pow(10.0f, db * 0.05f); }
// 0..1 -> lo..hi on an exponential curve (frequencies, times, rates)
inline float expMap(float v, float lo, float hi) { return lo * std::pow(hi / lo, clampf(v, 0.f, 1.f)); }

inline float fastTanh(float x) {
    x = clampf(x, -3.f, 3.f);
    const float x2 = x * x;
    return x * (27.f + x2) / (27.f + 9.f * x2);
}
inline float hardClip(float x) { return clampf(x, -1.f, 1.f); }
inline float softClipCubic(float x) {
    if (x > 1.f) return 2.f / 3.f;
    if (x < -1.f) return -2.f / 3.f;
    return x - x * x * x / 3.f;
}
inline float foldback(float x) {  // sine-ish wavefolder
    return std::sin(x * kPi * 0.5f);
}
inline float sanitize(float x) {  // kill NaN/inf/denormals
    if (!(x == x) || std::fabs(x) > 1e6f) return 0.f;
    return std::fabs(x) < 1e-20f ? 0.f : x;
}

// Tiny deterministic RNG (xorshift) — realtime safe.
struct Rng {
    uint32_t s = 0x9E3779B9u;
    float next01() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s >> 8) * (1.0f / 16777216.0f); }
    float nextBi() { return next01() * 2.f - 1.f; }
};

struct Smoother {
    float cur = 0.f, target = 0.f, coef = 0.999f;
    void prepare(float sr, float ms) { coef = std::exp(-1.0f / (0.001f * ms * sr)); }
    void snap(float v) { cur = target = v; }
    float next() { cur = target + (cur - target) * coef; return cur; }
};

struct OnePole {
    float a = 0.f, z = 0.f;
    void setCutoff(float fc, float sr) { a = std::exp(-kTwoPi * clampf(fc, 5.f, sr * 0.49f) / sr); }
    float lp(float x) { z = x + (z - x) * a; return z; }
    float hp(float x) { return x - lp(x); }
    void reset() { z = 0.f; }
};

struct DcBlock {
    float x1 = 0.f, y1 = 0.f, r = 0.995f;
    float process(float x) { float y = x - x1 + r * y1; x1 = x; y1 = sanitize(y); return y1; }
    void reset() { x1 = y1 = 0.f; }
};

// RBJ biquad
struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    enum Type { LP, HP, BP, Notch, Peak, LowShelf, HighShelf, AllPass };
    void set(Type t, float fc, float q, float gainDb, float sr) {
        fc = clampf(fc, 10.f, sr * 0.45f);
        q = std::max(q, 0.05f);
        const float A = std::pow(10.f, gainDb / 40.f);
        const float w = kTwoPi * fc / sr, cw = std::cos(w), sw = std::sin(w);
        const float alpha = sw / (2.f * q);
        float B0, B1, B2, A0, A1, A2;
        switch (t) {
            case LP: B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case HP: B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case BP: B0 = alpha; B1 = 0; B2 = -alpha; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case Notch: B0 = 1; B1 = -2 * cw; B2 = 1; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case AllPass: B0 = 1 - alpha; B1 = -2 * cw; B2 = 1 + alpha; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case Peak: B0 = 1 + alpha * A; B1 = -2 * cw; B2 = 1 - alpha * A; A0 = 1 + alpha / A; A1 = -2 * cw; A2 = 1 - alpha / A; break;
            case LowShelf: {
                const float sa = 2 * std::sqrt(A) * alpha;
                B0 = A * ((A + 1) - (A - 1) * cw + sa); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - sa);
                A0 = (A + 1) + (A - 1) * cw + sa; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - sa; break;
            }
            default: {  // HighShelf
                const float sa = 2 * std::sqrt(A) * alpha;
                B0 = A * ((A + 1) + (A - 1) * cw + sa); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - sa);
                A0 = (A + 1) - (A - 1) * cw + sa; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - sa; break;
            }
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    float process(float x) {
        const float y = b0 * x + z1;
        z1 = sanitize(b1 * x - a1 * y + z2);
        z2 = sanitize(b2 * x - a2 * y);
        return y;
    }
    void reset() { z1 = z2 = 0.f; }
};

// Topology-preserving state-variable filter (Zavalishin). Stable under fast modulation.
struct Svf {
    float g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    float lp = 0, bp = 0, hp = 0;
    void set(float fc, float q, float sr) {
        g = std::tan(kPi * clampf(fc, 20.f, sr * 0.45f) / sr);
        k = 1.f / std::max(q, 0.3f);
        a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void process(float x) {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = sanitize(2 * v1 - ic1); ic2 = sanitize(2 * v2 - ic2);
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
    void reset() { ic1 = ic2 = 0; }
};

struct DelayLine {
    std::vector<float> buf;
    int w = 0, mask = 0;
    void allocate(int maxSamples) {
        int n = 1; while (n < maxSamples + 4) n <<= 1;
        buf.assign((size_t)n, 0.f); mask = n - 1; w = 0;
    }
    void clear() { std::fill(buf.begin(), buf.end(), 0.f); }
    void push(float x) { buf[(size_t)w] = x; w = (w + 1) & mask; }
    // d in samples (>= 1), linear interpolation
    float read(float d) const {
        d = clampf(d, 1.f, (float)mask - 2.f);
        const float rp = (float)w - d;
        int i = (int)std::floor(rp);
        const float f = rp - (float)i;
        const float a = buf[(size_t)(i & mask)], b = buf[(size_t)((i + 1) & mask)];
        return a + (b - a) * f;
    }
    float readInt(int d) const { return buf[(size_t)((w - d) & mask)]; }
    int size() const { return mask + 1; }
};

struct Lfo {
    float phase = 0.f, inc = 0.f, held = 0.f, last = 0.f;
    Rng rng;
    enum Shape { Sine, Triangle, Square, SawUp, SawDown, Random, SmoothRandom };
    void setRate(float hz, float sr) { inc = hz / sr; }
    float next(int shape) {  // returns -1..1
        phase += inc;
        bool wrapped = false;
        if (phase >= 1.f) { phase -= 1.f; wrapped = true; }
        switch (shape) {
            case Triangle: return 4.f * std::fabs(phase - 0.5f) - 1.f;
            case Square: return phase < 0.5f ? 1.f : -1.f;
            case SawUp: return phase * 2.f - 1.f;
            case SawDown: return 1.f - phase * 2.f;
            case Random: if (wrapped) held = rng.nextBi(); return held;
            case SmoothRandom: if (wrapped) { last = held; held = rng.nextBi(); } return lerp(last, held, phase);
            default: return std::sin(kTwoPi * phase);
        }
    }
};

struct EnvFollower {
    float env = 0.f, att = 0.f, rel = 0.f;
    void set(float attMs, float relMs, float sr) {
        att = std::exp(-1.f / (0.001f * std::max(attMs, 0.05f) * sr));
        rel = std::exp(-1.f / (0.001f * std::max(relMs, 0.5f) * sr));
    }
    float process(float x) {
        x = std::fabs(x);
        env = x > env ? x + (env - x) * att : x + (env - x) * rel;
        return env = sanitize(env);
    }
};

// Rotating two-head pitch shifter (delay-line based, low CPU — fine for the MPC's ARM cores).
struct PitchShifter {
    DelayLine dl;
    float phase = 0.f, ratio = 1.f, window = 2048.f;
    void prepare(float sr) { dl.allocate((int)(sr * 0.2f)); window = sr * 0.045f; }
    void setSemis(float s) { ratio = std::pow(2.f, s / 12.f); }
    void reset() { dl.clear(); phase = 0.f; }
    float process(float x) {
        dl.push(x);
        phase += (1.f - ratio) / window;
        if (phase >= 1.f) phase -= 1.f;
        if (phase < 0.f) phase += 1.f;
        const float p2 = phase + 0.5f >= 1.f ? phase - 0.5f : phase + 0.5f;
        const float d1 = 2.f + phase * window, d2 = 2.f + p2 * window;
        const float g1 = std::sin(kPi * phase), g2 = std::sin(kPi * p2);
        return dl.read(d1) * g1 + dl.read(d2) * g2;
    }
};

struct Allpass {  // Schroeder allpass for diffusion
    DelayLine dl; int len = 100; float g = 0.6f;
    void prepare(int n) { len = n; dl.allocate(n + 4); }
    float process(float x) {
        const float d = dl.readInt(len);
        const float v = x + g * d;
        dl.push(sanitize(v));
        return d - g * v;
    }
};

}  // namespace mv
