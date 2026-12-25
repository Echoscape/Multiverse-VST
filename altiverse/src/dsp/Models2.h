// Multiverse by ECHOSCAPE — models added for the 2026-12 library update:
// ladder filter, granular cloud, freeze/glide, drums (kick, hits, impacts, drum box, metronome),
// chiptune arpeggiator (Melody), drone pad and plucked string. All original DSP, header-only C++17.
#pragma once
#include <vector>
#include "DspCore.h"

namespace mv {

// Shared helpers: onset detection and a light zero-crossing pitch tracker (same approach as SynthModel).
struct OnsetDetector {
    EnvFollower fast, slow; int hold = 0; float thr = 0.4f;
    void prepare(float sr) { fast.set(0.5f, 30.f, sr); slow.set(20.f, 300.f, sr); }
    // returns true on a new pluck/hit
    bool process(float x, float sr) {
        const float f = fast.process(x), s = slow.process(x);
        if (hold > 0) { --hold; return false; }
        const float floor = expMap(thr, 0.002f, 0.3f);
        if (f > floor && f > s * 1.9f) { hold = (int)(0.06f * sr); return true; }
        return false;
    }
};

struct PitchTracker {
    OnePole lp; float lastSign = 0.f, period = 200.f; int since = 0;
    void prepare(float sr) { lp.setCutoff(700.f, sr); }
    void process(float x, float sr) {
        const float y = lp.lp(x);
        ++since;
        const float s = y >= 0.f ? 1.f : -1.f;
        if (s > 0.f && lastSign < 0.f && since > (int)(sr / 1200.f)) { if (since < (int)(sr / 30.f)) period = lerp(period, (float)since, 0.35f); since = 0; }
        lastSign = s;
    }
    float hz(float sr) const { return sr / std::max(period, 8.f); }
};

inline float lfoNext(Lfo& o, float hz, float sr) { o.setRate(hz, sr); return o.next(Lfo::Sine); }
inline float midiHz(float note) { return 440.f * std::pow(2.f, (note - 69.f) / 12.f); }

// ───────────────────────────── Ladder: 4-pole low-pass with drive, envelope and LFO ─────
struct LadderModel : Model {
    float cutoff = 0.5f, reso = 0.3f, drive = 0.2f, envAmt = 0.3f, lfoRate = 0.3f, lfoAmt = 0.f; int poles = 4;
    float s[2][4]{}; EnvFollower env; Lfo lfo;
    void prepare(float sr_) override { Model::prepare(sr_); env.set(3.f, 120.f, sr_); }
    void reset() override { for (auto& c : s) for (auto& v : c) v = 0.f; }
    void set(Role r, float v, int) override {
        switch (r) {
            case Role::Freq: cutoff = v; break; case Role::Feedback: case Role::Q: reso = v; break; case Role::Gain: drive = v; break;
            case Role::Depth: case Role::Sense: envAmt = v; break; case Role::Rate: lfoRate = v; break; case Role::Color: lfoAmt = v; break;
            case Role::Type: poles = v < 0.5f ? 2 : 4; break; case Role::Pattern: poles = v < 0.5f ? 2 : 4; break; default: break;
        }
    }
    void process(float* l, float* r, int n) override {
        float* ch[2] = { l, r };
        const float rate = expMap(lfoRate, 0.05f, 12.f);
        const float k = reso * 4.2f, g0 = expMap(drive, 1.f, 12.f);
        for (int i = 0; i < n; ++i) {
            const float e = env.process((l[i] + r[i]) * 0.5f);
            const float lf = lfoNext(lfo, rate, sr);
            const float c = clampf(cutoff + envAmt * clampf(e * 3.f, 0.f, 1.f) * 0.5f + lfoAmt * lf * 0.3f, 0.f, 1.f);
            const float fc = expMap(c, 40.f, 16000.f);
            const float g = 1.f - std::exp(-kTwoPi * fc / sr);
            for (int cc = 0; cc < 2; ++cc) {
                float* st = s[cc];
                const float x = fastTanh(ch[cc][i] * g0 - k * st[3]);
                st[0] += g * (x - st[0]); st[1] += g * (st[0] - st[1]);
                st[2] += g * (st[1] - st[2]); st[3] += g * (st[2] - st[3]);
                for (auto& v : s[cc]) v = sanitize(v);
                ch[cc][i] = (poles == 2 ? st[1] : st[3]) * (1.f + reso * 0.6f) / std::sqrt(g0);
            }
        }
    }
};

// ───────────────────────────── Granular cloud / granular delay ─────
struct GranularModel : Model {
    float size = 0.4f, density = 0.5f, pitch = 0.f, spread = 0.5f, fb = 0.2f, revProb = 0.2f; bool hold = false;
    std::vector<float> buf[2]; int len = 0, w = 0;
    struct Grain { float pos = 0, inc = 1, age = 0, dur = 1, panL = 1, panR = 1; bool on = false; };
    std::array<Grain, 12> grains; Rng rng; float spawnAcc = 0.f; float fbL = 0.f, fbR = 0.f;
    void prepare(float sr_) override { Model::prepare(sr_); len = (int)(sr_ * 2.f); buf[0].assign((size_t)len, 0.f); buf[1].assign((size_t)len, 0.f); }
    void reset() override { std::fill(buf[0].begin(), buf[0].end(), 0.f); std::fill(buf[1].begin(), buf[1].end(), 0.f); for (auto& g : grains) g.on = false; }
    void set(Role r, float v, int) override {
        switch (r) {
            case Role::Decay: size = v; break; case Role::Density: density = v; break; case Role::Pitch: pitch = v; break;
            case Role::Spread: spread = v; break; case Role::Feedback: fb = v; break; case Role::Color: revProb = v; break;
            case Role::Hold: hold = v > 0.5f; break; default: break;
        }
    }
    bool parallel() const override { return true; }
    float defaultMix() const override { return 0.5f; }
    bool hasTail() const override { return true; }
    void process(float* l, float* r, int n) override {
        const float durS = expMap(size, 0.03f, 0.5f) * sr;
        const float perSec = expMap(density, 2.f, 60.f);
        for (int i = 0; i < n; ++i) {
            if (!hold) { buf[0][(size_t)w] = l[i] + fbL * fb * 0.8f; buf[1][(size_t)w] = r[i] + fbR * fb * 0.8f; w = (w + 1) % len; }
            spawnAcc += perSec / sr;
            if (spawnAcc >= 1.f) {
                spawnAcc -= 1.f;
                for (auto& g : grains) if (!g.on) {
                    g.on = true; g.age = 0; g.dur = durS * (0.7f + 0.6f * rng.next01());
                    const float semis = pitch + (rng.next01() < spread * 0.3f ? (rng.next01() < 0.5f ? 12.f : -12.f) : 0.f);
                    g.inc = std::pow(2.f, semis / 12.f) * (rng.next01() < revProb * 0.5f ? -1.f : 1.f);
                    g.pos = (float)w - g.dur * std::max(1.f, std::fabs(g.inc)) - rng.next01() * sr * 0.3f * spread - 64.f;
                    const float p = 0.5f + (rng.next01() - 0.5f) * spread;
                    g.panL = std::cos(p * kPi * 0.5f); g.panR = std::sin(p * kPi * 0.5f);
                    break;
                }
            }
            float yl = 0.f, yr = 0.f;
            for (auto& g : grains) if (g.on) {
                const float ph = g.age / g.dur;
                const float win = std::sin(kPi * clampf(ph, 0.f, 1.f));
                float p = std::fmod(g.pos, (float)len); if (p < 0) p += (float)len;
                const int i0 = (int)p; const float fr = p - (float)i0; const int i1 = (i0 + 1) % len;
                const float sl = buf[0][(size_t)i0] + (buf[0][(size_t)i1] - buf[0][(size_t)i0]) * fr;
                const float sr2 = buf[1][(size_t)i0] + (buf[1][(size_t)i1] - buf[1][(size_t)i0]) * fr;
                yl += sl * win * g.panL; yr += sr2 * win * g.panR;
                g.pos += g.inc; g.age += 1.f; if (g.age >= g.dur) g.on = false;
            }
            fbL = sanitize(yl * 0.4f); fbR = sanitize(yr * 0.4f);
            l[i] = yl * 0.55f; r[i] = yr * 0.55f;
        }
    }
};

// ───────────────────────────── Freeze / glide: holds the note you play ─────
struct FreezeModel : Model {
    float atk = 0.3f, rel = 0.4f, tone = 0.6f, holdKnob = 0.f, glide = 0.f, modDepth = 0.f, modRate = 0.3f;
    std::vector<float> rec[2]; int recLen = 0, w = 0;
    std::vector<float> loop[2]; int loopLen = 1; float lp = 0.f, inc = 1.f, targetInc = 1.f; float gain = 0.f;
    OnsetDetector onset; PitchTracker pt; float lastHz = 220.f; OnePole tlp[2]; Lfo lfo; int captureIn = -1;
    void prepare(float sr_) override {
        Model::prepare(sr_); recLen = (int)(sr_ * 0.6f); loopLen = (int)(sr_ * 0.25f);
        for (int c = 0; c < 2; ++c) { rec[c].assign((size_t)recLen, 0.f); loop[c].assign((size_t)recLen, 0.f); }
        onset.prepare(sr_); pt.prepare(sr_);
    }
    void set(Role r, float v, int) override {
        switch (r) {
            case Role::Hold: holdKnob = v; break; case Role::Attack: atk = v; break; case Role::Release: rel = v; break; case Role::Tone: tone = v; break;
            case Role::Glide: glide = v; break; case Role::Depth: modDepth = v; break; case Role::Rate: modRate = v; break; default: break;
        }
    }
    bool parallel() const override { return true; }
    float defaultMix() const override { return 0.6f; }
    bool hasTail() const override { return true; }
    void capture() {
        loopLen = std::max(256, std::min(recLen / 2, (int)(sr * 0.22f)));
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < loopLen; ++i) loop[c][(size_t)i] = rec[c][(size_t)((w - loopLen + i + recLen) % recLen)];
        // crossfade the loop seam
        const int xf = loopLen / 6;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < xf; ++i) {
            const float a = (float)i / (float)xf;
            loop[c][(size_t)i] = loop[c][(size_t)i] * a + loop[c][(size_t)(loopLen - xf + i)] * (1.f - a);
        }
        const float hz = pt.hz(sr);
        targetInc = glide > 0.01f && lastHz > 0.f ? 1.f : 1.f;
        inc = glide > 0.01f ? clampf(lastHz / std::max(hz, 20.f), 0.5f, 2.f) : 1.f;   // glide: start at the old pitch
        lastHz = hz; lp = 0.f;
    }
    void process(float* l, float* r, int n) override {
        tlp[0].setCutoff(expMap(tone, 800.f, 16000.f), sr); tlp[1].a = tlp[0].a;
        const float aRate = 1.f / (expMap(atk, 0.005f, 2.f) * sr), rRate = 1.f / (expMap(rel, 0.02f, 4.f) * sr);
        const bool latched = holdKnob > 0.5f;
        const float glideRate = 1.f / (expMap(glide, 0.02f, 1.5f) * sr);
        for (int i = 0; i < n; ++i) {
            const float x = (l[i] + r[i]) * 0.5f;
            rec[0][(size_t)w] = l[i]; rec[1][(size_t)w] = r[i]; w = (w + 1) % recLen;
            pt.process(x, sr);
            if (onset.process(x, sr)) captureIn = (int)(sr * 0.08f);        // let the attack pass, then grab the steady part
            if (captureIn > 0 && --captureIn == 0) capture();
            const bool active = latched || holdKnob > 0.02f;
            gain += active ? std::min(aRate, 1.f - gain) : -std::min(rRate, gain);
            inc += (targetInc - inc) * glideRate * 4.f;
            const float m = 1.f + modDepth * 0.01f * lfoNext(lfo, expMap(modRate, 0.1f, 8.f), sr);
            lp += inc * m; if (lp >= (float)loopLen) lp -= (float)loopLen;
            const int i0 = (int)lp % loopLen, i1 = (i0 + 1) % loopLen; const float fr = lp - std::floor(lp);
            const float yl = loop[0][(size_t)i0] + (loop[0][(size_t)i1] - loop[0][(size_t)i0]) * fr;
            const float yr = loop[1][(size_t)i0] + (loop[1][(size_t)i1] - loop[1][(size_t)i0]) * fr;
            l[i] = tlp[0].lp(yl) * gain; r[i] = tlp[1].lp(yr) * gain;
        }
    }
};

// ───────────────────────────── Drums: kick/tom, hits, impacts, drum box, metronome ─────
struct DrumModel : Model {
    enum V { Kick, Hits, Impact, Box, Metro };
    int variant = Kick, type = 0, pattern = 0;
    float tune = 0.5f, decay = 0.55f, thr = 0.4f, driveAmt = 0.2f, click = 0.3f, sweep = 0.5f, level = 1.f, swing = 0.f, tempoKnob = 1.f;
    OnsetDetector onset; Rng rng;
    // voice state
    struct Voice { float ph = 0, f0 = 50, f1 = 200, pd = 0.02f, env = 0, dec = 0.999f, nz = 0, nzDec = 0.99f, tone = 0; int kind = 0; float t = 0; } v[4];
    Biquad bp; double clock = 0.0; int step = -1;
    void setVariant(int x) override { variant = x; }
    void prepare(float sr_) override { Model::prepare(sr_); onset.prepare(sr_); bp.set(Biquad::BP, 3000.f, 0.8f, 0, sr_); }
    void set(Role r, float x, int idx) override {
        switch (r) {
            case Role::Type: type = (int)(x * 7.99f); break;
            case Role::Pattern: if (idx == 1) pattern = (int)x; else type = (int)x; break;
            case Role::Pitch: tune = clampf(0.5f + x / 48.f, 0.f, 1.f); break; case Role::Fine: tune = clampf(0.5f + x, 0.f, 1.f); break;
            case Role::Decay: decay = x; break; case Role::Threshold: thr = x; onset.thr = x; break;
            case Role::Gain: driveAmt = x; break; case Role::Color: click = x; break; case Role::Sweep: sweep = x; break;
            case Role::Glide: swing = x; break; case Role::Rate: tempoKnob = x; break; default: break;
        }
    }
    void trigger(int slotIdx, int kind, float pitchHz, float decS, float sweepOct, float vel = 1.f) {
        Voice& o = v[slotIdx];
        o.kind = kind; o.ph = 0; o.t = 0;
        o.f0 = pitchHz; o.f1 = pitchHz * std::pow(2.f, sweepOct); o.pd = expMap(sweep, 0.003f, 0.3f);
        o.env = vel; o.dec = std::exp(-6.9f / (decS * sr));
        o.nz = click * vel; o.nzDec = std::exp(-1.f / (0.004f * sr));
    }
    float runVoice(Voice& o) {
        if (o.env < 1e-4f && o.nz < 1e-4f) return 0.f;
        const float f = o.f0 + (o.f1 - o.f0) * std::exp(-o.t / (o.pd * sr));
        o.ph += f / sr; if (o.ph > 1.f) o.ph -= 1.f;
        float s;
        switch (o.kind) {
            case 1: s = rng.nextBi() * 0.7f + std::sin(kTwoPi * o.ph) * 0.3f; break;                // snare / clap
            case 2: s = bp.process(rng.nextBi()); break;                                               // hat / click
            case 3: s = std::sin(kTwoPi * o.ph) * 0.6f + std::sin(kTwoPi * o.ph * 2.76f) * 0.4f; break; // bell / wood
            case 4: { const float saw = o.ph * 2.f - 1.f; s = saw * 0.5f + (o.ph < 0.5f ? 0.3f : -0.3f); break; }  // stab / riser
            default: s = std::sin(kTwoPi * o.ph);
        }
        s = s * o.env + rng.nextBi() * o.nz;
        o.env *= o.dec; o.nz *= o.nzDec; o.t += 1.f;
        const float g = 1.f + driveAmt * 6.f;
        return fastTanh(s * g) / std::sqrt(g) * 1.2f;
    }
    // 16-step patterns: bit masks for kick, snare, hat
    static void patternBits(int p, uint16_t& k, uint16_t& s, uint16_t& h) {
        static const uint16_t P[17][3] = {
            { 0x0101, 0x1010, 0x5555 }, { 0x0101, 0x1010, 0xFFFF }, { 0x0001, 0x0100, 0x5555 }, { 0x1111, 0x1010, 0xAAAA },
            { 0x1111, 0x1010, 0xAAAA }, { 0x2109, 0x1010, 0x5555 }, { 0x0929, 0x9010, 0xFFFF }, { 0x0909, 0x1010, 0x9999 },
            { 0x0100, 0x0100, 0x5555 }, { 0x5555, 0x1010, 0x5555 }, { 0x0121, 0x1010, 0x5555 }, { 0x0001, 0x0100, 0x1111 },
            { 0x0909, 0x4848, 0x5555 }, { 0x1111, 0x4444, 0x5555 }, { 0x0001, 0x0410, 0x1111 }, { 0x0101, 0x1010, 0x9249 }, { 0x1111, 0x0000, 0x1111 } };
        const int i = p < 0 ? 0 : (p > 16 ? 16 : p);
        k = P[i][0]; s = P[i][1]; h = P[i][2];
    }
    void process(float* l, float* r, int n) override {
        const float decS = expMap(decay, 0.08f, 3.f);
        const float base = variant == Kick ? expMap(tune, 24.5f, 98.f) * (type == 1 ? 2.f : 1.f) : expMap(tune, 60.f, 600.f);
        const double tempo = (variant == Box || variant == Metro) && tempoKnob < 0.999f ? 40.0 + tempoKnob * 210.0 : bpm;
        const double stepLen = sr * 60.0 / std::max(tempo, 20.0) / (variant == Metro ? 1.0 : 4.0);
        for (int i = 0; i < n; ++i) {
            const float x = (l[i] + r[i]) * 0.5f;
            if (variant == Kick || variant == Hits || variant == Impact) {
                if (onset.process(x, sr)) {
                    if (variant == Kick) trigger(0, 0, base, decS, sweep * 4.f * (type == 1 ? 0.5f : 1.f));
                    else if (variant == Hits) {
                        const int t = type % 8;   // Orch, Choir, Gong, Bell, Clap, Snare, Tom, Stab
                        const int kinds[8] = { 4, 4, 3, 3, 1, 1, 0, 4 };
                        trigger(0, kinds[t], base * (t == 6 ? 0.4f : 1.f), decS * (t == 2 ? 3.f : 1.f), t == 6 ? 1.f : 0.f);
                    } else {
                        const int t = type % 7;   // 808, Drop, Boom, Riser, Laser, Siren, Alarm
                        const float sw[7] = { 1.5f, -2.f, 2.5f, 3.f, -4.f, 1.f, 0.5f };
                        trigger(0, t == 0 || t == 2 ? 0 : 4, t == 0 ? 45.f : base, decS * (t == 3 ? 2.f : 1.f), sw[t]);
                    }
                }
            } else {
                clock += 1.0;
                const double sl = stepLen * ((step & 1) ? (1.0 - swing * 0.3) : (1.0 + swing * 0.3));
                if (clock >= sl || step < 0) {
                    clock = 0.0; step = (step + 1) & 15;
                    if (variant == Metro) {
                        trigger(2, 3, (step % 4 == 0) ? 1800.f : 1200.f, 0.05f, 0.f);
                    } else {
                        uint16_t k, s, h; patternBits(pattern, k, s, h);
                        if ((k >> step) & 1) trigger(0, 0, 50.f * (0.6f + tune * 0.8f), 0.35f, 2.f);
                        if ((s >> step) & 1) trigger(1, 1, 190.f, 0.18f, 0.5f);
                        if ((h >> step) & 1) trigger(2, 2, 8000.f, 0.04f + decay * 0.1f, 0.f, 0.5f);
                    }
                }
            }
            float y = 0.f; for (auto& o : v) y += runVoice(o);
            l[i] += y * 0.5f; r[i] += y * 0.5f;
        }
    }
};

// ───────────────────────────── Melody: tempo-synced chiptune arpeggiator ─────
struct ArpModel : Model {
    int scale = 0, root = 0, octave = 0, division = 1, wave = 1; float gate = 0.6f, walk = 0.5f, rest = 0.1f, tone = 0.7f, seed = 0.f, tempoKnob = 1.f;
    bool followInput = true; PitchTracker pt; EnvFollower env; Rng rng; OnePole lpf;
    double clock = 0; int stepIdx = 0, degree = 0; float ph = 0.f, freq = 440.f, amp = 0.f; int gateLeft = 0;
    void prepare(float sr_) override { Model::prepare(sr_); pt.prepare(sr_); env.set(5.f, 400.f, sr_); }
    void set(Role r, float v, int idx) override {
        switch (r) {
            case Role::Pattern:
                if (idx == 4) scale = (int)v; else if (idx == 2) { root = (int)v; followInput = v < 0.5f; } else if (idx == 5) division = (int)v;
                else if (idx == 3) wave = (int)v; else if (idx == 7) octave = (int)v - 1; break;
            case Role::Decay: gate = v; break;
            case Role::Depth: walk = v; break; case Role::Color: rest = v; break; case Role::Tone: tone = v; break;
            case Role::Rate: tempoKnob = v; break; default: break;
        }
    }
    void process(float* l, float* r, int n) override {
        static const int scales[10][7] = { { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 4, 7, 9, 12, 14 }, { 0, 3, 5, 7, 10, 12, 15 },
                                           { 0, 2, 3, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 1, 4, 5, 7, 8, 11 }, { 0, 4, 7, 12, 16, 19, 24 },
                                           { 0, 3, 7, 12, 15, 19, 24 }, { 0, 1, 2, 3, 4, 5, 6 } };
        const int sc = scale % 10;
        const double tempo = tempoKnob < 0.999f ? 40.0 + tempoKnob * 210.0 : bpm;
        const double divs[4] = { 2.0, 4.0, 3.0, 8.0 };   // 8th, 16th, triplet 8th, 32nd
        const double stepLen = sr * 60.0 / std::max(tempo, 20.0) / divs[division & 3];
        lpf.setCutoff(expMap(tone, 800.f, 14000.f), sr);
        for (int i = 0; i < n; ++i) {
            const float x = (l[i] + r[i]) * 0.5f;
            pt.process(x, sr); const float e = env.process(x);
            clock += 1.0;
            if (clock >= stepLen) {
                clock -= stepLen;
                const int moves[4] = { 1, 1, 2, -1 };
                degree += rng.next01() < walk ? (rng.next01() < 0.5f ? -1 : 2) : moves[stepIdx & 3];
                degree = (degree % 14 + 14) % 14;
                stepIdx++;
                float rootNote;
                if (followInput) rootNote = 12.f * std::log2(std::max(pt.hz(sr), 30.f) / 440.f) + 69.f;
                else rootNote = 48.f + (float)(root - 2);
                rootNote = std::round(rootNote) + 12.f * (float)(octave + 1);
                const int deg = degree % 7, oct = degree / 7;
                freq = midiHz(rootNote + (float)scales[sc][deg] + 12.f * (float)oct);
                const bool play = rng.next01() >= rest * 0.6f && (!followInput || e > 0.004f);
                gateLeft = play ? (int)(stepLen * clampf(gate, 0.05f, 1.f)) : 0;
            }
            const float target = gateLeft > 0 ? 1.f : 0.f; if (gateLeft > 0) --gateLeft;
            amp += (target - amp) * 0.01f;
            ph += freq / sr; if (ph >= 1.f) ph -= 1.f;
            float s;
            switch (wave & 3) {
                case 0: s = ph * 2.f - 1.f; break;                              // saw
                case 1: s = ph < 0.5f ? 0.6f : -0.6f; break;                     // square (NES pulse 50%)
                case 2: s = ph < 0.25f ? 0.6f : -0.6f; break;                    // pulse 25%
                default: s = (std::fabs(ph * 4.f - 2.f) - 1.f) * 0.8f;           // triangle
            }
            const float y = lpf.lp(s) * amp * 0.35f;
            l[i] += y; r[i] += y;
        }
    }
};

// ───────────────────────────── Drone: sustained chord pad ─────
struct DroneModel : Model {
    int root = 0, chord = 1, voice = 0, octave = 0; float cut = 0.5f, move = 0.3f, rate = 0.2f, spread = 0.5f, fade = 0.3f;
    float ph[6]{}; Svf f[2]; Lfo lfo; float amp = 0.f;
    void set(Role r, float v, int idx) override {
        switch (r) {
            case Role::Pattern: if (idx == 6) chord = (int)v; else if (idx == 3) voice = (int)v; else if (idx == 7) octave = (int)v - 1; else if (idx == 2) root = (int)v; break;
            case Role::Freq: case Role::Tone: cut = v; break; case Role::Depth: move = v; break; case Role::Rate: rate = v; break;
            case Role::Spread: spread = v; break; case Role::Attack: fade = v; break; default: break;
        }
    }
    void process(float* l, float* r, int n) override {
        static const int chords[9][4] = { { 0, 0, 12, 12 }, { 0, 7, 12, 19 }, { 0, 12, 24, 12 }, { 0, 5, 7, 12 }, { 0, 3, 7, 12 },
                                          { 0, 4, 7, 12 }, { 0, 3, 7, 10 }, { 0, 4, 7, 11 }, { 0, 7, 14, 21 } };
        const int c = chord % 9;
        const float base = 36.f + (float)(root % 12) + 12.f * (float)std::max(-1, std::min(2, octave));
        float hz[4]; for (int k = 0; k < 4; ++k) hz[k] = midiHz(base + (float)chords[c][k]);
        const float fadeRate = 1.f / (expMap(fade, 0.05f, 6.f) * sr);
        for (int i = 0; i < n; ++i) {
            amp = std::min(1.f, amp + fadeRate);
            const float lf = lfoNext(lfo, expMap(rate, 0.02f, 2.f), sr);
            if ((i & 31) == 0) { const float fc = expMap(clampf(cut + move * lf * 0.25f, 0.f, 1.f), 120.f, 9000.f); f[0].set(fc, 0.9f, sr); f[1].set(fc * 1.02f, 0.9f, sr); }
            float yl = 0.f, yr = 0.f;
            for (int k = 0; k < 4; ++k) {
                const float det = 1.f + (k & 1 ? 0.003f : -0.003f) * (1.f + spread);
                ph[k] += hz[k] * det / sr; if (ph[k] >= 1.f) ph[k] -= 1.f;
                const float s = (voice % 4) == 0 ? ph[k] * 2.f - 1.f : ((voice % 4) == 1 ? (ph[k] < 0.5f ? 0.8f : -0.8f) : ((voice % 4) == 2 ? std::sin(kTwoPi * ph[k]) : std::sin(kTwoPi * ph[k]) * 0.6f + std::sin(kTwoPi * ph[k] * 2.f) * 0.3f));
                const float pan = 0.5f + ((float)k / 3.f - 0.5f) * spread;
                yl += s * (1.f - pan); yr += s * pan;
            }
            f[0].process(yl); f[1].process(yr);
            l[i] += f[0].lp * amp * 0.12f; r[i] += f[1].lp * amp * 0.12f;
        }
    }
};

// ───────────────────────────── Pluck: Karplus-Strong string played by your notes ─────
struct PluckModel : Model {
    float decay = 0.5f, tone = 0.6f, pick = 0.5f, dry = 1.f; int octave = 0;
    OnsetDetector onset; PitchTracker pt; Rng rng;
    std::vector<float> line; int len = 100, pos = 0; float last = 0.f; int wait = -1;
    void prepare(float sr_) override { Model::prepare(sr_); onset.prepare(sr_); pt.prepare(sr_); line.assign((size_t)(sr_ / 25.f), 0.f); }
    void set(Role r, float v, int) override {
        switch (r) {
            case Role::Decay: decay = v; break; case Role::Tone: tone = v; break; case Role::Color: pick = v; break;
            case Role::Pitch: octave = (int)std::round(v / 12.f); break; case Role::Threshold: onset.thr = v; break; default: break;
        }
    }
    void process(float* l, float* r, int n) override {
        const float fb = 0.990f + decay * 0.0095f, damp = 0.15f + (1.f - tone) * 0.7f;
        for (int i = 0; i < n; ++i) {
            const float x = (l[i] + r[i]) * 0.5f;
            pt.process(x, sr);
            if (onset.process(x, sr)) wait = (int)(sr * 0.03f);        // wait for the pitch tracker to settle
            if (wait > 0 && --wait == 0) {
                const float hz = pt.hz(sr) * std::pow(2.f, (float)octave);
                len = std::max(8, std::min((int)line.size() - 1, (int)(sr / std::max(hz, 25.f))));
                float lp = 0.f;
                for (int k = 0; k < len; ++k) { const float nz = rng.nextBi(); lp += (nz - lp) * (0.2f + pick * 0.8f); line[(size_t)k] = lp; }
                pos = 0;
            }
            const float y = line[(size_t)pos];
            const int nx = (pos + 1) % len;
            const float avg = (y * (1.f - damp) + line[(size_t)nx] * damp);
            line[(size_t)pos] = sanitize(avg * fb);
            pos = nx;
            l[i] += y * 0.45f; r[i] += y * 0.45f;
        }
    }
};

}  // namespace mv
