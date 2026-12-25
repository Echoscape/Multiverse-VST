// Multiverse by ECHOSCAPE — native effect models.
// Zoom's stock .ZDL effects are TI C6000 DSP machine code and cannot run on the MPC's ARM CPU,
// so each Zoom effect is voiced by one of these original algorithms. The Mapper decides which
// model and which variant a given Zoom effect uses, and how its knobs drive the model's roles.
#pragma once
#include <array>
#include <memory>
#include "DspCore.h"

namespace mv {

// What a knob does inside a model. Values arrive already converted (see Slot.h):
// Time = milliseconds, Pitch/Fine = semitones, Type = integer index, everything else 0..1.
enum class Role : uint8_t {
    None, Gain, Tone, Bass, Mid, Treble, Presence, Rate, Depth, Feedback, Time, Decay, PreDelay,
    Freq, Q, Sense, Attack, Release, Threshold, Ratio, Pitch, Fine, Bits, SampleRate, Wave,
    HiDamp, LoDamp, PingPong, Type, Color, Level, Mix, Tail, Pedal, BandGain, DryLevel, WetLevel,
    Hold, Density, Spread, Sweep, Glide, Chord, Pattern, Count
};

enum class ModelId : uint8_t {
    Pass, Drive, Amp, Cab, Comp, Limiter, Gate, Swell, Eq, Wah, StepFilter, Comb, Exciter,
    Chorus, Flanger, Phaser, Tremolo, Pitch, RingMod, Delay, Reverb, LoFi, Synth, Glitch, Organ,
    Ladder, Granular, Freeze, Drum, Arp, Drone, Pluck, Count
};

struct Model {
    float sr = 48000.f;
    double bpm = 120.0;
    virtual ~Model() = default;
    virtual void prepare(float sampleRate) { sr = sampleRate; }
    virtual void reset() {}
    virtual void set(Role, float, int /*index*/ = 0) {}
    virtual void setBandFreq(int, float) {}
    virtual void setVariant(int) {}
    virtual void process(float* l, float* r, int n) = 0;
    // Parallel models output wet signal only; the slot blends with dry. Inline models replace the signal.
    virtual bool parallel() const { return false; }
    virtual float defaultMix() const { return 1.f; }
    virtual bool hasTail() const { return false; }
};

// ───────────────────────────── Pass (visualisers, line selectors, unknowns) ─────
struct PassModel : Model { void process(float*, float*, int) override {} };

// ───────────────────────────── Drive ─────
struct DriveModel : Model {
    enum V { Overdrive, Distortion, Fuzz, Boost, Metal, Fold, AcousticSim, BassDrive };
    int variant = Overdrive;
    float gain = 0.5f, tone = 0.5f, bass = 0.5f, mid = 0.5f, treble = 0.5f, color = 0.5f;
    Biquad pre[2], toneF[2], post[2], lowF[2], midF[2], hiF[2];
    OnePole hp[2]; DcBlock dc[2]; Svf oct[2];
    void setVariant(int v) override { variant = v; update(); }
    void prepare(float s) override { Model::prepare(s); update(); reset(); }
    void reset() override { for (int c = 0; c < 2; ++c) { pre[c].reset(); toneF[c].reset(); post[c].reset(); lowF[c].reset(); midF[c].reset(); hiF[c].reset(); hp[c].reset(); dc[c].reset(); } }
    void set(Role r, float v, int) override {
        switch (r) { case Role::Gain: gain = v; break; case Role::Tone: tone = v; break; case Role::Bass: bass = v; break;
            case Role::Mid: mid = v; break; case Role::Treble: treble = v; break; case Role::Color: color = v; break; default: return; }
        update();
    }
    void update() {
        for (int c = 0; c < 2; ++c) {
            const float hpF = variant == BassDrive ? 30.f : (variant == Fuzz ? 60.f : 120.f);
            hp[c].setCutoff(hpF, sr);
            pre[c].set(Biquad::Peak, variant == Metal ? 1200.f : 750.f, 0.7f, variant == Boost ? 2.f : 6.f, sr);
            toneF[c].set(Biquad::LP, expMap(tone, 900.f, 12000.f), 0.707f, 0, sr);
            post[c].set(Biquad::Peak, 650.f, 0.8f, variant == Metal ? -7.f : 0.f, sr);
            lowF[c].set(Biquad::LowShelf, 120.f, 0.7f, (bass - 0.5f) * 24.f, sr);
            midF[c].set(Biquad::Peak, 800.f, 0.8f, (mid - 0.5f) * 24.f, sr);
            hiF[c].set(Biquad::HighShelf, 3500.f, 0.7f, (treble - 0.5f) * 24.f, sr);
        }
    }
    void process(float* l, float* r, int n) override {
        float* ch[2] = { l, r };
        const float drive = expMap(gain, 1.f, variant == Metal ? 400.f : (variant == Boost ? 8.f : 120.f));
        const float comp = 1.f / std::sqrt(drive) * (variant == Boost ? 1.f : 1.6f);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) {
                float x = hp[c].hp(ch[c][i]);
                if (variant == AcousticSim) {
                    x = hiF[c].process(lowF[c].process(pre[c].process(x)));
                    ch[c][i] = toneF[c].process(x) * 1.2f; continue;
                }
                x = pre[c].process(x) * drive;
                float y;
                switch (variant) {
                    case Distortion: y = hardClip(fastTanh(x * 1.5f)); break;
                    case Fuzz: { const float a = x + 0.3f; y = (a > 0 ? fastTanh(a * 2.f) : fastTanh(a * 0.6f)) ; y = lerp(y, std::fabs(y) * 1.4f - 0.5f, color * 0.6f); break; }
                    case Boost: y = softClipCubic(x * 0.8f) * 1.3f; break;
                    case Metal: y = hardClip(fastTanh(x) * 1.2f); y = fastTanh(y * 3.f); break;
                    case Fold: y = foldback(x * (1.f + color * 3.f)); break;
                    case BassDrive: y = lerp(x * 0.25f, fastTanh(x), 0.5f + color * 0.5f); break;
                    default: y = fastTanh(x + 0.1f * x * x); break;
                }
                y = dc[c].process(y) * comp;
                y = post[c].process(toneF[c].process(y));
                y = hiF[c].process(midF[c].process(lowF[c].process(y)));
                ch[c][i] = y;
            }
    }
};

// ───────────────────────────── Amp (preamp + tonestack + baked cab) ─────
struct AmpModel : Model {
    enum V { Clean, Crunch, HiGain, Bass, Acoustic };
    int variant = Crunch;
    float gain = 0.5f, bass = 0.5f, mid = 0.5f, treble = 0.5f, pres = 0.5f, color = 0.5f;
    OnePole hp[2], inter[2]; Biquad low[2], midB[2], hi[2], pr[2], cab1[2], cab2[2], cab3[2]; DcBlock dc[2];
    void setVariant(int v) override { variant = v; update(); }
    void prepare(float s) override { Model::prepare(s); update(); }
    void reset() override { for (int c = 0; c < 2; ++c) { low[c].reset(); midB[c].reset(); hi[c].reset(); pr[c].reset(); cab1[c].reset(); cab2[c].reset(); cab3[c].reset(); hp[c].reset(); inter[c].reset(); dc[c].reset(); } }
    void set(Role r, float v, int) override {
        switch (r) { case Role::Gain: gain = v; break; case Role::Bass: bass = v; break; case Role::Mid: mid = v; break;
            case Role::Treble: case Role::Tone: treble = v; break; case Role::Presence: pres = v; break; case Role::Color: color = v; break; default: return; }
        update();
    }
    void update() {
        const bool b = variant == Bass;
        for (int c = 0; c < 2; ++c) {
            hp[c].setCutoff(b ? 25.f : 90.f, sr);
            inter[c].setCutoff(variant == HiGain ? 5500.f : 8000.f, sr);
            low[c].set(Biquad::LowShelf, b ? 80.f : 120.f, 0.7f, (bass - 0.5f) * 20.f, sr);
            midB[c].set(Biquad::Peak, b ? 500.f : 700.f, 0.7f, (mid - 0.5f) * 20.f + (variant == HiGain ? -3.f : 0.f), sr);
            hi[c].set(Biquad::HighShelf, b ? 2500.f : 3200.f, 0.7f, (treble - 0.5f) * 20.f, sr);
            pr[c].set(Biquad::HighShelf, 5000.f, 0.7f, (pres - 0.5f) * 12.f, sr);
            // "cab as EQ" voicing
            cab1[c].set(Biquad::HP, b ? 40.f : 85.f, 0.7f, 0, sr);
            cab2[c].set(Biquad::Peak, b ? 250.f : 1800.f, 1.0f, variant == Acoustic ? 0.f : 3.f, sr);
            cab3[c].set(Biquad::LP, variant == Acoustic ? 14000.f : (b ? 4000.f : 5200.f), 0.8f, 0, sr);
        }
    }
    void process(float* l, float* r, int n) override {
        float* ch[2] = { l, r };
        const float maxG = variant == Clean || variant == Acoustic ? 6.f : (variant == HiGain ? 300.f : (variant == Bass ? 20.f : 60.f));
        const float g = expMap(gain, 1.f, maxG);
        const float trim = 0.9f / std::pow(g, 0.45f);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) {
                float x = hp[c].hp(ch[c][i]) * g;
                x = fastTanh(x + 0.15f * x * x);           // stage 1, asymmetric
                if (variant == HiGain || variant == Crunch) x = fastTanh(inter[c].lp(x) * (2.f + color * 4.f));
                x = dc[c].process(x);
                x = pr[c].process(hi[c].process(midB[c].process(low[c].process(x))));
                x = cab3[c].process(cab2[c].process(cab1[c].process(x)));
                ch[c][i] = x * trim * 1.6f;
            }
    }
};

// ───────────────────────────── Cabinet (EQ voiced) ─────
struct CabModel : Model {
    float color = 0.5f, tone = 0.5f;
    Biquad a[2], b[2], c3[2];
    void prepare(float s) override { Model::prepare(s); update(); }
    void set(Role r, float v, int) override { if (r == Role::Color || r == Role::Depth) color = v; else if (r == Role::Tone || r == Role::Treble) tone = v; update(); }
    void update() { for (int c = 0; c < 2; ++c) { a[c].set(Biquad::HP, 70.f + color * 60.f, 0.8f, 0, sr); b[c].set(Biquad::Peak, 2200.f, 1.2f, 4.f, sr); c3[c].set(Biquad::LP, expMap(tone, 3000.f, 8000.f), 0.9f, 0, sr); } }
    void reset() override { for (int c = 0; c < 2; ++c) { a[c].reset(); b[c].reset(); c3[c].reset(); } }
    void process(float* l, float* r, int n) override { float* ch[2] = { l, r }; for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) ch[c][i] = c3[c].process(b[c].process(a[c].process(ch[c][i]))); }
};

// ───────────────────────────── Dynamics ─────
struct CompModel : Model {
    float thr = 0.5f, ratio = 0.5f, att = 0.3f, rel = 0.4f, tone = 0.5f; float env = 0.f, gr = 1.f;
    void set(Role r, float v, int) override {
        switch (r) { case Role::Threshold: case Role::Gain: case Role::Depth: thr = v; break; case Role::Ratio: ratio = v; break;
            case Role::Attack: att = v; break; case Role::Release: rel = v; break; case Role::Tone: tone = v; break; default: break; }
    }
    void reset() override { env = 0.f; gr = 1.f; }
    void process(float* l, float* r, int n) override {
        const float thDb = -thr * 40.f;               // more knob = more squash
        const float rt = 1.5f + ratio * 18.5f;
        const float a = std::exp(-1.f / (0.001f * expMap(att, 0.2f, 80.f) * sr));
        const float re = std::exp(-1.f / (0.001f * expMap(rel, 30.f, 1200.f) * sr));
        const float makeup = dbToGain(-thDb * (1.f - 1.f / rt) * 0.5f);
        for (int i = 0; i < n; ++i) {
            const float lv = std::max(std::fabs(l[i]), std::fabs(r[i]));
            env = lv > env ? lv + (env - lv) * a : lv + (env - lv) * re;
            const float db = 20.f * std::log10(env + 1e-6f);
            const float over = db - thDb;
            const float target = over > 0.f ? dbToGain(-over * (1.f - 1.f / rt)) : 1.f;
            gr = sanitize(target);
            l[i] *= gr * makeup; r[i] *= gr * makeup;
        }
    }
};

struct LimiterModel : Model {
    float thr = 0.5f, rel = 0.4f, env = 0.f;
    void set(Role r, float v, int) override { if (r == Role::Threshold || r == Role::Gain) thr = v; else if (r == Role::Release) rel = v; }
    void process(float* l, float* r, int n) override {
        const float ceilG = dbToGain(-thr * 24.f);
        const float re = std::exp(-1.f / (0.001f * expMap(rel, 10.f, 800.f) * sr));
        for (int i = 0; i < n; ++i) {
            const float lv = std::max(std::fabs(l[i]), std::fabs(r[i]));
            env = lv > env ? lv : lv + (env - lv) * re;
            const float g = env > ceilG ? ceilG / env : 1.f;
            const float mk = 1.f / std::sqrt(ceilG);
            l[i] = softClipCubic(l[i] * g * mk) * 1.5f; r[i] = softClipCubic(r[i] * g * mk) * 1.5f;
        }
    }
};

struct GateModel : Model {
    float thr = 0.3f, rel = 0.4f, env = 0.f, g = 0.f;
    void set(Role r, float v, int) override { if (r == Role::Threshold || r == Role::Depth || r == Role::Sense) thr = v; else if (r == Role::Release || r == Role::Decay) rel = v; }
    void process(float* l, float* r, int n) override {
        const float th = dbToGain(-80.f + thr * 60.f);
        const float re = std::exp(-1.f / (0.001f * expMap(rel, 5.f, 600.f) * sr));
        const float at = std::exp(-1.f / (0.001f * 0.5f * sr));
        for (int i = 0; i < n; ++i) {
            const float lv = std::max(std::fabs(l[i]), std::fabs(r[i]));
            env = lv > env ? lv : lv + (env - lv) * 0.999f;
            const float tgt = env > th ? 1.f : 0.f;
            g = tgt > g ? tgt + (g - tgt) * at : tgt + (g - tgt) * re;
            l[i] *= g; r[i] *= g;
        }
    }
};

struct SwellModel : Model {  // SlowATTCK-style volume swell
    float time = 0.4f, sense = 0.5f, env = 0.f, g = 0.f; bool armed = true;
    void set(Role r, float v, int) override { if (r == Role::Time || r == Role::Attack) time = r == Role::Time ? clampf(v / 2000.f, 0.f, 1.f) : v; else if (r == Role::Sense || r == Role::Threshold) sense = v; }
    void process(float* l, float* r, int n) override {
        const float th = dbToGain(-60.f + (1.f - sense) * 40.f);
        const float inc = 1.f / (expMap(time, 0.02f, 2.f) * sr);
        for (int i = 0; i < n; ++i) {
            const float lv = std::max(std::fabs(l[i]), std::fabs(r[i]));
            env = lv > env ? lv : env * 0.9995f;
            if (env < th * 0.5f) { armed = true; g = std::max(0.f, g - 0.001f); }
            if (armed && env > th) { armed = false; g = 0.f; }
            if (!armed) g = std::min(1.f, g + inc);
            l[i] *= g * g; r[i] *= g * g;
        }
    }
};

// ───────────────────────────── EQ ─────
struct EqModel : Model {
    static constexpr int kBands = 8;
    std::array<float, kBands> freq{ 100, 250, 500, 1000, 2000, 4000, 8000, 12000 }, gainV{};
    std::array<bool, kBands> used{};
    float bass = 0.5f, mid = 0.5f, treble = 0.5f; float pFreq[2]{ 0.3f, 0.7f }, pQ[2]{ 0.4f, 0.4f }, pGain[2]{ 0.5f, 0.5f }; bool para[2]{};
    Biquad bands[2][kBands], shelfL[2], peakM[2], shelfH[2], pb[2][2];
    EqModel() { gainV.fill(0.5f); }
    void prepare(float s) override { Model::prepare(s); update(); }
    void setBandFreq(int i, float f) override { if (i >= 0 && i < kBands) { freq[(size_t)i] = f; used[(size_t)i] = true; update(); } }
    void set(Role r, float v, int idx) override {
        switch (r) {
            case Role::BandGain: if (idx >= 0 && idx < kBands) gainV[(size_t)idx] = v; break;
            case Role::Bass: bass = v; break; case Role::Mid: mid = v; break; case Role::Treble: treble = v; break;
            case Role::Freq: pFreq[idx & 1] = v; para[idx & 1] = true; break; case Role::Q: pQ[idx & 1] = v; para[idx & 1] = true; break; case Role::Gain: pGain[idx & 1] = v; para[idx & 1] = true; break;
            default: return;
        }
        update();
    }
    void update() {
        for (int c = 0; c < 2; ++c) {
            for (int b = 0; b < kBands; ++b) bands[c][b].set(Biquad::Peak, freq[(size_t)b], 1.2f, (gainV[(size_t)b] - 0.5f) * 24.f, sr);
            shelfL[c].set(Biquad::LowShelf, 120.f, 0.7f, (bass - 0.5f) * 24.f, sr);
            peakM[c].set(Biquad::Peak, 900.f, 0.8f, (mid - 0.5f) * 24.f, sr);
            shelfH[c].set(Biquad::HighShelf, 4000.f, 0.7f, (treble - 0.5f) * 24.f, sr);
            for (int k = 0; k < 2; ++k) pb[c][k].set(Biquad::Peak, expMap(pFreq[k], 30.f, 16000.f), expMap(pQ[k], 0.4f, 10.f), (pGain[k] - 0.5f) * 24.f, sr);
        }
    }
    void reset() override { for (int c = 0; c < 2; ++c) { for (auto& b : bands[c]) b.reset(); shelfL[c].reset(); peakM[c].reset(); shelfH[c].reset(); pb[c][0].reset(); pb[c][1].reset(); } }
    void process(float* l, float* r, int n) override {
        float* ch[2] = { l, r };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) {
                float x = shelfH[c].process(peakM[c].process(shelfL[c].process(ch[c][i])));
                for (int b = 0; b < kBands; ++b) if (used[(size_t)b]) x = bands[c][b].process(x);
                for (int k = 0; k < 2; ++k) if (para[k]) x = pb[c][k].process(x);
                ch[c][i] = x;
            }
    }
};

// ───────────────────────────── Filters ─────
struct WahModel : Model {  // auto-wah, envelope filter, pedal wah, fixed filter
    enum V { Auto, Pedal, LfoFilter, Fixed };
    int variant = Auto;
    float freq = 0.5f, q = 0.5f, sense = 0.5f, rate = 0.3f, depth = 0.5f; int wave = 0;
    Svf f[2]; EnvFollower env; Lfo lfo; Smoother sm;
    void setVariant(int v) override { variant = v; }
    void prepare(float s) override { Model::prepare(s); env.set(3.f, 120.f, s); sm.prepare(s, 8.f); }
    void reset() override { f[0].reset(); f[1].reset(); }
    void set(Role r, float v, int) override {
        switch (r) { case Role::Freq: case Role::Pedal: freq = v; break; case Role::Q: case Role::Feedback: q = v; break;
            case Role::Sense: sense = v; break; case Role::Rate: rate = v; if (variant == Fixed) variant = LfoFilter; break;
            case Role::Depth: depth = v; break; case Role::Wave: wave = (int)(v * 6.99f); break; case Role::Tone: freq = v; break; default: break; }
    }
    void process(float* l, float* r, int n) override {
        lfo.setRate(expMap(rate, 0.05f, 12.f), sr);
        const float Q = expMap(q, 0.7f, 14.f);
        for (int i = 0; i < n; ++i) {
            float pos = freq;
            if (variant == Auto) pos = clampf(freq * 0.4f + env.process((l[i] + r[i]) * 0.5f) * expMap(sense, 1.f, 40.f), 0.f, 1.f);
            else if (variant == LfoFilter) pos = clampf(freq + lfo.next(wave) * depth * 0.5f, 0.f, 1.f);
            sm.target = pos;
            const float fc = expMap(sm.next(), variant == Pedal ? 350.f : 150.f, variant == Pedal ? 2400.f : 6000.f);
            if ((i & 15) == 0) { f[0].set(fc, Q, sr); f[1].set(fc, Q, sr); }
            f[0].process(l[i]); f[1].process(r[i]);
            const bool bp = variant == Pedal || variant == Auto;
            l[i] = bp ? f[0].bp * 1.8f + f[0].lp * 0.3f : f[0].lp;
            r[i] = bp ? f[1].bp * 1.8f + f[1].lp * 0.3f : f[1].lp;
        }
    }
};

struct StepFilterModel : Model {  // SeqFLTR / RndmFLTR / Step / fCycle
    float rate = 0.4f, depth = 0.6f, q = 0.5f, freq = 0.5f; int steps = 8; bool random = false;
    Svf f[2]; Lfo clock; Rng rng; float cur = 0.5f, sm = 0.5f; std::array<float, 16> pattern{};
    void setVariant(int v) override { random = v == 1; }
    void prepare(float s) override { Model::prepare(s); for (auto& p : pattern) p = rng.next01(); }
    void set(Role r, float v, int) override {
        switch (r) { case Role::Rate: case Role::Time: rate = r == Role::Time ? clampf(v / 1000.f, 0, 1) : v; break; case Role::Depth: depth = v; break;
            case Role::Q: case Role::Feedback: q = v; break; case Role::Freq: case Role::Tone: freq = v; break; case Role::Wave: case Role::Type: steps = 4 + ((int)(v * 12.f) % 13); break; default: break; }
    }
    int step = 0;
    void process(float* l, float* r, int n) override {
        const float beatsPerSec = (float)bpm / 60.f;
        clock.setRate(beatsPerSec * expMap(rate, 0.5f, 8.f), sr);
        const float Q = expMap(q, 0.8f, 10.f);
        for (int i = 0; i < n; ++i) {
            const float ph = clock.phase; clock.next(0);
            if (clock.phase < ph) { step = (step + 1) % steps; cur = random ? rng.next01() : pattern[(size_t)step]; }
            sm += (cur - sm) * 0.002f;
            const float fc = expMap(clampf(freq * (1.f - depth) + sm * depth, 0, 1), 120.f, 7000.f);
            if ((i & 15) == 0) { f[0].set(fc, Q, sr); f[1].set(fc, Q, sr); }
            f[0].process(l[i]); f[1].process(r[i]);
            l[i] = f[0].lp + f[0].bp * 0.6f; r[i] = f[1].lp + f[1].bp * 0.6f;
        }
    }
};

struct CombModel : Model {  // CombFLTR / Resonance / resonator voices
    float freq = 0.4f, fb = 0.6f, tone = 0.6f; DelayLine d[2]; OnePole lp[2];
    void prepare(float s) override { Model::prepare(s); d[0].allocate((int)(s * 0.05f)); d[1].allocate((int)(s * 0.05f)); }
    void reset() override { d[0].clear(); d[1].clear(); }
    void set(Role r, float v, int) override { if (r == Role::Freq || r == Role::Pitch) freq = r == Role::Pitch ? clampf(v / 24.f + 0.5f, 0, 1) : v; else if (r == Role::Feedback || r == Role::Q || r == Role::Depth) fb = v; else if (r == Role::Tone || r == Role::HiDamp) tone = v; }
    bool parallel() const override { return true; }
    float defaultMix() const override { return 0.6f; }
    void process(float* l, float* r, int n) override {
        const float hz = expMap(freq, 55.f, 1760.f);
        const float dly = sr / hz; const float g = fb * 0.97f;
        lp[0].setCutoff(expMap(tone, 800.f, 16000.f), sr); lp[1].a = lp[0].a;
        float* ch[2] = { l, r };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) {
            const float y = d[c].read(dly * (c ? 1.003f : 1.f));
            d[c].push(sanitize(ch[c][i] + lp[c].lp(y) * g));
            ch[c][i] = y;
        }
    }
};

struct ExciterModel : Model {
    float bass = 0.5f, treble = 0.5f; OnePole hp[2]; Biquad lo[2];
    void prepare(float s) override { Model::prepare(s); for (int c = 0; c < 2; ++c) hp[c].setCutoff(3000.f, s); upd(); }
    void upd() { for (int c = 0; c < 2; ++c) lo[c].set(Biquad::LowShelf, 90.f, 0.7f, bass * 9.f, sr); }
    void set(Role r, float v, int) override { if (r == Role::Bass) { bass = v; upd(); } else if (r == Role::Treble || r == Role::Tone || r == Role::Depth) treble = v; }
    void process(float* l, float* r, int n) override {
        float* ch[2] = { l, r };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) {
            const float h = hp[c].hp(ch[c][i]);
            ch[c][i] = lo[c].process(ch[c][i]) + fastTanh(h * 4.f) * treble * 0.5f;
        }
    }
};

// ───────────────────────────── Modulation ─────
struct ChorusModel : Model {
    enum V { Chorus, Ensemble, Detune, Vibrato, Rotary };
    int variant = Chorus;
    float rate = 0.3f, depth = 0.5f, tone = 0.7f, fine = 0.1f;
    DelayLine d[2]; Lfo lfo[3]; OnePole lp[2]; PitchShifter ps[2];
    void setVariant(int v) override { variant = v; }
    void prepare(float s) override { Model::prepare(s); for (auto& x : d) x.allocate((int)(s * 0.06f)); ps[0].prepare(s); ps[1].prepare(s); lfo[1].phase = 0.33f; lfo[2].phase = 0.66f; }
    void reset() override { d[0].clear(); d[1].clear(); ps[0].reset(); ps[1].reset(); }
    void set(Role r, float v, int) override {
        switch (r) { case Role::Rate: rate = v; break; case Role::Depth: depth = v; break; case Role::Tone: case Role::HiDamp: tone = v; break;
            case Role::Fine: case Role::Pitch: fine = clampf(std::fabs(v) / 1.f, 0.f, 1.f); break; default: break; }
    }
    bool parallel() const override { return variant != Vibrato; }
    float defaultMix() const override { return variant == Rotary ? 0.8f : 0.5f; }
    void process(float* l, float* r, int n) override {
        const float hz = variant == Rotary ? expMap(rate, 0.6f, 7.f) : expMap(rate, 0.05f, 8.f);
        for (auto& o : lfo) o.setRate(hz, sr);
        lp[0].setCutoff(expMap(tone, 1500.f, 18000.f), sr); lp[1].a = lp[0].a;
        if (variant == Detune) { ps[0].setSemis(fine * 0.5f + 0.05f); ps[1].setSemis(-fine * 0.5f - 0.05f); }
        const float base = (variant == Vibrato ? 4.f : 9.f) * 0.001f * sr;
        const float dep = (variant == Vibrato ? 3.f : 6.f) * 0.001f * sr * depth;
        for (int i = 0; i < n; ++i) {
            if (variant == Detune) { l[i] = lp[0].lp(ps[0].process(l[i])); r[i] = lp[1].lp(ps[1].process(r[i])); continue; }
            d[0].push(l[i]); d[1].push(r[i]);
            const float s0 = lfo[0].next(0), s1 = lfo[1].next(variant == Rotary ? 0 : 1);
            float yl = d[0].read(base + dep * (0.5f + 0.5f * s0));
            float yr = d[1].read(base + dep * (0.5f + 0.5f * (variant == Rotary ? -s0 : s1)));
            if (variant == Ensemble) { const float s2 = lfo[2].next(0); const float m = d[0].read(base * 1.3f + dep * (0.5f + 0.5f * s2)); yl = (yl + m) * 0.7f; yr = (yr + m) * 0.7f; }
            if (variant == Rotary) { yl *= 0.7f + 0.3f * s0; yr *= 0.7f - 0.3f * s0; }
            l[i] = lp[0].lp(yl); r[i] = lp[1].lp(yr);
        }
    }
};

struct FlangerModel : Model {
    float rate = 0.2f, depth = 0.7f, fb = 0.6f, manual = 0.4f;
    DelayLine d[2]; Lfo lfo; float st[2]{};
    void prepare(float s) override { Model::prepare(s); d[0].allocate((int)(s * 0.03f)); d[1].allocate((int)(s * 0.03f)); }
    void reset() override { d[0].clear(); d[1].clear(); st[0] = st[1] = 0; }
    void set(Role r, float v, int) override { if (r == Role::Rate) rate = v; else if (r == Role::Depth) depth = v; else if (r == Role::Feedback || r == Role::Q) fb = v; else if (r == Role::Freq || r == Role::Color) manual = v; }
    bool parallel() const override { return true; }
    float defaultMix() const override { return 0.5f; }
    void process(float* l, float* r, int n) override {
        lfo.setRate(expMap(rate, 0.03f, 6.f), sr);
        const float lo = expMap(manual, 0.3f, 6.f) * 0.001f * sr;
        const float g = (fb * 2.f - 1.f) * 0.92f;
        float* ch[2] = { l, r };
        for (int i = 0; i < n; ++i) {
            const float m = lfo.next(1);
            for (int c = 0; c < 2; ++c) {
                const float mm = c ? -m : m;
                const float dl = lo * (1.f + depth * 2.5f * (0.5f + 0.5f * mm));
                const float y = d[c].read(dl);
                d[c].push(sanitize(ch[c][i] + y * g));
                ch[c][i] = y;
            }
        }
    }
};

struct PhaserModel : Model {
    enum V { Phaser4, Phaser8, Vibe };
    int variant = Phaser4;
    float rate = 0.3f, depth = 0.8f, fb = 0.4f, color = 0.5f;
    float z[2][8]{}, fbs[2]{}; Lfo lfo;
    void setVariant(int v) override { variant = v; }
    void reset() override { std::memset(z, 0, sizeof(z)); fbs[0] = fbs[1] = 0; }
    void set(Role r, float v, int) override { if (r == Role::Rate) rate = v; else if (r == Role::Depth) depth = v; else if (r == Role::Feedback || r == Role::Q) fb = v; else if (r == Role::Color || r == Role::Freq) color = v; }
    bool parallel() const override { return true; }
    float defaultMix() const override { return 0.5f; }
    void process(float* l, float* r, int n) override {
        lfo.setRate(expMap(rate, 0.05f, 8.f), sr);
        const int stages = variant == Phaser8 ? 8 : 4;
        float* ch[2] = { l, r };
        for (int i = 0; i < n; ++i) {
            const float m = lfo.next(variant == Vibe ? 0 : 1);
            for (int c = 0; c < 2; ++c) {
                const float mm = c ? -m * 0.8f : m;
                float x = ch[c][i] + fbs[c] * fb * 0.8f;
                for (int s = 0; s < stages; ++s) {
                    const float spread = variant == Vibe ? (1.f + s * 0.6f) : 1.f;
                    const float fc = expMap(clampf(color * 0.4f + 0.3f + mm * depth * 0.35f, 0.f, 1.f), 150.f, 3500.f) * spread;
                    const float t = std::tan(kPi * clampf(fc, 20.f, sr * 0.45f) / sr);
                    const float a = (t - 1.f) / (t + 1.f);
                    const float y = a * x + z[c][s];
                    z[c][s] = sanitize(x - a * y);
                    x = y;
                }
                fbs[c] = sanitize(x);
                ch[c][i] = variant == Vibe ? x * (0.85f + 0.15f * mm) : x;
            }
        }
    }
};

struct TremoloModel : Model {
    enum V { Trem, Pan, Slicer, DuoTrem };
    int variant = Trem;
    float rate = 0.4f, depth = 0.7f; int wave = 0; Lfo lfo, lfo2; Smoother sm[2];
    void setVariant(int v) override { variant = v; }
    void prepare(float s) override { Model::prepare(s); sm[0].prepare(s, 2.f); sm[1].prepare(s, 2.f); lfo2.phase = 0.25f; }
    void set(Role r, float v, int) override { if (r == Role::Rate) rate = v; else if (r == Role::Depth) depth = v; else if (r == Role::Wave || r == Role::Type) wave = (int)(v * 4.99f); }
    void process(float* l, float* r, int n) override {
        const float hz = variant == Slicer ? (float)bpm / 60.f * expMap(rate, 1.f, 8.f) : expMap(rate, 0.1f, 15.f);
        lfo.setRate(hz, sr); lfo2.setRate(hz * 1.5f, sr);
        const int shape = variant == Slicer ? Lfo::Square : wave;
        for (int i = 0; i < n; ++i) {
            const float m = lfo.next(shape) * 0.5f + 0.5f;
            if (variant == Pan) {
                sm[0].target = 1.f - depth * m; sm[1].target = 1.f - depth * (1.f - m);
            } else if (variant == DuoTrem) {
                const float m2 = lfo2.next(shape) * 0.5f + 0.5f;
                sm[0].target = 1.f - depth * m; sm[1].target = 1.f - depth * m2;
            } else { sm[0].target = sm[1].target = 1.f - depth * m; }
            l[i] *= sm[0].next(); r[i] *= sm[1].next();
        }
    }
};

struct PitchModel : Model {  // PitchSHFT, Octave, MonoPitch, HPS, BendCho (pitch part)
    enum V { Shift, OctaveDown, Harmony };
    int variant = Shift;
    float semis = 12.f, fine = 0.f, tone = 0.7f; PitchShifter ps[2]; OnePole lp[2];
    void setVariant(int v) override { variant = v; if (v == OctaveDown) semis = -12.f; else if (v == Harmony) semis = 4.f; }
    void prepare(float s) override { Model::prepare(s); ps[0].prepare(s); ps[1].prepare(s); }
    void reset() override { ps[0].reset(); ps[1].reset(); }
    void set(Role r, float v, int) override { if (r == Role::Pitch) semis = v; else if (r == Role::Fine) fine = v; else if (r == Role::Tone) tone = v; else if (r == Role::Pedal) semis = (v * 2.f - 1.f) * 12.f; }
    bool parallel() const override { return true; }
    float defaultMix() const override { return 0.5f; }
    void process(float* l, float* r, int n) override {
        ps[0].setSemis(semis + fine * 0.5f); ps[1].setSemis(semis - fine * 0.5f);
        lp[0].setCutoff(expMap(tone, 1500.f, 18000.f), sr); lp[1].a = lp[0].a;
        for (int i = 0; i < n; ++i) { l[i] = lp[0].lp(ps[0].process(l[i])); r[i] = lp[1].lp(ps[1].process(r[i])); }
    }
};

struct RingModModel : Model {
    float freq = 0.4f, tone = 0.7f, ph = 0.f; OnePole lp[2];
    void set(Role r, float v, int) override { if (r == Role::Freq || r == Role::Rate || r == Role::Pitch) freq = r == Role::Pitch ? clampf(v / 24.f + 0.5f, 0, 1) : v; else if (r == Role::Tone) tone = v; }
    bool parallel() const override { return true; }
    float defaultMix() const override { return 0.7f; }
    void process(float* l, float* r, int n) override {
        const float inc = expMap(freq, 20.f, 3000.f) / sr;
        lp[0].setCutoff(expMap(tone, 1000.f, 18000.f), sr); lp[1].a = lp[0].a;
        for (int i = 0; i < n; ++i) { ph += inc; if (ph >= 1.f) ph -= 1.f; const float c = std::sin(kTwoPi * ph); l[i] = lp[0].lp(l[i] * c); r[i] = lp[1].lp(r[i] * c); }
    }
};

// ───────────────────────────── Delay ─────
struct DelayModel : Model {
    enum V { Digital, Analog, Tape, Mod, Reverse, MultiTap, PitchDly, FilterDly, LoFi, Dual, Trem, PingPongV };
    int variant = Digital;
    float timeMs = 350.f, fb = 0.35f, hiDamp = 0.6f, loDamp = 0.1f, depth = 0.3f, rate = 0.3f, pitch = 12.f, color = 0.5f; bool pingpong = false;
    DelayLine d[2]; OnePole lp[2], hp[2]; Lfo lfo; Smoother tsm; PitchShifter ps[2]; Rng rng;
    std::vector<float> rev[2]; int revPos = 0;
    float crushHold[2]{}; int crushCnt = 0;
    void setVariant(int v) override { variant = v; if (v == PingPongV) pingpong = true; }
    void prepare(float s) override {
        Model::prepare(s);
        d[0].allocate((int)(s * 6.f)); d[1].allocate((int)(s * 6.f));
        tsm.prepare(s, 120.f); tsm.snap(timeMs * 0.001f * s);
        ps[0].prepare(s); ps[1].prepare(s);
        rev[0].assign((size_t)(s * 4.f), 0.f); rev[1].assign((size_t)(s * 4.f), 0.f);
    }
    void reset() override { d[0].clear(); d[1].clear(); ps[0].reset(); ps[1].reset(); lp[0].reset(); lp[1].reset(); }
    void set(Role r, float v, int) override {
        switch (r) {
            case Role::Time: timeMs = clampf(v, 1.f, 5000.f); break; case Role::Feedback: fb = v; break; case Role::HiDamp: case Role::Tone: hiDamp = v; break;
            case Role::LoDamp: loDamp = v; break; case Role::Depth: depth = v; break; case Role::Rate: rate = v; break; case Role::PingPong: pingpong = v > 0.5f; break;
            case Role::Pitch: pitch = v; break; case Role::Color: case Role::Freq: color = v; break; default: break;
        }
    }
    bool parallel() const override { return true; }
    float defaultMix() const override { return 0.35f; }
    bool hasTail() const override { return true; }
    void process(float* l, float* r, int n) override {
        tsm.target = timeMs * 0.001f * sr;
        lp[0].setCutoff(expMap(hiDamp, variant == Analog || variant == Tape ? 1200.f : 2000.f, 18000.f), sr); lp[1].a = lp[0].a;
        hp[0].setCutoff(expMap(loDamp, 20.f, 800.f), sr); hp[1].a = hp[0].a;
        lfo.setRate(variant == Tape ? 0.6f + rate * 2.f : expMap(rate, 0.1f, 6.f), sr);
        if (variant == PitchDly) { ps[0].setSemis(pitch); ps[1].setSemis(pitch); }
        const float g = std::min(fb * (variant == Tape ? 1.08f : 1.02f), 1.05f);
        const int revLen = std::max(64, std::min((int)rev[0].size(), (int)(tsm.target)));
        for (int i = 0; i < n; ++i) {
            float t = tsm.next();
            const float m = lfo.next(variant == Tape ? Lfo::SmoothRandom : Lfo::Sine);
            if (variant == Mod || variant == Tape || variant == Analog) t *= 1.f + m * (variant == Mod ? depth * 0.012f : 0.0025f);
            float yl = d[0].read(t), yr = d[1].read(variant == Dual ? t * (1.f + color * 0.5f) : t);
            if (variant == MultiTap) { yl = (yl + d[0].read(t * 0.5f) * 0.7f + d[0].read(t * 0.75f) * 0.5f) * 0.6f; yr = (yr + d[1].read(t * 0.25f) * 0.7f + d[1].read(t * 0.625f) * 0.5f) * 0.6f; }
            float fl = hp[0].hp(lp[0].lp(yl)), fr = hp[1].hp(lp[1].lp(yr));
            if (variant == Analog || variant == Tape) { fl = fastTanh(fl * 1.2f) / 1.1f; fr = fastTanh(fr * 1.2f) / 1.1f; }
            if (variant == PitchDly) { fl = ps[0].process(fl); fr = ps[1].process(fr); }
            if (variant == LoFi) { if (++crushCnt >= 4) { crushCnt = 0; crushHold[0] = std::round(fl * 24.f) / 24.f; crushHold[1] = std::round(fr * 24.f) / 24.f; } fl = crushHold[0]; fr = crushHold[1]; }
            if (variant == FilterDly) { const float k = 0.5f + 0.5f * m; fl *= k; fr *= 1.f - k * 0.5f; }
            const float inL = l[i], inR = r[i];
            if (pingpong) { d[0].push(sanitize((inL + inR) * 0.5f + fr * g)); d[1].push(sanitize(fl * g)); }
            else { d[0].push(sanitize(inL + fl * g)); d[1].push(sanitize(inR + fr * g)); }
            if (variant == Reverse) {  // play the last block backwards, crossfaded at the edges
                rev[0][(size_t)revPos] = yl; rev[1][(size_t)revPos] = yr;
                const int rp = revLen - 1 - revPos;
                const float edge = std::min(1.f, std::min((float)revPos, (float)(revLen - revPos)) / (0.01f * sr));
                yl = rev[0][(size_t)std::max(0, rp)] * edge; yr = rev[1][(size_t)std::max(0, rp)] * edge;
                revPos = (revPos + 1) % revLen;
            }
            if (variant == Trem) { const float k = 0.5f + 0.5f * lfo.next(0) * depth; yl *= k; yr *= k; }
            l[i] = yl; r[i] = yr;
        }
    }
};

// ───────────────────────────── Reverb (8-line FDN) ─────
struct ReverbModel : Model {
    enum V { Room, Hall, Plate, Spring, Shimmer, Gate, Reverse, ModVerb, Church, Early, LoFiVerb, Particle };
    int variant = Hall;
    float decay = 0.5f, preMs = 20.f, tone = 0.6f, loDamp = 0.2f, depth = 0.3f, color = 0.5f;
    static constexpr int N = 8;
    DelayLine lines[N], pre[2]; Allpass diff[2][4]; OnePole damp[N], lo[2]; Lfo mod[N]; PitchShifter shimmer;
    float lens[N]{}; EnvFollower gateEnv; float gateG = 0.f; Rng rng; float hold = 0.f; int holdCnt = 0;
    void setVariant(int v) override { variant = v; configure(); }
    void prepare(float s) override {
        Model::prepare(s);
        for (auto& ln : lines) ln.allocate((int)(s * 0.35f));
        pre[0].allocate((int)(s * 0.6f)); pre[1].allocate((int)(s * 0.6f));
        static const int ap[4] = { 142, 107, 379, 277 };
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) diff[c][k].prepare((int)(ap[k] * s / 29761.f) + c * 7);
        for (int k = 0; k < N; ++k) { mod[k].phase = k / (float)N; }
        shimmer.prepare(s); shimmer.setSemis(12.f);
        gateEnv.set(1.f, 80.f, s);
        configure();
    }
    void configure() {
        static const float base[N] = { 0.0297f, 0.0371f, 0.0411f, 0.0437f, 0.0533f, 0.0613f, 0.0677f, 0.0731f };
        float size = 1.f;
        switch (variant) { case Room: case Early: size = 0.45f; break; case Plate: size = 0.7f; break; case Spring: size = 0.55f; break;
            case Church: size = 1.9f; break; case Hall: case Shimmer: case Particle: size = 1.3f; break; default: size = 1.f; }
        size *= 0.6f + color * 0.8f;
        for (int k = 0; k < N; ++k) lens[k] = base[k] * size * sr;
    }
    void reset() override { for (auto& ln : lines) ln.clear(); pre[0].clear(); pre[1].clear(); shimmer.reset(); }
    void set(Role r, float v, int) override {
        switch (r) { case Role::Decay: case Role::Time: decay = r == Role::Time ? clampf(v / 5000.f, 0, 1) : v; break; case Role::PreDelay: preMs = v * 200.f; break;
            case Role::Tone: case Role::HiDamp: case Role::Treble: tone = v; break; case Role::LoDamp: case Role::Bass: loDamp = v; break; case Role::Depth: case Role::Rate: depth = v; break;
            case Role::Color: color = v; configure(); break; default: break; }
    }
    bool parallel() const override { return true; }
    float defaultMix() const override { return 0.3f; }
    bool hasTail() const override { return true; }
    void process(float* l, float* r, int n) override {
        const float rt60 = expMap(decay, 0.3f, variant == Church || variant == Shimmer ? 14.f : 8.f) * (variant == Early || variant == Gate ? 0.3f : 1.f);
        for (int k = 0; k < N; ++k) {
            damp[k].setCutoff(expMap(tone, 1500.f, 16000.f) * (variant == LoFiVerb ? 0.3f : 1.f), sr);
            mod[k].setRate(0.2f + k * 0.07f + depth * (variant == ModVerb ? 2.f : 0.3f), sr);
        }
        lo[0].setCutoff(expMap(loDamp, 20.f, 600.f), sr); lo[1].a = lo[0].a;
        float gk[N];
        for (int k = 0; k < N; ++k) gk[k] = std::pow(10.f, -3.f * (lens[k] / sr) / rt60);
        const float preS = 1.f + preMs * 0.001f * sr;
        const float modAmt = (variant == ModVerb ? 30.f : 6.f) * depth + 2.f;
        for (int i = 0; i < n; ++i) {
            pre[0].push(l[i]); pre[1].push(r[i]);
            float il = pre[0].read(preS), ir = pre[1].read(preS);
            for (int k = 0; k < 4; ++k) { il = diff[0][k].process(il); ir = diff[1][k].process(ir); }
            if (variant == Spring) { il = il + 0.5f * diff[0][0].process(il); ir = ir + 0.5f * diff[1][0].process(ir); }
            float o[N];
            for (int k = 0; k < N; ++k) o[k] = damp[k].lp(lines[k].read(lens[k] + modAmt * (1.f + mod[k].next(0))));
            // Householder feedback matrix
            float sum = 0.f; for (int k = 0; k < N; ++k) sum += o[k];
            sum *= 2.f / N;
            float shim = 0.f;
            if (variant == Shimmer || variant == Particle) shim = shimmer.process((o[0] + o[3]) * 0.5f) * 0.45f;
            for (int k = 0; k < N; ++k) {
                float in = (k & 1 ? ir : il) + (o[k] - sum) * gk[k];
                if (k < 2) in += shim;
                lines[k].push(sanitize(in));
            }
            float yl = (o[0] + o[2] + o[4] + o[6]) * 0.35f, yr = (o[1] + o[3] + o[5] + o[7]) * 0.35f;
            yl = lo[0].hp(yl); yr = lo[1].hp(yr);
            if (variant == Gate) {
                const float e = gateEnv.process((l[i] + r[i]) * 0.5f);
                const float t = e > 0.02f ? 1.f : 0.f; gateG += (t - gateG) * (t > gateG ? 0.01f : 0.0015f);
                yl *= gateG; yr *= gateG;
            }
            if (variant == Particle && ++holdCnt > 2) { holdCnt = 0; hold = rng.next01() < 0.08f ? 0.f : 1.f; }
            if (variant == Particle) { yl *= hold; yr *= hold; }
            if (variant == LoFiVerb) { yl = std::round(yl * 32.f) / 32.f; yr = std::round(yr * 32.f) / 32.f; }
            l[i] = yl; r[i] = yr;
        }
    }
};

// ───────────────────────────── Lo-fi / bit crush ─────
struct LoFiModel : Model {
    float bits = 0.5f, srate = 0.5f, tone = 0.7f, color = 0.f; float hold[2]{}; float acc = 0.f; OnePole lp[2]; Rng rng;
    void set(Role r, float v, int) override { if (r == Role::Bits) bits = v; else if (r == Role::SampleRate || r == Role::Rate) srate = v; else if (r == Role::Tone || r == Role::Treble) tone = v; else if (r == Role::Color || r == Role::Depth || r == Role::Gain) color = v; }
    void process(float* l, float* r, int n) override {
        const float levels = std::pow(2.f, 2.f + bits * 14.f);  // knob up = more bits (cleaner)
        const float step = expMap(1.f - srate, 1.f, 40.f);
        lp[0].setCutoff(expMap(tone, 1500.f, 18000.f), sr); lp[1].a = lp[0].a;
        for (int i = 0; i < n; ++i) {
            acc += 1.f;
            if (acc >= step) { acc -= step; hold[0] = std::round(l[i] * levels) / levels; hold[1] = std::round(r[i] * levels) / levels; }
            const float noise = rng.nextBi() * color * 0.01f;
            l[i] = lp[0].lp(hold[0] + noise); r[i] = lp[1].lp(hold[1] + noise);
        }
    }
};

// ───────────────────────────── Synth (pitch-tracked mono synth, SFX "Syn" effects) ─────
struct SynthModel : Model {
    float tone = 0.5f, q = 0.4f, sense = 0.5f, octave = 0.f; int wave = 0;
    OnePole det, envLp; Svf filt[2]; EnvFollower env; float lastSign = 0.f; int sinceCross = 0; float period = 200.f, ph = 0.f, sub = 1.f;
    void prepare(float s) override { Model::prepare(s); det.setCutoff(900.f, s); env.set(2.f, 150.f, s); }
    void set(Role r, float v, int) override { if (r == Role::Tone || r == Role::Freq) tone = v; else if (r == Role::Q || r == Role::Feedback) q = v; else if (r == Role::Sense || r == Role::Depth) sense = v; else if (r == Role::Pitch) octave = v; else if (r == Role::Wave || r == Role::Type) wave = (int)(v * 2.99f); }
    bool parallel() const override { return true; }
    float defaultMix() const override { return 0.7f; }
    void process(float* l, float* r, int n) override {
        const float ratio = std::pow(2.f, std::round(octave / 12.f));
        for (int i = 0; i < n; ++i) {
            const float in = (l[i] + r[i]) * 0.5f;
            const float x = det.lp(in);
            const float e = env.process(in);
            ++sinceCross;
            const float sgn = x >= 0.f ? 1.f : -1.f;
            if (sgn > 0.f && lastSign < 0.f && sinceCross > (int)(sr / 1500.f)) { period = lerp(period, (float)sinceCross, 0.3f); sinceCross = 0; }
            lastSign = sgn;
            ph += ratio / std::max(period, 8.f);
            if (ph >= 1.f) { ph -= 1.f; sub = -sub; }
            float osc = wave == 0 ? (ph * 2.f - 1.f) : (wave == 1 ? (ph < 0.5f ? 1.f : -1.f) : sub);
            const float gateAmt = clampf(e * expMap(sense, 2.f, 60.f), 0.f, 1.f);
            const float fc = expMap(clampf(tone + gateAmt * 0.4f, 0, 1), 120.f, 9000.f);
            if ((i & 15) == 0) { filt[0].set(fc, expMap(q, 0.7f, 10.f), sr); }
            filt[0].process(osc * clampf(e * 1.4f, 0.f, 1.f) * (0.3f + 0.7f * gateAmt));
            l[i] = r[i] = filt[0].lp * 0.5f;
        }
    }
};

// ───────────────────────────── Glitch (stutter / reverse / freeze — for the custom ZDL glitch effects) ─────
struct GlitchModel : Model {
    float timeMs = 250.f, chance = 0.5f, revAmt = 0.3f, rate = 0.5f, pitchAmt = 0.2f;
    std::vector<float> buf[2]; int w = 0, len = 0;
    int sliceStart = 0, sliceLen = 4800, pos = 0, remaining = 0; float speed = 1.f, fpos = 0.f; bool reverse = false, active = false;
    Rng rng; int countdown = 0;
    void prepare(float s) override { Model::prepare(s); len = (int)(s * 4.f); buf[0].assign((size_t)len, 0.f); buf[1].assign((size_t)len, 0.f); }
    void reset() override { std::fill(buf[0].begin(), buf[0].end(), 0.f); std::fill(buf[1].begin(), buf[1].end(), 0.f); active = false; }
    void set(Role r, float v, int) override {
        switch (r) { case Role::Time: timeMs = clampf(v, 20.f, 2000.f); break; case Role::Feedback: case Role::Depth: chance = v; break;
            case Role::Color: case Role::Wave: revAmt = v; break; case Role::Rate: rate = v; break; case Role::Pitch: pitchAmt = clampf(std::fabs(v) / 12.f, 0, 1); break; default: break; }
    }
    bool parallel() const override { return true; }
    float defaultMix() const override { return 0.6f; }
    bool hasTail() const override { return true; }
    void process(float* l, float* r, int n) override {
        const int beat = (int)(sr * 60.f / (float)bpm);
        const int interval = std::max(64, (int)(beat / expMap(rate, 0.25f, 4.f)));
        for (int i = 0; i < n; ++i) {
            buf[0][(size_t)w] = l[i]; buf[1][(size_t)w] = r[i];
            if (--countdown <= 0) {
                countdown = interval;
                active = rng.next01() < chance;
                if (active) {
                    sliceLen = std::max(64, std::min(len / 2, (int)(timeMs * 0.001f * sr * (rng.next01() < 0.5f ? 1.f : 0.5f))));
                    sliceStart = (w - sliceLen + len) % len; fpos = 0.f;
                    reverse = rng.next01() < revAmt;
                    speed = rng.next01() < pitchAmt ? (rng.next01() < 0.5f ? 0.5f : 2.f) : 1.f;
                    remaining = interval;
                }
            }
            float yl = l[i], yr = r[i];
            if (active && remaining-- > 0) {
                fpos += speed; if (fpos >= (float)sliceLen) fpos -= (float)sliceLen;
                const int p = (int)(reverse ? (float)sliceLen - 1.f - fpos : fpos);
                const int idx = (sliceStart + p) % len;
                const float edge = std::min(1.f, std::min(fpos, (float)sliceLen - fpos) / 64.f);
                yl = buf[0][(size_t)idx] * edge; yr = buf[1][(size_t)idx] * edge;
            }
            w = (w + 1) % len;
            l[i] = yl; r[i] = yr;
        }
    }
};

// ───────────────────────────── Organ (octave stack, Z-Organ style) ─────
struct OrganModel : Model {
    float upper = 0.5f, lower = 0.5f, tone = 0.6f; PitchShifter up[2], dn[2]; OnePole lp[2];
    void prepare(float s) override { Model::prepare(s); for (int c = 0; c < 2; ++c) { up[c].prepare(s); dn[c].prepare(s); up[c].setSemis(12.f); dn[c].setSemis(-12.f); } }
    void set(Role r, float v, int) override { if (r == Role::Treble || r == Role::Depth) upper = v; else if (r == Role::Bass || r == Role::Color) lower = v; else if (r == Role::Tone) tone = v; }
    bool parallel() const override { return true; }
    float defaultMix() const override { return 0.6f; }
    void process(float* l, float* r, int n) override {
        lp[0].setCutoff(expMap(tone, 1000.f, 12000.f), sr); lp[1].a = lp[0].a;
        float* ch[2] = { l, r };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const float x = ch[c][i]; ch[c][i] = lp[c].lp(x * 0.5f + up[c].process(x) * upper + dn[c].process(x) * lower); }
    }
};

}  // namespace mv
#include "Models2.h"
namespace mv {

inline std::unique_ptr<Model> createModel(ModelId id) {
    switch (id) {
        case ModelId::Drive: return std::make_unique<DriveModel>();
        case ModelId::Amp: return std::make_unique<AmpModel>();
        case ModelId::Cab: return std::make_unique<CabModel>();
        case ModelId::Comp: return std::make_unique<CompModel>();
        case ModelId::Limiter: return std::make_unique<LimiterModel>();
        case ModelId::Gate: return std::make_unique<GateModel>();
        case ModelId::Swell: return std::make_unique<SwellModel>();
        case ModelId::Eq: return std::make_unique<EqModel>();
        case ModelId::Wah: return std::make_unique<WahModel>();
        case ModelId::StepFilter: return std::make_unique<StepFilterModel>();
        case ModelId::Comb: return std::make_unique<CombModel>();
        case ModelId::Exciter: return std::make_unique<ExciterModel>();
        case ModelId::Chorus: return std::make_unique<ChorusModel>();
        case ModelId::Flanger: return std::make_unique<FlangerModel>();
        case ModelId::Phaser: return std::make_unique<PhaserModel>();
        case ModelId::Tremolo: return std::make_unique<TremoloModel>();
        case ModelId::Pitch: return std::make_unique<PitchModel>();
        case ModelId::RingMod: return std::make_unique<RingModModel>();
        case ModelId::Delay: return std::make_unique<DelayModel>();
        case ModelId::Reverb: return std::make_unique<ReverbModel>();
        case ModelId::LoFi: return std::make_unique<LoFiModel>();
        case ModelId::Synth: return std::make_unique<SynthModel>();
        case ModelId::Glitch: return std::make_unique<GlitchModel>();
        case ModelId::Organ: return std::make_unique<OrganModel>();
        case ModelId::Ladder: return std::make_unique<LadderModel>();
        case ModelId::Granular: return std::make_unique<GranularModel>();
        case ModelId::Freeze: return std::make_unique<FreezeModel>();
        case ModelId::Drum: return std::make_unique<DrumModel>();
        case ModelId::Arp: return std::make_unique<ArpModel>();
        case ModelId::Drone: return std::make_unique<DroneModel>();
        case ModelId::Pluck: return std::make_unique<PluckModel>();
        default: return std::make_unique<PassModel>();
    }
}

}  // namespace mv
