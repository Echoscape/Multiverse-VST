#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace mv;

static constexpr int kMaxEffectIndex = kBuiltinCount + kMaxImports;

MultiverseProcessor::MultiverseProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "MULTIVERSE", createLayout()) {
    for (int s = 0; s < kNumSlots; ++s) {
        for (int k = 0; k < kKnobsPerSlot; ++k) {
            knobParams[(size_t)(s * kKnobsPerSlot + k)] = apvts.getRawParameterValue(knobId(s, k));
            apvts.addParameterListener(knobId(s, k), this);
        }
        onParams[(size_t)s] = apvts.getRawParameterValue(onId(s));
        apvts.addParameterListener(fxId(s), this);
        requestedFx[(size_t)s] = 0; fxDirty[(size_t)s] = false;
    }
    for (int k = 0; k < kKnobsPerSlot; ++k) { apvts.addParameterListener(focusId(k), this); focusDirty[(size_t)k] = false; }
    inGain = apvts.getRawParameterValue("inGain");
    outGain = apvts.getRawParameterValue("outGain");
    rescanUserFolder();
    loadFactoryPatch(0);
}

MultiverseProcessor::~MultiverseProcessor() { cancelPendingUpdate(); }

juce::AudioProcessorValueTreeState::ParameterLayout MultiverseProcessor::createLayout() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{ "inGain", 1 }, "Input", juce::NormalisableRange<float>(-24.f, 12.f, 0.1f), 0.f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{ "outGain", 1 }, "Output", juce::NormalisableRange<float>(-24.f, 12.f, 0.1f), 0.f));
    // Q-Link friendly: these nine always drive the slot shown on screen, like the pedal's knob pages.
    for (int k = 0; k < kKnobsPerSlot; ++k)
        p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{ focusId(k), 1 }, "Focus Knob " + juce::String(k + 1), 0.f, 1.f, 0.5f));
    for (int s = 0; s < kNumSlots; ++s) {
        const juce::String n = "Slot " + juce::String(s + 1);
        p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{ onId(s), 1 }, n + " On", true));
        p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{ fxId(s), 1 }, n + " Effect", 0, kMaxEffectIndex, 0));
        for (int k = 0; k < kKnobsPerSlot; ++k)
            p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{ knobId(s, k), 1 }, n + " Knob " + juce::String(k + 1), 0.f, 1.f, 0.5f));
    }
    return { p.begin(), p.end() };
}

bool MultiverseProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    const auto in = layouts.getMainInputChannelSet();
    return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
}

void MultiverseProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    engine.prepare((float)sampleRate, samplesPerBlock);
    monoBuf.assign((size_t)std::max(samplesPerBlock, 32) * 4, 0.f);
}

void MultiverseProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0) return;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm()) engine.bpm = juce::jlimit(20.0, 400.0, *bpm);

    float* l = buffer.getWritePointer(0);
    float* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    if (r == nullptr) {  // mono output: borrow the preallocated right channel
        if ((int)monoBuf.size() < n) return;
        r = monoBuf.data(); std::copy(l, l + n, r);
    }
    else if (getTotalNumInputChannels() == 1) std::copy(l, l + n, r);

    const float gi = juce::Decibels::decibelsToGain(inGain->load());
    for (int i = 0; i < n; ++i) { l[i] *= gi; r[i] *= gi; }

    for (int s = 0; s < kNumSlots; ++s) {
        Slot& slot = engine.slots[(size_t)s];
        slot.on = onParams[(size_t)s]->load() > 0.5f;
        if (const EffectDef* d = slot.def)
            for (int k = 0; k < kKnobsPerSlot && k < (int)d->params.size(); ++k)
                slot.setRaw(k, (int)std::lround(knobParams[(size_t)(s * kKnobsPerSlot + k)]->load() * (float)d->params[(size_t)k].max));
    }
    engine.process(l, r, n);

    const float go = juce::Decibels::decibelsToGain(outGain->load());
    float pl = 0.f, pr = 0.f;
    int w = scopeWrite.load();
    for (int i = 0; i < n; ++i) {
        l[i] *= go; r[i] *= go;
        pl = std::max(pl, std::abs(l[i])); pr = std::max(pr, std::abs(r[i]));
        if ((i & 3) == 0) { scope[(size_t)w] = (l[i] + r[i]) * 0.5f; w = (w + 1) % kScopeSize; }
    }
    scopeWrite = w;
    meterL = std::max(pl, meterL.load() * 0.9f); meterR = std::max(pr, meterR.load() * 0.9f);
    if (buffer.getNumChannels() == 1) for (int i = 0; i < n; ++i) l[i] = (l[i] + r[i]) * 0.5f;
}

// ───────────────────────── parameter plumbing ─────────────────────────
void MultiverseProcessor::parameterChanged(const juce::String& id, float v) {
    if (id.endsWith("_fx")) {
        const int s = id.substring(1, 2).getIntValue() - 1;
        if (s >= 0 && s < kNumSlots) { requestedFx[(size_t)s] = (int)v; fxDirty[(size_t)s] = true; triggerAsyncUpdate(); }
        return;
    }
    if (id.startsWith("focus_k")) {
        if (focusMirror) return;
        const int k = id.fromFirstOccurrenceOf("focus_k", false, false).getIntValue() - 1;
        if (k >= 0 && k < kKnobsPerSlot) { focusDirty[(size_t)k] = true; triggerAsyncUpdate(); }
        return;
    }
    // a slot knob moved: if it's the focused slot, keep the Q-Link focus knobs in step
    const int s = id.substring(1, 2).getIntValue() - 1;
    if (s == focusSlot.load() && !focusMirror) triggerAsyncUpdate();
}

void MultiverseProcessor::handleAsyncUpdate() {
    for (int s = 0; s < kNumSlots; ++s)
        if (fxDirty[(size_t)s].exchange(false)) {
            const int want = requestedFx[(size_t)s].load();
            if (want != engine.slotEffect[(size_t)s]) engine.setSlotEffect(s, juce::jlimit(0, (int)engine.library.effects.size() - 1, want));
        }
    const int fs = focusSlot.load();
    bool focusMoved = false;
    for (int k = 0; k < kKnobsPerSlot; ++k)
        if (focusDirty[(size_t)k].exchange(false)) {
            focusMoved = true;
            if (auto* dst = apvts.getParameter(knobId(fs, k)))
                if (auto* src = apvts.getParameter(focusId(k))) {
                    focusMirror = true; dst->setValueNotifyingHost(src->getValue()); focusMirror = false;
                }
        }
    if (!focusMoved) syncFocusFromSlot();
}

void MultiverseProcessor::syncFocusFromSlot() {
    const int fs = focusSlot.load();
    focusMirror = true;
    for (int k = 0; k < kKnobsPerSlot; ++k)
        if (auto* dst = apvts.getParameter(focusId(k)))
            if (auto* src = apvts.getParameter(knobId(fs, k)))
                if (std::abs(dst->getValue() - src->getValue()) > 1e-5f) dst->setValueNotifyingHost(src->getValue());
    focusMirror = false;
}

void MultiverseProcessor::setFocusSlot(int slot) {
    focusSlot = juce::jlimit(0, kNumSlots - 1, slot);
    syncFocusFromSlot();
}

void MultiverseProcessor::selectEffect(int slot, int effectIndex, bool resetKnobs) {
    if (slot < 0 || slot >= kNumSlots) return;
    effectIndex = juce::jlimit(0, (int)engine.library.effects.size() - 1, effectIndex);
    engine.setSlotEffect(slot, effectIndex);
    if (auto* p = apvts.getParameter(fxId(slot))) p->setValueNotifyingHost(p->convertTo0to1((float)effectIndex));
    fxDirty[(size_t)slot] = false;
    if (resetKnobs) {
        const EffectDef* d = engine.library.get(effectIndex);
        for (int k = 0; k < kKnobsPerSlot; ++k)
            if (auto* p = apvts.getParameter(knobId(slot, k))) {
                float v = 0.5f;
                if (k < (int)d->params.size() && d->params[(size_t)k].max > 0) v = (float)d->params[(size_t)k].def / (float)d->params[(size_t)k].max;
                p->setValueNotifyingHost(juce::jlimit(0.f, 1.f, v));
            }
        if (auto* on = apvts.getParameter(onId(slot))) on->setValueNotifyingHost(effectIndex == 0 ? 0.f : 1.f);
    }
    if (slot == focusSlot.load()) syncFocusFromSlot();
}

int MultiverseProcessor::getSlotEffect(int slot) const { return engine.slotEffect[(size_t)juce::jlimit(0, kNumSlots - 1, slot)]; }
const EffectDef* MultiverseProcessor::getSlotDef(int slot) const { return engine.library.get(getSlotEffect(slot)); }

int MultiverseProcessor::knobRaw(int slot, int knob) const {
    const EffectDef* d = getSlotDef(slot);
    if (!d || knob >= (int)d->params.size()) return 0;
    return (int)std::lround(knobParams[(size_t)(slot * kKnobsPerSlot + knob)]->load() * (float)d->params[(size_t)knob].max);
}

juce::String MultiverseProcessor::knobValueText(int slot, int knob, float normalized) const {
    const EffectDef* d = getSlotDef(slot);
    if (!d || knob >= (int)d->params.size()) return {};
    const ParamDef& p = d->params[(size_t)knob];
    const int raw = (int)std::lround(normalized * (float)p.max);
    static const char* notes[22] = { "1/32", "1/16T", "1/32D", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T",
                                     "1/4D", "1/2", "1/1T", "1/2D", "1 bar", "5/4", "6/4", "7/4", "2 bars", "3 bars", "4 bars" };
    switch (p.role) {
        case Role::Time:
            if (p.max >= 1000) { const int ss = (p.max / 1000) * 1000; return raw < ss ? juce::String(raw + 1) + " ms" : juce::String(notes[juce::jlimit(0, 21, raw - ss)]); }
            if (p.max > 100) return juce::String(raw + 1) + " ms";
            return juce::String(juce::roundToInt(expMap((float)raw / (float)p.max, 10.f, 2000.f))) + " ms";
        case Role::Pitch: { const float st = convertKnob(p, raw, engine.bpm); return (st > 0 ? "+" : "") + juce::String((int)st) + " st"; }
        case Role::PingPong: case Role::Tail: return raw ? "ON" : "OFF";
        default:
            if (p.max == 1) return raw ? "ON" : "OFF";
            return juce::String(raw);
    }
}

// ───────────────────────── importing ZDL / ZD2 ─────────────────────────
juce::File MultiverseProcessor::getUserFolder() {
    auto f = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("ECHOSCAPE").getChildFile("Multiverse").getChildFile("Effects");
    f.createDirectory();
    return f;
}

int MultiverseProcessor::importFiles(const juce::Array<juce::File>& files) {
    int added = 0;
    for (auto& f : files) {
        if (f.isDirectory()) { added += importFiles(f.findChildFiles(juce::File::findFiles, true, "*.ZDL;*.zdl;*.ZD2;*.zd2")); continue; }
        const int before = (int)engine.library.effects.size();
        const int idx = engine.library.importFile(f.getFullPathName().toStdString());
        if (idx < 0) continue;
        ++added;
        if ((int)engine.library.effects.size() > before) importedPaths.addIfNotAlreadyThere(f.getFullPathName());
    }
    return added;
}

int MultiverseProcessor::rescanUserFolder() {
    return importFiles(getUserFolder().findChildFiles(juce::File::findFiles, true, "*.ZDL;*.zdl;*.ZD2;*.zd2"));
}

// ───────────────────────── patches & state ─────────────────────────
const juce::String MultiverseProcessor::getProgramName(int index) {
    if (index < 0 || index >= kNumFactoryPatches) return {};
    return juce::String(kFactoryPatches[index].genre) + " - " + kFactoryPatches[index].name;
}

void MultiverseProcessor::loadFactoryPatch(int index) {
    if (index < 0 || index >= kNumFactoryPatches) return;
    currentPatch = index;
    const Patch& pt = kFactoryPatches[index];
    for (int s = 0; s < kNumSlots; ++s) {
        const int fx = engine.library.find(pt.slots[s].key);
        selectEffect(s, fx, true);
        const EffectDef* d = engine.library.get(fx);
        for (auto& kv : parseKnobs(pt.slots[s].knobs))
            for (int k = 0; k < (int)d->params.size() && k < kKnobsPerSlot; ++k)
                if (normName(d->params[(size_t)k].name) == normName(kv.first) && d->params[(size_t)k].max > 0)
                    if (auto* p = apvts.getParameter(knobId(s, k)))
                        p->setValueNotifyingHost(juce::jlimit(0.f, 1.f, (float)kv.second / (float)d->params[(size_t)k].max));
    }
    syncFocusFromSlot();
}

void MultiverseProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    state.removeChild(state.getChildWithName("IMPORTS"), nullptr);
    state.removeChild(state.getChildWithName("SLOTKEYS"), nullptr);
    juce::ValueTree imports("IMPORTS");
    for (auto& p : importedPaths) { juce::ValueTree f("FILE"); f.setProperty("path", p, nullptr); imports.appendChild(f, nullptr); }
    state.appendChild(imports, nullptr);
    juce::ValueTree keys("SLOTKEYS");
    for (int s = 0; s < kNumSlots; ++s) keys.setProperty("s" + juce::String(s + 1), juce::String(getSlotDef(s)->key()), nullptr);
    keys.setProperty("focus", focusSlot.load(), nullptr);
    state.appendChild(keys, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void MultiverseProcessor::setStateInformation(const void* data, int sizeInBytes) {
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (!xml) return;
    auto state = juce::ValueTree::fromXml(*xml);
    if (!state.isValid()) return;
    // re-import user effects first so saved slot keys resolve
    juce::Array<juce::File> files;
    for (auto f : state.getChildWithName("IMPORTS")) { juce::File file(f.getProperty("path").toString()); if (file.existsAsFile()) files.add(file); }
    importFiles(files);
    auto keys = state.getChildWithName("SLOTKEYS");
    apvts.replaceState(state);
    for (int s = 0; s < kNumSlots; ++s) {
        int fx = (int)*apvts.getRawParameterValue(fxId(s));
        if (keys.isValid()) {
            const auto key = keys.getProperty("s" + juce::String(s + 1)).toString().toStdString();
            if (!key.empty()) fx = engine.library.find(key);
        }
        selectEffect(s, fx, false);
    }
    if (keys.isValid()) setFocusSlot((int)keys.getProperty("focus", 0));
}

juce::AudioProcessorEditor* MultiverseProcessor::createEditor() { return new MultiverseEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MultiverseProcessor(); }
