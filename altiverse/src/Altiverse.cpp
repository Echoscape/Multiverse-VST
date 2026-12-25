// Altiverse by ECHOSCAPE: the Multiverse pedalboard rebuilt for the MPC Plugin Builder SDK.
//
// Six pedal slots, each running one of 834 Zoom-style effects voiced by Multiverse's 31 DSP models
// (src/dsp, shared with Multiverse unchanged). The touch UI is a code-drawn skin (skin/build_skins.py)
// instead of Multiverse's JUCE editor, so it loads on standalone MPCs.
//
//   PERFORM   six neon stompboxes: effect name, three knobs, footswitch, tap to edit
//   EDIT      the focused pedal: category, effect browser and all twelve knobs
//   MASTER / PEDAL 1-6   generated knob pages (every parameter, Q-Link friendly)
//
// Threads: parameters are the truth. process() turns parameter changes into parameter changes only
// (patches, the browser, the focus knobs); a worker thread builds effect models when a slot's Effect
// parameter changes and hands them to the audio thread through mv::Engine (lock-free on that side).
// Files (imported .ZDL/.ZD2 effects and Zoom patches) are read once, when the plugin loads.
//
// SPDX-License-Identifier: MIT

#include "mpc_plugin.h"
#include "mpc_resources.h"

#include "dsp/Engine.h"
#include "dsp/Patches.h"
#include "dsp/ZoomPatch.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <dirent.h>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>

using namespace mv;

namespace
{
constexpr int kSlots = kNumSlots;            // 6
constexpr int kKnobs = kKnobsPerSlot;        // 12
constexpr int kMaxImportsSdk = 256;          // effects read from the user's .ZDL/.ZD2 files
constexpr int kMaxFx = kBuiltinCount + kMaxImportsSdk;   // Effect parameter range (fixed, so projects stay valid)
constexpr int kMaxZoomPatches = 999;
constexpr int kMaxPick = 511;
constexpr int kNamedKnobs = 3;               // knob names shown on each PERFORM pedal

// category order = pedal colours in the skin (index 0 is the empty slot)
const char* const kCats[] = { "---", "DYN", "FLT", "DRV", "AMP", "CAB", "MOD", "SFX", "DLY", "REV", "PDL", "EQ", "OTHER" };
constexpr int kNumCats = (int) (sizeof (kCats) / sizeof (kCats[0]));
const char* const kCatNames[] = { "Empty", "Dynamics", "Filter", "Drive", "Amp", "Cabinet", "Modulation", "SFX", "Delay",
                                  "Reverb", "Pedal", "EQ", "Other" };

int catIndex (const std::string& c)
{
    for (int i = 0; i < kNumCats - 1; ++i) if (c == kCats[i]) return i;
    return kNumCats - 1;
}

bool isDir (const std::string& p) { struct stat st; return stat (p.c_str(), &st) == 0 && S_ISDIR (st.st_mode); }

void listFiles (const std::string& dir, std::vector<std::string>& out, int depth = 0)
{
    if (depth > 6) return;
    DIR* d = opendir (dir.c_str());
    if (! d) return;
    std::vector<std::string> names;
    while (dirent* e = readdir (d)) { const std::string n = e->d_name; if (n != "." && n != ".." && n[0] != '.') names.push_back (n); }
    closedir (d);
    std::sort (names.begin(), names.end());
    for (auto& n : names)
    {
        const std::string p = dir + "/" + n;
        if (isDir (p)) listFiles (p, out, depth + 1); else out.push_back (p);
    }
}

std::string lowerExt (const std::string& p)
{
    const size_t dot = p.find_last_of ('.');
    std::string e = dot == std::string::npos ? std::string() : p.substr (dot + 1);
    for (auto& c : e) c = (char) std::tolower ((unsigned char) c);
    return e;
}

std::string stemOf (const std::string& p)
{
    size_t s = p.find_last_of ('/'); s = s == std::string::npos ? 0 : s + 1;
    const size_t dot = p.find_last_of ('.');
    return p.substr (s, dot == std::string::npos || dot < s ? std::string::npos : dot - s);
}

// A patch precomputed so process() only sets parameters.
struct PatchPlan
{
    std::string name;
    int fx[kSlots] = {};
    bool on[kSlots] = {};
    float knob[kSlots][kKnobs] = {};          // normalised 0..1
};
} // namespace

class Altiverse : public mpc::Plugin
{
public:
    // parameter indices
    enum
    {
        kPatch, kZoomPatch, kInput, kOutput, kFocusSlot, kFocusCat, kFocusPick,
        kFocusK1,                                            // 12 focus knobs
        kSlot1 = kFocusK1 + kKnobs,                          // per slot: On, Effect, K1..K12
        kSlotStride = 2 + kKnobs,
        kDisplay = kSlot1 + kSlots * kSlotStride,            // display-only parameters start here
        kSlotCat1 = kDisplay,                                // per slot: category (pedal colour)
        kSlotName1 = kSlotCat1 + kSlots,                     // per slot: names of knobs 1-3
        kFocusName1 = kSlotName1 + kSlots * kNamedKnobs,     // focus knob names
        kNumParamsTotal = kFocusName1 + kKnobs
    };
    static int onIdx (int s) { return kSlot1 + s * kSlotStride; }
    static int fxIdx (int s) { return kSlot1 + s * kSlotStride + 1; }
    static int knobIdx (int s, int k) { return kSlot1 + s * kSlotStride + 2 + k; }

    Altiverse() : mpc::Plugin (makeInfo())
    {
        // ---- the library: built-ins, then the user's own .ZDL / .ZD2 effects
        importUserEffects();
        catList.assign (kNumCats, {});
        for (int i = 0; i < (int) engine.library.effects.size(); ++i)
            catList[(size_t) catIndex (engine.library.effects[(size_t) i].cat)].push_back (i);
        buildPatchPlans();

        std::vector<std::string> patchNames;
        for (auto& p : factory) patchNames.push_back (p.name);
        std::vector<std::string> cats (kCatNames, kCatNames + kNumCats);
        std::vector<std::string> pedals;
        for (int s = 0; s < kSlots; ++s) pedals.push_back ("Pedal " + std::to_string (s + 1));

        addParam (mpc::choiceParam ("patch", "Patch", patchNames, 0));
        addParam (mpc::intParam ("zoom_patch", "Zoom Patch", 0, kMaxZoomPatches, 0));
        addParam (mpc::floatParam ("in_gain", "Input", -24.0f, 12.0f, 0.0f, "dB", 1));
        addParam (mpc::floatParam ("out_gain", "Output", -24.0f, 12.0f, 0.0f, "dB", 1));
        addParam (mpc::choiceParam ("focus_slot", "Edit Pedal", pedals, 0));
        addParam (mpc::choiceParam ("focus_cat", "Category", cats, 0));
        addParam (mpc::intParam ("focus_pick", "Browse", 0, kMaxPick, 0));
        for (int k = 0; k < kKnobs; ++k)
            addParam (mpc::floatParam (("focus_k" + std::to_string (k + 1)).c_str(), ("Edit Knob " + std::to_string (k + 1)).c_str(), 0.0f, 1.0f, 0.5f));
        for (int s = 0; s < kSlots; ++s)
        {
            const std::string n = "P" + std::to_string (s + 1);
            addParam (mpc::boolParam (("p" + std::to_string (s + 1) + "_on").c_str(), (n + " On").c_str(), true));
            addParam (mpc::intParam (("p" + std::to_string (s + 1) + "_fx").c_str(), (n + " Effect").c_str(), 0, kMaxFx, 0));
            for (int k = 0; k < kKnobs; ++k)
                addParam (mpc::floatParam (("p" + std::to_string (s + 1) + "_k" + std::to_string (k + 1)).c_str(),
                                           (n + " Knob " + std::to_string (k + 1)).c_str(), 0.0f, 1.0f, 0.5f));
        }
        auto display = [&] (mpc::Param p) { p.automatable = false; addParam (p); };
        for (int s = 0; s < kSlots; ++s)
            display (mpc::choiceParam (("p" + std::to_string (s + 1) + "_cat").c_str(), ("P" + std::to_string (s + 1) + " Category").c_str(), cats, 0));
        for (int s = 0; s < kSlots; ++s)
            for (int k = 0; k < kNamedKnobs; ++k)
                display (mpc::intParam (("p" + std::to_string (s + 1) + "_n" + std::to_string (k + 1)).c_str(),
                                        ("P" + std::to_string (s + 1) + " Knob " + std::to_string (k + 1) + " Name").c_str(), 0, kMaxFx, 0));
        for (int k = 0; k < kKnobs; ++k)
            display (mpc::intParam (("focus_n" + std::to_string (k + 1)).c_str(), ("Edit Knob " + std::to_string (k + 1) + " Name").c_str(),
                                    0, kSlots * (kMaxFx + 1), 0));

        applyPatch (factory[0]);          // the first factory patch
        syncFocusFromSlot (0);
        refreshDisplays (true);
        for (int s = 0; s < kSlots; ++s) engine.slotEffect[(size_t) s] = getInt (fxIdx (s));
        resync = true;
        worker = std::thread ([this] { workerLoop(); });
    }

    ~Altiverse() override
    {
        quit.store (true);
        if (worker.joinable()) worker.join();
    }

    void prepare (double sampleRate, int maxBlock) override
    {
        for (int s = 0; s < kSlots; ++s) engine.slotEffect[(size_t) s] = clampFx (getInt (fxIdx (s)));
        engine.prepare ((float) sampleRate, std::max (maxBlock, 32));
        bufL.assign ((size_t) std::max (maxBlock, 32) * 2, 0.0f);
        bufR.assign (bufL.size(), 0.0f);
    }

    void reset() override { resync = true; }      // after a project/state load: adopt the parameters as they are

    // ------------------------------------------------------------------ audio
    void process (mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 2) return;
        if ((size_t) n > bufL.size()) { passThrough (ctx); return; }   // never allocate here

        handleParameterLogic();

        const auto& t = ctx.transport;
        engine.bpm = (t.valid && t.tempoValid) ? mpc::clamp (t.bpm, 20.0, 400.0) : 120.0;
        for (int s = 0; s < kSlots; ++s)
        {
            Slot& slot = engine.slots[(size_t) s];
            slot.on = getBool (onIdx (s));
            if (const EffectDef* d = slot.def)
                for (int k = 0; k < kKnobs && k < (int) d->params.size(); ++k)
                    slot.setRaw (k, (int) std::lround (get (knobIdx (s, k)) * (float) d->params[(size_t) k].max));
            wantFx[(size_t) s].store (clampFx (getInt (fxIdx (s))), std::memory_order_relaxed);
        }

        const float gi = std::pow (10.0f, get (kInput) / 20.0f), go = std::pow (10.0f, get (kOutput) / 20.0f);
        const float* inL = ctx.numInputs > 0 && ctx.inputs ? ctx.inputs[0] : nullptr;
        const float* inR = ctx.numInputs > 1 && ctx.inputs ? ctx.inputs[1] : inL;
        for (int i = 0; i < n; ++i)
        {
            bufL[(size_t) i] = (inL ? inL[i] : 0.0f) * gi;
            bufR[(size_t) i] = (inR ? inR[i] : 0.0f) * gi;
        }
        engine.process (bufL.data(), bufR.data(), n);
        for (int i = 0; i < n; ++i)
        {
            ctx.outputs[0][i] = mpc::clamp (bufL[(size_t) i] * go, -4.0f, 4.0f);
            ctx.outputs[1][i] = mpc::clamp (bufR[(size_t) i] * go, -4.0f, 4.0f);
        }
    }

    // ------------------------------------------------------------------ text
    bool formatValue (int index, float plain, std::string& out) override
    {
        const int v = (int) std::lround (plain);
        if (index == kPatch) { out = v >= 0 && v < (int) factory.size() ? factory[(size_t) v].name : std::string ("-"); return true; }
        if (index == kZoomPatch)
        {
            if (v <= 0) { out = zoom.empty() ? std::string ("No Zoom patches") : std::string ("-"); return true; }
            out = v <= (int) zoom.size() ? zoom[(size_t) v - 1].name : std::string ("-");
            return true;
        }
        if (index == kFocusPick)
        {
            const auto& list = catList[(size_t) mpc::clamp (getInt (kFocusCat), 0, kNumCats - 1)];
            out = list.empty() ? std::string ("-") : effectName (list[(size_t) (v % (int) list.size())]);
            return true;
        }
        for (int s = 0; s < kSlots; ++s)
        {
            if (index == fxIdx (s)) { out = effectName (clampFx (v)); return true; }
            for (int k = 0; k < kKnobs; ++k)
                if (index == knobIdx (s, k)) { out = knobText (getInt (fxIdx (s)), k, plain); return true; }
        }
        if (index >= kFocusK1 && index < kFocusK1 + kKnobs)
        {
            const int s = mpc::clamp (getInt (kFocusSlot), 0, kSlots - 1);
            out = knobText (getInt (fxIdx (s)), index - kFocusK1, plain);
            return true;
        }
        if (index >= kSlotName1 && index < kSlotName1 + kSlots * kNamedKnobs)
        {
            out = knobName (clampFx (v), (index - kSlotName1) % kNamedKnobs);
            return true;
        }
        if (index >= kFocusName1 && index < kFocusName1 + kKnobs)
        {
            out = knobName (clampFx (v % (kMaxFx + 1)), index - kFocusName1);
            return true;
        }
        return false;
    }

    // Slot effects are saved by name too, so a project still finds them if the import folder changes.
    void saveExtraState (std::vector<uint8_t>& out) override
    {
        out.clear();
        out.insert (out.end(), { 'A', 'L', 'V', '1' });
        for (int s = 0; s < kSlots; ++s)
        {
            const std::string key = engine.library.get (clampFx (getInt (fxIdx (s))))->key();
            out.push_back ((uint8_t) std::min<size_t> (key.size(), 255));
            out.insert (out.end(), key.begin(), key.begin() + (long) std::min<size_t> (key.size(), 255));
        }
    }

    void loadExtraState (const uint8_t* data, size_t size) override
    {
        if (size < 4 || std::memcmp (data, "ALV1", 4) != 0) return;
        size_t p = 4;
        for (int s = 0; s < kSlots && p < size; ++s)
        {
            const size_t len = data[p++];
            if (p + len > size) break;
            const std::string key ((const char*) data + p, len);
            p += len;
            const int now = clampFx (getInt (fxIdx (s)));
            if (engine.library.get (now)->key() == key) continue;
            for (int i = 0; i < (int) engine.library.effects.size(); ++i)
                if (engine.library.effects[(size_t) i].key() == key) { set (fxIdx (s), (float) i); break; }
        }
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name = "Altiverse";
        info.vendor = "ECHOSCAPE";
        info.uniqueId = MPC_FOURCC ('E', 'A', 'l', 'v');
        info.version = 1000;
        info.isInstrument = false;
        info.numInputs = 2;
        info.numOutputs = 2;
        info.tailSamples = 48000 * 8;
        return info;
    }

    // ---------------------------------------------------------------- library & patches (load time)
    void importUserEffects()
    {
        std::vector<std::string> files;
        listFiles (mpc::contentPath ("Effects"), files);
        int added = 0;
        for (auto& f : files)
        {
            const std::string e = lowerExt (f);
            if (e != "zdl" && e != "zd2") continue;
            if ((int) engine.library.effects.size() >= kBuiltinCount + 1 + kMaxImportsSdk) break;
            if (engine.library.importFile (f) > kBuiltinCount) ++added;
        }
        (void) added;
    }

    PatchPlan planFrom (const std::string& name, const int* fx, const bool* on, const std::array<int, 16>* raw, const bool* hasRaw)
    {
        PatchPlan p;
        p.name = name;
        for (int s = 0; s < kSlots; ++s)
        {
            p.fx[s] = clampFx (fx[s]);
            p.on[s] = on[s] && p.fx[s] != 0;
            const EffectDef* d = engine.library.get (p.fx[s]);
            for (int k = 0; k < kKnobs; ++k)
            {
                float v = 0.5f;
                if (k < (int) d->params.size() && d->params[(size_t) k].max > 0)
                {
                    const int r = (hasRaw && hasRaw[s]) ? raw[s][(size_t) k] : d->params[(size_t) k].def;
                    v = mpc::clamp ((float) r / (float) d->params[(size_t) k].max, 0.0f, 1.0f);
                }
                p.knob[s][k] = v;
            }
        }
        return p;
    }

    void buildPatchPlans()
    {
        for (int i = 0; i < kNumFactoryPatches; ++i)
        {
            const Patch& pt = kFactoryPatches[i];
            int fx[kSlots]; bool on[kSlots]; bool has[kSlots]; std::array<int, 16> raw[kSlots];
            for (int s = 0; s < kSlots; ++s)
            {
                fx[s] = engine.library.find (pt.slots[s].key);
                on[s] = true; has[s] = true;
                const EffectDef* d = engine.library.get (fx[s]);
                for (int k = 0; k < 16; ++k) raw[s][(size_t) k] = k < (int) d->params.size() ? d->params[(size_t) k].def : 0;
                for (auto& kv : parseKnobs (pt.slots[s].knobs))
                    for (int k = 0; k < (int) d->params.size() && k < 16; ++k)
                        if (normName (d->params[(size_t) k].name) == normName (kv.first)) raw[s][(size_t) k] = kv.second;
            }
            factory.push_back (planFrom (std::string (pt.name) + " (" + pt.genre + ")", fx, on, raw, has));
        }
        // the user's Zoom patches (ToneLib / Guitar Lab files) from Content/Patches
        std::vector<std::string> files;
        listFiles (mpc::contentPath ("Patches"), files);
        for (auto& f : files)
        {
            if (! ZoomPatchReader::isPatchFile (f)) continue;
            const auto patches = ZoomPatchReader::load (f, engine.library);
            for (size_t i = 0; i < patches.size() && (int) zoom.size() < kMaxZoomPatches; ++i)
            {
                const ZoomPatch& zp = patches[i];
                int fx[kSlots]; bool on[kSlots]; bool has[kSlots]; std::array<int, 16> raw[kSlots];
                for (int s = 0; s < kSlots; ++s) { fx[s] = zp.slots[(size_t) s].effect; on[s] = zp.slots[(size_t) s].on; has[s] = zp.slots[(size_t) s].hasRaw; raw[s] = zp.slots[(size_t) s].raw; }
                std::string nm = zp.name;
                while (! nm.empty() && (nm.back() == ' ' || nm.back() == '\0')) nm.pop_back();
                if (nm.empty()) nm = stemOf (f);
                zoom.push_back (planFrom (nm, fx, on, raw, has));
            }
        }
    }

    // ---------------------------------------------------------------- parameter logic (audio thread)
    void applyPatch (const PatchPlan& p)
    {
        for (int s = 0; s < kSlots; ++s)
        {
            set (fxIdx (s), (float) p.fx[s]);
            set (onIdx (s), p.on[s] ? 1.0f : 0.0f);
            for (int k = 0; k < kKnobs; ++k) set (knobIdx (s, k), p.knob[s][k]);
        }
    }

    void resetKnobsToDefaults (int s, int fx)
    {
        const EffectDef* d = engine.library.get (fx);
        for (int k = 0; k < kKnobs; ++k)
        {
            float v = 0.5f;
            if (k < (int) d->params.size() && d->params[(size_t) k].max > 0) v = (float) d->params[(size_t) k].def / (float) d->params[(size_t) k].max;
            set (knobIdx (s, k), mpc::clamp (v, 0.0f, 1.0f));
        }
    }

    void syncFocusFromSlot (int s)
    {
        for (int k = 0; k < kKnobs; ++k) set (kFocusK1 + k, get (knobIdx (s, k)));
        const int fx = clampFx (getInt (fxIdx (s)));
        const int c = catIndex (engine.library.get (fx)->cat);
        const auto& list = catList[(size_t) c];
        int pick = 0;
        for (size_t i = 0; i < list.size(); ++i) if (list[i] == fx) { pick = (int) i; break; }
        set (kFocusCat, (float) c);
        set (kFocusPick, (float) pick);
    }

    void rememberAll()
    {
        lastPatch = getInt (kPatch); lastZoom = getInt (kZoomPatch); lastFocus = getInt (kFocusSlot);
        lastCat = getInt (kFocusCat); lastPick = getInt (kFocusPick);
        const int s = mpc::clamp (lastFocus, 0, kSlots - 1);
        lastFocusFx = getInt (fxIdx (s));
        for (int k = 0; k < kKnobs; ++k) { lastFocusK[k] = get (kFocusK1 + k); lastSlotK[k] = get (knobIdx (s, k)); }
    }

    void handleParameterLogic()
    {
        if (resync.exchange (false)) { rememberAll(); adoptDisplays(); return; }

        // patches
        const int patch = getInt (kPatch);
        if (patch != lastPatch)
        {
            lastPatch = patch;
            if (patch >= 0 && patch < (int) factory.size()) { applyPatch (factory[(size_t) patch]); syncFocusFromSlot (mpc::clamp (getInt (kFocusSlot), 0, kSlots - 1)); rememberAll(); }
        }
        const int zp = getInt (kZoomPatch);
        if (zp != lastZoom)
        {
            lastZoom = zp;
            if (zp >= 1 && zp <= (int) zoom.size()) { applyPatch (zoom[(size_t) zp - 1]); syncFocusFromSlot (mpc::clamp (getInt (kFocusSlot), 0, kSlots - 1)); rememberAll(); }
        }

        // the focused pedal (EDIT page and its Q-Links)
        const int fs = mpc::clamp (getInt (kFocusSlot), 0, kSlots - 1);
        if (fs != lastFocus) { syncFocusFromSlot (fs); rememberAll(); }

        const int cat = getInt (kFocusCat), pick = getInt (kFocusPick);
        if (cat != lastCat || pick != lastPick)
        {
            const auto& list = catList[(size_t) mpc::clamp (cat, 0, kNumCats - 1)];
            if (! list.empty())
            {
                const int fx = list[(size_t) (pick % (int) list.size())];
                if (fx != getInt (fxIdx (fs)))
                {
                    set (fxIdx (fs), (float) fx);
                    resetKnobsToDefaults (fs, fx);
                    set (onIdx (fs), fx != 0 ? 1.0f : 0.0f);
                    for (int k = 0; k < kKnobs; ++k) set (kFocusK1 + k, get (knobIdx (fs, k)));
                }
            }
            if (cat != lastCat && pick == lastPick && ! list.empty())   // a new category starts at its first effect
            {
                set (kFocusPick, 0.0f);
                const int fx = list[0];
                if (fx != getInt (fxIdx (fs))) { set (fxIdx (fs), (float) fx); resetKnobsToDefaults (fs, fx); set (onIdx (fs), fx != 0 ? 1.0f : 0.0f);
                                                 for (int k = 0; k < kKnobs; ++k) set (kFocusK1 + k, get (knobIdx (fs, k))); }
            }
            rememberAll();
        }
        else if (getInt (fxIdx (fs)) != lastFocusFx) { syncFocusFromSlot (fs); rememberAll(); }

        for (int k = 0; k < kKnobs; ++k)
        {
            const float fv = get (kFocusK1 + k), sv = get (knobIdx (fs, k));
            if (fv != lastFocusK[k]) { set (knobIdx (fs, k), fv); lastFocusK[k] = lastSlotK[k] = fv; }
            else if (sv != lastSlotK[k]) { set (kFocusK1 + k, sv); lastFocusK[k] = lastSlotK[k] = sv; }
        }
        refreshDisplays (false);
    }

    // after a state load the saved display values already match the saved effects: adopt them as they are
    void adoptDisplays()
    {
        for (int s = 0; s < kSlots; ++s) shownFx[s] = clampFx (getInt (fxIdx (s)));
        const int fs = mpc::clamp (getInt (kFocusSlot), 0, kSlots - 1);
        shownFocus = fs * (kMaxFx + 1) + clampFx (getInt (fxIdx (fs)));
    }

    // display-only parameters follow the effects so the skin's labels and pedal colours update
    void refreshDisplays (bool force)
    {
        const int fs = mpc::clamp (getInt (kFocusSlot), 0, kSlots - 1);
        for (int s = 0; s < kSlots; ++s)
        {
            const int fx = clampFx (getInt (fxIdx (s)));
            if (! force && fx == shownFx[s]) continue;
            shownFx[s] = fx;
            set (kSlotCat1 + s, (float) catIndex (engine.library.get (fx)->cat));
            for (int k = 0; k < kNamedKnobs; ++k) set (kSlotName1 + s * kNamedKnobs + k, (float) fx);
        }
        const int focusCode = fs * (kMaxFx + 1) + clampFx (getInt (fxIdx (fs)));
        if (force || focusCode != shownFocus)
        {
            shownFocus = focusCode;
            for (int k = 0; k < kKnobs; ++k) set (kFocusName1 + k, (float) focusCode);
        }
    }

    // ---------------------------------------------------------------- worker: builds effect models
    void workerLoop()
    {
        while (! quit.load())
        {
            for (int s = 0; s < kSlots; ++s)
            {
                const int want = wantFx[(size_t) s].load (std::memory_order_relaxed);
                if (want >= 0 && want != engine.slotEffect[(size_t) s]) engine.setSlotEffect (s, want);
            }
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
        }
    }

    // ---------------------------------------------------------------- helpers
    int clampFx (int v) const { return mpc::clamp (v, 0, (int) engine.library.effects.size() - 1); }

    std::string effectName (int fx) const
    {
        const EffectDef* d = engine.library.get (fx);
        return fx == 0 ? std::string ("Empty") : d->name;
    }

    std::string knobName (int fx, int k) const
    {
        const EffectDef* d = engine.library.get (fx);
        return k < (int) d->params.size() ? d->params[(size_t) k].name : std::string();
    }

    std::string knobText (int fxRaw, int k, float norm) const
    {
        const EffectDef* d = engine.library.get (clampFx (fxRaw));
        if (k >= (int) d->params.size()) return "-";
        const ParamDef& p = d->params[(size_t) k];
        const int raw = (int) std::lround (mpc::clamp (norm, 0.0f, 1.0f) * (float) p.max);
        static const char* notes[22] = { "1/32", "1/16T", "1/32D", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T",
                                         "1/4D", "1/2", "1/1T", "1/2D", "1 bar", "5/4", "6/4", "7/4", "2 bars", "3 bars", "4 bars" };
        switch (p.role)
        {
            case Role::Time:
                if (p.max >= 1000) { const int ss = (p.max / 1000) * 1000; return raw < ss ? std::to_string (raw + 1) + " ms" : std::string (notes[mpc::clamp (raw - ss, 0, 21)]); }
                if (p.max > 100) return std::to_string (raw + 1) + " ms";
                return std::to_string ((int) std::lround (expMap ((float) raw / (float) std::max (1, p.max), 10.0f, 2000.0f))) + " ms";
            case Role::Pitch: { const float st = convertKnob (p, raw, engine.bpm); return (st > 0 ? "+" : "") + std::to_string ((int) st) + " st"; }
            case Role::PingPong: case Role::Tail: return raw ? "ON" : "OFF";
            default:
                if (p.max == 1) return raw ? "ON" : "OFF";
                return std::to_string (raw);
        }
    }

    void passThrough (mpc::ProcessContext& ctx)
    {
        for (int c = 0; c < 2; ++c)
            if (ctx.numInputs > c && ctx.inputs && ctx.inputs[c] != ctx.outputs[c]) std::memcpy (ctx.outputs[c], ctx.inputs[c], sizeof (float) * (size_t) ctx.numFrames);
    }

    Engine engine;
    std::vector<std::vector<int>> catList;   // effect indices per category
    std::vector<PatchPlan> factory, zoom;
    std::vector<float> bufL, bufR;
    std::array<std::atomic<int>, kSlots> wantFx { { {-1}, {-1}, {-1}, {-1}, {-1}, {-1} } };
    std::atomic<bool> resync { true }, quit { false };
    int lastPatch = -1, lastZoom = -1, lastFocus = -1, lastCat = -1, lastPick = -1, lastFocusFx = -1;
    float lastFocusK[kKnobs] = {}, lastSlotK[kKnobs] = {};
    int shownFx[kSlots] = { -1, -1, -1, -1, -1, -1 };
    int shownFocus = -1;
    std::thread worker;
};

MPC_PLUGIN_ENTRY (Altiverse)
