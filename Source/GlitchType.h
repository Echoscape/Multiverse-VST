// Multiverse by ECHOSCAPE — expressive "stereoscopic glitch" lettering for pedal names.
// Every category gets its own type treatment, every effect a seeded variation of it, and all of it gets the
// red/cyan anaglyph split plus glitch-slice bursts. Built from glyph paths so it needs no font files, which matters
// on MPC standalone. Optional: drop <CAT>.ttf / <CAT>.otf (e.g. DLY.ttf) into Documents/ECHOSCAPE/Multiverse/Fonts
// to use your own typeface for that category.
#pragma once
#include <JuceHeader.h>
#include <map>

namespace mvui {

enum class TypeStyle { Squash3D, Wavy, Slant, BlockExtrude, Stencil, Ghost, Pixel, EchoTrail, Bloom, Tall, Wire, Plain };

inline TypeStyle styleFor(const std::string& cat) {
    if (cat == "DYN") return TypeStyle::Squash3D;      // squeezed, extruded: compression you can see
    if (cat == "FLT") return TypeStyle::Wavy;          // letters ride a filter sweep
    if (cat == "DRV") return TypeStyle::Slant;         // hard italic, pushed
    if (cat == "AMP") return TypeStyle::BlockExtrude;  // chunky amp-logo block letters
    if (cat == "CAB") return TypeStyle::Stencil;       // flight-case stencil
    if (cat == "MOD") return TypeStyle::Ghost;         // chorus ghosts either side
    if (cat == "SFX") return TypeStyle::Pixel;         // 8-bit dot matrix
    if (cat == "DLY") return TypeStyle::EchoTrail;     // repeats trailing off
    if (cat == "REV") return TypeStyle::Bloom;         // glow / tail
    if (cat == "PDL") return TypeStyle::Tall;          // tall and narrow
    if (cat == "EQ") return TypeStyle::Wire;           // wireframe outline
    return TypeStyle::Plain;
}

inline uint32_t hashStr(const juce::String& s) { uint32_t h = 2166136261u; for (auto c : s) { h ^= (uint32_t)c; h *= 16777619u; } return h; }
inline float hash01(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return (x & 0xffffff) / 16777216.f; }

// ── optional user fonts ──
inline juce::Typeface::Ptr userTypeface(const std::string& cat) {
    static std::map<std::string, juce::Typeface::Ptr> cache;
    auto it = cache.find(cat);
    if (it != cache.end()) return it->second;
    juce::Typeface::Ptr tf;
    auto dir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("ECHOSCAPE/Multiverse/Fonts");
    for (auto ext : { ".ttf", ".otf", ".TTF", ".OTF" }) {
        auto f = dir.getChildFile(juce::String(cat) + ext);
        juce::MemoryBlock mb;
        if (f.existsAsFile() && f.loadFileAsData(mb)) { tf = juce::Typeface::createSystemTypefaceFor(mb.getData(), mb.getSize()); break; }
    }
    cache[cat] = tf;
    return tf;
}

inline juce::Font baseFont(const std::string& cat, float h, bool bold = true) {
    if (auto tf = userTypeface(cat)) return juce::Font(juce::FontOptions().withTypeface(tf).withHeight(h));
    return juce::Font(juce::FontOptions(h, bold ? juce::Font::bold : juce::Font::plain));
}

// Font for small labels (knob names) that echoes the category's style but stays readable.
inline juce::Font labelFont(const std::string& cat, float h) {
    auto f = baseFont(cat, h);
    switch (styleFor(cat)) {
        case TypeStyle::Squash3D: case TypeStyle::Tall: f.setHorizontalScale(0.78f); break;
        case TypeStyle::Ghost: f.setHorizontalScale(1.15f); break;
        case TypeStyle::Slant: case TypeStyle::EchoTrail: f.setItalic(true); break;
        case TypeStyle::Bloom: case TypeStyle::Wire: f = baseFont(cat, h, false); break;
        default: break;
    }
    return f;
}

// ── 5×7 dot-matrix font (SFX pedals) ──
inline const uint8_t* pixelGlyph(juce::juce_wchar c) {
    static const uint8_t blank[7] = {};
    static const struct { char c; uint8_t rows[7]; } g[] = {
        {'A',{14,17,17,31,17,17,17}},{'B',{30,17,17,30,17,17,30}},{'C',{14,17,16,16,16,17,14}},{'D',{30,17,17,17,17,17,30}},
        {'E',{31,16,16,30,16,16,31}},{'F',{31,16,16,30,16,16,16}},{'G',{14,17,16,23,17,17,15}},{'H',{17,17,17,31,17,17,17}},
        {'I',{14,4,4,4,4,4,14}},{'J',{7,2,2,2,2,18,12}},{'K',{17,18,20,24,20,18,17}},{'L',{16,16,16,16,16,16,31}},
        {'M',{17,27,21,21,17,17,17}},{'N',{17,17,25,21,19,17,17}},{'O',{14,17,17,17,17,17,14}},{'P',{30,17,17,30,16,16,16}},
        {'Q',{14,17,17,17,21,18,13}},{'R',{30,17,17,30,20,18,17}},{'S',{15,16,16,14,1,1,30}},{'T',{31,4,4,4,4,4,4}},
        {'U',{17,17,17,17,17,17,14}},{'V',{17,17,17,17,17,10,4}},{'W',{17,17,17,21,21,21,10}},{'X',{17,17,10,4,10,17,17}},
        {'Y',{17,17,10,4,4,4,4}},{'Z',{31,1,2,4,8,16,31}},{'0',{14,17,19,21,25,17,14}},{'1',{4,12,4,4,4,4,14}},
        {'2',{14,17,1,2,4,8,31}},{'3',{30,1,1,14,1,1,30}},{'4',{2,6,10,18,31,2,2}},{'5',{31,16,30,1,1,17,14}},
        {'6',{6,8,16,30,17,17,14}},{'7',{31,1,2,4,8,8,8}},{'8',{14,17,17,14,17,17,14}},{'9',{14,17,17,15,1,2,12}},
        {'-',{0,0,0,31,0,0,0}},{'.',{0,0,0,0,0,12,12}},{'+',{0,4,4,31,4,4,0}},{'/',{1,1,2,4,8,16,16}},{'_',{0,0,0,0,0,0,31}},
    };
    c = juce::CharacterFunctions::toUpperCase(c);
    for (auto& e : g) if (e.c == (char)c) return e.rows;
    return blank;
}

inline juce::Path pixelTextPath(const juce::String& text) {
    juce::Path p;
    float x = 0.f;
    for (auto c : text) {
        const uint8_t* rows = pixelGlyph(c);
        for (int r = 0; r < 7; ++r)
            for (int b = 0; b < 5; ++b)
                if (rows[r] & (16 >> b)) p.addRectangle(x + b * 1.f + 0.08f, r * 1.f + 0.08f, 0.84f, 0.84f);
        x += 6.f;
    }
    if (p.isEmpty()) p.addRectangle(0, 0, 0.01f, 7.f);
    return p;
}

// Rebuild a path with every point displaced (for the wave warp).
template <typename Fn> juce::Path warpPath(const juce::Path& src, Fn fn) {
    juce::Path out;
    juce::Path::Iterator it(src);
    while (it.next()) {
        auto P = [&](float x, float y) { return fn(juce::Point<float>(x, y)); };
        switch (it.elementType) {
            case juce::Path::Iterator::startNewSubPath: out.startNewSubPath(P(it.x1, it.y1)); break;
            case juce::Path::Iterator::lineTo: out.lineTo(P(it.x1, it.y1)); break;
            case juce::Path::Iterator::quadraticTo: out.quadraticTo(P(it.x1, it.y1), P(it.x2, it.y2)); break;
            case juce::Path::Iterator::cubicTo: out.cubicTo(P(it.x1, it.y1), P(it.x2, it.y2), P(it.x3, it.y3)); break;
            case juce::Path::Iterator::closePath: out.closeSubPath(); break;
        }
    }
    return out;
}

class GlitchText {
public:
    // Cheap to call every paint: the glyph path is only rebuilt when text, box or style change.
    void set(const juce::String& text, juce::Rectangle<float> box, const std::string& cat, const juce::String& seedKey = {}) {
        const auto st = styleFor(cat);
        const uint32_t sd = hashStr(seedKey.isEmpty() ? text : seedKey);
        if (text == txt && box == area && st == style && sd == seed && cat == category) return;
        txt = text; area = box; style = st; seed = sd; category = cat;
        rebuild();
    }

    // t = seconds (animation clock), bg = colour behind the text (for stencil bridges)
    void draw(juce::Graphics& g, juce::Colour main, float t, juce::Colour bg = juce::Colours::black, float intensity = 1.f) const {
        if (path.isEmpty()) return;
        const float h = area.getHeight();
        // glitch bursts: each piece of text gets its own rhythm
        const float period = 2.6f + hash01(seed) * 3.5f;
        const float ph = std::fmod(t / period + hash01(seed ^ 0x55u), 1.f);
        const bool burst = ph > 0.94f && intensity > 0.f;
        const int frame = (int)(t * 24.f);
        const float flick = hash01(seed ^ (uint32_t)frame) > 0.97f ? 1.f : 0.f;
        const float d = h * (0.045f + 0.05f * (float)burst + 0.03f * flick) * intensity;   // stereo separation

        auto layers = [&](juce::Graphics& gg) {
            juce::Graphics::ScopedSaveState s(gg);
            // anaglyph: cyan left eye, red right eye, then the real colour on top
            drawShape(gg, juce::Colour(0xff00e5ff).withAlpha(0.85f), -d, 0.f, true, bg);
            drawShape(gg, juce::Colour(0xffff1f4f).withAlpha(0.85f), d, d * 0.25f, true, bg);
            drawShape(gg, main, 0.f, 0.f, false, bg);
        };

        if (!burst) { layers(g); return; }
        // glitch: slice into horizontal strips and shove them sideways
        const int strips = 5 + (int)(hash01(seed ^ (uint32_t)(frame / 2)) * 5.f);
        const auto full = area.expanded(area.getWidth() * 0.2f, h * 0.4f);
        for (int i = 0; i < strips; ++i) {
            const float y0 = full.getY() + full.getHeight() * i / strips, y1 = full.getY() + full.getHeight() * (i + 1) / strips;
            const float shove = (hash01(seed * 31u + (uint32_t)i * 977u + (uint32_t)(frame / 2) * 131u) - 0.5f) * area.getWidth() * 0.16f;
            juce::Graphics::ScopedSaveState s(g);
            g.reduceClipRegion(juce::Rectangle<float>(full.getX() - 40.f, y0, full.getWidth() + 80.f, y1 - y0).toNearestInt());
            g.addTransform(juce::AffineTransform::translation(shove, 0.f));
            layers(g);
        }
    }

private:
    void rebuild() {
        juce::Path raw;
        const float h = area.getHeight();
        const float v1 = hash01(seed), v2 = hash01(seed ^ 0xabcdu), v3 = hash01(seed ^ 0x1234u);
        if (style == TypeStyle::Pixel) {
            raw = pixelTextPath(txt);
        } else {
            juce::Font f = baseFont(category, h, style != TypeStyle::Bloom && style != TypeStyle::Wire);
            switch (style) {
                case TypeStyle::Squash3D: f.setHorizontalScale(0.62f + v1 * 0.12f); break;
                case TypeStyle::Tall: f.setHorizontalScale(0.5f + v1 * 0.1f); break;
                case TypeStyle::Ghost: f.setHorizontalScale(1.2f + v1 * 0.25f); break;
                case TypeStyle::BlockExtrude: f.setHorizontalScale(0.9f); break;
                default: break;
            }
            juce::GlyphArrangement ga;
            ga.addLineOfText(f, txt, 0.f, 0.f);
            ga.createPath(raw);
            if (style == TypeStyle::Slant || style == TypeStyle::EchoTrail)
                raw.applyTransform(juce::AffineTransform::shear(-(0.22f + v2 * 0.2f) * (style == TypeStyle::EchoTrail ? 0.6f : 1.f), 0.f));
            if (style == TypeStyle::Wavy) {
                const auto b = raw.getBounds();
                const float freq = 1.5f + v2 * 2.5f, amp = b.getHeight() * (0.09f + v3 * 0.08f);
                raw = warpPath(raw, [&](juce::Point<float> p) { return juce::Point<float>(p.x, p.y + std::sin((p.x - b.getX()) / b.getWidth() * juce::MathConstants<float>::twoPi * freq / 2.f) * amp); });
            }
        }
        // fit into the box, leaving room for extrusion / echoes
        auto box = area;
        if (style == TypeStyle::Squash3D || style == TypeStyle::BlockExtrude) box = box.withTrimmedRight(h * 0.15f).withTrimmedBottom(h * 0.15f);
        if (style == TypeStyle::EchoTrail) box = box.withTrimmedRight(box.getWidth() * 0.12f);
        if (style == TypeStyle::Ghost) box = box.reduced(box.getWidth() * 0.05f, 0.f);
        path = raw;
        if (!path.getBounds().isEmpty())
            path.applyTransform(juce::RectanglePlacement(juce::RectanglePlacement::centred).getTransformToFit(path.getBounds(), box.reduced(1.f)));
        extrudeDir = juce::Point<float>(v3 > 0.5f ? 1.f : -1.f, 1.f);
    }

    void drawShape(juce::Graphics& g, juce::Colour c, float dx, float dy, bool ghostLayer, juce::Colour bg) const {
        const float h = area.getHeight();
        const auto at = juce::AffineTransform::translation(dx, dy);
        const bool wire = style == TypeStyle::Wire;
        auto put = [&](juce::Colour col, juce::AffineTransform tr) {
            g.setColour(col);
            if (wire) g.strokePath(path, juce::PathStrokeType(juce::jmax(1.2f, h * 0.035f)), tr);
            else g.fillPath(path, tr);
        };
        if (ghostLayer) { put(c, at); return; }
        switch (style) {
            case TypeStyle::Squash3D: case TypeStyle::BlockExtrude: {   // stacked depth layers
                const int depth = style == TypeStyle::BlockExtrude ? 9 : 6;
                const float step = h * (style == TypeStyle::BlockExtrude ? 0.016f : 0.018f);
                for (int i = depth; i > 0; --i)
                    put(c.darker(1.6f).interpolatedWith(c, 1.f - i / (float)depth * 0.8f).withMultipliedAlpha(0.95f),
                        at.translated(extrudeDir.x * step * i, extrudeDir.y * step * i));
                if (style == TypeStyle::BlockExtrude) { g.setColour(juce::Colours::white.withAlpha(0.7f)); g.strokePath(path, juce::PathStrokeType(h * 0.03f), at); }
                put(c, at);
                break;
            }
            case TypeStyle::Ghost:
                put(c.withAlpha(0.3f), at.translated(-area.getWidth() * 0.035f, 0.f));
                put(c.withAlpha(0.3f), at.translated(area.getWidth() * 0.035f, 0.f));
                put(c, at);
                break;
            case TypeStyle::EchoTrail:
                for (int i = 4; i > 0; --i) put(c.withAlpha(0.12f + 0.12f * (4 - i)), at.translated(area.getWidth() * 0.03f * i, 0.f));
                put(c, at);
                break;
            case TypeStyle::Bloom:
                g.setColour(c.withAlpha(0.12f)); g.strokePath(path, juce::PathStrokeType(h * 0.22f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), at);
                g.setColour(c.withAlpha(0.25f)); g.strokePath(path, juce::PathStrokeType(h * 0.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), at);
                put(c.brighter(0.4f), at);
                break;
            case TypeStyle::Stencil: {
                put(c, at);
                g.setColour(bg);   // stencil bridges cut through the letters
                const auto b = path.getBounds();
                for (int i = 1; i <= 2; ++i) g.fillRect(juce::Rectangle<float>(b.getX() - 2.f, b.getY() + b.getHeight() * i / 3.f - h * 0.03f, b.getWidth() + 4.f, h * 0.06f).translated(dx, dy));
                break;
            }
            default: put(c, at); break;
        }
    }

    juce::String txt;
    juce::Rectangle<float> area;
    TypeStyle style = TypeStyle::Plain;
    uint32_t seed = 0;
    std::string category;
    juce::Path path;
    juce::Point<float> extrudeDir{ 1.f, 1.f };
};

}  // namespace mvui
