// Multiverse by ECHOSCAPE — factory patches. Each slot names an effect ("CAT:Name") and raw Zoom knob values.
#pragma once
#include <string>
#include <vector>

namespace mv {

struct PatchSlot { const char* key; const char* knobs; };  // knobs: "Name=raw,Name=raw"
struct Patch { const char* name; const char* genre; PatchSlot slots[6]; };

inline const Patch kFactoryPatches[] = {
    { "Glitter Vox", "Hyperpop", {
        { "DYN:OptComp", "Drive=8,Tone=60" }, { "FLT:Exciter", "" }, { "MOD:PitchSHFT", "Shift=24,Bal=18,Fine=30" },
        { "DLY:StereoDly", "TimeL=2006,TimeR=2009,Mix=30" }, { "REV:ShimmerRv", "Mix=28" }, { "DLY:Mangle", "Mix=25" } } },
    { "Bit Arp Crunch", "Chiptune", {
        { "SFX:BitCrush", "Bit=4,SMPL=18,Bal=85" }, { "MOD:Slicer", "" }, { "FLT:SeqFLTR", "Speed=30,Reso=8" },
        { "DLY:MultiTapD", "Mix=30" }, { "REV:Room", "Mix=18" }, { "---:Empty", "" } } },
    { "Slush Wash", "Slushwave", {
        { "MOD:Detune", "" }, { "DLY:TapeEcho", "Time=520,F.B=55,Mix=45" }, { "MOD:Chorus", "" },
        { "REV:Hall", "Decay=27,Mix=60" }, { "REV:ShimmerRv", "Mix=40" }, { "FLT:SlowFLTR", "" } } },
    { "PlugnB Glide", "PlugnB", {
        { "DYN:OptComp", "Drive=6" }, { "MOD:Vibrato", "" }, { "DLY:StereoDly", "TimeL=2009,TimeR=2012,Mix=25" },
        { "REV:Plate", "Mix=30" }, { "---:Empty", "" }, { "---:Empty", "" } } },
    { "Silk Room", "Future R&B", {
        { "DYN:OptComp", "Drive=5,Tone=55" }, { "FLT:Exciter", "" }, { "MOD:SuperCho", "" },
        { "DLY:AnalogDly", "Time=4006,F.B=20,Mix=20" }, { "REV:HD", "Decay=55,Mix=35" }, { "---:Empty", "" } } },
    { "Idol Shine", "K-pop", {
        { "DYN:RackComp", "" }, { "FLT:Exciter", "" }, { "MOD:StereoCho", "" },
        { "DLY:StereoDly", "TimeL=2006,TimeR=2009,Mix=22" }, { "REV:Plate", "Mix=24" }, { "---:Empty", "" } } },
    { "Stutter Heaven", "Glitch", {
        { "DLY:Chopdly", "" }, { "DLY:Shatter", "" }, { "MOD:PitchSHFT", "Shift=0,Bal=40" },
        { "DLY:ReverseDL", "Bal=35" }, { "REV:ParticleR", "Mix=35" }, { "---:Empty", "" } } },
    { "Pixel Dungeon", "Chiptune", {
        { "SFX:Z-Syn", "" }, { "SFX:BitCrush", "Bit=6,SMPL=10" }, { "MOD:Tremolo", "" },
        { "DLY:AnalogDly", "Time=4006,F.B=45,Mix=35" }, { "REV:Spring", "Mix=25" }, { "---:Empty", "" } } },
    { "Galaxy Pad", "Ambient", {
        { "MOD:Ensemble", "" }, { "DLY:Galactic", "" }, { "DLY:Aurora", "Shimmer=60,Mix=50" },
        { "REV:Hall", "Decay=29,Mix=70" }, { "---:Empty", "" }, { "---:Empty", "" } } },
    { "Clean Stack", "Guitar", {
        { "DYN:Comp", "" }, { "DRV:OverDrive", "" }, { "AMP:FD", "" }, { "MOD:Chorus", "" }, { "DLY:AnalogDly", "" }, { "REV:Hall", "" } } },
};
constexpr int kNumFactoryPatches = (int)(sizeof(kFactoryPatches) / sizeof(kFactoryPatches[0]));

// Parses "Name=raw,Name=raw" into pairs.
inline std::vector<std::pair<std::string, int>> parseKnobs(const char* s) {
    std::vector<std::pair<std::string, int>> out;
    std::string cur(s ? s : "");
    size_t p = 0;
    while (p < cur.size()) {
        size_t c = cur.find(',', p); if (c == std::string::npos) c = cur.size();
        const std::string tok = cur.substr(p, c - p);
        const size_t eq = tok.find('=');
        if (eq != std::string::npos) out.emplace_back(tok.substr(0, eq), std::atoi(tok.c_str() + eq + 1));
        p = c + 1;
    }
    return out;
}

}  // namespace mv
