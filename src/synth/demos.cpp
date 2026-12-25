#include "synth/song.hpp"

#include <algorithm>

namespace chipisizer::synth {
namespace {

// Songs in the format of the files.  Knobs that are not named here are where they start.
struct DemoTrack {
    Machine machine;
    int preset; // -1: none
    int volume;
    int pan;
    int drive;
    int delay;
    int room;
};
struct DemoSteps {
    int track; // from 1 on, as in the files
    int pattern;
    const char* steps;
};
struct Demo {
    const char* head;
    DemoTrack tracks[kTracks];
    std::vector<DemoSteps> steps;
};

const std::vector<Demo>& demos() {
    static const std::vector<Demo> all = {
        {"name ACID PARK\ntempo 132\nswing 8\ndelay 3 55\npump 45\n"
         "order 1 1 2 2 3 3 4 4 5 5 3 3 4 4 6 6",
         {{Machine::kDrums909, 0, 108, 64, 10, 0, 6}, {Machine::kBassline, 0, 88, 54, 25, 34, 8},
          {Machine::kBassline, 1, 74, 78, 10, 24, 10}, {Machine::kDrums808, 1, 62, 64, 0, 10, 16},
          {Machine::kSuperSaw, 0, 66, 64, 0, 50, 40}, {Machine::kAnalog, 0, 80, 64, 10, 0, 0},
          {Machine::kPluck, 1, 60, 84, 0, 60, 40}, {Machine::kFm, 1, 50, 40, 0, 40, 60}},
         {{1, 1, "x1/1 . x80/0 . x1/1 . x80/0 . x1/1 . x80/0 . x1/1 . x80/0 x80/0"},
          {1, 2, "x1/1 x80/0 x100/100 x80/0 x41/41 x80/0 x100/100 . x1/1 x80/0 x100/100 x80/0 x41/41 x80/0 x100/100 x80/80"},
          {1, 3, "x1/1 x80/0 x100/100 x80/0 x43/43 x80/0 x100/100 x80/0 x1/1 x80/0 x100/100 x80/0 x43/43 x80/0 x100/100 x2/0"},
          {1, 4, "x401/401 x80/0 x500/500 x80/0 x443/43 x80/0 x500/500 x80/0 x401/1 x80/0 x500/500 x80/0 x443/43 x20/0 x510/500 x8/8"},
          {1, 5, "x200/200 . . . x40/40 . . . . . . . x40/40 . . x2/0"},
          {1, 6, "x1/1 . x100/100 . x41/41 . x100/100 . x1/1 . x100/100 . x2/0 x2/0 x2/2 x2/2"},
          {2, 1, "A1! A1 A2~ A1 . A1 C2! A1 G1~ A1 . A1 A2! A1~ G2 E2"},
          {2, 2, "A1! A1 A2~ A1 . A1 C2! A1 G1~ A1 . E2! A2 A1~ G2 E2!"},
          {2, 3, "A1! A2 A1 C2~ D2 A1 . A2! A1 G1~ A1 E2! . A1~ C3 A2"},
          {2, 4, "F1! F2 F1 A1~ C2 F1 . F2! G1 G2~ G1 D2! . G1~ B2 G2"},
          {2, 5, "A1! . . C2~ A1 . . . G1! . A1~ E2 . . A2! ."},
          {2, 6, "A1! A1 A2~ A1 . A1 C2! A1 G1~ A1 . A1 . . . ."},
          {3, 2, ". . E3 . . E3! . . . D3~ E3 . . G3! . ."},
          {3, 3, "E3! . E3 . G3~ E3 . D3 . E3! . . A3~ G3 . ."},
          {3, 4, "C3! . C3 . E3~ C3 . A2 . D3! . . G3~ F3 . ."},
          {4, 2, ". . . x400/0 . . x400/400 . . . x400/0 . . x400/400 . ."},
          {4, 3, ". . x20/0 . . . . x20/20 . . x20/0 . . x20/0 . ."},
          {4, 4, ". . x400/0 x400/0 . . x400/400 . x20/0 . x400/0 . . x400/400 . x20/0"},
          {5, 3, "A3! . . A3 . . A3! . . . A3 . . . . ."},
          {5, 4, "F3! . . F3 . . F3! . G3! . . G3 . . G3! ."},
          {5, 5, "A3 . . . . . . . F3 . . . G3 . . ."},
          {6, 1, ". . A1 . . . A1 . . . A1 . . . A1 ."},
          {6, 3, ". . A1 . . . A1 . . . A1 . . . A1 ."},
          {6, 4, ". . F1 . . . F1 . . . G1 . . . G1 ."},
          {7, 5, "A4! . C5 . E5 . A5 . G5! . E5 . D5 . C5 ."},
          {8, 5, ". . . . . . . . . . . . . . A5 ."}}},

        {"name CHIP CARNIVAL\ntempo 152\nswing 0\ndelay 3 40\npump 0\n"
         "order 1 2 1 3 4 5 4 6 1 2 1 3 4 5 4 6",
         {{Machine::kNes, 0, 78, 56, 0, 26, 6}, {Machine::kNes, 1, 60, 78, 0, 10, 4},
          {Machine::kNes, 2, 104, 64, 0, 0, 0}, {Machine::kNes, 3, 74, 64, 0, 0, 0},
          {Machine::kGameBoy, 1, 54, 40, 0, 40, 10}, {Machine::kNes, 3, 84, 64, 0, 0, 0},
          {Machine::kPcEngine, 1, 50, 90, 0, 40, 24}, {Machine::kGameBoy, 0, 60, 64, 0, 0, 0}},
         {{1, 1, "E5! . E5 . G5 . E5 D5 C5! . D5 . E5 . . ."},
          {1, 2, "F5! . F5 . A5 . F5 E5 D5! . E5 . F5 . G5 ."},
          {1, 3, "F5! . E5 . D5 . C5 B4 C5! . . . C5 . . ."},
          {1, 4, "A5! . . G5 . . E5 . A5! . G5 . E5 . D5 ."},
          {1, 5, "F5! . . E5 . . C5 . D5! . E5 . F5 . D5 ."},
          {1, 6, "G5! . F5 . E5 . D5 . C5! D5 E5 F5 G5 A5 B5 C6!"},
          {2, 1, "C4 . C4 . C4 . C4 . A3 . A3 . A3 . A3 ."},
          {2, 2, "F4 . F4 . F4 . F4 . G4 . G4 . G4 . G4 ."},
          {2, 3, "F4 . F4 . G4 . G4 . C4 . C4 . C4 . . ."},
          {2, 4, "A3 . A3 . A3 . A3 . E4 . E4 . E4 . E4 ."},
          {2, 5, "F4 . F4 . F4 . F4 . G4 . G4 . G4 . G4 ."},
          {2, 6, "G4 . G4 . G4 . G4 . G4 . G4 . G4 G4 G4 G4"},
          {3, 1, "C4 . C5 . G3 . C5 . A3 . A4 . E4 . A4 ."},
          {3, 2, "F4 . F5 . C4 . F5 . G4 . G5 . D4 . G5 ."},
          {3, 3, "F4 . F5 . G4 . G5 . C4 . G3 . C4 . . ."},
          {3, 4, "A3 . A4 . E4 . A4 . E4 . E5 . B3 . E5 ."},
          {3, 5, "F4 . F5 . C4 . F5 . G4 . G5 . D4 . G5 ."},
          {3, 6, "G3 . G4 . G3 . G4 . G3 G3 A3 A3 B3 B3 C4 C4"},
          {4, 1, "C6 . C6 . C6 . C6 C6 C6 . C6 . C6 . C6 C6"},
          {4, 2, "C6 . C6 . C6 . C6 C6 C6 . C6 . C6 . C6 C6"},
          {4, 3, "C6 . C6 . C6 . C6 C6 C6 . C6 . C6 . . ."},
          {4, 4, "C6 C6 C6 . C6 . C6 C6 C6 C6 C6 . C6 . C6 C6"},
          {4, 5, "C6 C6 C6 . C6 . C6 C6 C6 C6 C6 . C6 . C6 C6"},
          {4, 6, "C6 . C6 . C6 . C6 . C6 C6 C6 C6 C6 C6 C6 C6"},
          {5, 4, ". E6 . C6 . A5 . . . B5 . G5 . E5 . ."},
          {5, 5, ". A5 . F5 . C6 . . . D6 . B5 . G5 . ."},
          {6, 1, ". . . . C3! . . . . . . . C3! . . ."},
          {6, 2, ". . . . C3! . . . . . . . C3! . . C3"},
          {6, 3, ". . . . C3! . . . . . . . C3! . C3 C3!"},
          {6, 4, ". . . . C3! . . . . . . . C3! . . ."},
          {6, 5, ". . . . C3! . . . . . . . C3! . . C3"},
          {6, 6, "C3 . C3 . C3! . C3 . C3 C3 C3 C3 C3! C3! C3! C3!"},
          {7, 4, "A4 . . . . . . . E5 . . . . . . ."},
          {7, 5, "C5 . . . . . . . D5 . . . B4 . . ."}}},

        {"name SID SIDESHOW\ntempo 118\nswing 20\ndelay 3 50\npump 20\norder 1 1 2 2 3 4 3 4 5 5 3 4 3 4",
         {{Machine::kSid, 0, 100, 64, 12, 0, 0}, {Machine::kSid, 1, 70, 44, 0, 24, 14},
          {Machine::kSid, 2, 82, 74, 0, 44, 20}, {Machine::kDrums808, 1, 100, 64, 10, 0, 8},
          {Machine::kSid, 3, 54, 90, 0, 60, 40}, {Machine::kPokey, 0, 54, 64, 0, 0, 0},
          {Machine::kAdLib, 2, 56, 34, 0, 40, 20}, {Machine::kMasterSystem, 0, 40, 64, 0, 30, 10}},
         {{1, 1, "D2! D2 . D3 . D2 C2 D2! . D2 F2~ D2 . C3! A2 C2"},
          {1, 2, "D2! D2 . D3 . D2 C2 D2! . D2 F2~ D2 . G2! A2 C3"},
          {1, 3, "D2! . D2 D3 . D2 . D2! A#1 . A#1 A#2 . A#1 C2 A#1"},
          {1, 4, "F2! . F2 F3 . F2 . F2! C2 . C2 C3 . C2 E2 G2"},
          {1, 5, "G1! . . G2 . . G1 . A1! . . A2 . . A1 C#2"},
          {2, 2, "D4 . . D4 . . D4 . . D4 . . D4 . D4 ."},
          {2, 3, "D4 . . D4 . . D4 . A#3 . . A#3 . . A#3 ."},
          {2, 4, "F4 . . F4 . . F4 . C4 . . C4 . . C4 ."},
          {2, 5, "G4 . G4 . G4 . G4 . A4 . A4 . A4 . A4 ."},
          {3, 3, "A4!~ A4~ A4 . F4 . G4 A4 A#4!~ A#4~ A#4 . A4 G4 F4 ."},
          {3, 4, "C5!~ C5~ C5 . A4 . F4 . G4!~ G4~ G4 . E4 F4 G4 ."},
          {3, 5, "D5!~ D5~ D5~ D5 A#4 . G4 . E5!~ E5~ E5 . C#5 . A4 ."},
          {4, 1, "x1/1 . x80/0 x80/0 x2/2 . x80/0 . x1/1 x80/0 x1/0 . x2/2 . x80/0 x80/0"},
          {4, 2, "x1/1 . x80/0 x80/0 x42/42 . x80/0 x400/0 x1/1 x80/0 x1/0 . x42/42 . x100/0 x80/0"},
          {4, 3, "x1/1 . x80/0 x80/0 x42/42 . x80/0 . x1/1 x80/0 x1/0 x80/0 x42/42 . x100/0 x80/0"},
          {4, 4, "x1/1 . x80/0 x80/0 x42/42 . x80/0 x1/0 x1/1 x80/0 x1/0 . x42/42 x10/0 x8/0 x4/4"},
          {4, 5, "x1/1 . . . x40/40 . . x20/0 . . x1/0 . x40/40 . x40/0 x40/0"},
          {5, 1, ". . . . . . . . . . . . D6 . A5 ."},
          {5, 5, "D6 . A#5 . G5 . D6 . E6 . C#6 . A5 . E6 ."},
          {7, 3, ". . D5 . . . F5 . . . D5 . . . A#4 ."},
          {7, 4, ". . F5 . . . A5 . . . E5 . . . C5 ."}}},

        {"name MEGA COASTER\ntempo 142\nswing 0\ndelay 3 45\npump 30\n"
         "order 1 1 2 3 2 4 5 5 2 3 2 4 6 6",
         {{Machine::kMegaDrive, 0, 104, 64, 8, 0, 0}, {Machine::kMegaDrive, 1, 62, 46, 0, 24, 24},
          {Machine::kMegaDrive, 2, 76, 72, 0, 40, 20}, {Machine::kDrums909, 1, 104, 64, 0, 0, 6},
          {Machine::kMegaDrive, 1, 56, 84, 0, 24, 24}, {Machine::kMasterSystem, 0, 40, 30, 0, 40, 10},
          {Machine::kFm, 0, 60, 64, 0, 30, 30}, {Machine::kMegaDrive, 3, 50, 64, 0, 20, 20}},
         {{1, 1, "E2! E2 E3 E2 . E2 G2! E2 A2 E2 B2! E2 . D3 E3 D2"},
          {1, 2, "E2! E2 E3 E2 . E2 G2! E2 C2! C2 C3 C2 . C2 E2 G2"},
          {1, 3, "D2! D2 D3 D2 . D2 F#2! D2 B1! B1 B2 B1 . B1 D2 F#2"},
          {1, 4, "D2! D2 D3 D2 . D2 F#2! D2 B1! . B2 . B1 B1 B2 B2"},
          {1, 5, "A1! . A2 A1 . A1 C2 E2 B1! . B2 B1 . B1 D#2 F#2"},
          {1, 6, "E2! E2 E3 E2 . E2 G2! E2 A2 E2 B2! E2 . D3 E3 D2"},
          {2, 2, "E4! . . E4 . . . . E4! . . E4 . . . ."},
          {2, 3, "D4! . . D4 . . . . D4! . . D4 . . . ."},
          {2, 4, "D4! . . D4 . . . . D#4! . D#4 . D#4 . D#4! ."},
          {2, 5, "C4!~ C4~ C4~ C4 . . . . D#4!~ D#4~ D#4~ D#4 . . . ."},
          {5, 2, "B4! . . B4 . . . . G4! . . G4 . . . ."},
          {5, 3, "A4! . . A4 . . . . F#4! . . F#4 . . . ."},
          {5, 4, "A4! . . A4 . . . . F#4! . F#4 . F#4 . F#4! ."},
          {5, 5, "E4!~ E4~ E4~ E4 . . . . F#4!~ F#4~ F#4~ F#4 . . . ."},
          {3, 2, "E5! . B5 . G5 . A5 B5 C6! . B5 . G5 . E5 ."},
          {3, 3, "F#5! . A5 . D6 . C#6 A5 B5!~ B5~ B5 . F#5 . . ."},
          {3, 4, "F#5! . A5 . D6 . E6 D6 D#6!~ D#6~ D#6~ D#6 . . B5 ."},
          {4, 1, "x1/1 . x100/0 . x3/3 . x100/0 x1/0 . x1/1 x100/0 . x3/3 . x100/0 ."},
          {4, 2, "x201/201 x80/0 x100/0 x80/0 x3/3 x80/0 x100/0 x81/0 x80/0 x1/1 x100/0 x80/0 x3/3 x80/0 x100/0 x80/0"},
          {4, 3, "x1/1 x80/0 x100/0 x80/0 x3/3 x80/0 x100/0 x81/0 x80/0 x1/1 x100/0 x80/0 x3/3 x80/0 x100/0 x2/0"},
          {4, 4, "x1/1 x80/0 x100/0 x80/0 x3/3 x80/0 x100/0 x81/0 x2/2 x2/0 x10/10 x10/0 x8/8 x8/0 x4/4 x4/4"},
          {4, 5, "x201/201 . x400/0 . x400/0 . x40/40 . x1/1 . x400/0 . x400/0 . x40/40 x40/0"},
          {4, 6, "x1/1 . x100/0 . x43/43 . x100/0 x1/0 . x1/1 x100/0 . x43/43 . x100/0 ."},
          {6, 5, "E5 C5 A4 C5 E5 C5 A4 C5 F#5 D#5 B4 D#5 F#5 D#5 B4 D#5"},
          {7, 5, "A4! . E5 . C5 . E5 . B4! . F#5 . D#5 . F#5 ."},
          {8, 6, "E3! . . . . . . . . . . . D3 . . ."}}},

        {"name MOON HALL OF MIRRORS\ntempo 84\nswing 35\ndelay 3 60\npump 55\norder 1 2 1 2 3 4 3 4 1 2",
         {{Machine::kDrums808, 0, 108, 64, 14, 0, 10}, {Machine::kAnalog, 0, 88, 64, 6, 0, 0},
          {Machine::kFm, 0, 78, 52, 0, 40, 44}, {Machine::kSuperSaw, 1, 50, 64, 0, 20, 60},
          {Machine::kPluck, 0, 70, 82, 0, 56, 50}, {Machine::kAnalog, 1, 56, 64, 0, 50, 40},
          {Machine::kDrums909, 2, 50, 64, 0, 24, 30}, {Machine::kFm, 2, 46, 64, 0, 30, 70}},
         {{1, 1, "x1/1 . x80/0 x80/0 x2/2 . x80/0 x1/0 . x80/0 x1/1 . x2/2 . x80/0 x100/0"},
          {1, 2, "x1/1 . x80/0 x80/0 x2/2 . x80/0 x1/0 . x1/0 x1/1 . x42/42 . x80/0 x80/0"},
          {1, 3, "x1/1 . x80/0 x80/0 x2/2 x80/0 x80/0 x1/0 . x80/0 x1/1 x80/0 x2/2 . x400/0 x100/0"},
          {1, 4, "x1/1 . x80/0 x80/0 x2/2 x80/0 x80/0 x1/0 . x1/0 x1/1 . x42/42 x80/0 x80/0 x80/0"},
          {2, 1, "D2! . . D2 . . F2 . . . C2 . . A1 . ."},
          {2, 2, "A#1! . . A#1 . . D2 . . . A1 . . C2 . ."},
          {2, 3, "G1! . . G1 . . A#1 . . . C2 . . C2 . E2"},
          {2, 4, "F1! . . F1 . . A1 . . . A1 . . C#2 . E2"},
          {3, 1, "F4 . A4 . C5 . . E5 . . C5 . A4 . . ."},
          {3, 2, "D4 . F4 . A4 . . C5 . . A4 . G4 . F4 ."},
          {3, 3, "A#4 . D5 . F5 . . A5 . . G5 . E5 . . C5"},
          {3, 4, "A4 . C5 . E5 . . G5 . . E5 . C#5 . A4 ."},
          {4, 1, "D4~ D4~ D4~ D4~ D4~ D4~ D4~ D4~ D4~ D4~ D4~ D4~ D4~ D4~ D4~ D4"},
          {4, 2, "A#3~ A#3~ A#3~ A#3~ A#3~ A#3~ A#3~ A#3~ A#3~ A#3~ A#3~ A#3~ A#3~ A#3~ A#3~ A#3"},
          {4, 3, "G3~ G3~ G3~ G3~ G3~ G3~ G3~ G3~ C4~ C4~ C4~ C4~ C4~ C4~ C4~ C4"},
          {4, 4, "D4~ D4~ D4~ D4~ D4~ D4~ D4~ D4~ A3~ A3~ A3~ A3~ A3~ A3~ A3~ A3"},
          {5, 2, ". . . . . . . . . . D5 F5 A5 C6 . ."},
          {5, 3, ". D6 . A#5 . G5 . . . E6 . C6 . G5 . ."},
          {5, 4, ". C6 . A5 . F5 . . . C#6 . A5 . E5 . ."},
          {6, 3, "D5~ D5~ D5 . . F5~ F5 . E5~ E5~ E5 . . D5 C5 ."},
          {6, 4, "C5~ C5~ C5 . . A4~ A4 . C#5~ C#5~ C#5~ C#5 . . . ."},
          {7, 3, ". . . . . . x20/20 . . . . . . . x20/0 x20/0"},
          {7, 4, ". . . . . . x20/20 . . x400/0 . . . . x20/0 ."}}},
        // The FM-1 on six tracks
        {"name GLASS ELEVATOR\ntempo 108\nswing 14\ndelay 3 48\npump 30\n"
         "order 1 1 2 2 3 4 3 4 2 2 5 5",
         {{Machine::kDrumsFm, 0, 96, 64, 0, 0, 10}, {Machine::kFm1, 40, 96, 64, 10, 0, 0},
          {Machine::kFm1, 0, 74, 46, 0, 26, 34}, {Machine::kFm1, 28, 58, 84, 0, 50, 40},
          {Machine::kFm1, 80, 62, 64, 0, 20, 60}, {Machine::kFm1, 64, 62, 72, 0, 46, 26},
          {Machine::kFm1, 36, 50, 34, 0, 60, 50}, {Machine::kGrains, 0, 44, 64, 0, 10, 60}},
         {{1, 1, "x1/1 . x80/0 . x40/40 . x80/0 x1/0 x80/0 x1/0 x80/0 . x40/40 . x80/0 x80/0{P60}"},
          {1, 2, "x1/1 . x80/80 x80/0 x42/40 . x80/0 x1/0 x80/0 x1/0 x180/100 . x42/40 . x80/0{R02} x20/0"},
          {1, 3, "x1/1 . x80/80 x80/0 x42/40 . x81/0 x1/0 x80/0 x1/0 x180/100 . x42/40 . x80/0 x20/0{P90}"},
          {1, 4, "x1/1 . x80/80 x80/0 x42/40 . x81/0 x1/0 x80/0 x1/0 x180/100 . x42/40 x8/0 x4/0 x4/4"},
          {1, 5, "x201/1 . . . . . . . . . . . . . . ."},
          {2, 1, "D3! . . D3 . . F3 . G3! . . G3 . A3 . C4"},
          {2, 2, "D3! . D4 D3 . D3 F3 . G3! . G4 G3 . A3 C4~ D4"},
          {2, 3, "A#2! . A#3 A#2 . . D3 . C3! . C4 C3 . E3 G3 ."},
          {2, 4, "A2! . A3 A2 . . C3 . D3! . D4 D3 . F3 A3~ C4"},
          {2, 5, "D3! . . . . . . . . . . . . . . ."},
          {3, 1, "D4{A37} . . F4{A47} . . A4{A37} . G4{A47} . . F4{A47} . . E4{A38} ."},
          {3, 2, "D4!{A37} . D4 . F4{A47} . C5 . B4!{A38} . G4 . F4{A47} . E4 ."},
          {3, 3, "A#3!{A47} . D4 . F4 . A4 . C4!{A47} . E4 . G4 . A#4 ."},
          {3, 4, "A3!{A37} . C4 . E4 . G4 . D4!{A37} . F4 . A4 . C5 ."},
          {4, 2, ". . A5 . . F5 . . . . D6 . . B5 . ."},
          {4, 3, ". . A5 . . . D6 . . . G5 . . . E6 ."},
          {4, 4, ". . C6 . . . E6 . . . F6 . A5 . C6 ."},
          {4, 5, "A5 . . . F5 . . . D5 . . . A4 . . ."},
          {5, 3, "D4~ . . . . . . . E4~ . . . . . . ."},
          {5, 4, "C4~ . . . . . . . F4~ . . . . . . ."},
          {5, 5, "D4~ . . . . . . . . . . . . . . ."},
          {6, 3, "F4 . . G4~ A4{V45} . . . G4 . . E4~ C4{V45} . . ."},
          {6, 4, "E4 . . G4~ C5{V45} . . . A4 . F4 . D4{V56} . . ."},
          {7, 1, "D5 . A5 . . . . . B5 . G5 . . . . ."},
          {7, 2, ". . . . D6{W03} . . . . . . . B5{W02} . . ."},
          {8, 1, "D4 . . . . . . . . . . . . . . ."},
          {8, 5, "D4 . . . . . . . A3 . . . . . . ."}}},

        // Eight notes in a bar, up and down in octaves
        {"name RED SQUARE DISCO\ntempo 122\nswing 0\ndelay 3 45\npump 55\n"
         "order 1 1 2 2 3 3 4 4 2 2 5 5 3 4",
         {{Machine::kDrumsFm, 1, 102, 64, 6, 0, 6}, {Machine::kMs20, 0, 100, 64, 14, 0, 0},
          {Machine::kWavetable, 3, 65, 80, 20, 40, 16}, {Machine::kPhase, 1, 60, 42, 0, 44, 20},
          {Machine::kGrains, 0, 45, 64, 0, 0, 70}, {Machine::kSid, 2, 76, 60, 0, 40, 40},
          {Machine::kDrumsChip, 0, 61, 84, 0, 50, 20}, {Machine::kChoir, 1, 58, 64, 0, 0, 60}},
         {{1, 1, "x1/1 . x80/0 . x1/1 . x80/0 . x1/1 . x80/0 . x1/1 . x80/0 x80/0"},
          {1, 2, "x1/1 x80/0 x100/100 x80/0 x3/3 x80/0 x100/100 x80/0 x1/1 x80/0 x100/100 x80/0 x3/3 x80/0 x100/100 x80/80"},
          {1, 3, "x1/1 x80/0 x100/100 x80/0 x43/43 x80/0 x100/100 x80/0 x1/1 x80/0 x100/100 x80/0 x43/43 x80/0 x110/100 x18/8"},
          {1, 4, "x201/1 x80/0 x100/100 x80/0 x43/43 x80/0 x100/100 x80/0 x1/1 x80/0 x100/100 x80/0 x43/43 x10/10 x8/8 x4/4{R02}"},
          {1, 5, "x1/1 . . . x400/0 . . . x1/1 . . . x2/0 x2/0 x2/0{R03} x2/2{R02}"},
          {2, 1, "E2! E3 E2 E3 E2 E3 E2 E3 E2! E3 E2 E3 G2 G3 D2 D3"},
          {2, 2, "E2! E3 E2 E3 E2 E3 E2 E3 C2! C3 C2 C3 D2 D3 D2 D#3"},
          {2, 3, "A2! A3 A2 A3 A2 A3 A2 A3 E2! E3 E2 E3 E2 E3 F#2 G2"},
          {2, 4, "C2! C3 C2 C3 C2 C3 C2 C3 B2! B3 B2 B3 D#3 B2 F#2 B2"},
          {2, 5, "E2! . . . . . . E3{U20} . . . . . . . ."},
          {3, 2, ". . E3! . . G3~ E3 . . . G3! . . A3 . B3"},
          {3, 4, "G3! . . E3 . . C3 . F#3! . . D#3 . . B2{D30} ."},
          {4, 1, "E4 B4 E5 B4 G4 B4 E5 G5 E4 B4 E5 B4 F#4 B4 D5 F#5"},
          {4, 2, "E4 B4 E5 B4 G4 B4 E5 G5 C4 G4 C5 G4 D4 A4 D5 F#5"},
          {4, 3, "A4 C5 E5 C5 A4 C5 E5 A5 G4 B4 E5 B4 G4 B4 E5 G5"},
          {4, 4, "C4 E4 G4 C5 E4 G4 C5 E5 B3 D#4 F#4 B4 D#4 F#4 A4 B4"},
          {5, 1, "E3~ . . . . . . . . . . . . . . ."},
          {5, 5, "E3~ . . . . . . . B2~ . . . . . . ."},
          {6, 3, "E4! . . . C5~ B4 A4~ . B4{V46} . . . G4 . E4 ."},
          {6, 4, "G4! . . . E4~ G4 C5~ . B4{V56} . . . A4~ F#4 D#4 ."},
          {6, 5, "E4{V37} . . . . . . . D#4{V37} . . . . . . ."},
          {7, 2, ". . . x20/20 . . . . . . . x10/10 . . x400/0{P70} ."},
          {7, 5, "x400/400 . . . . . . . x20/20 . . x10/10 . . x8/8 ."},
          {8, 3, "A3~ . . . . . . . E3~ . . . . . . ."},
          {8, 4, "C3~ . . . . . . . B2~ . . . . . . ."}}},

        // Keyboards that everybody knows, and tracks that are shorter than the others
        {"name MUSEUM AT NIGHT\ntempo 96\nswing 20\ndelay 6 50\npump 20\nlength 4 12\nlength 6 7\n"
         "order 1 1 2 2 3 3 2 4",
         {{Machine::kDrums808, 0, 92, 64, 0, 0, 12}, {Machine::kAnalog, 0, 124, 64, 10, 0, 0},
          {Machine::kJuno, 0, 78, 56, 0, 20, 50}, {Machine::kFm1, 0, 54, 84, 0, 50, 40},
          {Machine::kJuno, 0, 62, 64, 0, 10, 40}, {Machine::kPluck, 0, 57, 36, 0, 60, 50},
          {Machine::kSnes, 6, 75, 74, 0, 30, 40}, {Machine::kMs20, 1, 39, 64, 0, 40, 30}},
         {{1, 1, "x1/1 . x80/0 . x20/20 . x80/0 . . x1/0 x80/0 . x20/20 . x80/0 x80/0{P50}"},
          {1, 2, "x1/1 . x80/0 x80/0 x22/20 . x80/0 x1/0 . x1/0 x180/0 . x22/20 . x80/0{R03} x400/0{P60}"},
          {1, 3, "x1/1 . x80/0 x80/0 x22/20 . x80/0 x1/0 x1/0 . x180/0 . x22/20 x80/0 x80/0 x40/0"},
          {1, 4, "x201/1 . . . . . . . . . . . . . . ."},
          {2, 1, "A1! . . A1 . . E2 . F1! . . F1 . . C2 ."},
          {2, 2, "A1! . A2 A1 . . E2 . F1! . F2 F1 . . C2 E2"},
          {2, 3, "D2! . D3 D2 . . A2 . E2! . E3 E2 . . G#2 B2"},
          {2, 4, "A1! . . . . . . . . . . . . . . ."},
          {3, 2, "E3~ . . . . . . . C3~ . . . . . . ."},
          {3, 3, "F3~ . . . . . . . G#3~ . . . . . . ."},
          {3, 4, "A3~ . . . . . . . . . . . . . . ."},
          {4, 1, "A4 . . E5 . . C5 . . G5 . ."},
          {4, 2, "A4 . . E5 . . C5 . . B4 . ."},
          {5, 1, "A3~ . . . . . . . F3~ . . . . . . ."},
          {5, 2, "C4~ . . . . . . . A3~ . . . . . . ."},
          {5, 3, "A3~ . . . . . . . B3~ . . . . . . ."},
          {5, 4, "A3~ . . . . . . . . . . . . . . ."},
          {6, 2, "E5 . A5 . . C6 ."},
          {6, 3, "D5 . A5 . . F5 ."},
          {7, 3, "F4 . . E4 D4 . . . G#4 . . F4 E4 . . ."},
          {7, 4, "E4 . . . . . . . A4 . . . . . . ."},
          {8, 2, ". . . . E4 . G4~ A4{V35} . . . . C5~ B4 G4 ."},
          {8, 3, "A4{V35} . . . . . . . B4{V45} . . . E4{D20} . . ."}}},
    };
    return all;
}

} // namespace

int demo_count() { return static_cast<int>(demos().size()); }

Song demo_song(int number) {
    const Demo& demo = demos()[static_cast<std::size_t>(std::min(std::max(number, 0), demo_count() - 1))];
    std::string text = std::string("chipisizer 1\n") + demo.head + "\n";
    for (int i = 0; i < kTracks; ++i) {
        const DemoTrack& what = demo.tracks[i];
        Track track;
        track.set_machine(what.machine);
        apply_preset(track, what.preset);
        const int mix[kMixKnobs] = {what.volume, what.pan, what.drive, what.delay, what.room};
        for (int knob = 0; knob < kMixKnobs; ++knob) {
            track.knobs[static_cast<std::size_t>(kMachineKnobs + knob)] = static_cast<std::uint8_t>(mix[knob]);
        }
        text += "track " + std::to_string(i + 1) + " on";
        for (const std::uint8_t knob : track.knobs) {
            text += " " + std::to_string(knob);
        }
        text += std::string(" ") + machine_name(what.machine) + "\n";
        if (what.machine == Machine::kFm1) {
            text += "fm " + std::to_string(i + 1) + " " + fm_to_hex(track.fm) + "\n";
        }
    }
    for (const DemoSteps& steps : demo.steps) {
        text += "steps " + std::to_string(steps.track) + " " + std::to_string(steps.pattern) + " "
            + steps.steps + "\n";
    }
    Song song;
    (void)from_text(text, song);
    return song;
}

} // namespace chipisizer::synth
