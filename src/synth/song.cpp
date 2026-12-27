#include "synth/song.hpp"

#include "synth/dsp.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <cstdlib>
#include <sstream>

namespace chipisizer::synth {
namespace {

constexpr const char* kBassWaves[] = {"SAW", "SQUARE"};
constexpr const char* kWaves[] = {"SAW", "SQUARE", "TRIANGLE", "SINE"};
constexpr const char* kChordNames[] = {"OFF", "MAJOR", "MINOR", "7TH", "MINOR 7", "SUS 4", "FIFTH",
                                       "OCTAVE"};
constexpr const char* kAlgorithmNames[] = {"4>3>2>1", "(4+3)>2>1", "4+(3>2)>1", "(4>3)+2>1",
                                           "2 X 2>1", "1>3 VOICES", "2>1 +2", "ORGAN"};
constexpr const char* kRatioNames[] = {"X .5", "X 1", "X 2", "X 3", "X 4", "X 5", "X 6", "X 7", "X 8",
                                       "X 9", "X 10", "X 11", "X 12", "X 14", "X 1.41", "X 3.46"};
constexpr const char* kAdLibModes[] = {"CHANGE", "ADD"};
constexpr const char* kAdLibWaves[] = {"SINE", "HALF", "BUMPS", "QUARTERS"};
constexpr const char* kNesWaves[] = {"PULSE 12", "PULSE 25", "PULSE 50", "PULSE 75", "TRIANGLE",
                                     "NOISE", "BUZZ", "VRC6 SAW"};
constexpr const char* kNesStarts[] = {"SAME", "PULSE 12", "PULSE 25", "PULSE 50", "PULSE 75",
                                      "TRIANGLE", "NOISE", "BUZZ", "VRC6 SAW"};
constexpr const char* kBoyWaves[] = {"PULSE 12", "PULSE 25", "PULSE 50", "PULSE 75", "WAVE SAW",
                                     "WAVE TRI", "WAVE ORGAN", "WAVE BASS", "NOISE", "BUZZ"};
constexpr const char* kBoyStarts[] = {"SAME", "PULSE 12", "PULSE 25", "PULSE 50", "PULSE 75",
                                      "WAVE SAW", "WAVE TRI", "WAVE ORGAN", "WAVE BASS", "NOISE",
                                      "BUZZ"};
constexpr const char* kSidWaves[] = {"TRIANGLE", "SAW", "PULSE", "NOISE", "RING", "TRI+PULSE",
                                     "SAW+PULSE"};
constexpr const char* kSegaWaves[] = {"SQUARE", "NOISE", "BUZZ"};
constexpr const char* kSegaStarts[] = {"SAME", "SQUARE", "NOISE", "BUZZ"};
constexpr const char* kEngineWaves[] = {"SAW", "TRIANGLE", "SINE", "ORGAN", "BELL", "BRASS",
                                        "STRINGS", "SQUARE", "NOISE"};
constexpr const char* kEngineStarts[] = {"SAME", "SAW", "TRIANGLE", "SINE", "ORGAN", "BELL", "BRASS",
                                         "STRINGS", "SQUARE", "NOISE"};
constexpr const char* kPokeyWaves[] = {"PURE", "BUZZY", "RASP", "GRIT", "NOISE"};
constexpr const char* kPokeyStarts[] = {"SAME", "PURE", "BUZZY", "RASP", "GRIT", "NOISE"};

constexpr const char* kTableNames[] = {"BASIC", "THIN PULSE", "VOWELS", "BELLS", "SYNC", "NUMBERS", "PIPES", "GLASS"};
constexpr const char* kPhaseWaves[] = {"SAW", "SQUARE", "PULSE", "DOUBLE", "SAW PULSE", "SING 1", "SING 2", "SING 3"};
constexpr const char* kMaterials[] = {"WOOD", "GLASS", "BELL", "STEEL PAN", "BOWL", "SKIN", "PLATE", "GONG"};
constexpr const char* kGrainSources[] = {"STRINGS", "MOUTH", "BELLS", "RADIO", "RAIN", "OLD TAPE"};
constexpr const char* kOffOn[] = {"OFF", "ON"};
constexpr const char* kChoruses[] = {"OFF", "I", "II", "I + II"};
constexpr const char* kVoicings[] = {"POLY", "UNISON", "OCTAVE", "FIFTH", "RING", "POLY RING"};
constexpr const char* kReelNames[] = {"FLUTES", "VIOLINS", "CHOIR", "BRASS", "CELLO", "ORGAN", "SAX", "CHIMES"};
constexpr const char* kHits[] = {"NONE", "HAMMER", "BELL", "BREATH", "PLUCK", "MALLET", "CLICK"};
constexpr const char* kEngines[] = {"CLUSTER", "DIGITAL", "PULSE", "FOLD", "STRING", "NOISE", "SYNC", "TWO SINES"};
constexpr const char* kSovietWaves[] = {"TRIANGLE", "SAW", "SQUARE", "PULSE 25", "PULSE 10"};
constexpr const char* kFilterModes[] = {"LOW", "BAND"};
constexpr const char* kShortWaves[] = {"BRASS", "FLUTE", "ROUND BASS", "ORGAN", "BELL", "PULSE", "SAW", "VOICE", "OWN WAVE"};
constexpr const char* kAyWaves[] = {"SQUARE", "NOISE", "SQUARE+NOISE", "BUZZ SAW", "BUZZ TRI", "SYNC BUZZ", "SID TRICK"};
constexpr const char* kRecordings[] = {"STRINGS", "PIANO", "BRASS", "FLUTE", "SLAP BASS", "BELL", "CHOIR", "STAB"};
constexpr const char* kClips[] = {"WARM", "HARD", "FOLD", "ONE SIDE"};
constexpr const char* kKorgWaves[] = {"TRIANGLE", "SAW", "PULSE", "NOISE"};
constexpr const char* kKorgOthers[] = {"SAW", "SQUARE", "RING"};
constexpr const char* kHouseSounds[] = {"PIANO", "ORGAN", "BASS", "GLASS", "VOICES"};
constexpr const char* kAelitaWaves[] = {"SAW", "SQUARE", "PULSE"};
constexpr const char* kAltairWaves[] = {"TRIANGLE", "SAW", "SQUARE", "PULSE", "SINE"};
constexpr const char* kThirdWaves[] = {"TRIANGLE", "SAW", "SQUARE", "PULSE", "SINE", "NOISE"};
constexpr const char* kWreckSources[] = {"KICK", "REESE", "HOOVER", "GROWL", "METAL"};
constexpr const char* kRitmMoves[] = {"TRIANGLE", "SQUARE", "RANDOM", "AGAIN"};
constexpr const char* kUndertones[] = {"1/1", "1/2", "1/3", "1/4", "1/5", "1/6", "1/7", "1/8", "1/9", "1/10", "1/11", "1/12", "1/13", "1/14", "1/15",
                                       "1/16", "1/17", "1/18", "1/19", "1/20", "1/21", "1/22", "1/23", "1/24", "1/25", "1/26", "1/27", "1/28", "1/29"};
constexpr const char* kOpl3Modes[] = {"4>3>2>1", "2 X 2>1", "1 + 3>2>1", "1 + 2>1 + 1"};
constexpr const char* kOpl3Waves[] = {"SINE", "HALF", "BUMPS", "QUARTERS", "QUICK SINE", "QUICK BUMPS", "SQUARE", "SPIKES"};
constexpr const char* kChipRatios[] = {"X .5", "X 1", "X 2", "X 3", "X 4", "X 5", "X 6", "X 7", "X 8", "X 9", "X 10", "X 11", "X 12",
                                       "X 13", "X 14", "X 15"};
constexpr const char* kWordNames[] = {"CHIPISIZER", "HELLO", "COMPUTER", "DANCE", "ROBOT", "MUSIC", "ONE", "TWO", "THREE", "FOUR",
                                      "SYSTEM", "ERROR", "PLAY", "GAME OVER", "INSERT COIN", "A E I O U"};
constexpr const char* kDividers[] = {"1/1", "1/2", "1/3", "1/4", "1/5", "1/6", "1/7", "1/8", "1/9", "1/10", "1/11", "1/12"};

template <int kCount>
constexpr KnobInfo choice(const char* name, int start, const char* const (&names)[kCount]) {
    return {name, static_cast<std::uint8_t>(start), names, kCount};
}
constexpr KnobInfo knob(const char* name, int start) {
    return {name, static_cast<std::uint8_t>(start), nullptr, 0};
}

using Row = std::array<KnobInfo, kMachineKnobs>;

template <int kWaveCount, int kStartCount>
constexpr Row chip(const char* const (&waves)[kWaveCount], const char* const (&starts)[kStartCount],
                   int wave) {
    return {{choice("WAVE", wave, waves), choice("FIRST WAVE", 0, starts), knob("DECAY", 70),
             knob("SUSTAIN", 40), knob("RELEASE", 40), choice("ARPEGGIO", 0, kChordNames),
             knob("ARP SPEED", 110), knob("VIBRATO", 0), knob("SWEEP", 64), knob("SECOND VOICE", 0),
             knob("OCTAVE", 64)}};
}

struct MachineInfo {
    const char* name;
    const char* about;
    Row knobs;
};
const MachineInfo kMachines[] = {
    {"303 BASS", "THE SQUELCHING BASS LINE BOX. ACCENTS AND SLIDES MAKE IT TALK",
     {{choice("WAVE", 0, kBassWaves), knob("TUNE", 64), knob("CUTOFF", 45), knob("RESONANCE", 90),
       knob("ENV MOD", 70), knob("DECAY", 50), knob("ACCENT", 90), knob("SLIDE TIME", 40),
       knob("SUB", 0), knob("BITE", 30), knob(nullptr, 0)}}},
    {"909 DRUMS", "THE KICK OF HOUSE AND TECHNO",
     {{knob("KICK TUNE", 64), knob("KICK DECAY", 62), knob("KICK PUNCH", 70), knob("KICK DRIVE", 40),
       knob("SNARE TUNE", 64), knob("SNARE SNAP", 70), knob("TOM TUNE", 64), knob("HAT TUNE", 64),
       knob("HAT DECAY", 50), knob("CLAP SIZE", 50), knob("ACCENT", 60)}}},
    {"808 DRUMS", "THE LONG, DEEP KICK, THE COWBELL AND THE CLAP",
     {{knob("KICK TUNE", 64), knob("KICK DECAY", 80), knob("KICK PUNCH", 40), knob("KICK DRIVE", 20),
       knob("SNARE TUNE", 64), knob("SNARE SNAP", 60), knob("TOM TUNE", 64), knob("HAT TUNE", 64),
       knob("HAT DECAY", 45), knob("CLAP SIZE", 60), knob("ACCENT", 60)}}},
    {"ANALOG", "TWO OSCILLATORS, A SUB AND A WARM FILTER",
     {{choice("WAVE 1", 0, kWaves), choice("WAVE 2", 1, kWaves), knob("DETUNE", 70), knob("SUB", 40),
       knob("CUTOFF", 60), knob("RESONANCE", 40), knob("ENV MOD", 60), knob("ATTACK", 5),
       knob("DECAY", 60), knob("SUSTAIN", 60), knob("RELEASE", 40)}}},
    {"SUPER SAW", "SEVEN SAWS FOR EACH NOTE, AND WHOLE CHORDS",
     {{choice("CHORD", 2, kChordNames), knob("DETUNE", 60), knob("WIDTH", 90), knob("CUTOFF", 85),
       knob("RESONANCE", 20), knob("ENV MOD", 40), knob("ATTACK", 5), knob("DECAY", 70),
       knob("SUSTAIN", 50), knob("RELEASE", 60), knob("OCTAVE", 64)}}},
    {"PLUCK", "STRINGS, FROM A HARP TO A KOTO",
     {{knob("TONE", 80), knob("DECAY", 80), knob("PICK PLACE", 40), knob("BODY", 50),
       choice("CHORD", 0, kChordNames), knob("STRUM", 40), knob("OCTAVE", 64), knob(nullptr, 0),
       knob(nullptr, 0), knob(nullptr, 0), knob(nullptr, 0)}}},
    {"FM KEYS", "FOUR SINES THAT BEND EACH OTHER: BELLS, PIANOS AND GLASS",
     {{choice("ALGORITHM", 4, kAlgorithmNames), knob("FEEDBACK", 20), choice("RATIO 1", 1, kRatioNames),
       choice("RATIO 2", 13, kRatioNames), choice("RATIO 3", 1, kRatioNames), knob("BRIGHT", 60),
       knob("BRIGHT DECAY", 60), knob("ATTACK", 2), knob("DECAY", 85), knob("SUSTAIN", 10),
       knob("RELEASE", 60)}}},
    {"NES", "THE 2A03 AND THE VRC6'S SAW", chip(kNesWaves, kNesStarts, 1)},
    {"GAME BOY", "PULSES, AND WAVES OF 32 STEPS", chip(kBoyWaves, kBoyStarts, 2)},
    {"C64 SID", "THE CHIP WITH A FILTER",
     {{choice("WAVE", 2, kSidWaves), knob("WIDTH", 64), knob("WIDTH MOVE", 60), knob("CUTOFF", 80),
       knob("RESONANCE", 60), knob("DECAY", 70), knob("SUSTAIN", 60), knob("RELEASE", 45),
       choice("ARPEGGIO", 0, kChordNames), knob("ARP SPEED", 110), knob("VIBRATO", 20)}}},
    {"MEGA DRIVE", "THE YM2612: SLAP BASS AND BRASS",
     {{choice("ALGORITHM", 0, kAlgorithmNames), knob("FEEDBACK", 60), choice("RATIO 1", 1, kRatioNames),
       choice("RATIO 2", 1, kRatioNames), choice("RATIO 3", 1, kRatioNames), knob("BRIGHT", 70),
       knob("BRIGHT DECAY", 45), knob("ATTACK", 0), knob("DECAY", 70), knob("SUSTAIN", 50),
       knob("RELEASE", 35)}}},
    {"MASTER SYSTEM", "PLAIN SQUARES AND THE BUZZING BASS", chip(kSegaWaves, kSegaStarts, 0)},
    {"PC ENGINE", "SMALL WAVE TABLES", chip(kEngineWaves, kEngineStarts, 3)},
    {"ATARI POKEY", "ROUGH TONES, NEVER QUITE IN TUNE", chip(kPokeyWaves, kPokeyStarts, 1)},
    {"ADLIB", "TWO PARTS, FOUR WAVES: THE SOUND CARD",
     {{choice("MODE", 0, kAdLibModes), knob("FEEDBACK", 50), choice("RATIO", 1, kRatioNames),
       choice("WAVE 1", 0, kAdLibWaves), choice("WAVE 2", 0, kAdLibWaves), knob("BRIGHT", 70),
       knob("BRIGHT DECAY", 60), knob("ATTACK", 0), knob("DECAY", 75), knob("SUSTAIN", 40),
       knob("RELEASE", 45)}}},
    {"FM-1", "SIX SINES, 32 ALGORITHMS, 128 SOUNDS, AFTER THE M-VAVE AND THE DX7. READS SYSEX",
     {{knob("BRIGHT", 64), knob("FEEDBACK", 64), knob("ATTACK", 64), knob("DECAY", 64), knob("RELEASE", 64), knob("LFO SPEED", 64), knob("VIBRATO", 0), choice("CHORD", 0, kChordNames), knob("STRUM", 0), knob("OCTAVE", 64), knob("GLIDE", 20)}}},
    {"WAVETABLE", "WAVES THAT TURN INTO OTHERS, AS IN THE BLOFELD",
     {{choice("TABLE", 0, kTableNames), knob("POSITION", 40), knob("MOVE", 30), knob("MOVE SPEED", 50), knob("DETUNE", 40), knob("CUTOFF", 95), knob("RESONANCE", 20), knob("ATTACK", 4), knob("DECAY", 70), knob("SUSTAIN", 80), knob("RELEASE", 50)}}},
    {"PHASE CZ", "BENT COSINES: THE COUSIN OF FM",
     {{choice("WAVE", 0, kPhaseWaves), knob("BRIGHT", 40), knob("BRIGHT ENV", 80), knob("BRIGHT DECAY", 55), knob("DETUNE", 30), choice("CHORD", 0, kChordNames), knob("ATTACK", 4), knob("DECAY", 70), knob("SUSTAIN", 80), knob("RELEASE", 50), knob("OCTAVE", 64)}}},
    {"DRAWBARS", "WHEELS, SEVEN BARS AND A SPEAKER THAT TURNS",
     {{knob("BAR 16", 100), knob("BAR 5 1/3", 90), knob("BAR 8", 100), knob("BAR 4", 0), knob("BAR 2 2/3", 0), knob("BAR 2", 0), knob("BAR 1", 0), knob("PING", 60), knob("CLICK", 30), knob("ROTOR SPEED", 20), knob("ROTOR DEPTH", 70)}}},
    {"MODAL", "THINGS TO STRIKE: WOOD, GLASS, BELLS AND GONGS",
     {{choice("MATERIAL", 0, kMaterials), knob("DECAY", 64), knob("HARDNESS", 70), knob("PLACE", 40), knob("SPREAD", 64), knob("KNOCK", 30), knob("RATTLE", 0), knob("RING ON", 100), choice("CHORD", 0, kChordNames), knob("OCTAVE", 64), knob(nullptr, 0)}}},
    {"CHOIR", "SINGERS FROM A TO U, AND ROBOTS",
     {{knob("VOWEL", 10), knob("VOWEL MOVE", 30), knob("MOVE SPEED", 30), knob("THROAT", 64), knob("BREATH", 20), knob("ENSEMBLE", 70), knob("VIBRATO", 40), knob("ATTACK", 50), knob("RELEASE", 60), knob("OCTAVE", 64), choice("ROBOT", 0, kOffOn)}}},
    {"GRAINS", "CLOUDS OF TINY PIECES OF SOUND",
     {{choice("SOURCE", 0, kGrainSources), knob("POSITION", 40), knob("SIZE", 80), knob("DENSITY", 80), knob("SPRAY", 50), knob("JUMPS", 0), knob("WIDTH", 100), knob("BACKWARD", 0), knob("ATTACK", 60), knob("RELEASE", 75), knob("DRIFT", 20)}}},
    {"FM DRUMS", "METAL AND SKIN FROM TWO SINES",
     {{knob("KICK TUNE", 64), knob("KICK DECAY", 64), knob("KICK BEND", 60), knob("SNARE TUNE", 64), knob("SNARE DECAY", 60), knob("TOM TUNE", 64), knob("HAT TUNE", 64), knob("HAT DECAY", 50), knob("METAL", 60), knob("CRUSH", 0), knob("ACCENT", 60)}}},
    {"8-BIT DRUMS", "A KIT FROM A CONSOLE, WITH A COIN",
     {{knob("KICK TUNE", 64), knob("KICK DECAY", 64), knob("KICK BEND", 60), knob("SNARE TUNE", 64), knob("SNARE DECAY", 60), knob("TOM TUNE", 64), knob("HAT TUNE", 64), knob("HAT DECAY", 50), knob("DIRT", 60), knob("CRUSH", 0), knob("ACCENT", 60)}}},
    {"SUB 37", "TWO THICK OSCILLATORS, A SUB AND DRIVE, AFTER THE SUBSEQUENT 37",
     {{knob("WAVE", 45), knob("OSC 2", 68), knob("SUB", 60), knob("NOISE", 0), knob("CUTOFF", 50), knob("RESONANCE", 40), knob("DRIVE", 40), knob("ENV MOD", 60), knob("DECAY", 60), knob("SUSTAIN", 60), knob("GLIDE", 10)}}},
    {"ARP 2600", "CABLES: RING MODULATOR, SAMPLE AND HOLD, SPRING",
     {{knob("OSC 2", 64), knob("RING", 0), knob("OSC FM", 0), knob("NOISE", 0), knob("CUTOFF", 60), knob("RESONANCE", 50), knob("ENV MOD", 60), knob("SAMPLE HOLD", 0), knob("SPRING", 40), knob("ATTACK", 4), knob("DECAY", 70)}}},
    {"CS-80", "TWO LAYERS AND BRASS THAT SWELLS",
     {{knob("BRILLIANCE", 55), knob("RESONANCE", 25), knob("HIGH PASS", 10), knob("SINE", 40), knob("DETUNE", 50), knob("RING", 0), knob("ENV MOD", 80), knob("ATTACK", 55), knob("DECAY", 80), knob("RELEASE", 75), knob("WIDTH MOVE", 60)}}},
    {"PROPHET-5", "FIVE VOICES, SYNC AND POLY MOD",
     {{choice("WAVE A", 0, kWaves), choice("WAVE B", 0, kWaves), knob("OSC B", 70), choice("SYNC", 0, kOffOn), knob("POLY MOD", 0), knob("CUTOFF", 60), knob("RESONANCE", 30), knob("ENV MOD", 60), knob("ATTACK", 10), knob("DECAY", 75), knob("RELEASE", 55)}}},
    {"JUNO-60", "ONE OSCILLATOR AND THE CHORUS THAT EVERYBODY WANTS",
     {{knob("SAW", 100), knob("PULSE", 60), knob("PULSE MOVE", 60), knob("SUB", 60), knob("HIGH PASS", 0), knob("CUTOFF", 65), knob("RESONANCE", 25), knob("ENV MOD", 40), knob("ATTACK", 30), knob("RELEASE", 70), choice("CHORUS", 1, kChoruses)}}},
    {"VIRUS", "MANY SAWS, TWO FILTERS AND DIRT FROM KEMPEN",
     {{knob("SAWS", 100), knob("SPREAD", 60), knob("FM", 0), knob("CUTOFF", 85), knob("LOW CUT", 10), knob("RESONANCE", 30), knob("DIRT", 30), knob("ENV MOD", 50), knob("ATTACK", 4), knob("DECAY", 70), knob("RELEASE", 55)}}},
    {"VOLCA KEYS", "THREE OSCILLATORS THAT SHARE ONE FILTER",
     {{choice("VOICING", 0, kVoicings), knob("DETUNE", 40), knob("PORTAMENTO", 0), knob("ENV MOD", 60), knob("CUTOFF", 60), knob("PEAK", 50), knob("ATTACK", 4), knob("DECAY", 70), knob("SUSTAIN", 70), knob("LFO SPEED", 60), knob("LFO CUTOFF", 0)}}},
    {"TAPE KEYS", "EVERY KEY PULLS A TAPE, AS IN THE MELLOTRON",
     {{choice("REEL", 0, kReelNames), knob("TONE", 80), knob("WOW", 40), knob("WEAR", 30), knob("ATTACK", 10), knob("RELEASE", 35), choice("HALF SPEED", 0, kOffOn), choice("8 SECONDS", 0, kOffOn), knob(nullptr, 0), knob(nullptr, 0), knob(nullptr, 0)}}},
    {"JV LAYERS", "THE START OF ONE SOUND AND THE REST OF ANOTHER, AFTER THE JV-1080",
     {{choice("START", 1, kHits), choice("BODY", 1, kReelNames), knob("BALANCE", 64), knob("CUTOFF", 95), knob("RESONANCE", 10), knob("ENV MOD", 30), knob("ATTACK", 4), knob("DECAY", 70), knob("SUSTAIN", 80), knob("RELEASE", 50), knob("CHORUS", 60)}}},
    {"POCKET", "EIGHT SMALL ENGINES, AFTER THE OP-1 AND THE NTS-1",
     {{choice("ENGINE", 0, kEngines), knob("SHAPE", 50), knob("OTHER", 50), knob("CUTOFF", 95), knob("RESONANCE", 20), knob("SWIRL", 30), knob("ATTACK", 4), knob("DECAY", 70), knob("SUSTAIN", 80), knob("RELEASE", 50), knob("OCTAVE", 64)}}},
    {"POLIVOKS", "FROM THE SOVIET UNION: A FILTER THAT SHOUTS",
     {{choice("WAVE 1", 1, kSovietWaves), choice("WAVE 2", 2, kSovietWaves), knob("DETUNE", 70), knob("OSC FM", 0), knob("NOISE", 0), knob("CUTOFF", 50), knob("RESONANCE", 85), choice("FILTER", 0, kFilterModes), knob("ENV MOD", 70), knob("DECAY", 65), knob("SUSTAIN", 50)}}},
    {"ANS", "DRAWN LIGHT, 72 TONES IN AN OCTAVE: MOSCOW, 1957",
     {{knob("TONES", 90), knob("CLUSTER", 20), knob("CLUSTER SIZE", 80), knob("SHIMMER", 60), knob("SHAKE SPEED", 30), knob("GLARE", 40), knob("SMEAR", 0), knob("ATTACK", 80), knob("DECAY", 90), knob("SUSTAIN", 100), knob("RELEASE", 90)}}},
    {"PPG WAVE", "HAMBURG, 1981: SMALL WAVES AND A WARM FILTER",
     {{choice("TABLE", 2, kTableNames), knob("WAVE", 10), knob("WAVE ENV", 70), knob("WAVE MOVE", 10), knob("DETUNE", 70), knob("CUTOFF", 70), knob("RESONANCE", 35), knob("ENV MOD", 50), knob("ATTACK", 4), knob("DECAY", 80), knob("RELEASE", 60)}}},
    {"TRAUTONIUM", "BERLIN, 1930: A WIRE, AND TONES BELOW THE TONE",
     {{choice("TONE 1", 0, kDividers), choice("TONE 2", 2, kDividers), choice("TONE 3", 4, kDividers), knob("MIX", 80), knob("FORMANT 1", 60), knob("FORMANT 2", 60), knob("RESONANCE", 60), knob("BREATH", 20), knob("GLIDE", 60), knob("ATTACK", 30), knob("RELEASE", 50)}}},
    {"FORMANTA UDS", "THE SOVIET DISCO DRUMS",
     {{knob("KICK TUNE", 64), knob("KICK DECAY", 64), knob("FALL", 60), knob("SNARE TUNE", 64), knob("SNARE DECAY", 60), knob("TOM TUNE", 64), knob("HAT TUNE", 64), knob("LENGTH", 50), knob("WOBBLE", 60), knob("CRUSH", 0), knob("ACCENT", 60)}}},
    {"SNES", "SQUEEZED RECORDINGS, A SOFT TONE AND ITS OWN ECHO",
     {{choice("SOUND", 0, kRecordings), knob("ATTACK", 10), knob("DECAY", 90), knob("SUSTAIN", 90), knob("RELEASE", 50), knob("VIBRATO", 20), knob("ECHO", 50), knob("ECHO TIME", 60), knob("ECHO BACK", 60), choice("CHORD", 0, kChordNames), knob(nullptr, 0)}}},
    {"YM2151", "THE FM CHIP OF THE ARCADES AND THE X68000, WITH ALL ITS REGISTERS",
     {{choice("ALGORITHM", 4, kAlgorithmNames), knob("FEEDBACK", 60), choice("RATIO 1", 1, kChipRatios), choice("RATIO 2", 2, kChipRatios), knob("DETUNE", 40), knob("BRIGHT", 70), knob("BRIGHT DECAY", 60), knob("ATTACK", 0), knob("DECAY", 80), knob("RELEASE", 50), choice("CHORD", 0, kChordNames)}}},
    {"OPL3", "THE LAST ADLIB CHIP: FOUR PARTS AND EIGHT WAVES",
     {{choice("MODE", 1, kOpl3Modes), knob("FEEDBACK", 50), choice("WAVE 1", 0, kOpl3Waves), choice("WAVE 2", 0, kOpl3Waves), choice("RATIO 1", 1, kChipRatios), choice("RATIO 2", 1, kChipRatios), knob("BRIGHT", 70), knob("BRIGHT DECAY", 60), knob("ATTACK", 0), knob("DECAY", 80), knob("RELEASE", 50)}}},
    {"KONAMI SCC", "FIVE WAVES OF 32 STEPS IN AN MSX CARTRIDGE",
     {{choice("WAVE", 0, kShortWaves), choice("THEN", 0, kShortWaves), knob("AFTER", 30), knob("SECOND VOICE", 40), knob(nullptr, 0), knob("VIBRATO", 30), knob("ATTACK", 0), knob("DECAY", 80), knob("SUSTAIN", 60), knob("RELEASE", 40), choice("CHORD", 0, kChordNames)}}},
    {"NAMCO N163", "WAVES THAT TAKE TURNS, WITH A WHINE WHEN THERE ARE MANY",
     {{choice("WAVE", 3, kShortWaves), choice("THEN", 3, kShortWaves), knob("AFTER", 30), knob(nullptr, 0), knob("TURNS", 50), knob("VIBRATO", 30), knob("ATTACK", 0), knob("DECAY", 80), knob("SUSTAIN", 70), knob("RELEASE", 40), choice("CHORD", 0, kChordNames)}}},
    {"DISK SYSTEM", "ONE WAVE BENDS THE OTHER: THE FAMICOM'S FLOPPY DRIVE",
     {{choice("WAVE", 1, kShortWaves), choice("THEN", 1, kShortWaves), knob("AFTER", 30), knob("BEND RATIO", 16), knob("BEND", 50), knob("VIBRATO", 30), knob("ATTACK", 10), knob("DECAY", 90), knob("SUSTAIN", 80), knob("RELEASE", 50), choice("CHORD", 0, kChordNames)}}},
    {"AY-3-8910", "SPECTRUM, CPC, MSX AND ATARI ST: SQUARES AND BUZZING BASSES",
     {{choice("WAVE", 0, kAyWaves), choice("ARPEGGIO", 0, kChordNames), knob("ARP SPEED", 110), knob("NOISE PITCH", 60), knob("BUZZ TUNE", 66), knob("DECAY", 70), knob("SUSTAIN", 40), knob("RELEASE", 40), knob("VIBRATO", 20), knob(nullptr, 0), knob(nullptr, 0)}}},
    {"AMIGA PAULA", "8 BITS, FOUR VOICES, LEFT AND RIGHT",
     {{choice("SOUND", 7, kRecordings), choice("ARPEGGIO", 0, kChordNames), knob("ARP SPEED", 120), knob("RATE", 90), knob("WIDTH", 80), knob("ATTACK", 0), knob("DECAY", 80), knob("SUSTAIN", 70), knob("RELEASE", 40), knob("FILTER", 95), knob(nullptr, 0)}}},
    {"SPEECH", "A CHIP THAT TALKS, OR SINGS, IF YOU PLAY IT",
     {{choice("WORD", 0, kWordNames), choice("NEXT WORD", 0, kOffOn), knob("SPEED", 55), knob("THROAT", 60), knob("WHISPER", 0), knob("ROBOT", 80), choice("HOLD VOWEL", 1, kOffOn), knob("GRIT", 50), knob("RELEASE", 40), choice("CHORD", 0, kChordNames), knob(nullptr, 0)}}},
    {"GABBER KICK", "A KICK DRIVEN UNTIL IT IS A SQUARE. PLAY IT ON THE KEYS",
     {{knob("PUNCH", 70), knob("PUNCH TIME", 60), knob("LENGTH", 70), knob("CLICK", 60), knob("DISTORT", 85), choice("CLIP", 1, kClips), knob("MID TUNE", 60), knob("MID", 40), knob("TONE", 90), knob("DIRT", 10), knob("GLIDE", 30)}}},
    {"ALPHA HOOVER", "RAVE, 1991: A SAW WITH MOVING TEETH, A DIVE AND CHORUS, AFTER THE ALPHA JUNO",
     {{knob("SAW", 110), knob("PULSE", 90), knob("SUB", 90), knob("PWM SPEED", 95), knob("PWM", 100), knob("DIVE", 90), knob("DIVE TIME", 55), knob("CUTOFF", 95), knob("RESONANCE", 20), knob("RELEASE", 60), knob("CHORUS", 100)}}},
    {"XBASE 09", "BERLIN, 1996: A KICK WITH HARMONICS AND A SNARE OF TWO TONES",
     {{knob("KICK PITCH", 64), knob("KICK BEND", 60), knob("KICK DECAY", 64), knob("HARMONICS", 40), knob("PULSE", 60), knob("KICK DULL", 20), knob("SNARE TUNE", 64), knob("SNARE SPLIT", 50), knob("SNAP", 64), knob("HAT DECAY", 50), knob("ACCENT", 60)}}},
    {"RAVE 309", "KIRCHHAIN, 1996: A KIT THROUGH THE FILTER OF A SYNTHESIZER, WITH OVERBLAST",
     {{knob("KICK TUNE", 64), knob("KICK DECAY", 60), knob("KICK DIRT", 60), knob("SNARE TUNE", 64), knob("SNARE TONE", 60), knob("HAT TUNE", 64), knob("HAT DECAY", 50), knob("CUTOFF", 127), knob("RESONANCE", 0), knob("OVERBLAST", 50), knob("ACCENT", 60)}}},
    {"MS-20", "TOKYO, 1978: A HIGH AND A LOW FILTER, AND BOTH SCREAM",
     {{choice("WAVE 1", 1, kKorgWaves), choice("WAVE 2", 1, kKorgOthers), knob("OSC 2", 70), knob("HIGH PASS", 10), knob("HIGH PEAK", 20), knob("CUTOFF", 50), knob("PEAK", 85), knob("ENV MOD", 70), knob("ATTACK", 0), knob("DECAY", 65), knob("SUSTAIN", 50)}}},
    {"M1", "THE PIANO AND THE ORGAN OF HOUSE, CALCULATED",
     {{choice("SOUND", 0, kHouseSounds), knob("BRIGHT", 90), knob("KNOCK", 50), knob("OCTAVE UP", 50), knob("DETUNE", 30), knob("ATTACK", 0), knob("DECAY", 80), knob("SUSTAIN", 0), knob("RELEASE", 45), knob("CHORUS", 30), choice("CHORD", 0, kChordNames)}}},
    {"AELITA", "MUROM, SOVIET UNION: THREE OSCILLATORS AND A FILTER WITH TEETH",
     {{choice("WAVE", 0, kAelitaWaves), knob("OSC 2", 70), knob("OSC 3", 58), knob("CROSS", 0), knob("UNISON", 30), knob("CUTOFF", 50), knob("RESONANCE", 80), knob("ENV MOD", 65), knob("DECAY", 65), knob("SUSTAIN", 60), knob("STRINGS", 0)}}},
    {"ALTAIR 231", "ZHITOMIR: THE SOVIET COUSIN OF THE MINIMOOG, A LITTLE DRUNK",
     {{choice("WAVE 1", 1, kAltairWaves), choice("WAVE 2", 1, kAltairWaves), choice("WAVE 3", 2, kThirdWaves), knob("OSC 2", 70), knob("OSC 3", 64), knob("OSC 3 MOD", 0), knob("CUTOFF", 50), knob("RESONANCE", 45), knob("ENV MOD", 60), knob("DECAY", 65), knob("SUSTAIN", 60)}}},
    {"RITM-2", "KIROV: ONE OSCILLATOR, ALL ITS WAVES AT ONCE, AND A FILTER THAT SINGS",
     {{knob("TRIANGLE-SAW", 100), knob("SQUARE", 60), knob("NOISE", 0), knob("CUTOFF", 58), knob("RESONANCE", 70), choice("FILTER", 0, kFilterModes), knob("ENV MOD", 65), knob("DECAY", 65), choice("MOVE", 0, kRitmMoves), knob("MOVE SPEED", 60), knob("MOVE DEPTH", 0)}}},
    {"SUBHARCHORD", "EAST BERLIN, 1960S: A TONE AND FOUR UNDERTONES, CUT INTO BANDS",
     {{choice("UNDER 1", 1, kUndertones), choice("UNDER 2", 2, kUndertones), choice("UNDER 3", 4, kUndertones), choice("UNDER 4", 6, kUndertones), knob("MIX", 90), knob("BAND", 60), knob("BAND WIDTH", 80), knob("RHYTHM", 0), knob("ATTACK", 40), knob("RELEASE", 60), knob("BAND STEPS", 0)}}},
    {"WRECKER", "NO REAL MACHINE: GABBER KICKS, REESES AND GROWLS, FROM THE BEST PARTS OF MANY",
     {{choice("SOURCE", 1, kWreckSources), knob("SHAPE", 60), knob("SUB", 90), knob("PUNCH", 20), knob("CUTOFF", 70), knob("SCREAM", 40), knob("MOVE", 40), knob("MOVE SPEED", 30), knob("DISTORT", 60), choice("CLIP", 0, kClips), knob("LENGTH", 127)}}},
};
static_assert(sizeof(kMachines) / sizeof(kMachines[0]) == static_cast<std::size_t>(Machine::kCount),
              "one line for each machine");

constexpr KnobInfo kMix[kMixKnobs] = {knob("VOLUME", 96), knob("PAN", 64), knob("DRIVE", 0),
                                      knob("DELAY", 0), knob("ROOM", 0)};

const MachineInfo& info(Machine machine) {
    return kMachines[static_cast<std::size_t>(machine)];
}

struct Preset {
    Machine machine;
    const char* name;
    std::array<std::uint8_t, kMachineKnobs> knobs;
};
constexpr Preset kPresets[] = {
    {Machine::kBassline, "SQUELCH", {0, 64, 40, 105, 85, 45, 105, 40, 0, 45, 0}},
    {Machine::kBassline, "RUBBER", {1, 64, 30, 80, 60, 30, 80, 50, 40, 20, 0}},
    {Machine::kBassline, "SCREAMER", {0, 64, 70, 118, 90, 80, 120, 40, 0, 110, 0}},
    {Machine::kBassline, "DEEP", {1, 64, 20, 40, 40, 60, 50, 60, 90, 10, 0}},
    {Machine::kDrums909, "HOUSE", {60, 55, 70, 35, 64, 70, 64, 64, 50, 60, 60}},
    {Machine::kDrums909, "HARD", {58, 75, 110, 110, 80, 90, 64, 80, 30, 40, 50}},
    {Machine::kDrums909, "MINIMAL", {70, 35, 90, 10, 90, 40, 80, 90, 20, 20, 90}},
    {Machine::kDrums808, "BOOM", {55, 105, 30, 60, 60, 55, 60, 60, 40, 70, 60}},
    {Machine::kDrums808, "ELECTRO", {74, 60, 70, 30, 74, 80, 74, 74, 40, 50, 60}},
    {Machine::kDrums808, "SHORT", {80, 25, 80, 20, 80, 60, 90, 90, 15, 20, 80}},
    {Machine::kAnalog, "FAT BASS", {0, 0, 68, 90, 40, 45, 65, 0, 50, 50, 20}},
    {Machine::kAnalog, "SOFT LEAD", {1, 0, 74, 0, 75, 30, 40, 15, 70, 90, 50}},
    {Machine::kAnalog, "FIFTHS", {0, 0, 101, 30, 60, 50, 60, 0, 55, 40, 40}},
    {Machine::kAnalog, "SWEEP PAD", {0, 0, 72, 20, 45, 60, 80, 95, 100, 90, 95}},
    {Machine::kSuperSaw, "TRANCE STAB", {2, 65, 100, 95, 15, 60, 0, 50, 20, 60, 64}},
    {Machine::kSuperSaw, "WIDE PAD", {4, 55, 110, 65, 10, 30, 90, 100, 100, 100, 64}},
    {Machine::kSuperSaw, "DETUNED LOW", {0, 100, 120, 80, 40, 60, 10, 80, 90, 40, 32}},
    {Machine::kSuperSaw, "BIG LEAD", {7, 60, 100, 100, 20, 30, 0, 80, 90, 60, 64}},
    {Machine::kPluck, "HARP", {85, 100, 50, 30, 0, 40, 64, 0, 0, 0, 0}},
    {Machine::kPluck, "KOTO", {110, 75, 15, 60, 0, 40, 64, 0, 0, 0, 0}},
    {Machine::kPluck, "MUTED", {40, 45, 30, 70, 0, 40, 64, 0, 0, 0, 0}},
    {Machine::kPluck, "STRUM", {80, 95, 35, 60, 2, 60, 64, 0, 0, 0, 0}},
    {Machine::kFm, "TINE PIANO", {4, 10, 13, 1, 1, 50, 45, 0, 85, 10, 55}},
    {Machine::kFm, "BELL", {4, 0, 15, 1, 14, 70, 90, 0, 105, 0, 95}},
    {Machine::kFm, "GLASS PAD", {5, 5, 2, 1, 2, 45, 100, 85, 110, 90, 100}},
    {Machine::kFm, "ORGAN", {7, 20, 0, 1, 3, 40, 60, 0, 90, 120, 20}},
    {Machine::kNes, "LEAD", {1, 0, 80, 60, 30, 0, 110, 40, 64, 25, 64}},
    {Machine::kNes, "ARPEGGIO", {2, 0, 60, 40, 30, 2, 120, 0, 64, 0, 64}},
    {Machine::kNes, "BASS", {4, 0, 60, 80, 10, 0, 110, 0, 64, 0, 32}},
    {Machine::kNes, "DRUM NOISE", {5, 0, 25, 0, 10, 0, 110, 0, 50, 0, 100}},
    {Machine::kNes, "LASER", {2, 6, 50, 20, 20, 0, 110, 0, 20, 0, 90}},
    {Machine::kGameBoy, "WAVE BASS", {7, 0, 70, 90, 20, 0, 110, 0, 64, 0, 32}},
    {Machine::kGameBoy, "BLIP", {2, 9, 30, 10, 20, 0, 110, 0, 64, 0, 64}},
    {Machine::kGameBoy, "CHORDS", {1, 0, 80, 50, 40, 1, 127, 0, 64, 0, 64}},
    {Machine::kSid, "RUBBER BASS", {2, 30, 50, 45, 85, 55, 40, 20, 0, 110, 0}},
    {Machine::kSid, "FAST CHORDS", {2, 64, 40, 90, 30, 80, 60, 40, 2, 127, 0}},
    {Machine::kSid, "PULSE LEAD", {2, 50, 90, 100, 40, 90, 90, 50, 0, 110, 40}},
    {Machine::kSid, "RING BELL", {4, 64, 0, 110, 20, 85, 0, 80, 0, 110, 0}},
    {Machine::kMegaDrive, "SLAP BASS", {0, 70, 1, 1, 1, 78, 40, 0, 60, 30, 15}},
    {Machine::kMegaDrive, "BRASS", {4, 65, 1, 1, 1, 62, 100, 25, 90, 100, 35}},
    {Machine::kMegaDrive, "GLASS LEAD", {4, 30, 4, 1, 2, 55, 80, 0, 90, 90, 50}},
    {Machine::kMegaDrive, "GRIT", {0, 110, 2, 1, 3, 85, 90, 0, 80, 80, 20}},
    {Machine::kMasterSystem, "PLAIN", {0, 0, 75, 60, 30, 0, 110, 20, 64, 0, 64}},
    {Machine::kMasterSystem, "BUZZ BASS", {2, 0, 80, 90, 10, 0, 110, 0, 64, 0, 32}},
    {Machine::kPcEngine, "ORGAN", {3, 0, 90, 90, 40, 0, 110, 15, 64, 30, 64}},
    {Machine::kPcEngine, "BELL", {4, 0, 75, 0, 60, 0, 110, 0, 64, 20, 96}},
    {Machine::kPcEngine, "BRASS", {5, 0, 80, 70, 30, 0, 110, 25, 64, 40, 64}},
    {Machine::kPokey, "RASP BASS", {1, 0, 70, 80, 15, 0, 110, 0, 64, 0, 32}},
    {Machine::kPokey, "ENGINE", {2, 0, 90, 90, 20, 0, 110, 0, 70, 0, 32}},
    {Machine::kAdLib, "BASS", {0, 60, 1, 0, 0, 75, 45, 0, 65, 40, 20}},
    {Machine::kAdLib, "ORGAN", {1, 40, 2, 0, 1, 60, 60, 0, 90, 110, 20}},
    {Machine::kAdLib, "HARPSICHORD", {0, 80, 3, 1, 2, 80, 70, 0, 80, 0, 50}},
    {Machine::kBassline, "TB-03", {0, 64, 35, 110, 75, 55, 110, 45, 0, 60, 0}},
    {Machine::kBassline, "TB-03 DIRT", {1, 64, 50, 115, 85, 60, 115, 45, 30, 120, 0}},
    {Machine::kDrums909, "RD-909", {62, 60, 80, 55, 66, 80, 60, 70, 55, 65, 55}},
    {Machine::kDrums909, "RD-909 HOT", {58, 70, 95, 95, 70, 95, 60, 74, 60, 70, 40}},
    {Machine::kWavetable, "BLOFELD PAD", {0, 60, 60, 20, 60, 80, 20, 85, 90, 100, 90}},
    {Machine::kWavetable, "VOWEL BASS", {2, 20, 50, 60, 20, 70, 45, 0, 60, 60, 30}},
    {Machine::kWavetable, "ICE", {3, 90, 40, 25, 50, 110, 10, 4, 95, 20, 95}},
    {Machine::kWavetable, "SYNC LEAD", {4, 60, 40, 45, 25, 95, 30, 4, 80, 90, 45}},
    {Machine::kWavetable, "DATA", {5, 50, 90, 95, 0, 100, 30, 0, 55, 40, 30}},
    {Machine::kWavetable, "PIPES", {6, 90, 30, 30, 30, 100, 0, 20, 80, 110, 60}},
    {Machine::kPhase, "CZ BASS", {0, 20, 100, 45, 20, 0, 0, 65, 50, 25, 32}},
    {Machine::kPhase, "SINGING", {5, 30, 90, 70, 40, 0, 4, 85, 60, 60, 64}},
    {Machine::kPhase, "CZ BRASS", {0, 60, 60, 80, 60, 0, 25, 85, 100, 45, 64}},
    {Machine::kPhase, "GLASS ORGAN", {3, 40, 30, 60, 50, 0, 4, 80, 110, 60, 64}},
    {Machine::kPhase, "CHORD STAB", {4, 30, 90, 50, 40, 4, 0, 60, 10, 55, 64}},
    {Machine::kOrgan, "JAZZ", {100, 90, 100, 0, 0, 0, 0, 80, 40, 15, 60}},
    {Machine::kOrgan, "GOSPEL", {110, 100, 110, 90, 70, 80, 90, 0, 40, 110, 90}},
    {Machine::kOrgan, "CATHEDRAL", {110, 40, 100, 90, 60, 90, 70, 0, 0, 5, 20}},
    {Machine::kOrgan, "REGGAE", {100, 0, 110, 70, 0, 0, 60, 40, 70, 30, 50}},
    {Machine::kOrgan, "WHISTLE", {0, 0, 30, 0, 0, 60, 100, 0, 0, 60, 100}},
    {Machine::kModal, "MARIMBA", {0, 64, 60, 40, 64, 40, 0, 127, 0, 64, 0}},
    {Machine::kModal, "WINE GLASS", {1, 80, 40, 50, 64, 0, 0, 127, 0, 64, 0}},
    {Machine::kModal, "CHURCH BELL", {2, 80, 90, 30, 64, 10, 0, 127, 0, 32, 0}},
    {Machine::kModal, "STEEL PAN", {3, 64, 60, 40, 64, 10, 20, 127, 0, 64, 0}},
    {Machine::kModal, "SINGING BOWL", {4, 90, 20, 40, 64, 0, 10, 127, 0, 64, 0}},
    {Machine::kModal, "TABLA", {5, 40, 70, 60, 70, 60, 10, 0, 0, 64, 0}},
    {Machine::kModal, "BROKEN PLATE", {6, 60, 110, 30, 90, 20, 60, 127, 0, 64, 0}},
    {Machine::kModal, "TEMPLE GONG", {7, 90, 50, 30, 58, 20, 40, 127, 0, 32, 0}},
    {Machine::kChoir, "CATHEDRAL", {10, 20, 15, 64, 20, 90, 40, 75, 90, 64, 0}},
    {Machine::kChoir, "MONKS", {100, 20, 10, 40, 15, 60, 20, 60, 80, 32, 0}},
    {Machine::kChoir, "YA YA", {60, 120, 85, 64, 10, 30, 20, 4, 40, 64, 0}},
    {Machine::kChoir, "ROBOT", {40, 80, 60, 70, 0, 0, 0, 0, 30, 64, 1}},
    {Machine::kChoir, "GHOSTS", {120, 60, 20, 90, 110, 100, 70, 90, 110, 96, 0}},
    {Machine::kGrains, "CLOUD", {0, 40, 90, 90, 60, 0, 120, 0, 80, 95, 30}},
    {Machine::kGrains, "RAIN", {4, 30, 60, 60, 110, 60, 127, 0, 30, 90, 40}},
    {Machine::kGrains, "RADIO MOSCOW", {3, 50, 40, 70, 80, 20, 90, 0, 20, 60, 50}},
    {Machine::kGrains, "REVERSED", {2, 60, 100, 80, 40, 30, 100, 127, 90, 100, 10}},
    {Machine::kGrains, "SWARM", {1, 30, 10, 110, 120, 20, 120, 0, 10, 60, 60}},
    {Machine::kDrumsFm, "METAL KIT", {64, 64, 60, 64, 60, 64, 64, 50, 60, 0, 60}},
    {Machine::kDrumsFm, "DEEP CLUB", {50, 80, 40, 60, 50, 50, 70, 40, 30, 0, 70}},
    {Machine::kDrumsFm, "ROBOTS", {80, 50, 110, 90, 80, 90, 40, 70, 127, 40, 50}},
    {Machine::kDrumsChip, "CONSOLE", {64, 60, 60, 64, 60, 64, 64, 50, 30, 0, 60}},
    {Machine::kDrumsChip, "HANDHELD", {74, 40, 80, 84, 40, 84, 84, 30, 90, 30, 60}},
    {Machine::kDrumsChip, "BOSS FIGHT", {50, 90, 100, 50, 90, 50, 50, 80, 60, 60, 40}},
    {Machine::kSub37, "FAT BASS", {45, 68, 80, 0, 45, 40, 50, 65, 55, 60, 10}},
    {Machine::kSub37, "DRIVEN", {90, 67, 90, 10, 40, 70, 120, 75, 55, 50, 15}},
    {Machine::kSub37, "SOFT LEAD", {20, 69, 0, 0, 75, 20, 20, 30, 80, 100, 60}},
    {Machine::kSub37, "FUNK", {43, 64, 40, 0, 35, 85, 40, 85, 40, 20, 5}},
    {Machine::kSub37, "SUB DROP", {0, 64, 127, 0, 30, 10, 60, 40, 95, 90, 80}},
    {Machine::k2600, "SOLO", {64, 0, 0, 0, 60, 60, 55, 0, 40, 4, 80}},
    {Machine::k2600, "ROBOT TALK", {85, 90, 30, 0, 65, 75, 30, 60, 50, 0, 60}},
    {Machine::k2600, "SAMPLE HOLD", {64, 10, 0, 0, 50, 95, 20, 90, 60, 4, 110}},
    {Machine::k2600, "WIND", {64, 0, 0, 127, 45, 80, 30, 50, 80, 90, 110}},
    {Machine::k2600, "CLANG", {101, 127, 60, 0, 90, 30, 30, 0, 90, 0, 70}},
    {Machine::kCs80, "BLADE BRASS", {45, 30, 10, 40, 60, 0, 95, 60, 90, 85, 60}},
    {Machine::kCs80, "STRINGS", {60, 15, 30, 20, 80, 0, 40, 80, 100, 90, 90}},
    {Machine::kCs80, "FUNKY", {50, 60, 20, 20, 40, 0, 90, 10, 45, 40, 40}},
    {Machine::kCs80, "RING BELLS", {90, 10, 30, 60, 30, 100, 30, 0, 80, 90, 0}},
    {Machine::kCs80, "DARK SWELL", {30, 40, 5, 70, 60, 0, 110, 95, 110, 105, 40}},
    {Machine::kProphet, "SYNC LEAD", {0, 0, 90, 1, 90, 75, 30, 50, 4, 85, 40}},
    {Machine::kProphet, "BRASS", {0, 0, 69, 0, 0, 50, 20, 75, 30, 80, 50}},
    {Machine::kProphet, "POLY BELL", {2, 3, 101, 0, 100, 85, 10, 30, 0, 90, 85}},
    {Machine::kProphet, "SOFT PAD", {0, 1, 71, 0, 0, 45, 25, 50, 85, 100, 95}},
    {Machine::kProphet, "FIFTHS", {0, 0, 101, 0, 0, 55, 45, 65, 4, 65, 45}},
    {Machine::kJuno, "CHORUS PAD", {100, 60, 60, 60, 10, 60, 20, 30, 80, 90, 1}},
    {Machine::kJuno, "HOUSE STAB", {100, 40, 20, 60, 20, 45, 40, 80, 0, 45, 1}},
    {Machine::kJuno, "PWM STRINGS", {20, 110, 110, 20, 40, 75, 15, 20, 70, 80, 2}},
    {Machine::kJuno, "ACID SUB", {60, 90, 0, 127, 0, 30, 85, 75, 0, 30, 0}},
    {Machine::kJuno, "RESO SWEEP", {110, 0, 0, 60, 0, 25, 105, 95, 95, 95, 3}},
    {Machine::kVirus, "TRANCE", {127, 75, 0, 100, 20, 20, 30, 40, 0, 75, 60}},
    {Machine::kVirus, "DARK PAD", {100, 60, 20, 50, 10, 30, 40, 50, 90, 100, 95}},
    {Machine::kVirus, "HOT LEAD", {70, 40, 20, 90, 20, 45, 90, 40, 4, 90, 50}},
    {Machine::kVirus, "GOA", {20, 10, 60, 55, 10, 100, 60, 85, 0, 50, 30}},
    {Machine::kVirus, "NOISE WALL", {127, 127, 127, 100, 30, 20, 127, 30, 10, 100, 60}},
    {Machine::kVolca, "POLY", {0, 30, 0, 50, 65, 40, 4, 75, 80, 60, 0}},
    {Machine::kVolca, "BIG FIFTH", {3, 40, 20, 60, 60, 50, 4, 75, 70, 60, 0}},
    {Machine::kVolca, "WOBBLE", {1, 60, 0, 30, 55, 80, 0, 80, 100, 70, 90}},
    {Machine::kVolca, "RING TOY", {5, 20, 0, 50, 80, 40, 0, 70, 50, 60, 20}},
    {Machine::kVolca, "OCTAVES", {2, 40, 30, 70, 50, 60, 4, 60, 40, 60, 0}},
    {Machine::kTape, "FLUTES", {0, 75, 45, 30, 10, 35, 0, 0, 0, 0, 0}},
    {Machine::kTape, "VIOLINS", {1, 85, 40, 40, 10, 35, 0, 0, 0, 0, 0}},
    {Machine::kTape, "EIGHT VOICES", {2, 75, 40, 30, 20, 45, 0, 0, 0, 0, 0}},
    {Machine::kTape, "WORN BRASS", {3, 60, 70, 100, 10, 30, 0, 1, 0, 0, 0}},
    {Machine::kTape, "SLOW CELLO", {4, 60, 60, 60, 30, 50, 1, 0, 0, 0, 0}},
    {Machine::kTape, "CHIMES", {7, 90, 30, 20, 0, 60, 0, 0, 0, 0, 0}},
    {Machine::kRompler, "PIANO + STR", {1, 1, 50, 95, 5, 20, 60, 90, 90, 75, 60}},
    {Machine::kRompler, "BELL CHOIR", {2, 2, 60, 95, 5, 20, 50, 90, 90, 80, 80}},
    {Machine::kRompler, "SLAP", {4, 3, 30, 90, 20, 50, 0, 45, 20, 25, 20}},
    {Machine::kRompler, "PAN PIPE", {3, 0, 75, 100, 10, 20, 10, 80, 100, 45, 40}},
    {Machine::kRompler, "NEW AGE", {5, 2, 60, 110, 5, 20, 70, 100, 90, 95, 100}},
    {Machine::kRompler, "SAX SOLO", {3, 6, 90, 85, 15, 30, 15, 80, 110, 35, 20}},
    {Machine::kPocket, "CLUSTER", {0, 60, 100, 100, 10, 40, 4, 80, 90, 60, 64}},
    {Machine::kPocket, "TAPE STRING", {4, 70, 90, 110, 0, 50, 0, 90, 100, 80, 64}},
    {Machine::kPocket, "DIGITAL", {1, 60, 30, 90, 20, 20, 0, 60, 50, 30, 64}},
    {Machine::kPocket, "FOLDER", {3, 70, 20, 95, 30, 30, 4, 75, 80, 45, 64}},
    {Machine::kPocket, "CAR ALARM", {6, 90, 20, 110, 40, 20, 0, 80, 100, 30, 64}},
    {Machine::kPocket, "SINE BELL", {7, 60, 30, 120, 0, 60, 0, 85, 0, 85, 64}},
    {Machine::kPolivoks, "SHOUT", {1, 2, 69, 0, 0, 45, 110, 0, 85, 60, 40}},
    {Machine::kPolivoks, "FACTORY", {2, 3, 66, 60, 20, 50, 115, 1, 80, 70, 60}},
    {Machine::kPolivoks, "SOVIET BASS", {1, 1, 68, 0, 0, 30, 80, 0, 75, 50, 40}},
    {Machine::kPolivoks, "SIREN", {0, 1, 101, 40, 0, 60, 120, 1, 50, 100, 110}},
    {Machine::kPolivoks, "TRACTOR", {4, 4, 58, 80, 40, 35, 90, 0, 40, 90, 100}},
    {Machine::kAns, "SOLARIS", {100, 30, 80, 70, 25, 40, 0, 90, 100, 110, 105}},
    {Machine::kAns, "CLUSTER", {127, 127, 75, 60, 40, 90, 0, 70, 100, 110, 100}},
    {Machine::kAns, "GLASS DISC", {60, 0, 64, 30, 60, 20, 0, 0, 90, 20, 95}},
    {Machine::kAns, "SMEARED SKY", {110, 60, 100, 80, 20, 60, 120, 80, 110, 110, 110}},
    {Machine::kAns, "ORGAN OF LIGHT", {90, 0, 64, 10, 20, 30, 0, 30, 100, 120, 60}},
    {Machine::kPpg, "WAVE SWEEP", {2, 0, 110, 10, 69, 75, 30, 40, 4, 95, 65}},
    {Machine::kPpg, "DIGITAL BELL", {3, 60, 60, 0, 66, 100, 10, 20, 0, 80, 85}},
    {Machine::kPpg, "CHOIR PPG", {2, 30, 20, 40, 70, 65, 20, 20, 80, 95, 90}},
    {Machine::kPpg, "SEQUENCE", {4, 20, 90, 0, 68, 55, 55, 70, 0, 50, 30}},
    {Machine::kPpg, "MOON BASS", {1, 20, 80, 0, 67, 40, 45, 75, 0, 65, 35}},
    {Machine::kTrautonium, "THE BIRDS", {0, 4, 8, 100, 90, 100, 90, 60, 80, 10, 50}},
    {Machine::kTrautonium, "BERLIN 1930", {0, 1, 3, 70, 50, 60, 60, 20, 70, 40, 45}},
    {Machine::kTrautonium, "SUBHARMONIC", {1, 3, 6, 110, 40, 50, 70, 10, 50, 20, 60}},
    {Machine::kTrautonium, "SIRENS", {0, 2, 6, 60, 80, 90, 100, 10, 120, 60, 80}},
    {Machine::kDrumsUds, "DISCO", {64, 64, 90, 64, 60, 64, 64, 60, 40, 0, 60}},
    {Machine::kDrumsUds, "PEW PEW", {80, 50, 127, 90, 40, 90, 80, 80, 20, 0, 40}},
    {Machine::kDrumsUds, "COSMONAUT", {50, 90, 110, 50, 80, 50, 50, 100, 127, 20, 60}},
    {Machine::kSnes, "FOREST STRINGS", {0, 40, 100, 100, 80, 30, 70, 90, 75, 0, 0}},
    {Machine::kSnes, "CASTLE CHOIR", {6, 50, 110, 110, 90, 20, 80, 110, 80, 0, 0}},
    {Machine::kSnes, "SLAP", {4, 0, 75, 40, 30, 0, 20, 30, 30, 0, 0}},
    {Machine::kSnes, "ICE CAVE", {5, 0, 80, 10, 90, 0, 100, 80, 95, 0, 0}},
    {Machine::kSnes, "FANFARE", {2, 0, 90, 90, 40, 30, 50, 40, 50, 1, 0}},
    {Machine::kSnes, "TOWN PIANO", {1, 0, 85, 20, 50, 0, 45, 50, 40, 0, 0}},
    {Machine::kSnes, "WIND FLUTE", {3, 25, 100, 100, 50, 50, 70, 70, 60, 0, 0}},
    {Machine::kOpm, "ARCADE LEAD", {4, 70, 1, 1, 50, 80, 80, 0, 110, 40, 0}},
    {Machine::kOpm, "DRIVER BASS", {0, 90, 1, 1, 0, 85, 40, 0, 75, 30, 0}},
    {Machine::kOpm, "SUNSET BRASS", {4, 100, 1, 1, 60, 75, 110, 30, 120, 50, 1}},
    {Machine::kOpm, "MALLETS", {4, 0, 4, 7, 0, 65, 30, 0, 60, 60, 0}},
    {Machine::kOpm, "ORGAN BOX", {7, 40, 2, 4, 30, 60, 127, 0, 127, 20, 0}},
    {Machine::kOpm, "METAL", {2, 127, 3, 11, 127, 100, 90, 0, 90, 60, 0}},
    {Machine::kOpl3, "WIDE BELLS", {1, 20, 0, 0, 7, 1, 70, 60, 0, 85, 85}},
    {Machine::kOpl3, "DUNGEON", {0, 90, 2, 1, 1, 2, 80, 100, 20, 120, 60}},
    {Machine::kOpl3, "HEAVY GUITAR", {0, 127, 0, 2, 1, 1, 115, 120, 0, 120, 40}},
    {Machine::kOpl3, "SQUARE HARP", {1, 30, 6, 0, 2, 2, 60, 40, 0, 65, 50}},
    {Machine::kOpl3, "PIPES", {3, 40, 0, 0, 2, 4, 50, 127, 40, 127, 50}},
    {Machine::kScc, "SPACE RANGER", {0, 0, 30, 50, 0, 40, 0, 90, 80, 40, 0}},
    {Machine::kScc, "TEMPLE", {4, 3, 15, 30, 0, 20, 0, 85, 50, 60, 0}},
    {Machine::kScc, "MSX BASS", {2, 6, 10, 0, 0, 0, 0, 60, 40, 20, 0}},
    {Machine::kScc, "CHORDS OF 5", {5, 3, 20, 20, 0, 20, 0, 70, 50, 50, 2}},
    {Machine::kN163, "EIGHT TURNS", {3, 6, 20, 0, 127, 30, 0, 90, 80, 40, 0}},
    {Machine::kN163, "CLEAN ORGAN", {3, 3, 30, 0, 0, 20, 0, 100, 100, 30, 0}},
    {Machine::kN163, "KING OF BASS", {2, 0, 5, 0, 40, 0, 0, 70, 60, 20, 0}},
    {Machine::kN163, "DUSTY VOICE", {7, 1, 40, 0, 90, 60, 20, 100, 90, 60, 0}},
    {Machine::kDisk, "FAIRY", {1, 1, 30, 16, 20, 60, 20, 100, 90, 70, 0}},
    {Machine::kDisk, "METAL DOOR", {1, 1, 30, 90, 120, 0, 0, 80, 20, 70, 0}},
    {Machine::kDisk, "FLOPPY BRASS", {0, 6, 10, 0, 60, 40, 10, 90, 80, 40, 0}},
    {Machine::kDisk, "CASTLE LEAD", {3, 3, 30, 32, 45, 50, 0, 90, 70, 50, 0}},
    {Machine::kAy, "SPECTRUM LEAD", {0, 0, 110, 60, 64, 75, 60, 40, 50, 0, 0}},
    {Machine::kAy, "BUZZER", {3, 0, 110, 60, 66, 100, 120, 20, 0, 0, 0}},
    {Machine::kAy, "SYNC BUZZER", {5, 0, 110, 60, 70, 100, 120, 20, 20, 0, 0}},
    {Machine::kAy, "ST SID", {6, 0, 110, 60, 75, 90, 90, 30, 30, 0, 0}},
    {Machine::kAy, "CHIP CHORD", {0, 2, 127, 60, 64, 80, 40, 50, 0, 0, 0}},
    {Machine::kAy, "SNARE", {2, 0, 110, 100, 64, 25, 0, 20, 0, 0, 0}},
    {Machine::kPaula, "RAVE STAB", {7, 0, 120, 90, 80, 0, 60, 30, 30, 95, 0}},
    {Machine::kPaula, "DEMO STRINGS", {0, 2, 120, 70, 90, 20, 100, 100, 60, 90, 0}},
    {Machine::kPaula, "CRACKTRO", {2, 1, 127, 60, 80, 0, 70, 50, 30, 110, 0}},
    {Machine::kPaula, "LOW RATE BELL", {5, 0, 120, 0, 90, 0, 85, 20, 70, 100, 0}},
    {Machine::kPaula, "SLAP MODULE", {4, 0, 120, 80, 40, 0, 65, 30, 20, 100, 0}},
    {Machine::kTalk, "CHIPISIZER", {0, 0, 55, 60, 0, 80, 1, 50, 40, 0, 0}},
    {Machine::kTalk, "ROBOT CHOIR", {15, 0, 25, 60, 0, 127, 1, 30, 80, 2, 0}},
    {Machine::kTalk, "GAME OVER", {13, 0, 45, 30, 0, 110, 0, 90, 40, 0, 0}},
    {Machine::kTalk, "COUNT TO FOUR", {6, 1, 80, 60, 0, 90, 0, 60, 30, 0, 0}},
    {Machine::kTalk, "WHISPER", {5, 0, 45, 70, 127, 40, 0, 20, 40, 0, 0}},
    {Machine::kGabber, "ROTTERDAM", {80, 55, 80, 70, 100, 1, 60, 50, 95, 10, 20}},
    {Machine::kGabber, "FRANKFURT 1990", {65, 70, 70, 50, 80, 0, 50, 40, 75, 15, 20}},
    {Machine::kGabber, "PIEP", {110, 90, 85, 80, 110, 1, 85, 100, 110, 0, 20}},
    {Machine::kGabber, "INDUSTRIAL", {75, 60, 90, 90, 115, 3, 45, 80, 80, 70, 20}},
    {Machine::kGabber, "FOLDED", {60, 65, 75, 40, 60, 2, 60, 40, 90, 10, 40}},
    {Machine::kGabber, "RAW", {70, 50, 65, 60, 45, 0, 60, 10, 90, 0, 20}},
    {Machine::kWrecker, "ROTTERDAM KICK", {0, 40, 40, 80, 110, 20, 0, 0, 100, 1, 75}},
    {Machine::kWrecker, "TERROR KICK", {0, 90, 20, 115, 95, 80, 0, 0, 115, 3, 60}},
    {Machine::kWrecker, "HARDSTYLE TAIL", {0, 60, 60, 100, 70, 110, 50, 20, 105, 0, 100}},
    {Machine::kWrecker, "JUNGLE SUB", {1, 0, 127, 30, 10, 0, 0, 0, 15, 0, 100}},
    {Machine::kWrecker, "DARK REESE", {1, 60, 100, 0, 55, 30, 50, 12, 70, 0, 127}},
    {Machine::kWrecker, "TECHSTEP", {1, 90, 90, 25, 45, 80, 85, 45, 95, 1, 110}},
    {Machine::kWrecker, "NEURO GROWL", {3, 70, 100, 15, 60, 90, 100, 75, 95, 2, 127}},
    {Machine::kWrecker, "TALKING BASS", {3, 30, 90, 0, 40, 110, 110, 55, 60, 0, 127}},
    {Machine::kWrecker, "HOOVER STAB", {2, 100, 60, 60, 95, 30, 20, 30, 70, 0, 70}},
    {Machine::kWrecker, "MENTASM BASS", {2, 127, 110, 0, 65, 60, 70, 40, 90, 3, 127}},
    {Machine::kWrecker, "SCRAPYARD", {4, 70, 50, 70, 85, 90, 60, 90, 100, 2, 80}},
    {Machine::kWrecker, "WAREHOUSE DRONE", {4, 20, 110, 0, 45, 70, 90, 5, 80, 0, 127}},
    {Machine::kHoover, "WHAT THE", {127, 127, 127, 102, 127, 127, 95, 100, 0, 92, 92}},
    {Machine::kHoover, "MENTAL", {127, 60, 110, 95, 127, 120, 75, 100, 35, 90, 120}},
    {Machine::kHoover, "DOMINATE", {100, 110, 60, 75, 90, 78, 35, 110, 20, 45, 100}},
    {Machine::kHoover, "FROM ABOVE", {110, 90, 90, 85, 100, 25, 60, 95, 25, 50, 110}},
    {Machine::kHoover, "REESE", {90, 90, 60, 30, 100, 64, 0, 60, 15, 50, 90}},
    {Machine::kDrumsBase, "BERLIN", {64, 60, 66, 45, 65, 15, 64, 45, 66, 50, 60}},
    {Machine::kDrumsBase, "SUB", {25, 30, 110, 10, 20, 90, 50, 30, 50, 40, 60}},
    {Machine::kDrumsBase, "TRESOR", {58, 80, 70, 95, 100, 5, 74, 60, 90, 60, 45}},
    {Machine::kDrumsBase, "COWBELL SNARE", {70, 50, 45, 30, 50, 20, 100, 127, 20, 30, 60}},
    {Machine::kDrumsRave, "309", {64, 60, 60, 64, 60, 64, 50, 127, 0, 50, 60}},
    {Machine::kDrumsRave, "OVERBLAST", {58, 75, 95, 64, 70, 70, 60, 127, 0, 120, 50}},
    {Machine::kDrumsRave, "FILTERED", {64, 60, 50, 64, 60, 64, 60, 65, 85, 60, 60}},
    {Machine::kDrumsRave, "HARD TRANCE", {68, 55, 80, 74, 90, 80, 70, 120, 20, 80, 50}},
    {Machine::kMs20, "SCREAM BASS", {1, 1, 70, 5, 10, 38, 105, 85, 0, 55, 40}},
    {Machine::kMs20, "THIN LEAD", {1, 0, 71, 70, 80, 75, 70, 40, 5, 80, 80}},
    {Machine::kMs20, "FLAT BEAT", {2, 1, 64, 5, 20, 45, 95, 85, 0, 60, 30}},
    {Machine::kMs20, "RING CLANG", {1, 2, 96, 40, 60, 80, 60, 50, 0, 70, 20}},
    {Machine::kMs20, "HOWL", {3, 0, 64, 60, 110, 60, 115, 60, 40, 90, 60}},
    {Machine::kM1, "HOUSE PIANO", {0, 100, 60, 60, 25, 0, 78, 0, 45, 30, 0}},
    {Machine::kM1, "ORGAN 2", {1, 70, 90, 20, 10, 0, 75, 60, 20, 10, 0}},
    {Machine::kM1, "PIANO CHORDS", {0, 110, 60, 40, 30, 0, 70, 0, 40, 40, 4}},
    {Machine::kM1, "SLAP HOUSE", {2, 90, 80, 30, 0, 0, 55, 20, 20, 0, 0}},
    {Machine::kM1, "UNIVERSE", {4, 60, 0, 50, 90, 80, 100, 90, 95, 110, 0}},
    {Machine::kM1, "GLASS BELLS", {3, 90, 30, 60, 40, 0, 90, 0, 90, 70, 0}},
    {Machine::kAelita, "MUROM", {0, 70, 58, 0, 40, 45, 95, 75, 60, 55, 0}},
    {Machine::kAelita, "DEADLY", {2, 64, 101, 40, 50, 40, 115, 85, 70, 50, 0}},
    {Machine::kAelita, "STRINGS", {0, 72, 56, 0, 20, 75, 20, 20, 100, 100, 100}},
    {Machine::kAelita, "CROSSED", {1, 101, 85, 127, 0, 70, 60, 50, 75, 60, 20}},
    {Machine::kAltair, "DRUNK BASS", {1, 1, 2, 70, 0, 0, 40, 45, 65, 60, 50}},
    {Machine::kAltair, "ZHITOMIR LEAD", {2, 1, 1, 72, 68, 0, 70, 40, 40, 85, 90}},
    {Machine::kAltair, "SPACE BAZAAR", {1, 3, 0, 101, 22, 60, 60, 90, 30, 90, 80}},
    {Machine::kAltair, "STORM", {0, 4, 5, 64, 30, 127, 45, 80, 40, 110, 90}},
    {Machine::kAltair, "THREE SAWS", {1, 1, 1, 74, 54, 0, 50, 25, 60, 75, 70}},
    {Machine::kRitm, "KIROV BASS", {110, 60, 0, 45, 80, 0, 90, 70, 0, 60, 30}},
    {Machine::kRitm, "SINGING FILTER", {0, 0, 0, 65, 125, 0, 40, 85, 0, 70, 25}},
    {Machine::kRitm, "SAMPLE AND HOLD", {127, 40, 0, 50, 100, 0, 30, 100, 2, 75, 90}},
    {Machine::kRitm, "TRAIN", {0, 0, 127, 60, 70, 1, 20, 110, 3, 80, 100}},
    {Machine::kRitm, "WOBBLE", {127, 127, 0, 45, 90, 0, 20, 110, 0, 65, 80}},
    {Machine::kSubharchord, "UNDERTONES", {1, 2, 4, 6, 90, 60, 90, 0, 40, 60, 0}},
    {Machine::kSubharchord, "RADIO STUDIO", {2, 4, 8, 10, 110, 70, 25, 0, 30, 70, 60}},
    {Machine::kSubharchord, "DARK ORGAN", {1, 3, 7, 11, 100, 25, 80, 0, 60, 80, 0}},
    {Machine::kSubharchord, "SATELLITE", {4, 6, 10, 22, 127, 90, 25, 90, 10, 60, 95}},
};

const Preset* preset_at(Machine machine, int number) {
    for (const Preset& preset : kPresets) {
        if (preset.machine == machine && number-- == 0) {
            return &preset;
        }
    }
    return nullptr;
}

constexpr const char* kNotes[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

int note_number(const std::string& text, std::size_t& at) {
    constexpr int kWhite[7] = {9, 11, 0, 2, 4, 5, 7}; // A to G
    if (at >= text.size() || text[at] < 'A' || text[at] > 'G') {
        return 0;
    }
    int note = kWhite[text[at++] - 'A'];
    if (at < text.size() && text[at] == '#') {
        ++note;
        ++at;
    }
    if (at >= text.size() || text[at] < '0' || text[at] > '9') {
        return 0;
    }
    return std::clamp(note + 12 * (text[at++] - '0' + 1), 1, 127);
}

} // namespace

void Track::set_machine(Machine what) {
    fm = what == Machine::kFm1 && machine != what ? fm_factory(0) : fm;
    machine = what;
    const bool fresh = knobs[kMachineKnobs + kVolume] == 0;
    for (int i = 0; i < kKnobs; ++i) {
        knobs[static_cast<std::size_t>(i)] =
            i < kMachineKnobs || fresh ? knob_info(what, i).start : knobs[static_cast<std::size_t>(i)];
    }
}

Song::Song() {
    constexpr Machine kStart[kTracks] = {
        Machine::kDrums909, Machine::kBassline, Machine::kBassline, Machine::kDrums808,
        Machine::kSuperSaw, Machine::kNes, Machine::kSid, Machine::kFm,
    };
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        tracks[i].set_machine(kStart[i]);
    }
}

// --- From drums to notes and back ------------------------------------------------

namespace {

bool same_step(const Step& a, const Step& b) {
    return a.note == b.note && a.accent == b.accent && a.slide == b.slide && a.hits == b.hits
        && a.accents == b.accents && a.effect == b.effect && a.value == b.value;
}

// The lowest note that the other tracks have at the start of a pattern, or anywhere in it
int root_of(const Song& song, int track, std::size_t pattern, int otherwise) {
    int first = 0;
    int any = 0;
    for (int number = 0; number < kTracks; ++number) {
        const Track& other = song.tracks[static_cast<std::size_t>(number)];
        if (number == track || is_drums(other.machine)) {
            continue;
        }
        const Pattern& steps = other.patterns[pattern];
        for (std::size_t step = 0; step < steps.size(); ++step) {
            const int note = steps[step].note;
            any = note != 0 && (any == 0 || note < any) ? note : any;
            first = step == 0 && note != 0 && (first == 0 || note < first) ? note : first;
        }
    }
    return first != 0 ? first % 12 : any != 0 ? any % 12 : otherwise;
}

Step to_note(const Step& from, int low) {
    // The drum that counts most, and how far above the root its note is.  All fit into the picture of the steps.
    constexpr int kFirst[kDrums][2] = {{0, 0}, {1, 10}, {6, 10}, {5, 5}, {2, 3}, {3, 5}, {4, 7}, {8, 7}, {7, 7}, {10, 7}, {9, 7}};
    Step to = from;
    to.hits = to.accents = 0;
    for (const auto& [drum, above] : kFirst) {
        if ((from.hits >> drum & 1u) != 0u) {
            to.note = static_cast<std::uint8_t>(low + above);
            to.accent = (from.accents >> drum & 1u) != 0u;
            break;
        }
    }
    return to;
}

Step to_drum(const Step& from, bool held, int lowest, int highest) {
    Step to = from;
    to.note = 0;
    to.accent = to.slide = false;
    if (from.note != 0 && !held) { // low ones are kicks, high ones hats, those between are snares
        const int part = highest - lowest < 5 ? 0 : 3 * (from.note - lowest) / (highest - lowest + 1);
        to.hits = static_cast<std::uint16_t>(part == 0 ? 1u : part == 1 ? 2u : 0x80u);
        to.accents = from.accent ? to.hits : std::uint16_t{0};
    }
    return to;
}

} // namespace

void carry_steps(Song& song, int track, Machine to, int root) {
    Track& what = song.tracks[static_cast<std::size_t>(track)];
    const bool drums = is_drums(to);
    if (is_drums(what.machine) == drums) {
        return;
    }
    int lowest = 127;
    int highest = 0;
    for (const Pattern& steps : what.patterns) {
        for (const Step& step : steps) {
            lowest = step.note != 0 ? std::min<int>(lowest, step.note) : lowest;
            highest = std::max<int>(highest, step.note);
        }
    }
    const std::vector<Pattern> before(what.patterns.begin(), what.patterns.end());
    const bool known = what.were.size() == before.size() && what.became.size() == before.size();
    for (std::size_t pattern = 0; pattern < before.size(); ++pattern) {
        const int low = low_note(to) + (drums ? 0 : root_of(song, track, pattern, root));
        bool kept = false; // the step before is as it was
        for (std::size_t i = 0; i < kSteps; ++i) {
            const Step& now = before[pattern][i];
            const Step* const last = i > 0u ? &before[pattern][i - 1u] : nullptr;
            // A note that was held left nothing to see, so it comes back only with its start.
            kept = known && same_step(now, what.became[pattern][i])
                && (!now.empty() || what.were[pattern][i].empty() || kept);
            what.patterns[pattern][i] = kept ? what.were[pattern][i]
                : drums ? to_drum(now, last != nullptr && last->slide && last->note == now.note, lowest, highest)
                        : to_note(now, low);
        }
    }
    what.were = before;
    what.became.assign(what.patterns.begin(), what.patterns.end());
}

const char* machine_name(Machine machine) { return info(machine).name; }
const char* machine_about(Machine machine) { return info(machine).about; }

const std::vector<Machine>& offered_machines() {
    static const std::vector<Machine> all = [] {
        std::vector<Machine> some;
        for (int number = 0; number < static_cast<int>(Machine::kCount); ++number) {
            const auto machine = static_cast<Machine>(number);
            if (is_offered(machine)) {
                some.push_back(machine);
            }
        }
        return some;
    }();
    return all;
}
bool is_offered(Machine machine) {
    switch (machine) {
    case Machine::kSub37: case Machine::k2600: case Machine::kCs80: case Machine::kProphet: case Machine::kVirus:
    case Machine::kVolca: case Machine::kTape: case Machine::kRompler: case Machine::kPocket: case Machine::kPolivoks:
    case Machine::kAns: case Machine::kPpg: case Machine::kTrautonium: case Machine::kDrumsUds: case Machine::kDrumsBase:
    case Machine::kDrumsRave: case Machine::kM1: case Machine::kAelita: case Machine::kAltair: case Machine::kRitm:
    case Machine::kSubharchord: return false;
    default: return true;
    }
}

bool is_drums(Machine machine) {
    return machine == Machine::kDrums909 || machine == Machine::kDrums808 || machine == Machine::kDrumsFm
        || machine == Machine::kDrumsChip || machine == Machine::kDrumsUds || machine == Machine::kDrumsBase
        || machine == Machine::kDrumsRave;
}

float machine_level(Machine machine) {
    // In dB, from what the sounds of each are like next to each other.  See the test.
    static constexpr float kLevels[] = {
        -0.5f, 0.5f, 0.5f, 1.0f, 0.5f, 6.5f, -3.5f, 3.5f, 2.0f, 1.0f, -3.5f, 2.5f,
        3.5f, 1.0f, 0.5f, -2.0f, -3.0f, 0.0f, 0.5f, -0.5f, -2.0f, 2.5f, 0.5f, -1.0f,
        0.0f, 0.0f, -0.5f, -1.5f, 4.0f, -2.5f, -1.5f, -2.0f, 2.0f, 3.5f, -5.5f, 5.5f,
        1.5f, -1.5f, -2.0f, 6.5f, 0.5f, -5.0f, 3.0f, 2.0f, -0.5f, 0.0f, 10.0f, -4.5f,
        -1.0f, -1.0f, 0.0f, -1.0f, -4.0f, 6.5f, -2.5f, -1.5f, -1.5f, -2.5f, -5.0f,
    };
    static_assert(sizeof(kLevels) / sizeof(kLevels[0]) == static_cast<std::size_t>(Machine::kCount), "one for each");
    static const std::vector<float> kFactors = [] {
        std::vector<float> factors;
        for (const float level : kLevels) {
            factors.push_back(std::pow(10.0f, level / 20.0f));
        }
        return factors;
    }();
    return kFactors[static_cast<std::size_t>(machine)];
}

int low_note(Machine machine) {
    switch (machine) {
    case Machine::kBassline: case Machine::kSub37: case Machine::kPolivoks:
    case Machine::kGabber: case Machine::kMs20: case Machine::kAelita: case Machine::kAltair: case Machine::kRitm:
    case Machine::kWrecker: return 36;
    case Machine::kSuperSaw: case Machine::kVirus: case Machine::kCs80: case Machine::kJuno: case Machine::kAns:
    case Machine::kTape: case Machine::kChoir: case Machine::kProphet: case Machine::k2600: case Machine::kVolca:
    case Machine::kTrautonium: case Machine::kHoover: case Machine::kSubharchord: return 48;
    default: return 60;
    }
}

const char* drum_name(Machine machine, int drum) {
    constexpr const char* kNames909[kDrums] = {"KICK", "SNARE", "LOW TOM", "MID TOM", "HI TOM", "RIM",
                                               "CLAP", "CLOSED HAT", "OPEN HAT", "CRASH", "RIDE"};
    constexpr const char* kNames808[kDrums] = {"KICK", "SNARE", "LOW TOM", "MID TOM", "HI TOM", "RIM",
                                               "CLAP", "CLOSED HAT", "OPEN HAT", "CYMBAL", "COWBELL"};
    const int number = std::min(std::max(drum, 0), kDrums - 1);
    return number == 10 && machine == Machine::kDrumsChip ? "COIN" : number == 10 && machine == Machine::kDrumsFm ? "BELL"
        : number == 10 && machine == Machine::kDrumsUds ? "UFO"
        : machine == Machine::kDrums808 ? kNames808[number] : kNames909[number];
}

const KnobInfo& knob_info(Machine machine, int knob) {
    return knob < kMachineKnobs ? info(machine).knobs[static_cast<std::size_t>(knob)]
                                : kMix[knob - kMachineKnobs];
}

int knob_most(Machine machine, int knob) {
    const KnobInfo& what = knob_info(machine, knob);
    return what.choices != nullptr ? what.count - 1 : kKnobMax;
}

std::string knob_text(Machine machine, int knob, int value) {
    const KnobInfo& what = knob_info(machine, knob);
    if (what.name == nullptr) {
        return "";
    }
    if (what.choices != nullptr) {
        return what.choices[std::clamp(value, 0, what.count - 1)];
    }
    const std::string name = what.name;
    const auto sign = [](int number) { return (number > 0 ? "+" : "") + std::to_string(number); };
    if (name == "TUNE") {
        return sign(static_cast<int>(std::lround((value - 64) * 12.0 / 64.0)));
    }
    if (name == "OCTAVE") {
        return sign(static_cast<int>(std::lround((value - 64) * 2.0 / 64.0)));
    }
    if (name == "PAN" || name == "SWEEP") {
        return value == 64 ? "0" : sign(value - 64);
    }
    return std::to_string(value * 100 / kKnobMax);
}

int tone_knob(Machine machine) {
    for (int knob = 0; knob < kMachineKnobs; ++knob) {
        const char* const name = knob_info(machine, knob).name;
        const std::string text = name == nullptr ? "" : name;
        if (text == "CUTOFF" || text == "BRIGHT" || text == "TONE" || text == "BRILLIANCE" || text == "HARDNESS"
            || text == "VOWEL" || text == "GLARE" || text == "FORMANT 1" || text == "POSITION" || text == "BAND" || text == "BAR 4") {
            return knob;
        }
    }
    return -1;
}

std::string note_name(int note) {
    return note <= 0 ? "" : kNotes[note % 12] + std::to_string(note / 12 - 1);
}

int preset_count(Machine machine) {
    if (machine == Machine::kFm1) {
        return kFmFactory;
    }
    int count = 0;
    while (preset_at(machine, count) != nullptr) {
        ++count;
    }
    return count;
}

const char* preset_name(Machine machine, int preset) {
    if (machine == Machine::kFm1) {
        static const std::vector<std::string> kNames = [] {
            std::vector<std::string> names;
            for (int i = 0; i < kFmFactory; ++i) {
                names.push_back(fm_factory(i).name());
            }
            return names;
        }();
        return preset < 0 || preset >= kFmFactory ? "" : kNames[static_cast<std::size_t>(preset)].c_str();
    }
    const Preset* const found = preset_at(machine, preset);
    return found == nullptr ? "" : found->name;
}

void apply_preset(Track& track, int preset) {
    if (track.machine == Machine::kFm1) {
        track.fm = fm_factory(preset);
        for (int i = 0; i < kMachineKnobs; ++i) {
            track.knobs[static_cast<std::size_t>(i)] = knob_info(track.machine, i).start;
        }
        return;
    }
    if (const Preset* const found = preset_at(track.machine, preset)) {
        std::copy(found->knobs.begin(), found->knobs.end(), track.knobs.begin());
    }
}

int find_preset(const Track& track) {
    if (track.machine == Machine::kFm1) {
        for (int i = 0; i < kFmFactory; ++i) {
            if (fm_factory(i) == track.fm) {
                return i;
            }
        }
        return -1;
    }
    for (int number = 0; const Preset* const preset = preset_at(track.machine, number); ++number) {
        if (std::equal(preset->knobs.begin(), preset->knobs.end(), track.knobs.begin())) {
            return number;
        }
    }
    return -1;
}

namespace {

const std::vector<int>& scale_steps(int scale) {
    static const std::vector<int> kAll[] = {
        {0, 2, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 11}, {0, 3, 5, 7, 10}, {0, 1, 3, 5, 7, 8, 10},
        {0, 3, 5, 6, 7, 10}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11},
    };
    return kAll[std::clamp(scale, 0, 5)];
}

} // namespace

int scale_note(int scale, int degree) {
    const std::vector<int>& steps = scale_steps(scale);
    const int count = static_cast<int>(steps.size());
    return 12 * (degree / count) + steps[static_cast<std::size_t>(degree % count)];
}

void make_random(Track& track, int pattern, int root, int scale, std::uint32_t seed) {
    Noise noise{seed * 2654435761u | 1u};
    const auto chance = [&](float part) { return 0.5f + 0.5f * noise.next() < part; };
    const auto pick = [&](int count) {
        return std::min(static_cast<int>((0.5f + 0.5f * noise.next()) * static_cast<float>(count)), count - 1);
    };
    for (int i = 0; i < 8; ++i) {
        (void)noise.next();
    }
    Pattern& steps = track.patterns[static_cast<std::size_t>(pattern)];
    steps = {};
    if (is_drums(track.machine)) {
        const auto hit = [&](int step, int drum, bool accent) {
            Step& each = steps[static_cast<std::size_t>(step)];
            const auto bit = static_cast<std::uint16_t>(1u << drum);
            each.hits = static_cast<std::uint16_t>(each.hits | bit);
            each.accents = static_cast<std::uint16_t>(accent ? each.accents | bit : each.accents);
        };
        const bool four = chance(0.65f); // to the floor
        const int back = chance(0.5f) ? 1 : 6; // snare or clap
        for (int step = 0; step < 16; ++step) {
            if (four ? step % 4 == 0 : step == 0 || step == 10 || chance(0.13f)) {
                hit(step, 0, step % 8 == 0);
            }
            if (step % 8 == 4 || (step == 15 && chance(0.3f))) {
                hit(step, back, step % 8 == 4);
            }
            if (step % 4 == 2 && chance(0.8f)) {
                hit(step, 8, true);
            } else if (chance(0.6f)) {
                hit(step, 7, chance(0.3f));
            }
            if (chance(0.09f)) {
                hit(step, 2 + pick(4), chance(0.4f));
            }
            if (chance(0.07f)) {
                hit(step, 10, false);
            }
        }
        return;
    }
    const std::vector<int>& notes = scale_steps(scale);
    const bool bass = low_note(track.machine) == 36;
    const int low = root + low_note(track.machine);
    const float full = bass ? 0.75f : track.machine == Machine::kSuperSaw ? 0.3f : 0.6f;
    // A phrase of eight steps that comes back with a change
    for (int step = 0; step < 16; ++step) {
        Step& each = steps[static_cast<std::size_t>(step)];
        if (step >= 8 && chance(0.7f)) {
            each = steps[static_cast<std::size_t>(step - 8)];
            continue;
        }
        if (step != 0 && !chance(full)) {
            continue;
        }
        const int degree = chance(0.4f) ? 0 : pick(static_cast<int>(notes.size()));
        const int octave = chance(0.25f) ? 12 : chance(0.12f) ? -12 : 0;
        each.note = static_cast<std::uint8_t>(low + notes[static_cast<std::size_t>(degree)] + octave);
        each.accent = chance(0.28f);
        each.slide = bass && chance(0.25f);
    }
}

void random_sound(Track& track, std::uint32_t seed) {
    if (track.machine == Machine::kFm1) {
        track.fm = fm_random(seed);
        return;
    }
    Noise noise{seed * 2654435761u | 1u};
    for (int i = 0; i < 8; ++i) {
        (void)noise.next();
    }
    for (int knob = 0; knob < kMachineKnobs; ++knob) {
        const std::string name = knob_info(track.machine, knob).name == nullptr ? "" : knob_info(track.machine, knob).name;
        if (name.empty() || name == "TUNE" || name == "OCTAVE" || name == "CHORD") {
            continue;
        }
        const int most = knob_most(track.machine, knob);
        int value = static_cast<int>((0.5f + 0.5f * noise.next()) * static_cast<float>(most + 1));
        value = name == "ATTACK" ? value * value / (2 * kKnobMax)       // mostly short
            : name == "CUTOFF" || name == "BRILLIANCE" ? 30 + value * 3 / 4 // never quite closed
            : name == "LOW CUT" || name == "HIGH PASS" || name == "NOISE" ? value / 3 : value;
        track.knobs[static_cast<std::size_t>(knob)] = static_cast<std::uint8_t>(std::clamp(value, 0, most));
    }
}

void mutate_sound(Track& track, std::uint32_t seed) {
    if (track.machine == Machine::kFm1) {
        track.fm = fm_mutate(track.fm, seed);
        return;
    }
    Noise noise{seed * 2654435761u | 1u};
    for (int knob = 0; knob < kMachineKnobs; ++knob) {
        const KnobInfo& what = knob_info(track.machine, knob);
        const std::string name = what.name == nullptr ? "" : what.name;
        const float move = noise.next();
        if (name.empty() || name == "TUNE" || name == "OCTAVE" || what.choices != nullptr) {
            continue;
        }
        std::uint8_t& value = track.knobs[static_cast<std::size_t>(knob)];
        value = static_cast<std::uint8_t>(std::clamp(value + static_cast<int>(std::lround(move * 14.0f)), 0, kKnobMax));
    }
}

// --- Effects of a step -----------------------------------------------------------

namespace {
struct EffectInfo {
    char letter;
    const char* name;
};
constexpr EffectInfo kEffects[] = {{'.', "NONE"}, {'A', "ARP"}, {'U', "UP"}, {'D', "DOWN"},
                                   {'V', "SHAKE"}, {'L', "LOUD"}, {'X', "CUT"}, {'R', "REPEAT"},
                                   {'W', "WAIT"}, {'P', "CHANCE"}, {'O', "KEY UP"}};
static_assert(sizeof(kEffects) / sizeof(kEffects[0]) == static_cast<std::size_t>(StepEffect::kCount), "one for each");
} // namespace

const char* effect_name(StepEffect effect) { return kEffects[static_cast<std::size_t>(effect)].name; }
char effect_letter(StepEffect effect) { return kEffects[static_cast<std::size_t>(effect)].letter; }

// --- Files ---------------------------------------------------------------------

const char* Move::shape_name(Shape shape) {
    constexpr const char* kNames[] = {"WAVE", "FALL", "RISE", "SWITCH", "CHANCE"};
    return kNames[static_cast<std::size_t>(shape) % std::size(kNames)];
}
const char* Move::speed_name(int speed) {
    constexpr const char* kNames[kSpeeds] = {"1 STEP", "2 STEPS", "3 STEPS", "1 BEAT", "2 BEATS", "1 BAR", "2 BARS", "4 BARS", "8 BARS"};
    return kNames[std::clamp(speed, 0, kSpeeds - 1)];
}
double Move::speed_steps(int speed) {
    constexpr double kSteps_[kSpeeds] = {1.0, 2.0, 3.0, 4.0, 8.0, 16.0, 32.0, 64.0, 128.0};
    return kSteps_[std::clamp(speed, 0, kSpeeds - 1)];
}
float Move::at(double steps) const {
    const double turns = steps / speed_steps(speed);
    const auto part = static_cast<float>(turns - std::floor(turns));
    switch (shape) {
    case Shape::kFall: return 1.0f - 2.0f * part;
    case Shape::kRise: return 2.0f * part - 1.0f;
    case Shape::kSquare: return part < 0.5f ? 1.0f : -1.0f;
    case Shape::kChance: {
        auto number = static_cast<std::uint32_t>(static_cast<std::int64_t>(std::floor(turns))) * 2654435761u;
        number ^= number >> 15u;
        number *= 2246822519u;
        return static_cast<float>(number >> 16u) / 32767.5f - 1.0f;
    }
    default: return std::sin(6.2831853f * part);
    }
}

namespace {

std::string wave_to_hex(const std::array<std::int8_t, 32>& wave) {
    constexpr char kDigits[] = "0123456789abcdef";
    std::string text;
    for (const std::int8_t value : wave) {
        const auto byte = static_cast<std::uint8_t>(value);
        text += kDigits[byte >> 4u];
        text += kDigits[byte & 15u];
    }
    return text;
}
void wave_from_hex(const std::string& text, std::array<std::int8_t, 32>& wave) {
    if (text.size() != 2u * wave.size() || text.find_first_not_of("0123456789abcdef") != std::string::npos) {
        return;
    }
    for (std::size_t i = 0; i < wave.size(); ++i) {
        wave[i] = static_cast<std::int8_t>(static_cast<std::uint8_t>(std::strtoul(text.substr(2u * i, 2u).c_str(), nullptr, 16)));
    }
}

std::string move_to_text(const Move& move) {
    return std::to_string(move.knob) + " " + std::to_string(static_cast<int>(move.shape)) + " " + std::to_string(move.speed) + " " + std::to_string(move.depth);
}
Move move_from_text(std::istream& in) {
    int numbers[4] = {-1, 0, 5, 40};
    for (int& number : numbers) {
        if (!(in >> number)) {
            return {};
        }
    }
    Move move;
    move.knob = std::clamp(numbers[0], -1, kKnobs - 1);
    move.shape = static_cast<Move::Shape>(std::clamp(numbers[1], 0, static_cast<int>(Move::Shape::kCount) - 1));
    move.speed = std::clamp(numbers[2], 0, Move::kSpeeds - 1);
    move.depth = std::clamp(numbers[3], 0, Move::kMostDepth);
    return move;
}

} // namespace

std::string patch_to_text(const Track& track, const std::string& name) {
    std::string text = "chipisizer patch 1\nname " + name + "\nmachine " + machine_name(track.machine) + "\nknobs";
    for (int i = 0; i < kMachineKnobs; ++i) {
        text += " " + std::to_string(track.knobs[static_cast<std::size_t>(i)]);
    }
    for (std::size_t i = 0; i < kMoves; ++i) {
        text += track.moves[i].knob >= 0 ? "\nmove " + std::to_string(i + 1u) + " " + move_to_text(track.moves[i]) : "";
    }
    text += track.wave != kPlainWave ? "\nwave " + wave_to_hex(track.wave) : "";
    return text + "\n" + (track.machine == Machine::kFm1 ? "fm " + fm_to_hex(track.fm) + "\n" : "");
}

bool patch_from_text(const std::string& text, Track& track, std::string& name) {
    std::istringstream lines(text);
    std::string line;
    if (!std::getline(lines, line) || line.rfind("chipisizer patch ", 0) != 0) {
        return false;
    }
    Track made = track;
    made.moves = {};
    made.wave = kPlainWave;
    bool known = false;
    while (std::getline(lines, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.pop_back();
        }
        const std::size_t space = std::min(line.find(' '), line.size());
        const std::string what = line.substr(0, space);
        const std::string rest = line.substr(std::min(space + 1u, line.size()));
        if (what == "name") {
            name = rest;
        } else if (what == "machine") {
            for (int i = 0; i < static_cast<int>(Machine::kCount); ++i) {
                if (rest == machine_name(static_cast<Machine>(i))) {
                    made.set_machine(static_cast<Machine>(i));
                    known = true;
                }
            }
        } else if (what == "knobs") {
            std::istringstream in(rest);
            int value = 0;
            for (int i = 0; i < kMachineKnobs && in >> value; ++i) {
                made.knobs[static_cast<std::size_t>(i)] =
                    static_cast<std::uint8_t>(std::clamp(value, 0, knob_most(made.machine, i)));
            }
        } else if (what == "fm") {
            (void)fm_from_hex(rest, made.fm);
        } else if (what == "wave") {
            wave_from_hex(rest, made.wave);
        } else if (what == "move") {
            std::istringstream in(rest);
            int which = 0;
            if (in >> which && which >= 1 && which <= static_cast<int>(kMoves)) {
                made.moves[static_cast<std::size_t>(which - 1)] = move_from_text(in);
            }
        }
    }
    if (known) {
        track = std::move(made);
    }
    return known;
}

std::string to_text(const Song& song) {
    std::ostringstream out;
    out << "chipisizer 2\nname " << song.name << "\ntempo " << song.tempo << "\nswing " << song.swing
        << "\ndelay " << song.delay_steps << ' ' << song.delay_again << "\npump " << song.pump << "\norder";
    for (const std::uint8_t pattern : song.order) {
        out << ' ' << pattern + 1;
    }
    for (std::size_t number = 0; number < song.tracks.size(); ++number) {
        const Track& track = song.tracks[number];
        out << "\ntrack " << number + 1 << ' ' << (track.mute ? "off" : "on");
        for (const std::uint8_t knob : track.knobs) {
            out << ' ' << static_cast<int>(knob);
        }
        out << ' ' << machine_name(track.machine);
        if (track.length != kSteps) {
            out << "\nlength " << number + 1 << ' ' << track.length;
        }
        for (std::size_t i = 0; i < kMoves; ++i) {
            if (track.moves[i].knob >= 0) {
                out << "\nmove " << number + 1 << ' ' << i + 1u << ' ' << move_to_text(track.moves[i]);
            }
        }
        if (track.wave != kPlainWave) {
            out << "\nwave " << number + 1 << ' ' << wave_to_hex(track.wave);
        }
        if (track.machine == Machine::kFm1) {
            out << "\nfm " << number + 1 << ' ' << fm_to_hex(track.fm);
        }
        for (std::size_t pattern = 0; pattern < track.patterns.size(); ++pattern) {
            const Pattern& steps = track.patterns[pattern];
            if (std::all_of(steps.begin(), steps.end(), [](const Step& step) { return step.empty(); })) {
                continue;
            }
            out << "\nsteps " << number + 1 << ' ' << pattern + 1;
            for (const Step& step : steps) {
                out << ' ';
                if (step.hits != 0) {
                    out << 'x' << std::hex << step.hits << '/' << step.accents << std::dec;
                } else if (step.note != 0) {
                    out << note_name(step.note) << (step.accent ? "!" : "") << (step.slide ? "~" : "");
                } else {
                    out << '.';
                }
                if (step.effect != StepEffect::kNone) {
                    constexpr char kDigits[] = "0123456789ABCDEF";
                    out << '{' << effect_letter(step.effect) << kDigits[step.value >> 4u] << kDigits[step.value & 15u] << '}';
                }
            }
        }
    }
    out << '\n';
    return out.str();
}

bool from_text(const std::string& text, Song& song) {
    std::istringstream lines(text);
    std::string line;
    if (!std::getline(lines, line) || line.rfind("chipisizer ", 0) != 0) {
        return false;
    }
    // Before 2 the machines had levels of their own.  The knobs keep how loud each track was.
    const bool old = line.rfind("chipisizer 1", 0) == 0;
    Song made;
    while (std::getline(lines, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.pop_back();
        }
        std::istringstream in(line);
        std::string what;
        in >> what;
        const auto number = [&](int low, int high, int otherwise) {
            int value = otherwise;
            if (!(in >> value)) {
                in.clear();
                value = otherwise;
            }
            return std::clamp(value, low, high);
        };
        if (what == "name" && line.size() > 5u) {
            made.name = line.substr(5);
        } else if (what == "tempo") {
            made.tempo = number(kSlowest, kFastest, 130);
        } else if (what == "swing") {
            made.swing = number(0, 100, 0);
        } else if (what == "pump") {
            made.pump = number(0, 100, 0);
        } else if (what == "delay") {
            made.delay_steps = number(1, 8, 3);
            made.delay_again = number(0, 100, 50);
        } else if (what == "order") {
            made.order.clear();
            for (int pattern = 0; in >> pattern && made.order.size() < kLongestSong;) {
                made.order.push_back(static_cast<std::uint8_t>(std::clamp(pattern, 1, kPatterns) - 1));
            }
            if (made.order.empty()) {
                made.order.push_back(0);
            }
        } else if (what == "track") {
            Track& track = made.tracks[static_cast<std::size_t>(number(1, kTracks, 1) - 1)];
            std::string on;
            in >> on;
            std::array<int, kKnobs> knobs{};
            for (int& knob : knobs) {
                knob = number(0, kKnobMax, 0);
            }
            std::string name;
            std::getline(in >> std::ws, name);
            for (int i = 0; i < static_cast<int>(Machine::kCount); ++i) {
                if (name == machine_name(static_cast<Machine>(i))) {
                    track.set_machine(static_cast<Machine>(i));
                }
            }
            for (int i = 0; i < kKnobs; ++i) {
                track.knobs[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(
                    std::min(knobs[static_cast<std::size_t>(i)], knob_most(track.machine, i)));
            }
            if (old) {
                std::uint8_t& volume = track.knobs[static_cast<std::size_t>(kMachineKnobs + kVolume)];
                volume = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(
                    static_cast<float>(volume) / std::sqrt(machine_level(track.machine)))), 0, kKnobMax));
            }
            track.mute = on == "off";
        } else if (what == "length") {
            Track& track = made.tracks[static_cast<std::size_t>(number(1, kTracks, 1) - 1)];
            track.length = number(1, kSteps, kSteps);
        } else if (what == "move") {
            Track& track = made.tracks[static_cast<std::size_t>(number(1, kTracks, 1) - 1)];
            const auto which = static_cast<std::size_t>(number(1, static_cast<int>(kMoves), 1) - 1);
            track.moves[which] = move_from_text(in);
        } else if (what == "fm") {
            Track& track = made.tracks[static_cast<std::size_t>(number(1, kTracks, 1) - 1)];
            std::string hex;
            in >> hex;
            (void)fm_from_hex(hex, track.fm);
        } else if (what == "wave") {
            Track& track = made.tracks[static_cast<std::size_t>(number(1, kTracks, 1) - 1)];
            std::string hex;
            in >> hex;
            wave_from_hex(hex, track.wave);
        } else if (what == "steps") {
            Track& track = made.tracks[static_cast<std::size_t>(number(1, kTracks, 1) - 1)];
            Pattern& steps = track.patterns[static_cast<std::size_t>(number(1, kPatterns, 1) - 1)];
            std::string word;
            for (std::size_t i = 0; i < steps.size() && in >> word; ++i) {
                Step& step = steps[i];
                if (const std::size_t open = word.find('{'); open != std::string::npos) {
                    for (int effect = 1; effect < static_cast<int>(StepEffect::kCount); ++effect) {
                        if (open + 1u < word.size() && word[open + 1u] == effect_letter(static_cast<StepEffect>(effect))) {
                            step.effect = static_cast<StepEffect>(effect);
                            step.value = static_cast<std::uint8_t>(std::strtoul(word.substr(open + 2u, 2u).c_str(), nullptr, 16) & 0xFFu);
                        }
                    }
                    word.erase(open);
                    if (word.empty()) {
                        continue;
                    }
                }
                if (word[0] == 'x') {
                    char* end = nullptr;
                    constexpr unsigned kAll = (1u << kDrums) - 1u;
                    step.hits = static_cast<std::uint16_t>(std::strtoul(word.c_str() + 1, &end, 16) & kAll);
                    step.accents = static_cast<std::uint16_t>(
                        *end == '/' ? std::strtoul(end + 1, nullptr, 16) & step.hits : 0u);
                    continue;
                }
                std::size_t at = 0;
                step.note = static_cast<std::uint8_t>(note_number(word, at));
                step.accent = word.find('!', at) != std::string::npos;
                step.slide = word.find('~', at) != std::string::npos;
            }
        }
    }
    song = std::move(made);
    return true;
}

} // namespace chipisizer::synth
