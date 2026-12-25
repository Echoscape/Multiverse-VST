// Multiverse by ECHOSCAPE — effect library: Zoom effect descriptors, knob mapping, ZDL/ZD2 import.
#pragma once
#include <cctype>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>
#include "Models.h"

namespace mv {

struct ParamDef {
    std::string name;
    int max = 100;
    int def = 50;
    std::string help;
    Role role = Role::Color;
    int roleIndex = 0;      // band number for EQ bands
    float bandFreq = 0.f;   // Hz, EQ bands only
};

struct EffectDef {
    std::string name;
    std::string cat;        // DYN FLT DRV AMP CAB MOD SFX DLY REV PDL EQ
    std::string origin;     // pedal pack(s) or file it came from
    bool tail = false;
    bool bass = false;
    bool imported = false;  // loaded at runtime from a user's ZDL/ZD2
    std::vector<ParamDef> params;
    ModelId model = ModelId::Pass;
    int variant = 0;
    std::string key() const { return cat + ":" + name; }
};

// ─────────────────────────────── name helpers ───────────────────────────────
inline std::string normName(const std::string& s) {
    std::string o;
    for (char c : s) if (std::isalnum((unsigned char)c)) o += (char)std::toupper((unsigned char)c);
    return o;
}
inline bool contains(const std::string& hay, const char* needle) { return hay.find(needle) != std::string::npos; }
inline bool any(const std::string& n, std::initializer_list<const char*> keys) { for (auto k : keys) if (contains(n, k)) return true; return false; }
inline bool exact(const std::string& n, std::initializer_list<const char*> keys) { for (auto k : keys) if (n == k) return true; return false; }

// "160", "3.2k", "12k", "800Hz" -> Hz (0 if not a frequency name)
inline float parseBandFreq(const std::string& raw) {
    std::string s; for (char c : raw) if (c != ' ') s += (char)std::tolower((unsigned char)c);
    if (s.empty() || !(std::isdigit((unsigned char)s[0]))) return 0.f;
    char* end = nullptr; double v = std::strtod(s.c_str(), &end);
    std::string rest = end ? std::string(end) : "";
    if (!rest.empty() && rest[0] == 'k') v *= 1000.0;
    else if (!rest.empty() && rest != "hz") return 0.f;
    return (v >= 20.0 && v <= 20000.0) ? (float)v : 0.f;
}

// ─────────────────────────────── Mapper ───────────────────────────────
// Picks a native model for a Zoom effect from its category + name, then gives every knob a role.
struct Mapper {
    static void pickModel(EffectDef& e) {
        const std::string n = normName(e.name);
        const std::string& c = e.cat;
        using M = ModelId;
        auto setM = [&](M m, int v = 0) { e.model = m; e.variant = v; };

        // Effects from the community ZoomMultistompZDL pack (all filed under Delay on the pedal)
        // 2026-12 update: MS Plus Effects, Matujuice pack, Zoom-ZDL-FX, Custom-Zoom-ZDL
        if (exact(n, { "LADDER" })) return setM(M::Ladder);
        if (exact(n, { "GRAINCLOUD", "GRANULAR", "GRDELAY" })) return setM(M::Granular);
        if (exact(n, { "FREEZER", "GLIDER", "WASHOUT" })) return setM(M::Freeze);
        if (exact(n, { "KICK" })) return setM(M::Drum, DrumModel::Kick);
        if (exact(n, { "HITS" })) return setM(M::Drum, DrumModel::Hits);
        if (exact(n, { "IMPACT", "TAKEOFF" })) return setM(M::Drum, DrumModel::Impact);
        if (exact(n, { "DRUMBOX", "DRUMBOXZ" })) return setM(M::Drum, DrumModel::Box);
        if (exact(n, { "METRO", "BPM" })) return setM(M::Drum, DrumModel::Metro);
        if (exact(n, { "MELODY" })) return setM(M::Arp);
        if (exact(n, { "DRONE" })) return setM(M::Drone);
        if (exact(n, { "PLUCK" })) return setM(M::Pluck);
        if (exact(n, { "ORGANSYNTH", "ORGANUM" })) return setM(M::Organ);
        if (exact(n, { "FMSYNTH", "FRETSYN", "OCTSYNTH", "SWEEPSYNTH", "VOXSYNTH", "KEYFM", "KEYSWEEP", "KEYSYNTH", "KEYWAVE", "KEYPOLY",
                       "KEYBAND", "ORCHESTRA", "SYNX2" })) return setM(M::Synth);
        if (exact(n, { "DIMENSION", "WIDER" })) return setM(M::Chorus, ChorusModel::Ensemble);
        if (exact(n, { "RINGER" })) return setM(M::RingMod);
        if (exact(n, { "SLAMDRIVE" })) return setM(M::Drive, DriveModel::BassDrive);
        if (exact(n, { "OSCDLY" })) return setM(M::Delay, DelayModel::Analog);
        if (exact(n, { "NAM5150" })) return setM(M::Amp, AmpModel::HiGain);
        if (exact(n, { "PXL441", "PLEXI", "JCM800" })) return setM(M::Amp, AmpModel::Crunch);
        if (exact(n, { "ENGL" })) return setM(M::Amp, AmpModel::HiGain);
        if (exact(n, { "CABSIMAMP" })) return setM(M::Cab);
        if (exact(n, { "DJFILTER" })) return setM(M::Wah, WahModel::Fixed);
        if (exact(n, { "GOOEY", "LOUDER" })) return setM(M::Comp);
        if (exact(n, { "KICKKILL" })) return setM(M::Eq);
        if (exact(n, { "GRDLOOP" })) return setM(M::Glitch);
        if (exact(n, { "RTCLOSET" })) return setM(M::Chorus, ChorusModel::Rotary);
        if (exact(n, { "SITARSIM" })) return setM(M::Comb);
        if (exact(n, { "FRETLESS" })) return setM(M::Wah, WahModel::Auto);
        if (n.size() > 2 && n.compare(n.size() - 2, 2, "V2") == 0) { EffectDef base = e; base.name = e.name.substr(0, e.name.size() - 3); pickModel(base); return setM(base.model, base.variant); }
        if (exact(n, { "SCOPE", "SPECTRUM", "RING", "SKULL", "LFO", "LINESEL", "SPLITTER" })) return setM(M::Pass);
        if (exact(n, { "MANGLE", "CHOPDLY", "DISSOLVE", "STASIS", "LOOP", "SHATTER", "MICROLM", "MICROLOOM", "TRGHLDDLY", "SCRUB", "EUGATE" })) return setM(M::Glitch);
        if (exact(n, { "GALACTIC", "HORIZON", "HORIZONL" })) return setM(M::Reverb, ReverbModel::Hall);
        if (exact(n, { "ROOMS", "ROOMS6" })) return setM(M::Reverb, ReverbModel::Room);
        if (exact(n, { "CLOUD", "AURORA" })) return setM(M::Reverb, ReverbModel::Shimmer);
        if (exact(n, { "SCORCH" })) return setM(M::Amp, AmpModel::HiGain);
        if (exact(n, { "DUSTBOX", "CORRUPT", "GENLOSS", "SGNL" })) return setM(M::LoFi);
        if (exact(n, { "HOTSPICE" })) return setM(M::Drive, DriveModel::Fuzz);
        if (exact(n, { "LOOPROLL" })) return setM(M::Glitch);
        if (exact(n, { "PHDIST" })) return setM(M::Phaser, PhaserModel::Phaser4);
        if (exact(n, { "DEFORM", "WAVEFOLD" })) return setM(M::Drive, DriveModel::Fold);
        if (exact(n, { "DIRTBOX" })) return setM(M::Drive, DriveModel::Fuzz);
        if (exact(n, { "OXIDE", "TONIC" })) return setM(M::Drive, DriveModel::Boost);
        if (exact(n, { "REWIRE" })) return setM(M::RingMod);
        if (exact(n, { "FLOWER", "SWEEP" })) return setM(M::Wah, WahModel::LfoFilter);
        if (exact(n, { "KLANG", "HOWL", "CARILLON" })) return setM(M::Comb);
        if (exact(n, { "CHIMERA" })) return setM(M::Synth);
        if (exact(n, { "TAFFY", "DUALSHFT" })) return setM(M::Pitch, PitchModel::Harmony);
        if (exact(n, { "ARRAKIS", "CHORAL" })) return setM(M::Chorus, ChorusModel::Ensemble);
        if (exact(n, { "SPIRAL", "DUBSIREN" })) return setM(M::Delay, DelayModel::Mod);
        if (exact(n, { "HYDRA", "DROPLETS", "GRIDDLY" })) return setM(M::Delay, DelayModel::MultiTap);
        if (exact(n, { "SPOOL", "REEL" })) return setM(M::Delay, DelayModel::Tape);
        if (exact(n, { "GYRE" })) return setM(M::Delay, DelayModel::PingPongV);
        if (exact(n, { "OTT" })) return setM(M::Comp);
        if (exact(n, { "SYNCEQ" })) return setM(M::StepFilter);
        if (exact(n, { "APAN", "BREATHER" })) return setM(M::Tremolo, TremoloModel::Pan);

        if (c == "DLY") {
            if (any(n, { "REVERSE" })) return setM(M::Delay, DelayModel::Reverse);
            if (any(n, { "TAPE", "ECHO", "DRIVEECHO" })) return setM(M::Delay, DelayModel::Tape);
            if (any(n, { "ANALOG", "CARBON", "STOMP" })) return setM(M::Delay, DelayModel::Analog);
            if (any(n, { "MULTI", "TAP" })) return setM(M::Delay, DelayModel::MultiTap);
            if (any(n, { "PITCH", "ICE", "SHIMMER" })) return setM(M::Delay, DelayModel::PitchDly);
            if (any(n, { "FILTER", "FLTR", "PHASE" })) return setM(M::Delay, DelayModel::FilterDly);
            if (any(n, { "LOFI", "DIRT" })) return setM(M::Delay, DelayModel::LoFi);
            if (any(n, { "DUAL", "STEREO" })) return setM(M::Delay, DelayModel::Dual);
            if (any(n, { "TREM" })) return setM(M::Delay, DelayModel::Trem);
            if (any(n, { "PING" })) return setM(M::Delay, DelayModel::PingPongV);
            if (any(n, { "MOD", "DYNA" })) return setM(M::Delay, DelayModel::Mod);
            if (any(n, { "LOOP" })) return setM(M::Glitch);
            return setM(M::Delay, DelayModel::Digital);
        }
        if (c == "REV") {
            if (any(n, { "ECHO", "SLAPBACK" })) return setM(M::Delay, DelayModel::Digital);
            if (any(n, { "SPRING" })) return setM(M::Reverb, ReverbModel::Spring);
            if (any(n, { "PLATE" })) return setM(M::Reverb, ReverbModel::Plate);
            if (any(n, { "SHIMMER", "HOLY", "SHIM" })) return setM(M::Reverb, ReverbModel::Shimmer);
            if (any(n, { "GATE" })) return setM(M::Reverb, ReverbModel::Gate);
            if (any(n, { "REVERSE" })) return setM(M::Reverb, ReverbModel::Reverse);
            if (any(n, { "PARTICLE", "SPACEHOLE", "MANGLED" })) return setM(M::Reverb, ReverbModel::Particle);
            if (any(n, { "LOFI" })) return setM(M::Reverb, ReverbModel::LoFiVerb);
            if (any(n, { "MOD", "TREM", "DYNA" })) return setM(M::Reverb, ReverbModel::ModVerb);
            if (any(n, { "CHURCH", "CAVE", "CATHED" })) return setM(M::Reverb, ReverbModel::Church);
            if (any(n, { "EARLY" })) return setM(M::Reverb, ReverbModel::Early);
            if (any(n, { "ROOM", "TILED", "AMBI", "CHAMBER", "AIR" })) return setM(M::Reverb, ReverbModel::Room);
            return setM(M::Reverb, ReverbModel::Hall);
        }
        if (c == "MOD") {
            if (any(n, { "RING" })) return setM(M::RingMod);
            if (any(n, { "FLANG", "FLNG" })) return setM(M::Flanger);
            if (any(n, { "VIBE" })) return setM(M::Phaser, PhaserModel::Vibe);
            if (any(n, { "WARP", "DUOPHASE" })) return setM(M::Phaser, PhaserModel::Phaser8);
            if (any(n, { "PHA" })) return setM(M::Phaser, PhaserModel::Phaser4);
            if (any(n, { "DUOTREM" })) return setM(M::Tremolo, TremoloModel::DuoTrem);
            if (any(n, { "SLICER" })) return setM(M::Tremolo, TremoloModel::Slicer);
            if (any(n, { "PAN" })) return setM(M::Tremolo, TremoloModel::Pan);
            if (any(n, { "TREM" })) return setM(M::Tremolo, TremoloModel::Trem);
            if (any(n, { "DETUNE" })) return setM(M::Chorus, ChorusModel::Detune);
            if (any(n, { "ENSEMBLE", "TRI" })) return setM(M::Chorus, ChorusModel::Ensemble);
            if (any(n, { "VIBRATO" })) return setM(M::Chorus, ChorusModel::Vibrato);
            if (any(n, { "ROLLE", "ROTARY", "ROT" })) return setM(M::Chorus, ChorusModel::Rotary);
            if (any(n, { "OCT" })) return setM(M::Pitch, PitchModel::OctaveDown);
            if (any(n, { "HPS" })) return setM(M::Pitch, PitchModel::Harmony);
            if (any(n, { "PITCH", "SHFT", "BEND", "PDL" })) return setM(M::Pitch, PitchModel::Shift);
            return setM(M::Chorus, ChorusModel::Chorus);
        }
        if (c == "FLT") {
            if (any(n, { "EXCITER" })) return setM(M::Exciter);
            if (any(n, { "COMB", "RESONANCE" })) return setM(M::Comb);
            if (any(n, { "RNDM", "RANDOM" })) return setM(M::StepFilter, 1);
            if (any(n, { "SEQ", "STEP", "CYCLE" })) return setM(M::StepFilter, 0);
            if (any(n, { "SLOW" })) return setM(M::Wah, WahModel::LfoFilter);
            if (any(n, { "WAH", "CRY", "AFILTER", "AUTO", "MFILTER" })) return setM(M::Wah, WahModel::Auto);
            if (any(n, { "EQ", "BOTTOM" })) return setM(M::Eq);
            return setM(M::Wah, WahModel::Fixed);
        }
        if (c == "DRV") {
            if (any(n, { "ACO" })) return setM(M::Drive, DriveModel::AcousticSim);
            if (any(n, { "FUZZ", "MUFF", "SMILE", "SQUEAK", "FZ" })) return setM(M::Drive, DriveModel::Fuzz);
            if (any(n, { "METAL", "EXTREME", "XTREME" })) return setM(M::Drive, DriveModel::Metal);
            if (any(n, { "BOOST", "BOOSTER", "CLEAN" })) return setM(M::Drive, DriveModel::Boost);
            if (e.bass || any(n, { "BASS" }) || (n.size() >= 2 && n.rfind("BA", 0) == 0)) return setM(M::Drive, DriveModel::BassDrive);
            if (any(n, { "DIST", "GOVERNOR", "HOTBOX", "LEAD", "RAT", "DS" })) return setM(M::Drive, DriveModel::Distortion);
            return setM(M::Drive, DriveModel::Overdrive);
        }
        if (c == "AMP") {
            if (e.bass || any(n, { "SVT", "BMAN", "SMR", "HRT", "KRUEGER", "FLIP", "SUPERB", "HEAVEN", "MONOTONE", "BASS", "DI5" }) || exact(n, { "AG", "DI", "AC", "MARK" }))
                return setM(M::Amp, AmpModel::Bass);
            if (any(n, { "ACOUSTIC", "ACO" })) return setM(M::Amp, AmpModel::Acoustic);
            if (any(n, { "MS", "DZ", "BGN", "ALIEN", "REVO", "ENGL", "DIEZEL", "5150", "PV", "RECT", "MATCH", "XTASY", "HIGAIN" })) return setM(M::Amp, AmpModel::HiGain);
            if (any(n, { "FD", "US", "TW", "DELUXE", "TONE", "CAR", "JC", "CLEAN", "TANGERINE", "TWIN" })) return setM(M::Amp, AmpModel::Clean);
            return setM(M::Amp, AmpModel::Crunch);
        }
        if (c == "CAB") return setM(M::Cab);
        if (c == "DYN") {
            if (any(n, { "LIMIT" })) return setM(M::Limiter);
            if (any(n, { "GATE", "ZNR", "NR" })) return setM(M::Gate);
            if (any(n, { "SLOW" })) return setM(M::Swell);
            return setM(M::Comp);
        }
        if (c == "EQ") return setM(M::Eq);
        if (c == "PDL") {
            if (any(n, { "PIT", "MNP", "PITCH", "BEND" })) return setM(M::Pitch, PitchModel::Shift);
            if (any(n, { "VOL" })) return setM(M::Pass);
            return setM(M::Wah, WahModel::Pedal);
        }
        if (c == "SFX") {
            if (n == "ST") return setM(M::Eq);
            if (n == "BA") return setM(M::Synth);
            if (n == "BASS") return setM(M::Drive, DriveModel::BassDrive);
            if (any(n, { "ORGAN" })) return setM(M::Organ);
            if (any(n, { "SYN", "SYNTH" })) return setM(M::Synth);
            if (any(n, { "BIT", "CRUSH", "LOFI" })) return setM(M::LoFi);
            if (any(n, { "PAN" })) return setM(M::Tremolo, TremoloModel::Pan);
            if (any(n, { "DEFRET" })) return setM(M::Wah, WahModel::Auto);
            if (exact(n, { "RT", "ROTARY" })) return setM(M::Chorus, ChorusModel::Rotary);
            if (any(n, { "BOMBER" })) return setM(M::Glitch);
            return setM(M::Pass);
        }
        setM(M::Pass);
    }

    static int trailingIndex(const std::string& n) { return (!n.empty() && std::isdigit((unsigned char)n.back())) ? std::max(0, n.back() - '1') : 0; }
    static Role roleForName(const std::string& raw, const EffectDef& e) {
        std::string n = normName(raw);
        using R = Role;
        if (parseBandFreq(raw) == 0.f) while (n.size() > 1 && std::isdigit((unsigned char)n.back())) n.pop_back();  // Freq1 -> FREQ
        if (exact(n, { "DRY", "DRYLV", "DIRLV", "DIRECT", "DRYLVL", "ORG", "ORIGINAL" })) return R::DryLevel;
        if (exact(n, { "SYNTH", "SYN", "WETLV", "EFFECT", "FXLV", "WETLVL" })) return R::WetLevel;
        if (e.model == ModelId::Pitch && (contains(n, "OCT") && n != "OCTAVE")) return R::WetLevel;
        if (exact(n, { "SOUND", "VOICE" })) return R::Wave;
        if (exact(n, { "LEVEL", "OUTLV", "OUT", "VOL", "VOLUME", "OUTPUT", "LV", "OUTLVL", "EFXLV" })) return R::Level;
        if (exact(n, { "MIX", "BAL", "BALANCE", "BLEND", "DRYWET", "EFX", "WET" })) return R::Mix;
        if (exact(n, { "TAIL" })) return R::Tail;
        if (exact(n, { "PP", "PINGPONG", "PINGPNG" })) return R::PingPong;
        if (exact(n, { "TIME", "DLYTIME", "DTIME", "TIME1" })) return e.model == ModelId::Comp ? R::Release : R::Time;
        if (exact(n, { "DECAY", "LENGTH", "LEN" })) return R::Decay;
        if (exact(n, { "SIZE" })) return e.model == ModelId::Reverb ? R::Color : R::Decay;
        if (exact(n, { "PREDLY", "PRED", "PREDELAY", "PREDL", "PREDLAY" })) return R::PreDelay;
        if (exact(n, { "HIDMP", "HIDAMP", "HDMP", "DAMP", "HICUT", "HIGHCUT", "HCUT", "HIDAMPING" })) return R::HiDamp;
        if (exact(n, { "LODMP", "LOCUT", "LOWCUT", "LCUT", "LODAMP" })) return R::LoDamp;
        if (exact(n, { "GAIN", "DRIVE", "DIST", "FUZZ", "DRV", "BOOST", "GAIN1" })) return R::Gain;
        if (exact(n, { "TONE", "TONE1" })) return R::Tone;
        if (exact(n, { "COLOR", "COLOUR", "CHAR", "CHARACTER" })) return R::Color;
        if (exact(n, { "BASS", "LOW", "LO", "BS" })) return R::Bass;
        if (exact(n, { "MID", "MIDDLE", "MIDFRQ", "MD" })) return R::Mid;
        if (exact(n, { "TREBLE", "TREB", "HIGH", "HI", "TRBL", "TRE", "TRB" })) return R::Treble;
        if (exact(n, { "PRES", "PRESENCE", "PRSNC", "PRS" })) return R::Presence;
        if (exact(n, { "RATE", "SPEED", "SPD" })) return R::Rate;
        if (exact(n, { "DEPTH", "DPTH", "INTENSITY", "AMOUNT", "AMT", "INT", "MOD", "MODDEPTH" })) return R::Depth;
        if (exact(n, { "FB", "FEEDBACK", "REGEN", "RESO", "RES", "RESONANCE", "PEAK", "FBK" })) return R::Feedback;
        if (exact(n, { "Q" })) return R::Q;
        if (exact(n, { "FREQ", "FRQ", "CUTOFF", "MANUAL", "MANU", "CENTER", "FREQUENCY" })) return R::Freq;
        if (exact(n, { "SENS", "SENSE", "SENSITIVITY", "SNS", "SENSI" })) return R::Sense;
        if (exact(n, { "ATTACK", "ATK", "ATTCK", "ATTK" })) return R::Attack;
        if (exact(n, { "RELEASE", "REL", "RLS" })) return R::Release;
        if (exact(n, { "THRESH", "THRSH", "THR", "THRESHOLD", "SUSTN", "SUSTAIN", "SUS", "COMP", "THRES" })) return R::Threshold;
        if (exact(n, { "RATIO" })) return R::Ratio;
        if (exact(n, { "SHIFT", "PITCH", "KEY", "SEMI", "INTERVAL", "OCTAVE", "OCT", "SCALE" })) return R::Pitch;
        if (exact(n, { "FINE", "DETUNE", "DTN", "CENT", "CENTS" })) return R::Fine;
        if (exact(n, { "BIT", "BITS" })) return R::Bits;
        if (exact(n, { "SMPL", "SAMPLE", "SR", "SRATE", "SMPLRT" })) return R::SampleRate;
        if (exact(n, { "WAVE", "SHAPE", "WAV" })) return R::Wave;
        if (exact(n, { "TYPE", "MODE", "MDE", "SYNC", "VARI" })) return R::Type;
        if (exact(n, { "PEDAL", "PDL", "POS", "POSITION" })) return R::Pedal;
        if (exact(n, { "CHNCE", "CHANCE", "PROB", "CHOPS" })) return R::Depth;
        if (exact(n, { "DWELL" })) return R::Decay;
        if (n.rfind("FEED", 0) == 0) return R::Feedback;
        if (n.rfind("BRGHT", 0) == 0 || n.rfind("BRIGHT", 0) == 0) return R::Tone;
        if (n.rfind("DETUN", 0) == 0) return R::Fine;
        if (n.rfind("TREB", 0) == 0) return R::Treble;
        if (n.rfind("MIDD", 0) == 0) return R::Mid;
        if (n.rfind("PRES", 0) == 0) return R::Presence;
        if (n.rfind("BASS", 0) == 0) return R::Bass;
        if (any(n, { "TIME" })) return R::Time;
        if (any(n, { "RATE" })) return R::Rate;
        if (any(n, { "DEPTH", "DPT" })) return R::Depth;
        if (any(n, { "FREQ", "FRQ" })) return R::Freq;
        if (any(n, { "DECAY" })) return R::Decay;
        if (any(n, { "TONE" })) return R::Tone;
        if (any(n, { "FB", "RESO" })) return R::Feedback;
        return R::Color;
    }

    // Knob names the 2026-12 models understand (only applied to those models, so older effects keep their mapping).
    static bool newModel(ModelId m) { return m >= ModelId::Ladder && m < ModelId::Count; }
    // Selector knobs of the new models arrive as raw indices (Role::Pattern, roleIndex = which selector):
    // 0 type/mode/kit/sound, 1 drum pattern, 2 arp root, 3 wave/voice, 4 scale, 5 note division, 6 chord, 7 octave
    enum Sel { SelType = 0, SelPattern, SelRoot, SelWave, SelScale, SelDiv, SelChord, SelOct };
    static bool newRole(const std::string& raw, const EffectDef& e, Role& out, int& idx) {
        const std::string n = normName(raw);
        using R = Role;
        idx = 0;
        auto sel = [&](int s) { out = R::Pattern; idx = s; return true; };
        auto set = [&](R r) { out = r; return true; };
        const bool drum = e.model == ModelId::Drum, arp = e.model == ModelId::Arp, drone = e.model == ModelId::Drone;
        if (exact(n, { "FRZ", "HOLD", "FREEZE" })) return set(R::Hold);
        if (exact(n, { "DENS", "DENSITY" })) return set(R::Density);
        if (exact(n, { "SCAT", "SPRD", "SPREAD", "WIDTH" })) return set(R::Spread);
        if (exact(n, { "REV", "CLICK", "PICK", "LFO" })) return set(R::Color);
        if (exact(n, { "FDBK" })) return set(R::Feedback);
        if (exact(n, { "SIZE", "LEN", "LENGTH" }) && !drum) return set(R::Decay);
        if (exact(n, { "SWEEP", "PDCY" }) && drum) return set(R::Sweep);
        if (exact(n, { "GLIDE", "GLISS", "SWING" })) return set(R::Glide);
        if (exact(n, { "PATTERN", "BEATA" })) return sel(SelPattern);
        if (exact(n, { "TEMPO" })) return set(R::Rate);
        if (exact(n, { "TUNE" })) return set(R::Fine);
        if (exact(n, { "THR", "THRSH" })) return set(R::Threshold);
        if (exact(n, { "CUTOFF", "CUT", "FREQ" })) return set(R::Freq);
        if (exact(n, { "AMNT", "ENV", "FOLLW", "MOVE" })) return set(R::Depth);
        if (exact(n, { "POLES" })) return sel(SelType);
        if (exact(n, { "FADE", "ATK", "ATTACK" })) return set(R::Attack);
        if (exact(n, { "REL", "RELEASE" })) return set(R::Release);
        if (drum && exact(n, { "HIT", "SOUND", "MODE", "KIT" })) return sel(SelType);
        if (drum && exact(n, { "TRIG", "KEY", "METER", "SUB", "ACC", "TRAIN", "FILL", "FILLA", "COUNTIN", "LENA", "BEATB", "FILLB", "LENB" })) return set(R::None);
        if (arp) {
            if (exact(n, { "SCALE" })) return sel(SelScale);
            if (exact(n, { "ROOT" })) return sel(SelRoot);
            if (exact(n, { "DIV" })) return sel(SelDiv);
            if (exact(n, { "WAVE" })) return sel(SelWave);
            if (exact(n, { "OCT" })) return sel(SelOct);
            if (exact(n, { "GATE" })) return set(R::Decay);
            if (exact(n, { "WALK" })) return set(R::Depth);
            if (exact(n, { "REST" })) return set(R::Color);
            if (exact(n, { "SEED" })) return set(R::None);
        }
        if (drone) {
            if (exact(n, { "ROOT" })) return sel(SelRoot);
            if (exact(n, { "CHORD" })) return sel(SelChord);
            if (exact(n, { "VOICE" })) return sel(SelWave);
            if (exact(n, { "OCT" })) return sel(SelOct);
        }
        return false;
    }

    static void classify(EffectDef& e) {
        pickModel(e);
        int band = 0;
        for (auto& p : e.params) {
            const float f = parseBandFreq(p.name);
            if (f > 0.f && (e.model == ModelId::Eq || e.cat == "EQ")) { p.role = Role::BandGain; p.roleIndex = band++; p.bandFreq = f; continue; }
            p.role = roleForName(p.name, e);
            p.roleIndex = trailingIndex(normName(p.name));
            if (newModel(e.model)) { Role nr; int ix = 0; if (newRole(p.name, e, nr, ix)) { p.role = nr; if (nr == Role::Pattern) p.roleIndex = ix; } }
            if (p.role == Role::Level && p.max < 20) p.role = Role::Type;  // e.g. amp "OUT" = output-stage selector, not volume
            if (e.model == ModelId::Eq && p.role == Role::Feedback) p.role = Role::Q;
            if (e.model == ModelId::Eq && p.role == Role::Level && e.cat == "EQ" && normName(p.name) == "GAIN") p.role = Role::Gain;
        }
    }
};

// ─────────────────────────────── ZDL / ZD2 file import ───────────────────────────────
struct ZoomFile {
    static uint32_t u32(const std::vector<uint8_t>& d, size_t o) { return o + 4 <= d.size() ? (uint32_t)d[o] | (uint32_t)d[o + 1] << 8 | (uint32_t)d[o + 2] << 16 | (uint32_t)d[o + 3] << 24 : 0u; }
    static std::string cstr(const std::vector<uint8_t>& d, size_t o, size_t maxLen) {
        std::string s; for (size_t i = o; i < d.size() && i < o + maxLen && d[i]; ++i) s += (char)d[i]; return s;
    }

    static const char* zdlCategory(int realType, bool& bass) {
        bass = false;
        switch (realType) {
            case 1: return "DYN"; case 2: return "FLT"; case 3: return "DRV"; case 4: return "AMP";
            case 5: bass = true; return "AMP"; case 6: return "MOD"; case 7: return "SFX"; case 8: return "DLY";
            case 9: return "REV"; case 11: return "PDL"; case 12: case 20: bass = true; return "DRV";
            case 13: case 22: bass = true; return "AMP"; default: return "SFX";
        }
    }

    // MultiStomp / "on" series .ZDL: wrapper header + TI C6000 ELF. We only read the knob descriptor table.
    static bool parseZdl(const std::vector<uint8_t>& d, EffectDef& out) {
        if (d.size() < 200 || d[4] != 'S' || d[5] != 'I' || d[6] != 'Z' || d[7] != 'E') return false;
        const char* cat = zdlCategory(d.size() > 60 ? d[60] : 0, out.bass);
        // descriptor: 0x30-byte entries; entry0 "OnOff" (max 1), entry1 = effect itself (max 0xFFFFFFFF)
        for (size_t i = 0; i + 0x60 <= d.size(); i += 4) {
            if (std::memcmp(&d[i], "OnOff\0", 6) != 0) continue;
            if (u32(d, i + 12) != 1u || u32(d, i + 0x30 + 12) != 0xFFFFFFFFu) continue;
            out.cat = cat;
            out.name = cstr(d, i + 0x30, 12);
            for (int k = 2; k < 40; ++k) {
                const size_t o = i + (size_t)k * 0x30;
                if (o + 0x30 > d.size()) break;
                const std::string pn = cstr(d, o, 12);
                if (pn.empty()) break;
                const uint32_t flags = u32(d, o + 44);
                if (normName(pn) == "TAIL") out.tail = true;
                else {
                    ParamDef p; p.name = pn; p.max = (int)std::min<uint32_t>(u32(d, o + 12), 100000u); p.def = (int)std::min<uint32_t>(u32(d, o + 16), (uint32_t)p.max);
                    if (p.max > 0 && p.max < 100000) out.params.push_back(p);
                }
                if (flags & 0x04u) break;
            }
            return !out.name.empty();
        }
        return false;
    }

    // "Four" / "n" / MS+ series .ZD2: ZDLF header with name, group and a JSON knob list (PRME = English).
    static bool parseZd2(const std::vector<uint8_t>& d, EffectDef& out) {
        if (d.size() < 130 || std::memcmp(d.data(), "ZDLF", 4) != 0) return false;
        static const char* groups[32] = { "SFX", "DYN", "FLT", "DRV", "AMP", "CAB", "MOD", "SFX", "DLY", "REV", "SFX", "PDL", "SFX", "SFX", "SFX", "SFX",
                                          "SFX", "SFX", "SFX", "SFX", "AMP", "SFX", "SFX", "SFX", "SFX", "SFX", "SFX", "SFX", "SFX", "AMP", "SFX", "DLY" };
        out.cat = groups[d[95] & 31];
        out.name = cstr(d, 100, 11);
        const std::string gname = normName(cstr(d, 111, 11));
        if (contains(gname, "BASS")) out.bass = true;
        // find PRME (English) or PRMJ (Japanese) JSON
        for (const char* tag : { "PRME", "PRMJ" }) {
            for (size_t i = 0; i + 8 < d.size(); ++i) {
                if (std::memcmp(&d[i], tag, 4) != 0) continue;
                const size_t len = u32(d, i + 4);
                if (len == 0 || i + 8 + len > d.size()) continue;
                const std::string js(d.begin() + (long)(i + 8), d.begin() + (long)(i + 8 + len));
                size_t p = 0;
                while ((p = js.find("\"name\"", p)) != std::string::npos) {
                    const size_t q1 = js.find('"', js.find(':', p) + 1); const size_t q2 = js.find('"', q1 + 1);
                    if (q1 == std::string::npos || q2 == std::string::npos) break;
                    ParamDef pd; pd.name = js.substr(q1 + 1, q2 - q1 - 1);
                    const size_t x = js.find("\"explanation\"", q2);
                    const size_t nextName = js.find("\"name\"", q2);
                    if (x != std::string::npos && (nextName == std::string::npos || x < nextName) && tag[3] == 'E') {
                        const size_t e1 = js.find('"', js.find(':', x) + 1), e2 = js.find('"', e1 + 1);
                        if (e1 != std::string::npos && e2 != std::string::npos) pd.help = js.substr(e1 + 1, e2 - e1 - 1);
                    }
                    pd.max = 100; pd.def = 50;
                    out.params.push_back(pd);
                    p = q2;
                }
                if (!out.params.empty()) break;
            }
            if (!out.params.empty()) break;
        }
        return !out.name.empty();
    }

    static void applyZd2Defaults(EffectDef& e) {
        for (auto& p : e.params) {
            const Role r = Mapper::roleForName(p.name, e);
            if (r == Role::Level) p.def = 80;
            else if (r == Role::Mix) p.def = 50;
        }
    }

    static bool load(const std::string& path, EffectDef& out) {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        bool ok = false; bool zd2 = false;
        if (parseZdl(d, out)) ok = true;
        else if (parseZd2(d, out)) { ok = true; zd2 = true; }
        if (!ok) return false;
        out.imported = true;
        const size_t slash = path.find_last_of("/\\");
        out.origin = slash == std::string::npos ? path : path.substr(slash + 1);
        Mapper::classify(out);
        if (zd2) applyZd2Defaults(out);
        return true;
    }
};

}  // namespace mv

namespace mv {
// Human-readable "which Multiverse engine voices this effect" — shown on the pedal edit page.
inline std::string modelDescription(const EffectDef& e) {
    static const char* models[] = { "Pass-through", "Drive", "Amp", "Cabinet", "Compressor", "Limiter", "Gate", "Swell", "EQ", "Wah / filter",
                                    "Step filter", "Comb resonator", "Exciter", "Chorus", "Flanger", "Phaser", "Tremolo", "Pitch", "Ring mod",
                                    "Delay", "Reverb", "Lo-fi", "Synth", "Glitch", "Organ",
                                    "Ladder filter", "Granular", "Freeze", "Drums", "Arpeggiator", "Drone", "Plucked string" };
    static const char* drive[] = { "overdrive", "distortion", "fuzz", "boost", "metal", "wavefold", "acoustic sim", "bass drive" };
    static const char* amp[] = { "clean", "crunch", "high gain", "bass", "acoustic" };
    static const char* chorus[] = { "chorus", "ensemble", "detune", "vibrato", "rotary" };
    static const char* phaser[] = { "4-stage", "8-stage", "vibe" };
    static const char* trem[] = { "tremolo", "auto-pan", "slicer", "duo" };
    static const char* pitch[] = { "shift", "octave down", "harmony" };
    static const char* wah[] = { "auto", "pedal", "LFO", "fixed" };
    static const char* delay[] = { "digital", "analog", "tape", "mod", "reverse", "multi-tap", "pitch", "filter", "lo-fi", "dual", "tremolo", "ping-pong" };
    static const char* reverb[] = { "room", "hall", "plate", "spring", "shimmer", "gate", "reverse", "mod", "church", "early reflections", "lo-fi", "particle" };
    std::string s = models[(int)e.model];
    auto pick = [&](const char* const* arr, int n) { if (e.variant >= 0 && e.variant < n) s += std::string(" (") + arr[e.variant] + ")"; };
    switch (e.model) {
        case ModelId::Drive: pick(drive, 8); break; case ModelId::Amp: pick(amp, 5); break; case ModelId::Chorus: pick(chorus, 5); break;
        case ModelId::Phaser: pick(phaser, 3); break; case ModelId::Tremolo: pick(trem, 4); break; case ModelId::Pitch: pick(pitch, 3); break;
        case ModelId::Wah: pick(wah, 4); break; case ModelId::Delay: pick(delay, 12); break; case ModelId::Reverb: pick(reverb, 12); break;
        default: break;
    }
    return s;
}
}  // namespace mv
