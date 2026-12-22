// Multiverse engine test: runs every built-in effect, checks output sanity, imports ZDL/ZD2 files.
// Build: g++ -std=c++17 -O2 -I../Source/dsp engine_test.cpp -o engine_test
// Run:   ./engine_test [file.ZDL|file.ZD2 ...]
#include <cstdio>
#include <map>
#include "Engine.h"
#include "Patches.h"

using namespace mv;

static void makeSignal(std::vector<float>& l, std::vector<float>& r, float sr) {
    Rng rng; float ph = 0.f;
    const float notes[4] = { 110.f, 146.83f, 164.81f, 220.f };
    for (size_t i = 0; i < l.size(); ++i) {
        const float t = (float)i / sr;
        const int beat = (int)(t * 4.f);
        const float bt = t * 4.f - (float)beat;
        const float env = std::exp(-bt * 6.f);
        ph += notes[beat % 4] / sr; if (ph > 1.f) ph -= 1.f;
        const float saw = (ph * 2.f - 1.f) * env * 0.4f;
        const float kick = (beat % 2 == 0) ? std::sin(kTwoPi * 55.f * bt * (1.f + 2.f * std::exp(-bt * 30.f))) * std::exp(-bt * 10.f) * 0.5f : 0.f;
        const float hat = rng.nextBi() * std::exp(-bt * 60.f) * 0.1f;
        l[i] = saw + kick + hat; r[i] = saw + kick - hat;
    }
}

static void writeWav(const char* path, const std::vector<float>& l, const std::vector<float>& r, int sr) {
    FILE* f = std::fopen(path, "wb"); if (!f) return;
    const uint32_t n = (uint32_t)l.size(), dataBytes = n * 4;
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); }; auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + dataBytes); std::fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(1); w16(2); w32((uint32_t)sr); w32((uint32_t)sr * 4); w16(4); w16(16);
    std::fwrite("data", 1, 4, f); w32(dataBytes);
    for (uint32_t i = 0; i < n; ++i) { int16_t a = (int16_t)(clampf(l[i], -1, 1) * 32767), b = (int16_t)(clampf(r[i], -1, 1) * 32767); std::fwrite(&a, 2, 1, f); std::fwrite(&b, 2, 1, f); }
    std::fclose(f);
}

int main(int argc, char** argv) {
    const float sr = 48000.f; const int block = 256; const int len = (int)(sr * 2.f);
    std::vector<float> inL((size_t)len), inR((size_t)len);
    makeSignal(inL, inR, sr);
    double inRms = 0; for (int i = 0; i < len; ++i) inRms += inL[(size_t)i] * inL[(size_t)i]; inRms = std::sqrt(inRms / len);

    Engine eng; eng.prepare(sr, block);
    std::map<int, int> modelCount;
    int bad = 0, silent = 0, loud = 0;
    for (int e = 1; e < (int)eng.library.effects.size(); ++e) {
        const EffectDef& d = eng.library.effects[(size_t)e];
        modelCount[(int)d.model]++;
        eng.setSlotEffect(0, e);
        std::vector<float> l = inL, r = inR;
        for (int off = 0; off < len; off += block) eng.process(l.data() + off, r.data() + off, std::min(block, len - off));
        double rms = 0, peak = 0; bool nan = false;
        for (int i = 0; i < len; ++i) { const float x = l[(size_t)i]; if (!(x == x)) nan = true; rms += x * x; peak = std::max(peak, (double)std::fabs(x)); }
        rms = std::sqrt(rms / len);
        const double db = 20 * std::log10(rms / inRms + 1e-9);
        const bool isPass = d.model == ModelId::Pass;
        if (nan || peak > 8.0) { ++bad; std::printf("BAD   %-4s %-12s model=%d peak=%.2f nan=%d\n", d.cat.c_str(), d.name.c_str(), (int)d.model, peak, nan); }
        else if (db < -24 && !isPass) { ++silent; std::printf("QUIET %-4s %-12s model=%d  %.1f dB\n", d.cat.c_str(), d.name.c_str(), (int)d.model, db); }
        else if (db > 12) { ++loud; std::printf("LOUD  %-4s %-12s model=%d  %.1f dB\n", d.cat.c_str(), d.name.c_str(), (int)d.model, db); }
        const char* demos[] = { "AnalogDly", "Hall", "PitchSHFT", "SeqFLTR", "Z-Syn", "Mangle", "ShimmerRv", "BitCrush", "Phaser", "MS", "GreatMuff", "Slicer" };
        for (auto* dn : demos) if (d.name == dn) { std::string p = "demo_" + d.name + ".wav"; writeWav(p.c_str(), l, r, (int)sr); }
    }
    std::printf("\n%zu effects run: %d bad, %d quiet, %d loud\nModels used:", eng.library.effects.size() - 1, bad, silent, loud);
    for (auto& kv : modelCount) std::printf(" %d:%d", kv.first, kv.second);
    std::printf("\n");

    // Factory patches: every effect key and knob name must resolve
    int patchErr = 0;
    for (int pi = 0; pi < kNumFactoryPatches; ++pi)
        for (int s = 0; s < 6; ++s) {
            const char* key = kFactoryPatches[pi].slots[s].key;
            const int idx = eng.library.find(key);
            if (idx == 0 && std::string(key) != "---:Empty") { ++patchErr; std::printf("PATCH %s: missing effect %s\n", kFactoryPatches[pi].name, key); continue; }
            const EffectDef* d = eng.library.get(idx);
            for (auto& kv : parseKnobs(kFactoryPatches[pi].slots[s].knobs)) {
                bool found = false;
                for (auto& p : d->params) if (normName(p.name) == normName(kv.first)) { found = true; if (kv.second > p.max) { ++patchErr; std::printf("PATCH %s: %s %s=%d > max %d\n", kFactoryPatches[pi].name, key, kv.first.c_str(), kv.second, p.max); } }
                if (!found) { ++patchErr; std::printf("PATCH %s: %s has no knob %s\n", kFactoryPatches[pi].name, key, kv.first.c_str()); }
            }
        }
    std::printf("Factory patches: %d problems\n", patchErr);

    // Full 6-slot chain with tempo sync
    const char* chain[6] = { "DYN:OptComp", "DRV:GreatMuff", "MOD:Phaser", "DLY:AnalogDly", "REV:Hall", "DLY:Mangle" };
    for (int s = 0; s < 6; ++s) eng.setSlotEffect(s, eng.library.find(chain[s]));
    std::vector<float> l = inL, r = inR;
    for (int off = 0; off < len; off += block) eng.process(l.data() + off, r.data() + off, std::min(block, len - off));
    writeWav("demo_chain.wav", l, r, (int)sr);

    // Imports
    int ok = 0, fail = 0;
    for (int a = 1; a < argc; ++a) {
        const int idx = eng.library.importFile(argv[a]);
        if (idx >= 0) ++ok; else { ++fail; if (fail < 8) std::printf("import failed: %s\n", argv[a]); }
    }
    if (argc > 1) std::printf("Imported %d / %d files (%d failed); library now %zu\n", ok, argc - 1, fail, eng.library.effects.size());
    return bad ? 1 : 0;
}
