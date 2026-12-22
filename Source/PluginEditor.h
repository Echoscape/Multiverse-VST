// Multiverse by ECHOSCAPE — LED pedalboard GUI (sized for the MPC touchscreen, 1280×800, scales freely).
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "GlitchType.h"

namespace mvui {
juce::Colour categoryColour(const std::string& cat);   // pedal powder-coat colour
juce::String categoryName(const std::string& cat);
const juce::Colour boardColour{ 0xff1a1b22 }, railColour{ 0xff101116 }, ledOn{ 0xffff2a2a }, ledOff{ 0xff4a1515 },
    lcdBg{ 0xff05060c }, lcdInk{ 0xffe8f0ff }, lcdDim{ 0xff8090c0 }, plateInk{ 0xdd000000 };

class PedalLook : public juce::LookAndFeel_V4 {
public:
    PedalLook();
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;   // metal footswitch
    juce::Font getPopupMenuFont() override { return juce::Font(juce::FontOptions(16.f)); }
};
}  // namespace mvui

// One stompbox per slot: LED, pixel LCD, type buttons, 3 knobs + page LEDs, name plate, footswitch.
class PedalView : public juce::Component {
public:
    PedalView(MultiverseProcessor& p, int index);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    void tick();                 // called by the editor's timer
    void refresh();              // effect changed: rebuild knob page
    std::function<void(int)> onFocus;
    std::function<void(int)> onOpen;          // tap the screen: open this pedal's edit page
    std::function<void(const juce::String&)> onMessage;
    bool focused = false;
    int slotIndex() const { return slot; }
private:
    void drawLcd(juce::Graphics&, juce::Rectangle<int>);
    void showEffectMenu();
    void step(int dir);
    void setPage(int p);
    int numPages() const;
    MultiverseProcessor& proc;
    int slot, page = 0, shownEffect = -1;
    juce::Image lcd{ juce::Image::RGB, 128, 64, true };
    juce::TextButton prev{ "<" }, next{ ">" };
    juce::ToggleButton footswitch;
    std::array<juce::Slider, 3> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 3> atts;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAtt;
    juce::Rectangle<int> lcdArea, pageArea, plateArea, ledArea, ledArea2, catArea;
    std::array<juce::Rectangle<int>, 3> knobLabelAreas;
    mvui::GlitchText plateText, catText;
    float t = 0.f;
};

// Full-screen editing page for one pedal: big pedal on the left, effect browser + all 9 knobs on the right.
class DetailView : public juce::Component, private juce::ListBoxModel {
public:
    explicit DetailView(MultiverseProcessor& p);
    void setSlot(int s);
    int getSlot() const { return slot; }
    void paint(juce::Graphics&) override;
    void resized() override;
    void tick();
    std::function<void(int)> onSlotChange;   // slot arrows
private:
    int getNumRows() override { return (int)rows.size(); }
    void paintListBoxItem(int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;
    void rebuild();          // effect changed: knobs, list, labels
    void showCategory(const std::string& cat);
    void drawBigLcd(juce::Graphics&, juce::Rectangle<int>);
    MultiverseProcessor& proc;
    int slot = 0, shownEffect = -1, lastKnob = -1;
    std::string category = "DLY";
    std::vector<int> rows;
    juce::ListBox list{ "effects", this };
    std::array<juce::TextButton, 11> catButtons;
    std::array<juce::Slider, mv::kKnobsPerSlot> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, mv::kKnobsPerSlot> atts;
    std::array<juce::Rectangle<int>, mv::kKnobsPerSlot> labelAreas;
    juce::TextButton prevFx{ "<" }, nextFx{ ">" }, prevSlot{ "< SLOT" }, nextSlot{ "SLOT >" };
    juce::ToggleButton footswitch;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAtt;
    juce::Image lcd{ juce::Image::RGB, 160, 120, true };
    juce::Rectangle<int> pedalArea, lcdArea, plateArea, ledArea, helpArea, infoArea, knobArea;
    mvui::GlitchText plateText, catText;
    float t = 0.f;
};

class MultiverseEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit MultiverseEditor(MultiverseProcessor&);
    ~MultiverseEditor() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;  // patch cables
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
private:
    void timerCallback() override;
    void setFocus(int slot);
    void openDetail(int slot);
    void closeDetail();
    void showPatchMenu();
    void importClicked();
    void message(const juce::String& m);

    MultiverseProcessor& proc;
    mvui::PedalLook look;
    std::vector<std::unique_ptr<PedalView>> pedals;
    juce::Slider inKnob, outKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inAtt, outAtt;
    juce::TextButton importBtn{ "IMPORT" }, rescanBtn{ "RESCAN" }, boardBtn{ "BOARD" };
    std::unique_ptr<DetailView> detail;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String statusText; int statusTicks = 0;
    mvui::GlitchText logoText;
    float t = 0.f;
    int focus = 0;
    juce::Rectangle<int> header, logoArea, patchNumArea, patchLcdArea, boardArea;
};
