// Multiverse by ECHOSCAPE — Zoom MultiStomp-style 6-slot effect chain for MPC standalone & desktop.
#pragma once
#include <JuceHeader.h>
#include "dsp/Engine.h"
#include "dsp/Patches.h"

class MultiverseProcessor : public juce::AudioProcessor,
                            private juce::AudioProcessorValueTreeState::Listener,
                            private juce::AsyncUpdater {
public:
    MultiverseProcessor();
    ~MultiverseProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Multiverse"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return mv::kNumFactoryPatches; }
    int getCurrentProgram() override { return currentPatch; }
    void setCurrentProgram(int index) override { loadFactoryPatch(index); }
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // ── used by the editor (message thread) ──
    mv::Engine& getEngine() { return engine; }
    juce::AudioProcessorValueTreeState apvts;
    void selectEffect(int slot, int effectIndex, bool resetKnobs = true);
    int getSlotEffect(int slot) const;
    const mv::EffectDef* getSlotDef(int slot) const;
    int importFiles(const juce::Array<juce::File>& files);   // returns number of effects added/found
    int rescanUserFolder();
    static juce::File getUserFolder();
    void loadFactoryPatch(int index);
    void setFocusSlot(int slot);
    int getFocusSlot() const { return focusSlot.load(); }
    juce::String knobValueText(int slot, int knob, float normalized) const;
    int knobRaw(int slot, int knob) const;

    // scope for the GUI
    static constexpr int kScopeSize = 512;
    std::array<float, kScopeSize> scope{};
    std::atomic<int> scopeWrite{ 0 };
    std::atomic<float> meterL{ 0.f }, meterR{ 0.f };
    double getBpm() const { return engine.bpm; }

    static juce::String knobId(int slot, int knob) { return "s" + juce::String(slot + 1) + "_k" + juce::String(knob + 1); }
    static juce::String fxId(int slot) { return "s" + juce::String(slot + 1) + "_fx"; }
    static juce::String onId(int slot) { return "s" + juce::String(slot + 1) + "_on"; }
    static juce::String focusId(int knob) { return "focus_k" + juce::String(knob + 1); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged(const juce::String& id, float newValue) override;
    void handleAsyncUpdate() override;
    void syncFocusFromSlot();

    mv::Engine engine;
    juce::StringArray importedPaths;
    std::array<std::atomic<int>, mv::kNumSlots> requestedFx{};
    std::array<std::atomic<bool>, mv::kNumSlots> fxDirty{};
    std::array<std::atomic<bool>, mv::kKnobsPerSlot> focusDirty{};
    std::atomic<int> focusSlot{ 0 };
    std::atomic<bool> focusMirror{ false };
    std::array<std::atomic<float>*, mv::kNumSlots * mv::kKnobsPerSlot> knobParams{};
    std::array<std::atomic<float>*, mv::kNumSlots> onParams{};
    std::atomic<float>* inGain = nullptr;
    std::atomic<float>* outGain = nullptr;
    int currentPatch = 0;
    std::vector<float> monoBuf;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MultiverseProcessor)
};
