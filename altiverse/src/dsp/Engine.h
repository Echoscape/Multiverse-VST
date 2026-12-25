// Multiverse by ECHOSCAPE — 6-slot multi-stomp chain.
#pragma once
#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include "Library.h"
#include "BuiltinLibrary.h"

namespace mv {

constexpr int kNumSlots = 6;
constexpr int kKnobsPerSlot = 12;  // MS-70CDR shows 9 knobs over 3 pages; MS Plus effects have up to 12 (4 pages)

// Zoom delay-time values above 4000 are tempo divisions. Beats per division (quarter note = 1).
inline float zoomNoteBeats(int idx) {
    static const float t[22] = { 0.125f, 0.1667f, 0.1875f, 0.25f, 0.3333f, 0.375f, 0.5f, 0.6667f, 0.75f, 1.f, 1.3333f,
                                 1.5f, 2.f, 2.6667f, 3.f, 4.f, 5.f, 6.f, 7.f, 8.f, 12.f, 16.f };
    return t[std::clamp(idx, 0, 21)];
}

inline float convertKnob(const ParamDef& p, int raw, double bpm) {
    const float v = p.max > 0 ? clampf((float)raw / (float)p.max, 0.f, 1.f) : 0.f;
    switch (p.role) {
        case Role::Time:
            if (p.max >= 1000) {  // e.g. max 4022 = 4000 ms + note values, max 2014 = 2000 ms + note values
                const int syncStart = (p.max / 1000) * 1000;
                return raw < syncStart ? (float)raw + 1.f : zoomNoteBeats(raw - syncStart) * 60000.f / (float)std::max(bpm, 20.0);
            }
            if (p.max > 100) return (float)raw + 1.f;
            return expMap(v, 10.f, 2000.f);
        case Role::Pitch:
            if (p.max == 25) return raw <= 24 ? (float)raw - 12.f : 24.f;  // Zoom: -12..+12, then +24
            if (p.max <= 1) return v * 12.f;
            if (p.max > 48) return std::round((v * 2.f - 1.f) * 12.f);
            return clampf((float)raw - p.max * 0.5f, -24.f, 24.f);
        case Role::Fine: return (v * 2.f - 1.f) * 0.5f;
        case Role::Pattern: return (float)raw;   // selector index for the 2026-12 models
        default: return v;
    }
}

struct Slot {
    const EffectDef* def = nullptr;
    std::unique_ptr<Model> model;
    std::array<int, 16> raw{};
    std::array<int, 16> applied{};
    bool on = true;
    float level = 1.f, mix = 1.f, dryG = 1.f, wetG = 1.f, fade = 1.f;
    bool hasMix = false, hasDryWet = false, hasWet = false, tailOn = false;
    std::vector<float> dl, dr;
    float sr = 48000.f;

    void prepareBuffers(float sampleRate, int maxBlock) { sr = sampleRate; dl.assign((size_t)maxBlock, 0.f); dr.assign((size_t)maxBlock, 0.f); }

    // Builds the model for an effect. Allocates — call off the audio thread, then swap in.
    static std::unique_ptr<Model> build(const EffectDef* e, float sampleRate, double bpm) {
        auto m = createModel(e ? e->model : ModelId::Pass);
        m->bpm = bpm;
        m->setVariant(e ? e->variant : 0);
        m->prepare(sampleRate);
        m->setVariant(e ? e->variant : 0);
        if (e) for (auto& p : e->params) if (p.role == Role::BandGain) m->setBandFreq(p.roleIndex, p.bandFreq);
        return m;
    }

    void install(const EffectDef* e, std::unique_ptr<Model>& m) {  // audio-thread swap (no alloc)
        def = e; std::swap(model, m);
        hasMix = hasDryWet = hasWet = tailOn = false; level = 1.f; dryG = wetG = 1.f;
        mix = model ? model->defaultMix() : 1.f;
        if (def) {
            for (size_t i = 0; i < def->params.size() && i < raw.size(); ++i) {
                raw[i] = def->params[i].def; applied[i] = -1;
                if (def->params[i].role == Role::Mix) hasMix = true;
                if (def->params[i].role == Role::DryLevel || def->params[i].role == Role::WetLevel) hasDryWet = true;
                if (def->params[i].role == Role::WetLevel) hasWet = true;
            }
        }
        applyAll(model ? model->bpm : 120.0, true);
    }

    void setRaw(int idx, int value) { if (idx >= 0 && idx < (int)raw.size()) raw[(size_t)idx] = value; }

    void applyAll(double bpm, bool force = false) {
        if (!def || !model) return;
        model->bpm = bpm;
        float wetSum = 0.f; bool wetSeen = false;
        for (size_t i = 0; i < def->params.size() && i < raw.size(); ++i) {
            const ParamDef& p = def->params[i];
            const int rv = std::clamp(raw[i], 0, p.max);
            if (p.role == Role::WetLevel) { wetSum += (float)rv / (float)std::max(1, p.max); wetSeen = true; }
            if (!force && rv == applied[i] && p.role != Role::Time) continue;
            applied[i] = rv;
            const float v = convertKnob(p, rv, bpm);
            switch (p.role) {
                case Role::Level: level = p.max > 100 ? (float)rv / 100.f : (float)rv / 80.f; break;
                case Role::Mix: mix = v; break;
                case Role::Tail: tailOn = rv > 0; break;
                case Role::DryLevel: dryG = v; if (p.max == 1 && !hasWet) dryG = rv ? 1.f : 0.f; break;
                case Role::WetLevel: break;
                default: model->set(p.role, v, p.roleIndex); break;
            }
        }
        if (wetSeen) wetG = std::min(1.5f, wetSum);
    }

    void process(float* l, float* r, int n) {
        if (!model) return;
        const float target = on ? 1.f : 0.f;
        const bool tailing = !on && tailOn && model->hasTail();
        if (!on && fade <= 0.f && !tailing) return;
        const bool par = model->parallel();
        std::copy(l, l + n, dl.begin()); std::copy(r, r + n, dr.begin());
        if (tailing && fade <= 0.f) {  // effect off but let delays/reverbs ring out
            std::fill(l, l + n, 0.f); std::fill(r, r + n, 0.f);
            model->process(l, r, n);
            for (int i = 0; i < n; ++i) { l[i] = dl[(size_t)i] + l[i] * (hasWet ? wetG : mix) * level; r[i] = dr[(size_t)i] + r[i] * (hasWet ? wetG : mix) * level; }
            return;
        }
        model->process(l, r, n);
        const float step = 1.f / (0.01f * sr);
        for (int i = 0; i < n; ++i) {
            fade += fade < target ? step : (fade > target ? -step : 0.f);
            fade = clampf(fade, 0.f, 1.f);
            const float xl = dl[(size_t)i], xr = dr[(size_t)i];
            float yl, yr;
            if (hasDryWet) { const float wg = hasWet ? wetG : (hasMix ? mix : 1.f); yl = xl * dryG + l[i] * wg; yr = xr * dryG + r[i] * wg; }
            else if (par || hasMix) { yl = xl * (1.f - mix) + l[i] * mix; yr = xr * (1.f - mix) + r[i] * mix; }
            else { yl = l[i]; yr = r[i]; }
            yl = sanitize(yl * level); yr = sanitize(yr * level);
            l[i] = xl + (yl - xl) * fade; r[i] = xr + (yr - xr) * fade;
        }
    }
};

constexpr int kMaxImports = 4096;

inline bool sameLayout(const EffectDef& a, const EffectDef& b) {
    if (a.key() != b.key() || a.params.size() != b.params.size()) return false;
    for (size_t i = 0; i < a.params.size(); ++i) if (a.params[i].name != b.params[i].name || a.params[i].max != b.params[i].max) return false;
    return true;
}

class Library {
public:
    std::vector<EffectDef> effects;
    void loadBuiltins() {
        effects.clear();
        effects.reserve(kBuiltinCount + kMaxImports + 1);
        EffectDef none; none.name = "Empty"; none.cat = "---"; none.origin = "Multiverse"; none.model = ModelId::Pass;
        effects.push_back(none);
        for (int i = 0; i < kBuiltinCount; ++i) {
            const BuiltinEffect& b = kBuiltins[i];
            EffectDef e; e.name = b.name; e.cat = b.cat; e.origin = b.origin; e.tail = b.tail; e.bass = b.bass;
            for (int k = 0; k < b.numParams; ++k) { ParamDef p; p.name = b.params[k].name; p.max = b.params[k].max; p.def = b.params[k].def; p.help = b.params[k].help; e.params.push_back(p); }
            Mapper::classify(e);
            effects.push_back(std::move(e));
        }
    }
    // Adds (or replaces, for an "update") an effect from a user's ZDL/ZD2. Returns its index or -1.
    int importFile(const std::string& path) {
        EffectDef e;
        if (!ZoomFile::load(path, e)) return -1;
        // Already known with the same knobs (built-in or imported): reuse it. A changed layout
        // (a firmware update that adds/changes knobs) is added alongside, tagged with its file name.
        for (size_t i = 0; i < effects.size(); ++i) if (sameLayout(effects[i], e)) return (int)i;
        if (effects.size() >= effects.capacity()) return -1;  // keep element addresses stable for the audio thread
        effects.push_back(std::move(e));
        return (int)effects.size() - 1;
    }
    int find(const std::string& key) const { for (size_t i = 0; i < effects.size(); ++i) if (effects[i].key() == key) return (int)i; return 0; }
    const EffectDef* get(int i) const { return (i >= 0 && i < (int)effects.size()) ? &effects[(size_t)i] : &effects[0]; }
};

class Engine {
public:
    Library library;
    std::array<Slot, kNumSlots> slots;
    std::array<int, kNumSlots> slotEffect{};
    double bpm = 120.0;
    float sr = 48000.f; int maxBlock = 512;
    std::mutex swapMutex;
    std::array<std::unique_ptr<Model>, kNumSlots> pending, graveyard;
    std::array<const EffectDef*, kNumSlots> pendingDef{};
    std::array<std::atomic<bool>, kNumSlots> hasPending{};

    Engine() { library.loadBuiltins(); for (auto& h : hasPending) h = false; }

    void prepare(float sampleRate, int block) {
        std::lock_guard<std::mutex> lk(swapMutex);
        sr = sampleRate; maxBlock = std::max(block, 32);
        for (int s = 0; s < kNumSlots; ++s) {
            slots[(size_t)s].prepareBuffers(sr, maxBlock);
            const EffectDef* d = library.get(slotEffect[(size_t)s]);
            auto m = Slot::build(d, sr, bpm);
            std::array<int, 16> keep = slots[(size_t)s].raw; const bool same = slots[(size_t)s].def == d;
            slots[(size_t)s].install(d, m);
            if (same) { slots[(size_t)s].raw = keep; slots[(size_t)s].applyAll(bpm, true); }
        }
    }

    // Message thread: build the new model, hand it to the audio thread.
    void setSlotEffect(int s, int effectIndex) {
        if (s < 0 || s >= kNumSlots) return;
        const EffectDef* d = library.get(effectIndex);
        auto m = Slot::build(d, sr, bpm);
        std::lock_guard<std::mutex> lk(swapMutex);
        slotEffect[(size_t)s] = effectIndex;
        graveyard[(size_t)s].reset();
        pending[(size_t)s] = std::move(m); pendingDef[(size_t)s] = d; hasPending[(size_t)s] = true;
    }

    void process(float* l, float* r, int n) {
        {
            std::unique_lock<std::mutex> lk(swapMutex, std::try_to_lock);
            if (lk.owns_lock())
                for (int s = 0; s < kNumSlots; ++s)
                    if (hasPending[(size_t)s]) {
                        slots[(size_t)s].install(pendingDef[(size_t)s], pending[(size_t)s]);
                        graveyard[(size_t)s] = std::move(pending[(size_t)s]);  // old model, freed later off-thread
                        hasPending[(size_t)s] = false;
                    }
        }
        for (int off = 0; off < n; off += maxBlock) {
            const int len = std::min(maxBlock, n - off);
            for (auto& s : slots) { s.applyAll(bpm); s.process(l + off, r + off, len); }
        }
    }
};

}  // namespace mv
