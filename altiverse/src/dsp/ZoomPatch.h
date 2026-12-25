// Multiverse by ECHOSCAPE — Zoom patch importer.
// Reads Zoom patch files and turns each patch into a 6-slot Multiverse chain:
//   * ToneLib containers (.ms50g .ms60b .ms70cdr .g1on .g1xon .b1on .b1xon .zg1f .zg1xf .zb1f .zb1xf .zg5n .zg3n .zg3xn .zb3n,
//     plus their *_Backup bank files): a length prefix + ZIP holding ToneLib.data (XML with one SysEx or PTCF dump per patch)
//   * Guitar Lab / Handy Guitar Lab .zptc files (PTCF)
// Two dump layouts are understood:
//   * MultiStomp / "on" series SysEx (F0 52 00 dev 28 ... F7, 7-bit packed): 18-byte effect blocks,
//     on/off bit 0, effect ID in bits 1-28 (flag bits 14 and 22 masked), knobs at bits 29/42/55 then 8-bit fields
//     (layout measured against the MS-70CDR/MS-50G patches in ECHOSCAPE's collection: ~97% of knobs in range).
//   * PTCF (Four / n / MS+ series): EDTB blocks of 24 bytes, on/off bit 0, ID bits 1-29, knobs 5×12 / 3×8 / 4×12 bits.
// Effect IDs resolve through ZoomIds.h. IDs with no known name fall back to a stand-in effect of the same category,
// flagged as approximate. Header-only C++17, no JUCE, no OS calls beyond <fstream>.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include "Engine.h"
#include "ZoomIds.h"

namespace mv {

// ─────────────────────────────── tiny inflate (RFC 1951) ───────────────────────────────
class Inflate {
public:
    static bool run(const uint8_t* src, size_t n, std::vector<uint8_t>& out, size_t limit = 64u << 20) {
        Inflate z(src, n, out, limit);
        return z.go();
    }
private:
    struct Huff { uint16_t count[16]{}; uint16_t sym[320]{}; };
    const uint8_t* s; size_t n, pos = 0; uint32_t bitbuf = 0; int bitcnt = 0; std::vector<uint8_t>& o; size_t limit; bool err = false;
    Inflate(const uint8_t* src, size_t len, std::vector<uint8_t>& out, size_t lim) : s(src), n(len), o(out), limit(lim) {}
    int bits(int need) {
        while (bitcnt < need) { if (pos >= n) { err = true; return 0; } bitbuf |= (uint32_t)s[pos++] << bitcnt; bitcnt += 8; }
        const int v = (int)(bitbuf & ((1u << need) - 1)); bitbuf >>= need; bitcnt -= need; return v;
    }
    static void build(Huff& h, const uint8_t* len, int nsym) {
        std::memset(h.count, 0, sizeof(h.count));
        for (int i = 0; i < nsym; ++i) h.count[len[i]]++;
        h.count[0] = 0;
        uint16_t offs[16]; offs[1] = 0;
        for (int i = 1; i < 15; ++i) offs[i + 1] = (uint16_t)(offs[i] + h.count[i]);
        for (int i = 0; i < nsym; ++i) if (len[i]) h.sym[offs[len[i]]++] = (uint16_t)i;
    }
    int decode(const Huff& h) {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; ++len) {
            code |= bits(1); if (err) return -1;
            const int count = h.count[len];
            if (code - count < first) return h.sym[index + (code - first)];
            index += count; first += count; first <<= 1; code <<= 1;
        }
        err = true; return -1;
    }
    bool codes(const Huff& lit, const Huff& dist) {
        static const uint16_t lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
        static const uint8_t lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
        static const uint16_t dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
        static const uint8_t dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
        for (;;) {
            int sym = decode(lit); if (err || sym < 0) return false;
            if (sym < 256) { if (o.size() >= limit) return false; o.push_back((uint8_t)sym); continue; }
            if (sym == 256) return true;
            sym -= 257; if (sym >= 29) return false;
            const int len = lbase[sym] + bits(lext[sym]);
            const int ds = decode(dist); if (err || ds < 0 || ds >= 30) return false;
            const size_t d = (size_t)(dbase[ds] + bits(dext[ds]));
            if (err || d > o.size() || o.size() + (size_t)len > limit) return false;
            for (int i = 0; i < len; ++i) o.push_back(o[o.size() - d]);
        }
    }
    bool go() {
        int last;
        do {
            last = bits(1); const int type = bits(2); if (err) return false;
            if (type == 0) {
                bitbuf = 0; bitcnt = 0;
                if (pos + 4 > n) return false;
                const unsigned len = s[pos] | (unsigned)s[pos + 1] << 8; pos += 4;
                if (pos + len > n || o.size() + len > limit) return false;
                o.insert(o.end(), s + pos, s + pos + len); pos += len;
            } else if (type == 1) {
                static Huff lit, dist; static bool built = false;
                if (!built) {
                    uint8_t l[288]; int i = 0;
                    for (; i < 144; ++i) l[i] = 8; for (; i < 256; ++i) l[i] = 9; for (; i < 280; ++i) l[i] = 7; for (; i < 288; ++i) l[i] = 8;
                    build(lit, l, 288);
                    uint8_t d[30]; for (auto& x : d) x = 5; build(dist, d, 30);
                    built = true;
                }
                if (!codes(lit, dist)) return false;
            } else if (type == 2) {
                const int nlen = bits(5) + 257, ndist = bits(5) + 1, ncode = bits(4) + 4;
                if (err || nlen > 286 || ndist > 30) return false;
                static const uint8_t order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
                uint8_t lens[320]{};
                for (int i = 0; i < ncode; ++i) lens[order[i]] = (uint8_t)bits(3);
                Huff lc; build(lc, lens, 19);
                uint8_t all[320]{}; int idx = 0;
                while (idx < nlen + ndist) {
                    int sym = decode(lc); if (err || sym < 0) return false;
                    if (sym < 16) { all[idx++] = (uint8_t)sym; continue; }
                    int rep = 0; uint8_t val = 0;
                    if (sym == 16) { if (idx == 0) return false; val = all[idx - 1]; rep = 3 + bits(2); }
                    else if (sym == 17) rep = 3 + bits(3); else rep = 11 + bits(7);
                    if (idx + rep > nlen + ndist) return false;
                    while (rep--) all[idx++] = val;
                }
                Huff lit, dist; build(lit, all, nlen); build(dist, all + nlen, ndist);
                if (!codes(lit, dist)) return false;
            } else return false;
        } while (!last);
        return true;
    }
};

// ─────────────────────────────── patch model ───────────────────────────────
struct ZoomPatchSlot {
    int effect = 0;            // Multiverse library index (0 = empty)
    bool on = true;
    bool approx = false;       // stand-in effect: the Zoom effect's name isn't known
    std::array<int, 16> raw{};
    bool hasRaw = false;
};
struct ZoomPatch {
    std::string name, desc, file, format;
    std::array<ZoomPatchSlot, kNumSlots> slots{};
    int effectsInFile = 0, approx = 0, dropped = 0;
};

class ZoomPatchReader {
public:
    static bool isPatchFile(const std::string& path) {
        const std::string e = ext(path);
        static const char* exts[] = { "zptc", "ms50g", "ms60b", "ms70cdr", "g1on", "g1xon", "g1xon-k", "b1on", "b1xon", "zg1f", "zg1xf", "zb1f", "zb1xf",
                                      "zg5n", "zg3n", "zg3xn", "zb3n", "zg1xf_backup", "g1xon_backup", "zb1xf_backup", "zg5n_backup", "ms50g_backup", "ms70cdr_backup" };
        for (auto* x : exts) if (e == x) return true;
        return false;
    }
    // All patches in one file (bank backups hold many).
    static std::vector<ZoomPatch> load(const std::string& path, const Library& lib) {
        std::vector<ZoomPatch> out;
        std::vector<uint8_t> d;
        if (!readFile(path, d)) return out;
        const std::string e = ext(path);
        const bool bass = e.find("b1") != std::string::npos || e.find("b3") != std::string::npos || e.find("60b") != std::string::npos;
        const std::string fileName = baseName(path);
        auto finish = [&](ZoomPatch&& p) { p.file = fileName; out.push_back(std::move(p)); };
        if (d.size() >= 4 && std::memcmp(d.data(), "PTCF", 4) == 0) {
            ZoomPatch p; p.file = fileName; if (decodePtcf(d, lib, bass, p)) { if (p.name.empty()) p.name = stem(fileName); p.format = "Guitar Lab .zptc"; finish(std::move(p)); }
            return out;
        }
        std::string xml;
        if (!toneLibXml(d, xml)) return out;
        size_t at = 0;
        while ((at = xml.find("<patch", at)) != std::string::npos) {
            const size_t endTag = xml.find('>', at); if (endTag == std::string::npos) break;
            const std::string head = xml.substr(at, endTag - at);
            const size_t dataAt = xml.find("<data", endTag); if (dataAt == std::string::npos) break;
            const size_t dataEnd = xml.find("/>", dataAt); if (dataEnd == std::string::npos) break;
            const std::string data = xml.substr(dataAt, dataEnd - dataAt);
            at = dataEnd;
            std::vector<uint8_t> dump; hexList(attr(data, "dump"), dump);
            ZoomPatch p; p.file = fileName;
            p.name = unescape(attr(head, "name")); p.desc = unescape(attr(head, "desc"));
            bool ok = false;
            if (dump.size() >= 4 && std::memcmp(dump.data(), "PTCF", 4) == 0) { ok = decodePtcf(dump, lib, bass, p); p.format = "ToneLib (PTCF)"; }
            else if (dump.size() > 8 && dump[0] == 0xF0 && dump[1] == 0x52) { ok = decodeSysex(dump, lib, p); p.format = "ToneLib (MultiStomp)"; }
            if (ok) { if (p.name.empty()) p.name = stem(fileName); p.name = trim(p.name); finish(std::move(p)); }
        }
        return out;
    }

    // ── helpers (public for tests) ──
    static bool readFile(const std::string& path, std::vector<uint8_t>& d) {
        std::ifstream f(path, std::ios::binary); if (!f) return false;
        f.seekg(0, std::ios::end); const auto sz = (size_t)f.tellg(); f.seekg(0);
        if (sz == 0 || sz > (32u << 20)) return false;
        d.resize(sz); f.read((char*)d.data(), (std::streamsize)sz); return (bool)f;
    }
    static bool toneLibXml(const std::vector<uint8_t>& d, std::string& xml) {
        // 4-byte header, then a ZIP local file entry "ToneLib.data"
        for (size_t z = 0; z + 30 < d.size() && z < 64; ++z) {
            if (!(d[z] == 'P' && d[z + 1] == 'K' && d[z + 2] == 3 && d[z + 3] == 4)) continue;
            const int method = d[z + 8] | d[z + 9] << 8;
            const size_t nameLen = d[z + 26] | d[z + 27] << 8, extraLen = d[z + 28] | d[z + 29] << 8;
            const size_t start = z + 30 + nameLen + extraLen;
            if (start >= d.size()) return false;
            std::vector<uint8_t> out;
            if (method == 0) out.assign(d.begin() + (long)start, d.end());
            else if (method != 8 || !Inflate::run(d.data() + start, d.size() - start, out)) return false;
            xml.assign(out.begin(), out.end());
            return true;
        }
        return false;
    }

private:
    static std::string ext(const std::string& p) {
        const size_t dot = p.find_last_of('.'); if (dot == std::string::npos) return {};
        std::string e = p.substr(dot + 1); for (auto& c : e) c = (char)std::tolower((unsigned char)c); return e;
    }
    static std::string baseName(const std::string& p) { const size_t s = p.find_last_of("/\\"); return s == std::string::npos ? p : p.substr(s + 1); }
    static std::string stem(const std::string& f) { const size_t d = f.find_last_of('.'); return d == std::string::npos ? f : f.substr(0, d); }
    static std::string trim(std::string s) { while (!s.empty() && (s.back() == ' ' || s.back() == '\0')) s.pop_back(); while (!s.empty() && s.front() == ' ') s.erase(0, 1); return s; }
    static std::string attr(const std::string& tag, const char* key) {
        const std::string k = std::string(" ") + key + "=\"";
        size_t a = tag.find(k); if (a == std::string::npos) { const std::string k2 = std::string("\n") + key + "=\""; a = tag.find(k2); if (a == std::string::npos) return {}; }
        a = tag.find('"', a) + 1; const size_t b = tag.find('"', a); return b == std::string::npos ? std::string() : tag.substr(a, b - a);
    }
    static std::string unescape(std::string s) {
        const char* from[] = { "&amp;", "&lt;", "&gt;", "&quot;", "&apos;", "&#10;", "&#13;" }; const char* to[] = { "&", "<", ">", "\"", "'", " ", "" };
        for (int i = 0; i < 7; ++i) { size_t p = 0; while ((p = s.find(from[i], p)) != std::string::npos) { s.replace(p, std::strlen(from[i]), to[i]); p += std::strlen(to[i]); } }
        std::string o; for (char c : s) if ((unsigned char)c >= 32 || c == ' ') o += c; return o;
    }
    static void hexList(const std::string& s, std::vector<uint8_t>& out) {
        int v = 0; bool have = false;
        for (char c : s) {
            int h = -1;
            if (c >= '0' && c <= '9') h = c - '0'; else if (c >= 'a' && c <= 'f') h = c - 'a' + 10; else if (c >= 'A' && c <= 'F') h = c - 'A' + 10;
            if (h >= 0) { v = v * 16 + h; have = true; }
            else if (c == ',') { if (have) out.push_back((uint8_t)v); v = 0; have = false; }
        }
        if (have) out.push_back((uint8_t)v);
    }
    // little-endian bit field from a byte span
    static uint32_t field(const uint8_t* b, size_t nbytes, int bit, int width) {
        uint32_t v = 0;
        for (int i = 0; i < width; ++i) {
            const int p = bit + i; if ((size_t)(p >> 3) >= nbytes) break;
            v |= (uint32_t)((b[p >> 3] >> (p & 7)) & 1) << i;
        }
        return v;
    }
    static int bitLen(int v) { int n = 0; while (v > 0) { ++n; v >>= 1; } return std::max(n, 1); }

    // ── ID resolution ──
    static int lookup(const Library& lib, std::initializer_list<int> families, uint32_t id) {
        for (int fam : families)
            for (int i = 0; i < kZoomIdCount; ++i)
                if (kZoomIds[i].family == fam && kZoomIds[i].id == id) { const int idx = lib.find(kZoomIds[i].key); if (idx > 0) return idx; }
        return 0;
    }
    static int standIn(const Library& lib, const char* cat, bool bass) {
        struct C { const char* cat; const char* keys[3]; };
        static const C table[] = { { "DYN", { "DYN:Comp", "DYN:OptComp", nullptr } }, { "FLT", { "FLT:AutoWah", "FLT:Cry", nullptr } },
                                   { "DRV", { "DRV:OverDrive", "DRV:TS Drive", nullptr } }, { "AMP", { "AMP:MATCH30", "AMP:MS 800", "AMP:FD" } },
                                   { "CAB", { "CAB:MS4x12", "CAB:UK2x12", nullptr } }, { "MOD", { "MOD:Chorus", "MOD:StereoCho", nullptr } },
                                   { "SFX", { "MOD:PitchSHFT", nullptr, nullptr } }, { "DLY", { "DLY:AnalogDly", "DLY:Delay", nullptr } },
                                   { "REV", { "REV:Hall", "REV:Room", nullptr } }, { "PDL", { "PDL:PedalWah", "PDL:PDL Vol", nullptr } } };
        if (bass && std::strcmp(cat, "AMP") == 0) { const int i = lib.find("AMP:AMPG SVT"); if (i > 0) return i; }
        if (bass && std::strcmp(cat, "CAB") == 0) { const int i = lib.find("CAB:SVT8x10"); if (i > 0) return i; }
        for (auto& c : table) if (std::strcmp(c.cat, cat) == 0) for (auto* k : c.keys) if (k) { const int i = lib.find(k); if (i > 0) return i; }
        return 0;
    }
    // legacy MultiStomp/on-series category codes (same as the ZDL header's type byte)
    static const char* legacyCat(uint32_t id, bool& bass) {
        bass = false;
        switch ((id >> 24) & 0x1F) {
            case 1: return "DYN"; case 2: return "FLT"; case 3: return "DRV"; case 4: return "AMP"; case 5: bass = true; return "AMP";
            case 6: return "MOD"; case 7: return "SFX"; case 8: return "DLY"; case 9: return "REV"; case 11: return "PDL";
            case 12: case 20: bass = true; return "DRV"; case 13: case 22: bass = true; return "AMP"; default: return "SFX";
        }
    }
    static const char* plusCat(uint32_t id, bool bassFamily) {
        switch ((id >> 24) & 0x1F) {
            case 1: return "DYN"; case 2: return "FLT"; case 3: return "DRV"; case 4: return bassFamily ? "AMP" : "AMP"; case 5: return bassFamily ? "AMP" : "CAB";
            case 6: return "MOD"; case 7: return "MOD"; case 8: return "DLY"; case 9: return "REV"; case 0x0b: return "REV"; case 0x0a: return "SFX"; default: return "SFX";
        }
    }

    // Amp/cab stand-ins: the Four/n series amp IDs aren't published, so pick a voice from the patch's own words
    // (name, description, file name) — artist, amp brand or genre — and pair the cab with it.
    static int voiceFor(const Library& lib, const ZoomPatch& p, bool cab, bool bass) {
        std::string t = " " + p.name + " " + p.desc + " " + p.file + " ";
        for (auto& c : t) c = (char)std::toupper((unsigned char)c);
        struct V { const char* words[10]; const char* amp; const char* cab; };
        static const V v[] = {
            { { "AMPEG", "SVT", nullptr }, "AMP:AMPG SVT", "CAB:SVT8x10" },
            { { "BOGNER", "BGN", "XTASY", "ECSTASY", nullptr }, "AMP:BGN", "CAB:BGN4x12" },
            { { "ENGL", "POWERBALL", nullptr }, "AMP:ENGL", "CAB:MS4x12" },
            { { "DIEZEL", "VH4", nullptr }, "AMP:DZ", "CAB:DZ4x12F" },
            { { "5150", "PEAVEY", "EVH", "6505", nullptr }, "AMP:ENGL", "CAB:MS4x12" },
            { { "MESA", "RECTI", "BOOGIE", "DUAL REC", nullptr }, "AMP:RectiDual", "CAB:RCT4x12" },
            { { "JCM", "MARSHALL", "PLEXI", "1959", "JTM", "SLASH", "AC/DC", "ACDC", nullptr }, "AMP:MS 1959", "CAB:MS4x12" },
            { { "ORANGE", "OR120", "ROCKERVERB", nullptr }, "AMP:ORG120", "CAB:ORG4x12" },
            { { "HIWATT", "GILMOUR", "FLOYD", nullptr }, "AMP:HW 100", "CAB:HW4x12" },
            { { "VOX", "AC30", "AC 30", "BEATLES", "U2", "EDGE", nullptr }, "AMP:UK 30A", "CAB:UK2x12" },
            { { "MATCHLESS", "DC30", "DC-30", nullptr }, "AMP:MATCH30", "CAB:MA2x12" },
            { { "FENDER", "TWIN", "DELUXE", "BASSMAN", "TWEED", "SRV", "HENDRIX", "MAYER", nullptr }, "AMP:FD TWIN-R", "CAB:FD2x12" },
            { { "METAL", "DJENT", "THRASH", "SLAYER", "METALLICA", "KORN", "TOOL", "GOJIRA", "PANTERA", "MESHUGGAH" }, "AMP:RectiDual", "CAB:RCT4x12" },
            { { " LEAD", "HI GAIN", "HIGAIN", "HI-GAIN", "SOLO", "DIST", "GRUNGE", "PUNK", "HARD ROCK", nullptr }, "AMP:MS 800", "CAB:MS4x12" },
            { { "CLEAN", "JAZZ", "FUNK", "COUNTRY", "SPANK", "CHIME", "WORSHIP", "AMBIENT", "SHOEGAZE", nullptr }, "AMP:FD TWIN-R", "CAB:FD2x12" },
        };
        for (auto& x : v) {
            if (bass && std::strcmp(x.amp, "AMP:AMPG SVT") != 0) continue;
            for (auto* w : x.words) if (w && t.find(w) != std::string::npos) { const int i = lib.find(cab ? x.cab : x.amp); if (i > 0) return i; }
        }
        return 0;
    }

    struct RawFx { uint32_t id; bool on; std::array<uint32_t, 12> v; int nv; bool legacy; uint64_t bitsLo, bitsHi; std::array<uint8_t, 24> block; };

    static void place(std::vector<RawFx>& fx, const Library& lib, ZoomPatch& p, bool legacy, int family, bool bass) {
        std::vector<ZoomPatchSlot> slots;
        for (auto& f : fx) {
            ZoomPatchSlot s; s.on = f.on;
            int idx = 0; bool b = false; const char* cat;
            if (legacy) { idx = lookup(lib, { kFamLegacy }, f.id); cat = legacyCat(f.id, b); }
            else {
                if (family == kFamMS60BP || bass) idx = lookup(lib, { kFamMS60BP, kFamMS50GP, kFamMS70CDRP, kFamMS200DP, kFamMS80IRP }, f.id);
                else if (family == kFamMS200DP) idx = lookup(lib, { kFamMS200DP, kFamMS50GP, kFamMS70CDRP }, f.id);
                else if (family == kFamMS80IRP) idx = lookup(lib, { kFamMS80IRP, kFamMS50GP }, f.id);
                else {
                    // Four / n series and MS-50G+/70CDR+: categories 3-5 differ between the guitar multis and the MS+ pedals,
                    // so only trust MS+ names for those on the MS+ pedals themselves.
                    const int c = (int)((f.id >> 24) & 0x1F);
                    const bool msplus = family == kFamMS50GP || family == kFamMS70CDRP;
                    if (msplus || (c != 4 && c != 5)) idx = lookup(lib, { kFamMS50GP, kFamMS70CDRP, kFamMS60BP, kFamMS200DP }, f.id);
                }
                cat = plusCat(f.id, bass); b = bass;
            }
            if (idx == 0) {
                if (std::strcmp(cat, "AMP") == 0 || std::strcmp(cat, "CAB") == 0) idx = voiceFor(lib, p, std::strcmp(cat, "CAB") == 0, b);
                if (idx == 0) idx = standIn(lib, cat, b);
                s.approx = idx > 0;
            }
            if (idx == 0) continue;
            s.effect = idx;
            const EffectDef* d = lib.get(idx);
            if (!s.approx) {
                // legacy knob widths follow each knob's range (measured); PTCF fields are fixed width
                static const int lOff[9] = { 29, 42, 55, 68, 76, 84, 92, 100, 108 }, lW[9] = { 13, 13, 13, 8, 8, 8, 8, 8, 8 };
                for (size_t k = 0; k < d->params.size() && k < 12; ++k) {
                    const int mx = d->params[k].max;
                    int v;
                    if (legacy) { if (k >= 9) break; v = (int)field(f.block.data(), 18, lOff[k], std::min(lW[k], bitLen(mx))); }
                    else v = (int)f.v[k];
                    s.raw[k] = std::clamp(v, 0, std::max(mx, 0));
                }
                s.hasRaw = true;
            }
            slots.push_back(s);
        }
        p.effectsInFile = (int)slots.size();
        // more effects than pedals (G5n/G1 Four chains hold up to 9): drop stand-ins first, then from the end
        while ((int)slots.size() > kNumSlots) {
            int drop = -1;
            for (int i = (int)slots.size() - 1; i >= 0; --i) if (slots[(size_t)i].approx && lib.get(slots[(size_t)i].effect)->cat == "CAB") { drop = i; break; }
            if (drop < 0) for (int i = (int)slots.size() - 1; i >= 0; --i) if (slots[(size_t)i].approx) { drop = i; break; }
            if (drop < 0) drop = (int)slots.size() - 1;
            slots.erase(slots.begin() + drop); ++p.dropped;
        }
        for (size_t i = 0; i < slots.size(); ++i) { p.slots[i] = slots[i]; if (slots[i].approx) ++p.approx; }
    }

    static bool decodeSysex(const std::vector<uint8_t>& dump, const Library& lib, ZoomPatch& p) {
        // F0 52 00 <dev> 28 <packed> F7
        size_t end = dump.size(); while (end > 0 && dump[end - 1] != 0xF7) --end;
        if (end < 8) return false;
        std::vector<uint8_t> u;
        for (size_t i = 5; i < end - 1; i += 8) {
            const uint8_t hi = dump[i];
            for (size_t j = 1; j < 8 && i + j < end - 1; ++j) u.push_back((uint8_t)(dump[i + j] | (((hi >> (j - 1)) & 1) << 7)));
        }
        const int nslots = u.size() >= 118 ? 6 : 5;
        if (u.size() < (size_t)nslots * 18) return false;
        std::vector<RawFx> fx;
        for (int s = 0; s < nslots; ++s) {
            RawFx f{}; std::memcpy(f.block.data(), &u[(size_t)s * 18], 18);
            f.on = (f.block[0] & 1) != 0;
            f.id = field(f.block.data(), 18, 1, 28) & 0x0F001FFFu;
            f.legacy = true;
            if (f.id == 0) continue;
            fx.push_back(f);
        }
        place(fx, lib, p, true, kFamLegacy, false);
        return true;
    }

    static bool decodePtcf(const std::vector<uint8_t>& d, const Library& lib, bool bass, ZoomPatch& p) {
        auto u32 = [&](size_t o) -> uint32_t { return o + 4 <= d.size() ? (uint32_t)d[o] | (uint32_t)d[o + 1] << 8 | (uint32_t)d[o + 2] << 16 | (uint32_t)d[o + 3] << 24 : 0u; };
        if (d.size() < 40) return false;
        const uint32_t nslots = std::min<uint32_t>(u32(12), 16);
        const uint32_t mask = u32(16);
        int family = -1;
        if (mask == 0x00080000u) family = kFamMS60BP;
        else if (mask == 0x00040000u) family = kFamMS50GP;
        else if (mask == 0x00100000u) family = kFamMS200DP;
        std::string shortName; for (int i = 26; i < 36; ++i) shortName += (char)(d[(size_t)i] >= 32 && d[(size_t)i] < 127 ? d[(size_t)i] : ' ');
        p.name = trim(p.name.empty() ? shortName : p.name);
        size_t at = 36 + 4 * (size_t)nslots;
        std::vector<RawFx> fx;
        while (at + 8 <= d.size()) {
            const std::string tag((const char*)&d[at], 4); const uint32_t len = u32(at + 4);
            const size_t body = at + 8; if (body + len > d.size()) break;
            if (tag == "EDTB") {
                for (size_t b = 0; b + 24 <= len; b += 24) {
                    RawFx f{}; std::memcpy(f.block.data(), &d[body + b], 24);
                    f.on = (f.block[0] & 1) != 0;
                    f.id = field(f.block.data(), 24, 1, 29);
                    if (f.id <= 1) continue;   // BLANK tile / empty unit
                    for (int k = 0; k < 5; ++k) f.v[(size_t)k] = field(f.block.data(), 24, 30 + 12 * k, 12);
                    for (int k = 0; k < 3; ++k) f.v[(size_t)(5 + k)] = field(f.block.data(), 24, 90 + 8 * k, 8);
                    for (int k = 0; k < 4; ++k) f.v[(size_t)(8 + k)] = field(f.block.data(), 24, 114 + 12 * k, 12);
                    fx.push_back(f);
                }
            } else if (tag == "NAME" && len > 0) {
                std::string n; for (size_t i = 0; i < len && d[body + i]; ++i) n += (char)d[body + i];
                n = trim(n); if (!n.empty() && p.name.size() <= shortName.size()) p.name = n;
            } else if (tag == "TXE1" && len > 0 && p.desc.empty()) {
                std::string n; for (size_t i = 0; i < len && d[body + i]; ++i) n += (char)((d[body + i] >= 32 && d[body + i] < 127) ? d[body + i] : ' ');
                p.desc = trim(n);
            }
            at = body + len;
        }
        place(fx, lib, p, false, family, bass || family == kFamMS60BP);
        return true;
    }
};

}  // namespace mv
