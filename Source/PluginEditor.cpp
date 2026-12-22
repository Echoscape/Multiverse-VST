#include "PluginEditor.h"

using namespace mv;

namespace mvui {
juce::Colour categoryColour(const std::string& c) {
    if (c == "DYN") return juce::Colour(0xff2fbf71);
    if (c == "FLT") return juce::Colour(0xff9bd23a);
    if (c == "DRV") return juce::Colour(0xffff7a2e);
    if (c == "AMP") return juce::Colour(0xffd8323f);
    if (c == "CAB") return juce::Colour(0xffb88a55);
    if (c == "MOD") return juce::Colour(0xff20b8d8);
    if (c == "SFX") return juce::Colour(0xfff2c230);
    if (c == "DLY") return juce::Colour(0xffe0409c);
    if (c == "REV") return juce::Colour(0xff7b5cff);
    if (c == "PDL") return juce::Colour(0xff3d8bff);
    if (c == "EQ") return juce::Colour(0xffd9dbe3);
    return juce::Colour(0xff6a6d7a);   // empty slot: grey labels
}
juce::String categoryName(const std::string& c) {
    if (c == "DYN") return "Dynamics"; if (c == "FLT") return "Filter"; if (c == "DRV") return "Drive"; if (c == "AMP") return "Amp";
    if (c == "CAB") return "Cabinet"; if (c == "MOD") return "Modulation"; if (c == "SFX") return "SFX"; if (c == "DLY") return "Delay";
    if (c == "REV") return "Reverb"; if (c == "PDL") return "Pedal"; if (c == "EQ") return "EQ"; return "Empty";
}

static void drawLed(juce::Graphics& g, juce::Rectangle<float> r, bool on) {
    if (on) { g.setColour(ledOn.withAlpha(0.25f)); g.fillEllipse(r.expanded(r.getWidth() * 0.6f)); }
    g.setColour(on ? ledOn : ledOff); g.fillEllipse(r);
    g.setColour(juce::Colours::black.withAlpha(0.7f)); g.drawEllipse(r, 1.5f);
    if (on) { g.setColour(juce::Colours::white.withAlpha(0.55f)); g.fillEllipse(r.reduced(r.getWidth() * 0.3f).translated(-r.getWidth() * 0.12f, -r.getHeight() * 0.12f)); }
}

// Classic red 7-segment digit for the patch number.
static void drawSevenSeg(juce::Graphics& g, juce::Rectangle<float> r, int digit) {
    static const uint8_t seg[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
    const float w = r.getWidth(), h = r.getHeight(), t = w * 0.16f, x = r.getX(), y = r.getY();
    const juce::Rectangle<float> s[7] = {
        { x + t, y, w - 2 * t, t }, { x + w - t, y + t, t, h / 2 - 1.5f * t }, { x + w - t, y + h / 2 + 0.5f * t, t, h / 2 - 1.5f * t },
        { x + t, y + h - t, w - 2 * t, t }, { x, y + h / 2 + 0.5f * t, t, h / 2 - 1.5f * t }, { x, y + t, t, h / 2 - 1.5f * t },
        { x + t, y + h / 2 - t / 2, w - 2 * t, t } };
    for (int i = 0; i < 7; ++i) {
        const bool lit = (seg[juce::jlimit(0, 9, digit)] >> i) & 1;
        g.setColour(lit ? ledOn : juce::Colour(0xff2a0b0d));
        g.fillRoundedRectangle(s[i].reduced(t * 0.08f), t * 0.4f);
    }
}

PedalLook::PedalLook() {
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff22232b));
    setColour(juce::PopupMenu::textColourId, juce::Colour(0xffe9e9f0));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xffe0409c).withAlpha(0.45f));
    setColour(juce::TextButton::textColourOffId, juce::Colour(0xffdddfe8));
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

// Black pedal knob with a metal skirt and white pointer.
void PedalLook::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& sl) {
    auto b = juce::Rectangle<float>((float)x, (float)y, (float)w, (float)h);
    const auto ring = sl.findColour(juce::Slider::rotarySliderFillColourId);
    const bool hasRing = ring.getAlpha() > 0;
    const float r = juce::jmin(b.getWidth(), b.getHeight()) * 0.5f - (hasRing ? 10.f : 2.f);
    const auto c = b.getCentre();
    const float ang = a0 + pos * (a1 - a0);
    if (hasRing) {   // LED-style value ring (edit page)
        const float rr = r + 7.f;
        juce::Path track; track.addCentredArc(c.x, c.y, rr, rr, 0.f, a0, a1, true);
        g.setColour(juce::Colours::black.withAlpha(0.5f)); g.strokePath(track, juce::PathStrokeType(4.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path val; val.addCentredArc(c.x, c.y, rr, rr, 0.f, a0, ang, true);
        g.setColour(ring); g.strokePath(val, juce::PathStrokeType(4.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour(juce::Colours::black.withAlpha(0.35f)); g.fillEllipse(c.x - r + 2, c.y - r + 4, r * 2, r * 2);     // drop shadow on the enclosure
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffe6e8ee), c.x - r, c.y - r, juce::Colour(0xff80838f), c.x + r, c.y + r, false));
    g.fillEllipse(c.x - r, c.y - r, r * 2, r * 2);                                                             // metal skirt
    const float kr = r * 0.78f;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3c46), c.x, c.y - kr, juce::Colour(0xff111217), c.x, c.y + kr, false));
    g.fillEllipse(c.x - kr, c.y - kr, kr * 2, kr * 2);                                                         // black cap
    for (int i = 0; i < 24; ++i) {                                                                             // knurling
        const float a = i * juce::MathConstants<float>::twoPi / 24.f;
        g.setColour(juce::Colours::white.withAlpha(0.06f));
        g.drawLine(c.x + std::sin(a) * kr * 0.86f, c.y - std::cos(a) * kr * 0.86f, c.x + std::sin(a) * kr, c.y - std::cos(a) * kr, 1.5f);
    }
    juce::Path ptr; ptr.addRoundedRectangle(-r * 0.09f, -kr * 0.95f, r * 0.18f, kr * 0.6f, r * 0.08f);
    g.setColour(juce::Colours::white); g.fillPath(ptr, juce::AffineTransform::rotation(ang).translated(c.x, c.y));
}

void PedalLook::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) {   // small rubber buttons
    auto r = b.getLocalBounds().toFloat().reduced(1.f);
    g.setColour(juce::Colours::black.withAlpha(0.4f)); g.fillRoundedRectangle(r.translated(0, 2), 5.f);
    const bool lit = b.getToggleState();
    g.setColour(down ? juce::Colour(0xff15161b) : (lit ? juce::Colour(0xff3d3f4b) : (over ? juce::Colour(0xff34363f) : juce::Colour(0xff26272e))));
    g.fillRoundedRectangle(r.withTrimmedBottom(down ? 0.f : 2.f).translated(0, down ? 2.f : 0.f), 5.f);
    if (lit) { g.setColour(b.findColour(juce::TextButton::textColourOffId)); g.fillRoundedRectangle(r.getX() + 6.f, r.getBottom() - 6.f, r.getWidth() - 12.f, 3.f, 1.5f); }   // LED bar under the selected tab
}

void PedalLook::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool down) {
    g.setColour(b.findColour(juce::TextButton::textColourOffId));
    g.setFont(juce::Font(juce::FontOptions(juce::jmax(11.f, b.getHeight() * 0.45f), juce::Font::bold)));
    g.drawText(b.getButtonText(), b.getLocalBounds().translated(0, down ? 2 : 0), juce::Justification::centred);
}

void PedalLook::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool over, bool down) {   // metal stomp switch
    auto r = b.getLocalBounds().toFloat();
    const float d = juce::jmin(r.getWidth(), r.getHeight()) - 4.f;
    auto o = juce::Rectangle<float>(d, d).withCentre(r.getCentre());
    g.setColour(juce::Colours::black.withAlpha(0.4f)); g.fillEllipse(o.translated(2, 5));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffd4d7e0), o.getX(), o.getY(), juce::Colour(0xff5d606c), o.getRight(), o.getBottom(), false));
    g.fillEllipse(o);                                                       // hex nut / bezel
    auto cap = o.reduced(d * (down ? 0.2f : 0.16f));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff0f1f5), cap.getX(), cap.getY(), juce::Colour(0xff8d909c), cap.getRight(), cap.getBottom(), false));
    g.fillEllipse(cap);                                                     // stomp cap
    g.setColour(juce::Colour(0xff6d707c)); g.drawEllipse(cap, 2.f);
    if (over) { g.setColour(juce::Colours::white.withAlpha(0.12f)); g.fillEllipse(cap); }
    juce::ignoreUnused(b);
}
}  // namespace mvui

// ═════════════════════════════════ PedalView ═════════════════════════════════
PedalView::PedalView(MultiverseProcessor& p, int index) : proc(p), slot(index) {
    addAndMakeVisible(prev); addAndMakeVisible(next); addAndMakeVisible(footswitch);
    prev.onClick = [this] { step(-1); };
    next.onClick = [this] { step(1); };
    footswitch.onClick = [this] { if (onFocus) onFocus(slot); };
    onAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, MultiverseProcessor::onId(slot), footswitch);
    for (auto& k : knobs) {
        k.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        k.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        k.setMouseDragSensitivity(240);
        k.setColour(juce::Slider::rotarySliderFillColourId, juce::Colours::transparentBlack);   // plain pedal knobs on the board
        k.onDragStart = [this] { if (onFocus) onFocus(slot); };
        k.onValueChange = [this] { repaint(lcdArea); };
        addAndMakeVisible(k);
    }
    refresh();
}

int PedalView::numPages() const {
    const int n = (int)proc.getSlotDef(slot)->params.size();
    return juce::jlimit(1, 3, (n + 2) / 3);
}

void PedalView::refresh() {
    const int fx = proc.getSlotEffect(slot);
    if (fx != shownEffect) { shownEffect = fx; page = 0; }
    setPage(page);
}

void PedalView::setPage(int p) {
    page = juce::jlimit(0, numPages() - 1, p);
    const EffectDef* d = proc.getSlotDef(slot);
    for (int i = 0; i < 3; ++i) {
        atts[(size_t)i].reset();
        const int k = page * 3 + i;
        const bool used = k < (int)d->params.size();
        knobs[(size_t)i].setVisible(used);
        if (!used) continue;
        const ParamDef& pd = d->params[(size_t)k];
        atts[(size_t)i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.apvts, MultiverseProcessor::knobId(slot, k), knobs[(size_t)i]);
        if (pd.max > 0 && pd.max <= 200) knobs[(size_t)i].setRange(0.0, 1.0, 1.0 / pd.max);   // the pedal's real steps
        knobs[(size_t)i].setTooltip(juce::String(pd.help));
    }
    repaint();
}

void PedalView::resized() {
    // Proportions follow the 191×636 pedal in the 1280×800 layout.
    const float w = (float)getWidth(), h = (float)getHeight();
    auto R = [&](float x, float y, float ww, float hh) { return juce::Rectangle<float>(x * w, y * h, ww * w, hh * h).toNearestInt(); };
    ledArea = R(0.45f, 0.030f, 0.10f, 0.030f);
    lcdArea = R(0.085f, 0.075f, 0.83f, 0.19f);
    prev.setBounds(R(0.09f, 0.283f, 0.18f, 0.042f));
    next.setBounds(R(0.73f, 0.283f, 0.18f, 0.042f));
    catArea = R(0.30f, 0.283f, 0.40f, 0.042f);
    for (int i = 0; i < 3; ++i) {
        knobs[(size_t)i].setBounds(R(0.04f + i * 0.31f, 0.355f, 0.30f, 0.115f));
        knobLabelAreas[(size_t)i] = R(0.02f + i * 0.31f, 0.47f, 0.34f, 0.03f);
    }
    pageArea = R(0.25f, 0.51f, 0.50f, 0.065f);
    plateArea = R(0.10f, 0.61f, 0.80f, 0.088f);
    ledArea2 = R(0.465f, 0.755f, 0.07f, 0.021f);
    footswitch.setBounds(R(0.22f, 0.79f, 0.56f, 0.17f));
}

void PedalView::mouseUp(const juce::MouseEvent& e) {
    if (onFocus) onFocus(slot);
    if (lcdArea.contains(e.getPosition())) { if (onOpen) onOpen(slot); }
    else if (plateArea.contains(e.getPosition())) showEffectMenu();
    else if (pageArea.contains(e.getPosition())) setPage((page + 1) % numPages());
}

void PedalView::step(int dir) {  // like the pedal's type buttons: scroll effects in the same category
    auto& lib = proc.getEngine().library.effects;
    const int cur = proc.getSlotEffect(slot);
    const std::string cat = lib[(size_t)cur].cat;
    const int n = (int)lib.size();
    for (int i = 1; i < n; ++i) {
        const int cand = ((cur + dir * i) % n + n) % n;
        if (cand != 0 && (cat == "---" || lib[(size_t)cand].cat == cat)) { proc.selectEffect(slot, cand); break; }
    }
    refresh();
    if (onFocus) onFocus(slot);
}

void PedalView::showEffectMenu() {
    auto& lib = proc.getEngine().library.effects;
    juce::PopupMenu menu;
    menu.addSectionHeader("SLOT " + juce::String(slot + 1));
    menu.addItem(1, "Empty (remove pedal)");
    static const char* cats[] = { "DYN", "FLT", "DRV", "AMP", "CAB", "MOD", "SFX", "DLY", "REV", "PDL", "EQ" };
    for (auto* c : cats) {
        juce::PopupMenu sub, imported;
        int count = 0;
        for (size_t i = 1; i < lib.size(); ++i) {
            if (lib[i].cat != c) continue;
            const juce::String label = juce::String(lib[i].name) + (lib[i].bass ? "  (bass)" : "");
            if (lib[i].imported) imported.addItem((int)i + 1, label + "  [" + juce::String(lib[i].origin) + "]");
            else sub.addItem((int)i + 1, label, true, (int)i == proc.getSlotEffect(slot));
            ++count;
        }
        if (imported.getNumItems() > 0) sub.addSubMenu("Imported", imported);
        if (count) menu.addSubMenu(mvui::categoryName(c) + "  (" + juce::String(count) + ")", sub);
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withStandardItemHeight(34), [this](int r) {
        if (r > 0) { proc.selectEffect(slot, r - 1); refresh(); if (onFocus) onFocus(slot); }
    });
}

void PedalView::tick() {
    t += 1.f / 30.f;
    if (proc.getSlotEffect(slot) != shownEffect) refresh();
    repaint(lcdArea); repaint(ledArea.expanded(8)); repaint(ledArea2.expanded(8));
    repaint(plateArea.expanded(plateArea.getWidth() / 4, plateArea.getHeight() / 2)); repaint(catArea.expanded(20, 8));   // glitch animation
}

void PedalView::paint(juce::Graphics& g) {
    const EffectDef* d = proc.getSlotDef(slot);
    const bool on = proc.apvts.getRawParameterValue(MultiverseProcessor::onId(slot))->load() > 0.5f;
    const auto col = mvui::categoryColour(d->cat);
    auto r = getLocalBounds().toFloat().reduced(3.f);
    const float rad = getWidth() * 0.075f;

    g.setColour(juce::Colours::black.withAlpha(0.45f)); g.fillRoundedRectangle(r.translated(4.f, 7.f), rad);   // shadow on the board
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a2b31), r.getX(), r.getY(), juce::Colour(0xff0b0c0f), r.getRight(), r.getBottom(), false));
    g.fillRoundedRectangle(r, rad);                                                                            // black MultiStomp-style enclosure
    g.setColour(juce::Colours::white.withAlpha(0.10f)); g.drawRoundedRectangle(r.reduced(1.5f), rad, 1.5f);
    g.setColour(col.withAlpha(0.85f));                                                                         // category colour trim lines
    g.fillRoundedRectangle(r.getX() + getWidth() * 0.12f, r.getY() + getHeight() * 0.006f, r.getWidth() - getWidth() * 0.24f, 3.f, 1.5f);
    g.fillRoundedRectangle(r.getX() + getWidth() * 0.12f, r.getBottom() - getHeight() * 0.006f - 3.f, r.getWidth() - getWidth() * 0.24f, 3.f, 1.5f);
    for (auto sc : { juce::Point<float>(r.getX() + 12, r.getY() + 12), juce::Point<float>(r.getRight() - 12, r.getY() + 12),
                     juce::Point<float>(r.getX() + 12, r.getBottom() - 12), juce::Point<float>(r.getRight() - 12, r.getBottom() - 12) }) {
        g.setColour(juce::Colour(0xffa9acb8)); g.fillEllipse(sc.x - 4, sc.y - 4, 8, 8);                        // screws
        g.setColour(juce::Colour(0xff55586a)); g.drawLine(sc.x - 3, sc.y, sc.x + 3, sc.y, 1.2f);
    }
    if (focused) { g.setColour(juce::Colours::white); g.drawRoundedRectangle(r.reduced(1.f), rad, 3.5f); }

    mvui::drawLed(g, ledArea.toFloat(), on);
    drawLcd(g, lcdArea);

    const auto plate = col;   // coloured silkscreen labels on black
    catText.set(d->cat == "---" ? juce::String("---") : juce::String(d->cat), catArea.toFloat().reduced(4.f, catArea.getHeight() * 0.12f), d->cat, juce::String(d->name) + "cat");
    catText.draw(g, plate, t, juce::Colour(0xff141519), 0.6f);
    g.setColour(plate);

    for (int i = 0; i < 3; ++i) {
        const int k = page * 3 + i;
        if (k >= (int)d->params.size()) continue;
        g.setFont(mvui::labelFont(d->cat, knobLabelAreas[(size_t)i].getHeight() * 0.72f));
        g.drawFittedText(juce::String(d->params[(size_t)k].name).toUpperCase(), knobLabelAreas[(size_t)i], juce::Justification::centred, 1);
    }
    // page LEDs (amber), like the knob-page indicators on the pedal
    const int pages = numPages();
    const float dot = pageArea.getHeight() * 0.3f;
    for (int i = 0; i < 3; ++i) {
        const float cx = pageArea.getCentreX() + (i - 1) * dot * 3.f, cy = (float)pageArea.getY() + dot;
        g.setColour(i >= pages ? juce::Colours::white.withAlpha(0.06f) : (i == page ? juce::Colour(0xffffe14a) : juce::Colour(0xff3a3420)));
        g.fillEllipse(cx - dot / 2, cy - dot / 2, dot, dot);
    }
    g.setColour(plate); g.setFont(juce::Font(juce::FontOptions(pageArea.getHeight() * 0.32f, juce::Font::bold)));
    g.drawText("PAGE", pageArea.withTrimmedTop((int)(dot * 2.f)), juce::Justification::centred);

    // engraved name plate
    g.setColour(col.withAlpha(0.12f)); g.fillRoundedRectangle(plateArea.toFloat(), 8.f);
    g.setColour(col.withAlpha(0.7f)); g.drawRoundedRectangle(plateArea.toFloat().reduced(1.f), 8.f, 1.5f);
    plateText.set(d->cat == "---" ? juce::String("EMPTY") : juce::String(d->name).toUpperCase(),
                  plateArea.toFloat().reduced(plateArea.getWidth() * 0.07f, plateArea.getHeight() * 0.2f), d->cat, juce::String(d->name));
    plateText.draw(g, col, t, juce::Colour(0xff17181d), d->cat == "---" ? 0.f : 1.f);

    mvui::drawLed(g, ledArea2.toFloat(), on);
    g.setColour(plate); g.setFont(juce::Font(juce::FontOptions(getHeight() * 0.018f, juce::Font::bold)));
    g.drawText("SLOT " + juce::String(slot + 1), getLocalBounds().removeFromBottom((int)(getHeight() * 0.045f)), juce::Justification::centred);
}

// 128×64 pixel screen, white-on-black like the MultiStomp LCD, scaled up with hard pixels.
void PedalView::drawLcd(juce::Graphics& g, juce::Rectangle<int> area) {
    const EffectDef* d = proc.getSlotDef(slot);
    const bool on = proc.apvts.getRawParameterValue(MultiverseProcessor::onId(slot))->load() > 0.5f;
    {
        juce::Graphics lg(lcd);
        lg.fillAll(mvui::lcdBg);
        lg.setColour(mvui::lcdInk);
        lg.setFont(juce::Font(juce::FontOptions(14.f, juce::Font::bold)));
        lg.drawText(d->cat == "---" ? juce::String("EMPTY") : juce::String(d->name).toUpperCase(), 3, 1, 96, 16, juce::Justification::centredLeft, true);
        lg.setColour(mvui::lcdDim);
        lg.setFont(juce::Font(juce::FontOptions(9.f)));
        lg.drawText(juce::String(page + 1) + "/" + juce::String(numPages()), 98, 2, 27, 12, juce::Justification::centredRight);
        lg.fillRect(3, 17, 122, 1);
        for (int i = 0; i < 3; ++i) {
            const int k = page * 3 + i;
            if (k >= (int)d->params.size()) continue;
            const int y = 21 + i * 14;
            const float norm = proc.apvts.getRawParameterValue(MultiverseProcessor::knobId(slot, k))->load();
            lg.setColour(mvui::lcdInk.withAlpha(0.8f));
            lg.setFont(juce::Font(juce::FontOptions(10.f, juce::Font::bold)));
            lg.drawText(juce::String(d->params[(size_t)k].name).toUpperCase(), 3, y, 60, 12, juce::Justification::centredLeft, true);
            lg.setColour(mvui::lcdInk);
            lg.drawText(proc.knobValueText(slot, k, norm), 62, y, 63, 12, juce::Justification::centredRight, true);
            lg.setColour(mvui::lcdInk.withAlpha(0.25f)); lg.fillRect(3, y + 12, 122, 1);
            lg.setColour(mvui::lcdInk.withAlpha(0.8f)); lg.fillRect(3, y + 12, (int)(122 * norm), 1);   // tiny value bar
        }
        if (!on && d->cat != "---") {
            lg.setColour(mvui::lcdBg.withAlpha(0.8f)); lg.fillRect(0, 18, 128, 46);
            lg.setColour(mvui::lcdInk); lg.setFont(juce::Font(juce::FontOptions(13.f, juce::Font::bold)));
            lg.drawText("BYPASS", 0, 30, 128, 16, juce::Justification::centred);
        }
    }
    g.setColour(juce::Colour(0xff0b0b0e)); g.fillRoundedRectangle(area.toFloat().expanded(4.f), 6.f);   // bezel
    g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
    g.drawImage(lcd, area.toFloat(), juce::RectanglePlacement::stretchToFit);
    g.setColour(juce::Colours::black.withAlpha(0.18f));                                                  // pixel grid
    const float px = area.getHeight() / 64.f;
    if (px > 2.5f) for (float y = (float)area.getY(); y < area.getBottom(); y += px) g.drawHorizontalLine((int)y, (float)area.getX(), (float)area.getRight());
}

// ═════════════════════════════════ Editor ═════════════════════════════════
MultiverseEditor::MultiverseEditor(MultiverseProcessor& p) : AudioProcessorEditor(&p), proc(p) {
    setLookAndFeel(&look);
    for (int s = 0; s < kNumSlots; ++s) {
        pedals.push_back(std::make_unique<PedalView>(proc, s));
        pedals.back()->onFocus = [this](int i) { setFocus(i); };
        addAndMakeVisible(*pedals.back());
    }
    for (auto* s : { &inKnob, &outKnob }) {
        s->setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s->setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        s->setPopupDisplayEnabled(true, true, this);
        s->setColour(juce::Slider::rotarySliderFillColourId, juce::Colours::transparentBlack);
        addAndMakeVisible(*s);
    }
    inAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.apvts, "inGain", inKnob);
    outAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.apvts, "outGain", outKnob);
    importBtn.onClick = [this] { importClicked(); };
    rescanBtn.onClick = [this] { message("Rescan: " + juce::String(proc.rescanUserFolder()) + " effects in " + MultiverseProcessor::getUserFolder().getFileName()); };
    addAndMakeVisible(importBtn); addAndMakeVisible(rescanBtn);
    for (auto& pd : pedals) pd->onOpen = [this](int i) { openDetail(i); };
    detail = std::make_unique<DetailView>(proc);
    detail->onSlotChange = [this](int i) { setFocus(i); };
    addChildComponent(*detail);
    boardBtn.onClick = [this] { closeDetail(); };
    addChildComponent(boardBtn);

    setResizable(true, true);
    setResizeLimits(800, 500, 2560, 1600);
    getConstrainer()->setFixedAspectRatio(1280.0 / 800.0);
    setSize(1280, 800);
    setFocus(proc.getFocusSlot());
    startTimerHz(30);
}

MultiverseEditor::~MultiverseEditor() { stopTimer(); setLookAndFeel(nullptr); }

void MultiverseEditor::message(const juce::String& m) { statusText = m; statusTicks = 30 * 5; repaint(patchLcdArea); }

void MultiverseEditor::setFocus(int s) {
    focus = juce::jlimit(0, kNumSlots - 1, s);
    proc.setFocusSlot(focus);
    for (auto& p : pedals) { p->focused = p->slotIndex() == focus; p->repaint(); }
}

void MultiverseEditor::openDetail(int s) {
    setFocus(s);
    detail->setSlot(s);
    for (auto& p : pedals) p->setVisible(false);
    detail->setVisible(true); boardBtn.setVisible(true);
    resized(); repaint();
}

void MultiverseEditor::closeDetail() {
    detail->setVisible(false); boardBtn.setVisible(false);
    for (auto& p : pedals) { p->setVisible(true); p->refresh(); }
    setFocus(detail->getSlot());
    resized(); repaint();
}

void MultiverseEditor::showPatchMenu() {
    juce::PopupMenu m;
    m.addSectionHeader("FACTORY PATCHES");
    for (int i = 0; i < proc.getNumPrograms(); ++i) m.addItem(i + 1, juce::String(i + 1).paddedLeft('0', 2) + "  " + proc.getProgramName(i), true, i == proc.getCurrentProgram());
    m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(patchLcdArea)).withStandardItemHeight(34), [this](int r) {
        if (r > 0) { proc.loadFactoryPatch(r - 1); for (auto& p : pedals) p->refresh(); if (detail->isVisible()) detail->setSlot(detail->getSlot()); repaint(); }
    });
}

void MultiverseEditor::importClicked() {
    chooser = std::make_unique<juce::FileChooser>("Import Zoom effects (.ZDL / .ZD2 files or a folder)", MultiverseProcessor::getUserFolder(), "*.ZDL;*.zdl;*.ZD2;*.zd2");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::canSelectMultipleItems,
        [this](const juce::FileChooser& fc) {
            const auto files = fc.getResults();
            if (files.isEmpty()) return;
            const int before = (int)proc.getEngine().library.effects.size();
            const int found = proc.importFiles(files);
            message(juce::String(found) + " effects read, " + juce::String((int)proc.getEngine().library.effects.size() - before) + " new (see Imported in each menu)");
        });
}

void MultiverseEditor::mouseUp(const juce::MouseEvent& e) {
    if (patchLcdArea.contains(e.getPosition()) || patchNumArea.contains(e.getPosition())) showPatchMenu();
}

void MultiverseEditor::timerCallback() {
    t += 1.f / 30.f;
    if (detail->isVisible()) {
        detail->tick();
        if (proc.getFocusSlot() != detail->getSlot()) detail->setSlot(proc.getFocusSlot());
    } else for (auto& p : pedals) p->tick();
    if (proc.getFocusSlot() != focus) setFocus(proc.getFocusSlot());
    if (statusTicks > 0 && --statusTicks == 0) repaint(patchLcdArea);
    repaint(header);
}

void MultiverseEditor::paint(juce::Graphics& g) {
    const float sc = getWidth() / 1280.f;
    g.fillAll(juce::Colours::black);
    g.setColour(mvui::boardColour); g.fillRoundedRectangle(getLocalBounds().toFloat(), 18.f * sc);
    for (float y = 150.f * sc; y < getHeight(); y += 38.f * sc) {   // pedalboard rails
        g.setColour(mvui::railColour); g.fillRoundedRectangle(14.f * sc, y, getWidth() - 28.f * sc, 5.f * sc, 2.f * sc);
    }
    // header strip
    g.setColour(juce::Colour(0xff26272f)); g.fillRoundedRectangle(header.toFloat(), 12.f * sc);
    g.setColour(juce::Colour(0xff3a3c48)); g.drawRoundedRectangle(header.toFloat(), 12.f * sc, 1.5f);
    logoText.set("MULTIVERSE", logoArea.withTrimmedBottom((int)(34 * sc)).withTrimmedRight((int)(20 * sc)).toFloat(), "DYN", "MULTIVERSE-LOGO");
    logoText.draw(g, juce::Colour(0xffe9e9f0), t, juce::Colour(0xff26272f), 1.f);
    g.setColour(juce::Colour(0xff8a8ca0)); g.setFont(juce::Font(juce::FontOptions(13.f * sc, juce::Font::bold)));
    g.drawText("ECHOSCAPE  MULTI-STOMP", logoArea.withTrimmedTop((int)(58 * sc)), juce::Justification::topLeft);

    // patch number (7-segment) + patch name LCD
    g.setColour(juce::Colour(0xff120607)); g.fillRoundedRectangle(patchNumArea.toFloat(), 6.f * sc);
    const int num = proc.getCurrentProgram() + 1;
    auto digits = patchNumArea.toFloat().reduced(12.f * sc, 12.f * sc);
    const float dw = (digits.getWidth() - 8.f * sc) / 2.f;
    mvui::drawSevenSeg(g, digits.removeFromLeft(dw), (num / 10) % 10);
    digits.removeFromLeft(8.f * sc);
    mvui::drawSevenSeg(g, digits.removeFromLeft(dw), num % 10);

    g.setColour(mvui::lcdBg); g.fillRoundedRectangle(patchLcdArea.toFloat(), 6.f * sc);
    g.setColour(juce::Colour(0xff2c2f45)); g.drawRoundedRectangle(patchLcdArea.toFloat(), 6.f * sc, 1.5f);
    auto t = patchLcdArea.reduced((int)(18 * sc), (int)(10 * sc));
    const int pi = juce::jlimit(0, kNumFactoryPatches - 1, proc.getCurrentProgram());
    g.setColour(mvui::lcdInk); g.setFont(juce::Font(juce::FontOptions(26.f * sc, juce::Font::bold)));
    g.drawText(juce::String(kFactoryPatches[pi].name).toUpperCase(), t.removeFromTop(t.getHeight() / 2 + 4), juce::Justification::centredLeft);
    g.setColour(mvui::lcdDim); g.setFont(juce::Font(juce::FontOptions(14.f * sc)));
    int active = 0; for (int s = 0; s < kNumSlots; ++s) if (proc.getSlotEffect(s) != 0) ++active;
    g.drawText(statusTicks > 0 ? statusText : juce::String(kFactoryPatches[pi].genre).toUpperCase() + "  -  " + juce::String(active) + " PEDALS  -  " + juce::String(proc.getBpm(), 1) + " BPM",
               t, juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xff8a8ca0)); g.setFont(juce::Font(juce::FontOptions(12.f * sc, juce::Font::bold)));
    g.drawText("IN", inKnob.getBounds().withY(inKnob.getBottom()).withHeight((int)(16 * sc)), juce::Justification::centred);
    g.drawText("OUT", outKnob.getBounds().withY(outKnob.getBottom()).withHeight((int)(16 * sc)), juce::Justification::centred);
    // output meter LEDs between the gain knobs and the buttons
    const float lvl = juce::jmax(proc.meterL.load(), proc.meterR.load());
    for (int i = 0; i < 8; ++i) {
        const float th = juce::Decibels::decibelsToGain(-42.f + i * 6.f);
        const auto c = i >= 7 ? juce::Colour(0xffff2a2a) : (i >= 5 ? juce::Colour(0xffffc22a) : juce::Colour(0xff3cff6a));
        g.setColour(lvl >= th ? c : c.withAlpha(0.15f));
        g.fillRoundedRectangle(outKnob.getRight() + 14.f * sc, header.getBottom() - 22.f * sc - i * 10.f * sc, 10.f * sc, 7.f * sc, 2.f);
    }
}

void MultiverseEditor::paintOverChildren(juce::Graphics& g) {   // patch cables between the pedals
    if (detail->isVisible()) return;
    static const juce::uint32 cols[5] = { 0xffffcc33, 0xff33ccff, 0xffff5577, 0xff88ee55, 0xffcc88ff };
    const float sc = getWidth() / 1280.f;
    for (int i = 0; i + 1 < kNumSlots; ++i) {
        const auto a = pedals[(size_t)i]->getBounds(), b = pedals[(size_t)i + 1]->getBounds();
        const float y = a.getY() + 70.f * sc;
        juce::Path p; p.startNewSubPath((float)a.getRight() - 4.f * sc, y);
        p.cubicTo((float)a.getRight() + 10.f * sc, y - 34.f * sc, (float)b.getX() - 10.f * sc, y - 34.f * sc, (float)b.getX() + 4.f * sc, y);
        g.setColour(juce::Colours::black.withAlpha(0.4f)); g.strokePath(p, juce::PathStrokeType(8.f * sc), juce::AffineTransform::translation(0, 3.f * sc));
        g.setColour(juce::Colour(cols[i])); g.strokePath(p, juce::PathStrokeType(6.f * sc, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

void MultiverseEditor::resized() {
    const float sc = getWidth() / 1280.f;
    auto S = [sc](float x, float y, float w, float h) { return juce::Rectangle<float>(x * sc, y * sc, w * sc, h * sc).toNearestInt(); };
    header = S(14, 12, 1252, 110);
    logoArea = S(36, 22, 280, 90);
    patchNumArea = S(330, 26, 96, 82);
    patchLcdArea = S(440, 26, 420, 82);
    inKnob.setBounds(S(876, 32, 52, 52));
    outKnob.setBounds(S(944, 32, 52, 52));
    importBtn.setBounds(S(1040, 44, 100, 38));
    boardBtn.setBounds(S(1040, 44, 210, 38));
    rescanBtn.setBounds(S(1150, 44, 100, 38));
    boardArea = S(24, 140, 1232, 646);
    for (int i = 0; i < kNumSlots; ++i) pedals[(size_t)i]->setBounds(S(24.f + i * 209.f, 140, 191, 636));
    detail->setBounds(S(14, 134, 1252, 652));
    // in the edit page the BOARD button takes IMPORT's spot; IMPORT/RESCAN stay available on the board
    if (detail->isVisible()) { importBtn.setVisible(false); rescanBtn.setVisible(false); }
    else { importBtn.setVisible(true); rescanBtn.setVisible(true); }
}

// ═════════════════════════════════ DetailView (one pedal, full screen) ═════════════════════════════════
static const char* kCats[11] = { "DYN", "FLT", "DRV", "AMP", "CAB", "MOD", "SFX", "DLY", "REV", "PDL", "EQ" };

DetailView::DetailView(MultiverseProcessor& p) : proc(p) {
    for (int i = 0; i < 11; ++i) {
        auto& b = catButtons[(size_t)i];
        b.setButtonText(kCats[i]);
        b.setColour(juce::TextButton::textColourOffId, mvui::categoryColour(kCats[i]));
        b.onClick = [this, i] { showCategory(kCats[i]); };
        addAndMakeVisible(b);
    }
    list.setRowHeight(34);
    list.setColour(juce::ListBox::backgroundColourId, mvui::lcdBg);
    list.setColour(juce::ListBox::outlineColourId, juce::Colour(0xff2c2f45));
    list.setOutlineThickness(1);
    addAndMakeVisible(list);
    for (int k = 0; k < kKnobsPerSlot; ++k) {
        auto& s = knobs[(size_t)k];
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 110, 22);
        s.setColour(juce::Slider::textBoxTextColourId, mvui::lcdInk);
        s.setColour(juce::Slider::textBoxBackgroundColourId, mvui::lcdBg);
        s.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        s.setMouseDragSensitivity(260);
        s.onDragStart = [this, k] { lastKnob = k; repaint(helpArea); };
        s.onValueChange = [this] { repaint(lcdArea); };
        addAndMakeVisible(s);
    }
    prevFx.onClick = [this] { auto& lib = proc.getEngine().library.effects; const int cur = proc.getSlotEffect(slot); const int n = (int)lib.size();
        for (int i = 1; i < n; ++i) { const int c = ((cur - i) % n + n) % n; if (c && (lib[(size_t)cur].cat == "---" || lib[(size_t)c].cat == lib[(size_t)cur].cat)) { proc.selectEffect(slot, c); break; } } rebuild(); };
    nextFx.onClick = [this] { auto& lib = proc.getEngine().library.effects; const int cur = proc.getSlotEffect(slot); const int n = (int)lib.size();
        for (int i = 1; i < n; ++i) { const int c = (cur + i) % n; if (c && (lib[(size_t)cur].cat == "---" || lib[(size_t)c].cat == lib[(size_t)cur].cat)) { proc.selectEffect(slot, c); break; } } rebuild(); };
    prevSlot.onClick = [this] { setSlot((slot + kNumSlots - 1) % kNumSlots); if (onSlotChange) onSlotChange(slot); };
    nextSlot.onClick = [this] { setSlot((slot + 1) % kNumSlots); if (onSlotChange) onSlotChange(slot); };
    for (auto* b : { &prevFx, &nextFx, &prevSlot, &nextSlot }) addAndMakeVisible(*b);
    addAndMakeVisible(footswitch);
}

void DetailView::setSlot(int s) {
    slot = juce::jlimit(0, kNumSlots - 1, s);
    onAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, MultiverseProcessor::onId(slot), footswitch);
    shownEffect = -1; lastKnob = -1;
    rebuild();
}

void DetailView::rebuild() {
    shownEffect = proc.getSlotEffect(slot);
    const EffectDef* d = proc.getSlotDef(slot);
    if (d->cat != "---") category = d->cat;
    for (int k = 0; k < kKnobsPerSlot; ++k) {
        auto& s = knobs[(size_t)k];
        atts[(size_t)k].reset();
        const bool used = k < (int)d->params.size();
        s.setVisible(used);
        if (!used) continue;
        const ParamDef& p = d->params[(size_t)k];
        const int sl = slot;
        s.textFromValueFunction = [this, sl, k](double v) { return proc.knobValueText(sl, k, (float)v); };
        s.valueFromTextFunction = [d, k](const juce::String& t) { const int mx = d->params[(size_t)k].max; return mx > 0 ? juce::jlimit(0.0, 1.0, t.getDoubleValue() / mx) : 0.0; };
        s.setColour(juce::Slider::rotarySliderFillColourId, mvui::categoryColour(d->cat));
        atts[(size_t)k] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.apvts, MultiverseProcessor::knobId(slot, k), s);
        if (p.max > 0 && p.max <= 200) s.setRange(0.0, 1.0, 1.0 / p.max); else s.setRange(0.0, 1.0, 0.0);
        s.setTooltip(juce::String(p.help));
        s.updateText();
    }
    showCategory(category);
    resized(); repaint();
}

void DetailView::showCategory(const std::string& cat) {
    category = cat;
    rows.clear();
    rows.push_back(0);   // "Empty" always first
    auto& lib = proc.getEngine().library.effects;
    for (size_t i = 1; i < lib.size(); ++i) if (lib[i].cat == cat) rows.push_back((int)i);
    list.updateContent();
    const int cur = proc.getSlotEffect(slot);
    for (size_t r = 0; r < rows.size(); ++r) if (rows[r] == cur) { list.selectRow((int)r, false, true); list.scrollToEnsureRowIsOnscreen((int)r); }
    for (int i = 0; i < 11; ++i) catButtons[(size_t)i].setToggleState(cat == kCats[i], juce::dontSendNotification);
    list.repaint(); repaint();
}

void DetailView::paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) {
    if (row < 0 || row >= (int)rows.size()) return;
    const EffectDef& e = proc.getEngine().library.effects[(size_t)rows[(size_t)row]];
    const auto col = mvui::categoryColour(e.cat);
    if (selected) { g.setColour(mvui::categoryColour(category).withAlpha(0.35f)); g.fillRect(0, 0, w, h); }
    g.setColour(selected ? juce::Colours::white : mvui::lcdInk.withAlpha(0.85f));
    g.setFont(juce::Font(juce::FontOptions(17.f, juce::Font::bold)));
    g.drawText(rows[(size_t)row] == 0 ? juce::String("EMPTY") : juce::String(e.name).toUpperCase(), 14, 0, w / 2, h, juce::Justification::centredLeft);
    g.setColour(mvui::lcdDim); g.setFont(juce::Font(juce::FontOptions(12.f)));
    juce::String tag = e.imported ? "imported: " + juce::String(e.origin) : juce::String(e.origin);
    if (e.bass) tag = "bass  " + tag;
    g.drawFittedText(tag, w / 2, 0, w / 2 - 12, h, juce::Justification::centredRight, 1);
    g.setColour(col.withAlpha(0.15f)); g.drawHorizontalLine(h - 1, 0.f, (float)w);
}

void DetailView::listBoxItemClicked(int row, const juce::MouseEvent&) {
    if (row < 0 || row >= (int)rows.size()) return;
    proc.selectEffect(slot, rows[(size_t)row]);
    rebuild();
}

void DetailView::tick() {
    t += 1.f / 30.f;
    if (proc.getSlotEffect(slot) != shownEffect) rebuild();
    repaint(lcdArea); repaint(ledArea.expanded(10));
    repaint(plateArea.expanded(plateArea.getWidth() / 4, plateArea.getHeight() / 2));
    repaint(prevFx.getBounds().getUnion(nextFx.getBounds()).expanded(10, 10));
}

void DetailView::resized() {
    const float sc = getWidth() / 1252.f;
    auto S = [sc](float x, float y, float w, float h) { return juce::Rectangle<float>(x * sc, y * sc, w * sc, h * sc).toNearestInt(); };
    // big pedal (left)
    pedalArea = S(10, 6, 400, 640);
    ledArea = S(196, 26, 28, 28);
    lcdArea = S(40, 70, 340, 255);
    prevFx.setBounds(S(40, 338, 70, 40));
    nextFx.setBounds(S(310, 338, 70, 40));
    plateArea = S(40, 390, 340, 60);
    footswitch.setBounds(S(130, 468, 160, 150));
    // right side: slot arrows + category tabs + list, then knobs
    prevSlot.setBounds(S(430, 6, 120, 36));
    nextSlot.setBounds(S(1122, 6, 120, 36));
    infoArea = S(560, 6, 552, 36);
    const float tabW = 812.f / 11.f;
    for (int i = 0; i < 11; ++i) catButtons[(size_t)i].setBounds(S(430 + i * tabW, 50, tabW - 4, 34));
    list.setBounds(S(430, 90, 812, 196));
    knobArea = S(430, 298, 812, 300);
    const float cw = 812.f / 5.f;      // up to 5 per row, 2 rows
    for (int k = 0; k < kKnobsPerSlot; ++k) {
        const int r = k / 5, c = k % 5;
        labelAreas[(size_t)k] = S(430 + c * cw, 302 + r * 150, cw, 22);
        knobs[(size_t)k].setBounds(S(430 + c * cw + 18, 324 + r * 150, cw - 36, 122));
    }
    helpArea = S(430, 604, 812, 40);
}

void DetailView::paint(juce::Graphics& g) {
    const EffectDef* d = proc.getSlotDef(slot);
    const bool on = proc.apvts.getRawParameterValue(MultiverseProcessor::onId(slot))->load() > 0.5f;
    const auto col = mvui::categoryColour(d->cat);
    const float sc = getWidth() / 1252.f;

    // the big pedal
    auto r = pedalArea.toFloat();
    g.setColour(juce::Colours::black.withAlpha(0.45f)); g.fillRoundedRectangle(r.translated(5.f, 9.f), 26.f * sc);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a2b31), r.getX(), r.getY(), juce::Colour(0xff0b0c0f), r.getRight(), r.getBottom(), false));
    g.fillRoundedRectangle(r, 26.f * sc);
    g.setColour(juce::Colours::white.withAlpha(0.10f)); g.drawRoundedRectangle(r.reduced(2.f), 26.f * sc, 2.f);
    g.setColour(col.withAlpha(0.85f));
    g.fillRoundedRectangle(r.getX() + 50.f * sc, r.getY() + 5.f * sc, r.getWidth() - 100.f * sc, 4.f * sc, 2.f);
    g.fillRoundedRectangle(r.getX() + 50.f * sc, r.getBottom() - 9.f * sc, r.getWidth() - 100.f * sc, 4.f * sc, 2.f);
    mvui::drawLed(g, ledArea.toFloat(), on);
    drawBigLcd(g, lcdArea);
    g.setColour(col.withAlpha(0.12f)); g.fillRoundedRectangle(plateArea.toFloat(), 10.f * sc);
    g.setColour(col.withAlpha(0.7f)); g.drawRoundedRectangle(plateArea.toFloat().reduced(1.f), 10.f * sc, 1.5f);
    plateText.set(d->cat == "---" ? juce::String("EMPTY") : juce::String(d->name).toUpperCase(),
                  plateArea.toFloat().reduced(plateArea.getWidth() * 0.06f, plateArea.getHeight() * 0.16f), d->cat, juce::String(d->name));
    plateText.draw(g, col, t, juce::Colour(0xff17181d), d->cat == "---" ? 0.f : 1.f);
    const auto catBox = juce::Rectangle<int>(prevFx.getRight(), prevFx.getY(), nextFx.getX() - prevFx.getRight(), prevFx.getHeight());
    catText.set(mvui::categoryName(d->cat).toUpperCase(), catBox.toFloat().reduced(10.f, catBox.getHeight() * 0.18f), d->cat, juce::String(d->name) + "cat");
    catText.draw(g, col, t, juce::Colour(0xff141519), 0.6f);
    g.setColour(col); g.setFont(juce::Font(juce::FontOptions(16.f * sc, juce::Font::bold)));
    g.drawText("SLOT " + juce::String(slot + 1), pedalArea.withTop(pedalArea.getBottom() - (int)(28 * sc)), juce::Justification::centred);

    // info line
    g.setColour(mvui::lcdInk); g.setFont(juce::Font(juce::FontOptions(15.f * sc, juce::Font::bold)));
    juce::String info = "SLOT " + juce::String(slot + 1) + "  -  " + juce::String(d->name);
    if (d->cat != "---") info += "  -  voiced by " + juce::String(modelDescription(*d));
    g.drawFittedText(info, infoArea, juce::Justification::centred, 1);

    // knob panel
    g.setColour(juce::Colour(0xff22232b)); g.fillRoundedRectangle(knobArea.toFloat(), 12.f * sc);
    g.setColour(col.withAlpha(0.5f)); g.drawRoundedRectangle(knobArea.toFloat(), 12.f * sc, 1.5f);
    for (int k = 0; k < (int)d->params.size() && k < kKnobsPerSlot; ++k) {
        g.setColour(k == lastKnob ? juce::Colours::white : col);
        g.setFont(mvui::labelFont(d->cat, 16.f * sc));
        g.drawFittedText(juce::String(d->params[(size_t)k].name).toUpperCase(), labelAreas[(size_t)k], juce::Justification::centred, 1);
    }
    if (d->params.empty()) {
        g.setColour(mvui::lcdDim); g.setFont(juce::Font(juce::FontOptions(18.f * sc)));
        g.drawText(d->cat == "---" ? "Pick an effect from the list to put a pedal here." : "This effect has no knobs.", knobArea, juce::Justification::centred);
    }
    // help line for the last knob touched (ZD2 descriptions), else a hint
    g.setColour(mvui::lcdDim); g.setFont(juce::Font(juce::FontOptions(15.f * sc)));
    juce::String help = "Touch a knob to see what it does. Values are the pedal's own steps.";
    if (lastKnob >= 0 && lastKnob < (int)d->params.size()) {
        const ParamDef& p = d->params[(size_t)lastKnob];
        help = juce::String(p.name) + ":  " + (p.help.empty() ? "range 0 to " + juce::String(p.max) + ", default " + juce::String(p.def) : juce::String(p.help));
    }
    g.drawFittedText(help, helpArea, juce::Justification::centred, 2);
}

// Big LCD: every knob of the effect at once, in the pedal's pixel style.
void DetailView::drawBigLcd(juce::Graphics& g, juce::Rectangle<int> area) {
    const EffectDef* d = proc.getSlotDef(slot);
    const bool on = proc.apvts.getRawParameterValue(MultiverseProcessor::onId(slot))->load() > 0.5f;
    {
        juce::Graphics lg(lcd);
        lg.fillAll(mvui::lcdBg);
        lg.setColour(mvui::lcdInk);
        lg.setFont(juce::Font(juce::FontOptions(15.f, juce::Font::bold)));
        lg.drawText(d->cat == "---" ? juce::String("EMPTY") : juce::String(d->name).toUpperCase(), 4, 2, 152, 16, juce::Justification::centredLeft, true);
        lg.fillRect(4, 19, 152, 1);
        lg.setFont(juce::Font(juce::FontOptions(10.f, juce::Font::bold)));
        for (int k = 0; k < (int)d->params.size() && k < kKnobsPerSlot; ++k) {
            const int y = 23 + k * 10;
            const float norm = proc.apvts.getRawParameterValue(MultiverseProcessor::knobId(slot, k))->load();
            lg.setColour(k == lastKnob ? juce::Colours::white : mvui::lcdInk.withAlpha(0.75f));
            lg.drawText(juce::String(d->params[(size_t)k].name).toUpperCase(), 4, y, 56, 10, juce::Justification::centredLeft, true);
            lg.setColour(mvui::lcdInk.withAlpha(0.2f)); lg.fillRect(62, y + 4, 50, 3);
            lg.setColour(mvui::lcdInk); lg.fillRect(62, y + 4, (int)(50 * norm), 3);
            lg.drawText(proc.knobValueText(slot, k, norm), 114, y, 42, 10, juce::Justification::centredRight, true);
        }
        if (!on && d->cat != "---") {
            lg.setColour(mvui::lcdBg.withAlpha(0.8f)); lg.fillRect(0, 21, 160, 99);
            lg.setColour(mvui::lcdInk); lg.setFont(juce::Font(juce::FontOptions(16.f, juce::Font::bold)));
            lg.drawText("BYPASS", 0, 60, 160, 18, juce::Justification::centred);
        }
    }
    g.setColour(juce::Colour(0xff0b0b0e)); g.fillRoundedRectangle(area.toFloat().expanded(6.f), 8.f);
    g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
    g.drawImage(lcd, area.toFloat(), juce::RectanglePlacement::stretchToFit);
    g.setColour(juce::Colours::black.withAlpha(0.18f));
    const float px = area.getHeight() / 120.f;
    if (px > 1.8f) for (float y = (float)area.getY(); y < area.getBottom(); y += px) g.drawHorizontalLine((int)y, (float)area.getX(), (float)area.getRight());
}
