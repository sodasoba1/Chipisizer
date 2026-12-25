#include "synth/fm_patch.hpp"

#include "synth/dsp.hpp"

#include <algorithm>

namespace chipisizer::synth {
namespace {

constexpr std::size_t kVoiceBytes = 155;  // of one patch, unpacked
constexpr std::size_t kPackedBytes = 128; // of one in a bank of 32
constexpr std::size_t kBankBytes = 32u * kPackedBytes;

// from: for operators 1 to 6
constexpr FmAlgorithm kTable[kFmAlgorithms] = {
    {{2, 0, 8, 16, 32, 0}, 5, 5, 5},    {{2, 0, 8, 16, 32, 0}, 5, 1, 1},
    {{2, 4, 0, 16, 32, 0}, 9, 5, 5},    {{2, 4, 0, 16, 32, 0}, 9, 3, 5},
    {{2, 0, 8, 0, 32, 0}, 21, 5, 5},    {{2, 0, 8, 0, 32, 0}, 21, 4, 5},
    {{2, 0, 24, 0, 32, 0}, 5, 5, 5},    {{2, 0, 24, 0, 32, 0}, 5, 3, 3},
    {{2, 0, 24, 0, 32, 0}, 5, 1, 1},    {{2, 4, 0, 48, 0, 0}, 9, 2, 2},
    {{2, 4, 0, 48, 0, 0}, 9, 5, 5},     {{2, 0, 56, 0, 0, 0}, 5, 1, 1},
    {{2, 0, 56, 0, 0, 0}, 5, 5, 5},     {{2, 0, 8, 48, 0, 0}, 5, 5, 5},
    {{2, 0, 8, 48, 0, 0}, 5, 1, 1},     {{22, 0, 8, 0, 32, 0}, 1, 5, 5},
    {{22, 0, 8, 0, 32, 0}, 1, 1, 1},    {{14, 0, 0, 16, 32, 0}, 1, 2, 2},
    {{2, 4, 0, 32, 32, 0}, 25, 5, 5},   {{4, 4, 0, 48, 0, 0}, 11, 2, 2},
    {{4, 4, 0, 32, 32, 0}, 27, 2, 2},   {{2, 0, 32, 32, 32, 0}, 29, 5, 5},
    {{0, 4, 0, 32, 32, 0}, 27, 5, 5},   {{0, 0, 32, 32, 32, 0}, 31, 5, 5},
    {{0, 0, 0, 32, 32, 0}, 31, 5, 5},   {{0, 4, 0, 48, 0, 0}, 11, 5, 5},
    {{0, 4, 0, 48, 0, 0}, 11, 2, 2},    {{2, 0, 8, 16, 0, 0}, 37, 4, 4},
    {{0, 0, 8, 0, 32, 0}, 23, 5, 5},    {{0, 0, 8, 16, 0, 0}, 39, 4, 4},
    {{0, 0, 0, 0, 32, 0}, 31, 5, 5},    {{0, 0, 0, 0, 0, 0}, 63, 5, 5},
    // Operator 4 is the first part there, with the feedback, and 1 the last.
    {{2, 4, 8, 0, 0, 0}, 1, 3, 3},      {{2, 12, 0, 0, 0, 0}, 1, 3, 3},
    {{10, 4, 0, 0, 0, 0}, 1, 3, 3},     {{6, 0, 8, 0, 0, 0}, 1, 3, 3},
    {{2, 0, 8, 0, 0, 0}, 5, 3, 3},      {{8, 8, 8, 0, 0, 0}, 7, 3, 3},
    {{0, 0, 8, 0, 0, 0}, 7, 3, 3},      {{0, 0, 0, 0, 0, 0}, 15, 3, 3},
};

// --- The patches that come along ------------------------------------------------------

struct Part { // of a sound: one operator
    int coarse;
    int fine;
    int output;
    int rates[4];
    int levels[4];
    int detune = 7;
    int velocity = 2;
    int rate_scale = 2;
};
struct Sound {
    const char* names[4]; // of it and its three relatives
    int algorithm;        // 1..32
    int feedback;
    int transpose;
    int lfo[4]; // speed, delay, depth of the pitch, its sense
    Part parts[kFmOperators];
};

// Shapes that many of them share
#define PIANO {96, 45, 24, 50}, {99, 78, 0, 0}
#define STRUCK {98, 38, 20, 42}, {99, 60, 0, 0}
#define TICK {99, 70, 40, 60}, {99, 20, 0, 0}
#define HELD {90, 60, 40, 60}, {99, 95, 92, 0}
#define BLOWN {68, 55, 40, 58}, {99, 90, 86, 0}
#define SLOW {54, 35, 30, 42}, {99, 95, 92, 0}
#define SWELL {48, 28, 25, 38}, {99, 88, 80, 0}
#define LONG {95, 28, 16, 28}, {99, 80, 0, 0}
#define THUMP {99, 55, 35, 60}, {99, 70, 40, 0}

constexpr Sound kSounds[] = {
    {{"TINE PIANO", "GLASS KEYS", "WIDE TINE", "SOFT TINE"}, 5, 4, 24, {34, 30, 0, 2},
     {{1, 0, 99, PIANO, 7, 2, 3}, {14, 0, 58, STRUCK, 7, 6, 3}, {1, 0, 96, PIANO, 9, 2, 3},
      {1, 0, 76, STRUCK, 7, 5, 3}, {1, 0, 88, PIANO, 4, 2, 3}, {1, 0, 70, STRUCK, 7, 5, 3}}},
    {{"REED PIANO", "BARK PIANO", "REED WIDE", "REED SOFT"}, 7, 5, 24, {36, 20, 4, 2},
     {{1, 0, 98, PIANO, 6, 2, 3}, {1, 0, 74, STRUCK, 7, 6, 3}, {1, 0, 92, PIANO, 8, 2, 3},
      {2, 0, 62, STRUCK, 7, 5, 3}, {1, 0, 66, STRUCK, 7, 4, 3}, {3, 0, 55, TICK, 7, 5, 3}}},
    {{"GRAND", "BRIGHT GR", "HONKY TONK", "FELT PIANO"}, 3, 5, 24, {30, 0, 0, 0},
     {{1, 0, 99, PIANO, 7, 3, 4}, {1, 0, 80, STRUCK, 8, 5, 4}, {3, 0, 58, TICK, 7, 5, 4},
      {1, 0, 94, PIANO, 9, 3, 4}, {2, 0, 74, STRUCK, 6, 5, 4}, {5, 0, 56, TICK, 7, 5, 4}}},
    {{"CLAV", "WAH CLAV", "TWO CLAVS", "MUTE CLAV"}, 5, 6, 24, {40, 0, 0, 0},
     {{1, 0, 98, {98, 50, 35, 78}, {99, 80, 0, 0}, 7, 2, 2}, {3, 0, 80, {98, 45, 30, 60}, {99, 75, 0, 0}, 7, 4, 2},
      {2, 0, 88, {98, 52, 38, 78}, {99, 74, 0, 0}, 8, 2, 2}, {5, 0, 74, TICK, 7, 4, 2},
      {1, 0, 86, {98, 50, 34, 78}, {99, 78, 0, 0}, 5, 2, 2}, {1, 0, 82, STRUCK, 7, 4, 2}}},
    {{"HARPSI", "BRIGHT HRP", "FULL HARPS", "LUTE STOP"}, 5, 5, 24, {30, 0, 0, 0},
     {{1, 0, 97, {97, 40, 25, 70}, {99, 72, 0, 0}, 7, 0, 3}, {4, 0, 78, LONG, 7, 1, 3},
      {2, 0, 92, {97, 42, 25, 70}, {99, 70, 0, 0}, 9, 0, 3}, {3, 0, 74, LONG, 7, 1, 3},
      {1, 0, 88, {97, 42, 25, 70}, {99, 70, 0, 0}, 5, 0, 3}, {8, 0, 70, STRUCK, 7, 1, 3}}},
    {{"BELL TOWER", "SMALL BELL", "TWO BELLS", "FAR BELL"}, 5, 3, 24, {20, 0, 0, 0},
     {{1, 0, 96, LONG, 7, 2, 2}, {3, 50, 76, LONG, 7, 3, 2}, {2, 0, 88, LONG, 9, 2, 2},
      {5, 40, 70, LONG, 7, 3, 2}, {1, 0, 88, LONG, 4, 2, 2}, {1, 41, 74, STRUCK, 7, 3, 2}}},
    {{"MUSIC BOX", "TOY BOX", "MUSICBOX 2", "LULLABY"}, 5, 2, 36, {20, 0, 0, 0},
     {{1, 0, 97, STRUCK, 7, 2, 3}, {4, 0, 58, TICK, 7, 4, 3}, {4, 0, 80, STRUCK, 8, 2, 3},
      {7, 0, 50, TICK, 7, 4, 3}, {1, 0, 82, STRUCK, 5, 2, 3}, {11, 0, 46, TICK, 7, 4, 3}}},
    {{"MARIMBA", "XYLOPHONE", "TWO MALLET", "KALIMBA"}, 5, 2, 24, {20, 0, 0, 0},
     {{1, 0, 99, {99, 54, 42, 50}, {99, 60, 0, 0}, 7, 3, 4}, {4, 0, 64, TICK, 7, 6, 4},
      {4, 0, 74, {99, 64, 50, 55}, {99, 40, 0, 0}, 7, 3, 4}, {10, 0, 54, TICK, 7, 5, 4},
      {1, 0, 80, {99, 56, 44, 50}, {99, 50, 0, 0}, 9, 3, 4}, {3, 0, 58, TICK, 7, 5, 4}}},
    {{"VIBES", "HARD VIBES", "WIDE VIBES", "DREAMVIBES"}, 23, 1, 24, {32, 0, 6, 2},
     {{1, 0, 95, LONG, 7, 2, 2}, {1, 0, 90, LONG, 8, 2, 2}, {4, 0, 60, STRUCK, 7, 5, 2},
      {4, 0, 72, STRUCK, 7, 2, 2}, {1, 0, 84, LONG, 6, 2, 2}, {10, 0, 44, TICK, 7, 5, 2}}},
    {{"GLOCKEN", "ICE CHIMES", "GLOCKEN 2", "SNOWFALL"}, 21, 2, 36, {25, 0, 0, 0},
     {{1, 0, 94, LONG, 7, 2, 2}, {2, 76, 78, STRUCK, 8, 2, 2}, {5, 40, 52, TICK, 7, 4, 2},
      {1, 0, 86, LONG, 9, 2, 2}, {5, 40, 66, STRUCK, 7, 2, 2}, {8, 93, 48, TICK, 7, 4, 2}}},
    {{"SOLID BASS", "HARD BASS", "TWO BASSES", "ROUND BASS"}, 16, 6, 12, {30, 0, 0, 0},
     {{1, 0, 99, {99, 48, 30, 68}, {99, 86, 40, 0}, 7, 2, 1}, {1, 0, 80, THUMP, 7, 4, 1},
      {1, 0, 70, THUMP, 8, 4, 1}, {4, 0, 58, TICK, 7, 5, 1}, {2, 0, 64, THUMP, 7, 4, 1},
      {5, 0, 56, TICK, 7, 5, 1}}},
    {{"SLAP BASS", "POP BASS", "WIDE SLAP", "THUMB BASS"}, 17, 5, 12, {30, 0, 0, 0},
     {{1, 0, 99, {99, 50, 28, 70}, {99, 84, 0, 0}, 7, 3, 1}, {1, 0, 78, STRUCK, 7, 5, 1},
      {3, 0, 74, TICK, 7, 6, 1}, {9, 0, 70, TICK, 7, 6, 1}, {2, 0, 66, STRUCK, 7, 5, 1},
      {7, 0, 62, TICK, 7, 6, 1}}},
    {{"FRETLESS", "GROWL BASS", "CHORUSBASS", "SUB BASS"}, 1, 3, 12, {33, 40, 5, 2},
     {{1, 0, 99, {82, 40, 25, 64}, {99, 90, 60, 0}, 7, 2, 1}, {1, 0, 70, {76, 48, 30, 60}, {99, 78, 50, 0}, 7, 4, 1},
      {1, 0, 88, {82, 42, 25, 64}, {99, 88, 55, 0}, 9, 2, 1}, {1, 0, 60, THUMP, 7, 3, 1},
      {2, 0, 48, THUMP, 7, 3, 1}, {1, 0, 46, THUMP, 7, 3, 1}}},
    {{"RAVE BASS", "ACID METAL", "RAVE WIDE", "UNDERWATER"}, 4, 7, 12, {30, 0, 0, 0},
     {{1, 0, 98, HELD, 7, 1, 1}, {1, 0, 82, {99, 42, 28, 60}, {99, 74, 50, 0}, 7, 4, 1},
      {2, 0, 66, {99, 46, 30, 60}, {99, 66, 40, 0}, 7, 4, 1}, {1, 0, 92, HELD, 10, 1, 1},
      {1, 0, 78, {99, 40, 28, 60}, {99, 74, 50, 0}, 7, 4, 1}, {3, 0, 60, THUMP, 7, 4, 1}}},
    {{"BRASS", "FANFARE", "BRASS SECT", "MELLOW HRN"}, 22, 6, 24, {36, 50, 4, 2},
     {{1, 0, 95, BLOWN, 7, 1, 1}, {1, 0, 76, {60, 46, 36, 60}, {99, 86, 82, 0}, 7, 4, 1},
      {1, 0, 92, BLOWN, 9, 1, 1}, {1, 0, 92, BLOWN, 5, 1, 1}, {1, 0, 86, BLOWN, 7, 1, 1},
      {1, 0, 76, {56, 44, 36, 60}, {99, 86, 82, 0}, 7, 4, 1}}},
    {{"TRUMPET", "PICCOLO TR", "TWO TRUMPT", "MUTE HORN"}, 18, 5, 24, {37, 60, 8, 3},
     {{1, 0, 99, {72, 60, 45, 70}, {99, 92, 90, 0}, 7, 1, 1}, {1, 0, 80, {66, 50, 40, 66}, {99, 86, 84, 0}, 7, 4, 1},
      {1, 0, 74, {62, 50, 40, 66}, {99, 84, 80, 0}, 8, 4, 1}, {2, 0, 62, BLOWN, 7, 3, 1},
      {4, 0, 46, TICK, 7, 3, 1}, {1, 0, 42, TICK, 7, 3, 1}}},
    {{"SYNTH LEAD", "RAZOR LEAD", "FAT LEAD", "ROUND LEAD"}, 5, 7, 24, {38, 35, 9, 3},
     {{1, 0, 95, HELD, 7, 1, 1}, {1, 0, 78, HELD, 7, 3, 1}, {1, 0, 92, HELD, 10, 1, 1},
      {2, 0, 72, HELD, 7, 3, 1}, {1, 0, 90, HELD, 4, 1, 1}, {1, 0, 79, HELD, 7, 3, 1}}},
    {{"SQUARE LD", "HOLLOW LD", "SQUARES", "CLARINET"}, 5, 2, 24, {36, 40, 7, 3},
     {{1, 0, 96, BLOWN, 7, 1, 1}, {2, 0, 78, BLOWN, 7, 2, 1}, {1, 0, 88, BLOWN, 9, 1, 1},
      {2, 0, 74, BLOWN, 7, 2, 1}, {3, 0, 66, BLOWN, 7, 1, 1}, {2, 0, 58, BLOWN, 7, 2, 1}}},
    {{"FLUTE", "PAN FLUTE", "TWO FLUTES", "OCARINA"}, 16, 6, 36, {38, 45, 8, 3},
     {{1, 0, 97, {62, 60, 45, 62}, {99, 94, 92, 0}, 7, 1, 1}, {1, 0, 52, BLOWN, 7, 3, 1},
      {2, 0, 42, BLOWN, 7, 2, 1}, {5, 0, 40, TICK, 7, 3, 1}, {9, 30, 38, TICK, 7, 3, 1},
      {14, 70, 72, TICK, 7, 2, 1}}},
    {{"STRINGS", "BRIGHT STR", "BIG STRING", "SOFT STR"}, 2, 6, 24, {32, 20, 7, 2},
     {{1, 0, 94, SLOW, 5, 1, 1}, {1, 0, 74, SLOW, 7, 2, 1}, {1, 0, 94, SLOW, 10, 1, 1},
      {1, 0, 72, SLOW, 7, 2, 1}, {2, 0, 64, SLOW, 9, 2, 1}, {3, 0, 52, SLOW, 7, 2, 1}}},
    {{"GLASS PAD", "SHIMMER", "WIDE GLASS", "FOG"}, 21, 2, 24, {22, 0, 8, 2},
     {{1, 0, 92, SWELL, 5, 1, 1}, {1, 0, 90, SWELL, 10, 1, 1}, {2, 0, 62, SLOW, 7, 2, 1},
      {2, 0, 80, SWELL, 8, 1, 1}, {4, 0, 66, SWELL, 6, 1, 1}, {3, 0, 58, LONG, 7, 2, 1}}},
    {{"CHOIR FM", "AIR CHOIR", "BIG CHOIR", "MONKS"}, 5, 1, 24, {30, 20, 9, 2},
     {{1, 0, 93, SLOW, 5, 1, 1}, {1, 0, 60, SLOW, 7, 1, 1}, {1, 0, 91, SLOW, 9, 1, 1},
      {5, 0, 48, SLOW, 8, 1, 1}, {2, 0, 76, SLOW, 7, 1, 1}, {7, 0, 42, SLOW, 7, 1, 1}}},
    {{"SPACE PAD", "METAL SKY", "WIDE SPACE", "DEEP SPACE"}, 14, 4, 24, {14, 0, 14, 3},
     {{1, 0, 94, SWELL, 6, 1, 1}, {1, 1, 66, SWELL, 7, 1, 1}, {1, 0, 92, SWELL, 9, 1, 1},
      {3, 1, 60, SWELL, 7, 1, 1}, {5, 3, 50, SLOW, 7, 1, 1}, {7, 2, 48, SWELL, 7, 1, 1}}},
    {{"ORGAN", "ROCK ORGAN", "ROTARY", "CHAPEL"}, 32, 4, 24, {40, 0, 5, 2},
     {{1, 0, 90, HELD, 7, 0, 0}, {2, 0, 86, HELD, 8, 0, 0}, {3, 0, 80, HELD, 6, 0, 0},
      {4, 0, 74, HELD, 7, 0, 0}, {0, 0, 88, HELD, 7, 0, 0}, {8, 0, 64, {99, 60, 40, 70}, {99, 60, 0, 0}, 7, 0, 0}}},
    {{"PIPE ORGAN", "FULL PIPES", "TWO PIPES", "SMALL PIPE"}, 31, 5, 24, {20, 0, 0, 0},
     {{1, 0, 90, BLOWN, 7, 0, 0}, {2, 0, 84, BLOWN, 9, 0, 0}, {4, 0, 74, BLOWN, 6, 0, 0},
      {0, 0, 88, BLOWN, 8, 0, 0}, {6, 0, 62, BLOWN, 7, 0, 0}, {1, 0, 70, BLOWN, 7, 0, 0}}},
    {{"ACCORDION", "MUSETTE", "WIDE ACCRD", "HARMONICA"}, 5, 6, 24, {38, 0, 6, 2},
     {{1, 0, 92, BLOWN, 4, 1, 0}, {2, 0, 78, BLOWN, 7, 1, 0}, {1, 0, 92, BLOWN, 11, 1, 0},
      {3, 0, 72, BLOWN, 7, 1, 0}, {2, 0, 80, BLOWN, 7, 1, 0}, {1, 0, 70, BLOWN, 7, 1, 0}}},
    {{"GUITAR", "STEEL STR", "TWELVE STR", "NYLON"}, 8, 6, 24, {30, 0, 0, 0},
     {{1, 0, 97, {97, 42, 28, 58}, {99, 75, 0, 0}, 7, 2, 3}, {3, 0, 70, STRUCK, 7, 5, 3},
      {1, 0, 88, {97, 44, 28, 58}, {99, 72, 0, 0}, 9, 2, 3}, {1, 0, 76, STRUCK, 7, 5, 3},
      {2, 0, 62, TICK, 7, 4, 3}, {6, 0, 56, TICK, 7, 5, 3}}},
    {{"SITAR", "HOT SITAR", "TWO SITARS", "KOTO FM"}, 5, 7, 24, {34, 0, 4, 1},
     {{1, 0, 95, {95, 34, 22, 48}, {99, 78, 0, 0}, 7, 2, 2}, {1, 0, 82, {80, 30, 22, 48}, {90, 80, 0, 0}, 7, 4, 2},
      {1, 0, 86, {95, 34, 22, 48}, {99, 76, 0, 0}, 9, 2, 2}, {5, 0, 74, LONG, 7, 4, 2},
      {3, 0, 68, LONG, 7, 2, 2}, {1, 0, 78, LONG, 7, 4, 2}}},
    {{"STEEL DRUM", "OIL BARREL", "TWO PANS", "SOFT PAN"}, 15, 4, 24, {38, 0, 5, 2},
     {{1, 0, 97, {97, 48, 34, 48}, {99, 70, 0, 0}, 7, 3, 2}, {1, 72, 68, STRUCK, 7, 5, 2},
      {2, 0, 86, {90, 50, 36, 48}, {99, 60, 0, 0}, 8, 3, 2}, {1, 1, 66, STRUCK, 7, 5, 2},
      {2, 0, 52, TICK, 7, 4, 2}, {3, 0, 50, TICK, 7, 4, 2}}},
    {{"GAMELAN", "GONGS", "GAMELAN 2", "TEMPLE"}, 7, 5, 24, {18, 0, 0, 0},
     {{1, 0, 95, LONG, 7, 2, 2}, {1, 73, 78, LONG, 7, 4, 2}, {1, 38, 88, LONG, 9, 2, 2},
      {2, 91, 70, LONG, 7, 4, 2}, {4, 17, 64, STRUCK, 7, 4, 2}, {0, 72, 70, LONG, 7, 4, 2}}},
    {{"ROBOT", "BROKEN BOT", "TWO ROBOTS", "DROID"}, 18, 7, 24, {60, 0, 40, 4},
     {{1, 0, 97, HELD, 7, 1, 1}, {1, 50, 76, HELD, 7, 2, 1}, {0, 30, 80, HELD, 7, 2, 1},
      {2, 70, 72, THUMP, 7, 3, 1}, {3, 33, 66, THUMP, 7, 3, 1}, {7, 11, 60, THUMP, 7, 3, 1}}},
    {{"LASER ZAP", "ALARM", "TWO LASERS", "UFO"}, 6, 6, 24, {70, 0, 75, 6},
     {{1, 0, 96, HELD, 7, 1, 1}, {1, 0, 80, THUMP, 7, 3, 1}, {2, 0, 90, HELD, 9, 1, 1},
      {3, 0, 78, THUMP, 7, 3, 1}, {1, 0, 88, HELD, 5, 1, 1}, {5, 0, 74, THUMP, 7, 3, 1}}},
};
#undef PIANO
#undef STRUCK
#undef TICK
#undef HELD
#undef BLOWN
#undef SLOW
#undef SWELL
#undef LONG
#undef THUMP
static_assert(sizeof(kSounds) / sizeof(kSounds[0]) * 4u == kFmFactory, "four of each");

FmPatch make_factory(int number) {
    const Sound& sound = kSounds[static_cast<std::size_t>(number / 4)];
    const int kind = number % 4; // plain, brighter, wide, soft
    FmPatch patch;
    const FmAlgorithm& algorithm = fm_algorithm(sound.algorithm - 1);
    for (int each = 0; each < kFmOperators; ++each) {
        const Part& part = sound.parts[each];
        const bool heard = (algorithm.heard >> each & 1) != 0;
        for (int i = 0; i < 4; ++i) {
            // The soft ones come and go slowly.
            const int slower = kind == 3 && heard && (i == 0 || i == 3) ? (i == 0 ? std::min(part.rates[0] / 4, std::max(part.rates[0] - 44, 0)) : 8) : 0;
            patch.set(each + 1, kRate1 + i, part.rates[i] - slower);
            patch.set(each + 1, kLevel1 + i, part.levels[i]);
        }
        const int more = heard ? 0 : kind == 1 ? 9 : kind == 3 ? -11 : 0;
        patch.set(each + 1, kOutput, part.output + more);
        patch.set(each + 1, kCoarse, part.coarse);
        patch.set(each + 1, kFine, part.fine);
        patch.set(each + 1, kDetune, kind == 2 ? (each % 2 == 0 ? 1 : 13) : part.detune);
        patch.set(each + 1, kVelocity, part.velocity);
        patch.set(each + 1, kRateScale, part.rate_scale);
        patch.set(each + 1, kBreakPoint, 39);
        if (!heard) { // less bright high up
            patch.set(each + 1, kRightDepth, 14);
        }
    }
    const auto put = [&](int place, int value) {
        patch.values[static_cast<std::size_t>(place)] = static_cast<std::uint8_t>(value);
    };
    put(kAlgorithm, sound.algorithm - 1);
    put(kFmFeedback, std::min(sound.feedback + (kind == 1 ? 1 : 0), 7));
    put(kLfoSpeed, sound.lfo[0]);
    put(kLfoDelay, sound.lfo[1]);
    put(kLfoPitch, sound.lfo[2]);
    put(kPitchSense, sound.lfo[3]);
    put(kTranspose, sound.transpose);
    patch.set_name(sound.names[kind]);
    return patch;
}

} // namespace

FmPatch::FmPatch() {
    for (int number = 1; number <= kFmOperators; ++number) {
        for (int i = 0; i < 4; ++i) {
            set(number, kRate1 + i, 99);
            set(number, kLevel1 + i, i == 3 ? 0 : 99);
        }
        set(number, kDetune, 7);
        set(number, kCoarse, 1);
        set(number, kBreakPoint, 39);
        set(number, kOutput, number == 1 ? 99 : 0);
    }
    for (std::size_t i = 0; i < 4u; ++i) {
        values[kPitchRate1 + i] = 99;
        values[kPitchLevel1 + i] = 50;
    }
    values[kLfoSpeed] = 35;
    values[kLfoWave] = 0;
    values[kPitchSense] = 3;
    values[kTranspose] = 24;
    values[kKeySync] = 1;
    set_name("INIT");
}

void FmPatch::set(int number, int value, int to) {
    const int at = place(number, value);
    values[static_cast<std::size_t>(at)] = static_cast<std::uint8_t>(std::clamp(to, 0, fm_most(at)));
}

std::string FmPatch::name() const {
    std::string text(letters.begin(), letters.end());
    text.erase(text.find_last_not_of(' ') + 1u);
    return text.empty() ? "NO NAME" : text;
}

void FmPatch::set_name(const std::string& text) {
    for (std::size_t i = 0; i < letters.size(); ++i) {
        const char c = i < text.size() ? text[i] : ' ';
        letters[i] = c >= ' ' && c < 127 ? c : '_';
    }
}

int fm_most(int value_place) {
    if (value_place < kPitchRate1) {
        switch (value_place % kOperatorValues) {
        case kLeftCurve: case kRightCurve: case kAmpMod: return 3;
        case kRateScale: case kVelocity: return 7;
        case kFixed: return 1;
        case kCoarse: return 31;
        case kDetune: return 14;
        default: return 99;
        }
    }
    switch (value_place) {
    case kAlgorithm: return kFmAlgorithms - 1;
    case kFmFeedback: case kPitchSense: return 7;
    case kKeySync: case kLfoSync: return 1;
    case kLfoWave: return 5;
    case kTranspose: return 48;
    default: return 99;
    }
}

const char* fm_operator_value_name(int value) {
    constexpr const char* kNames[kOperatorValues] = {
        "R 1", "R 2", "R 3", "R 4", "LEV 1", "LEV 2", "LEV 3", "LEV 4", "SPLIT",
        "LOW", "HIGH", "LOW IS", "HIGH IS", "KEYS", "SHAKE", "TOUCH",
        "OUTPUT", "MODE", "RATIO", "FINE", "DETUNE"};
    return kNames[std::clamp(value, 0, kOperatorValues - 1)];
}

const FmAlgorithm& fm_algorithm(int number) { return kTable[std::clamp(number, 0, kFmAlgorithms - 1)]; }

const FmPatch& fm_factory(int number) {
    static const std::vector<FmPatch> kAll = [] {
        std::vector<FmPatch> all;
        for (int i = 0; i < kFmFactory; ++i) {
            all.push_back(make_factory(i));
        }
        return all;
    }();
    return kAll[static_cast<std::size_t>(std::clamp(number, 0, kFmFactory - 1))];
}

FmPatch fm_from_chip(const recca::FmTone& tone, const std::string& name, int& bright) {
    FmPatch patch;
    patch.set_name(name);
    const bool two = tone.algorithm >= 8u; // parts
    patch.values[kAlgorithm] = static_cast<std::uint8_t>(kSysexAlgorithms + (tone.algorithm == 8u ? 4 : tone.algorithm == 9u ? 7 : tone.algorithm));
    patch.values[kFmFeedback] = std::min<std::uint8_t>(tone.feedback, 7u);
    patch.values[kKeySync] = 1;
    patch.values[kTranspose] = 24;
    patch.values[kLfoPitch] = patch.values[kLfoAmp] = 0;
    for (int stage = 0; stage < 4; ++stage) {
        patch.values[static_cast<std::size_t>(kPitchRate1 + stage)] = 99;
        patch.values[static_cast<std::size_t>(kPitchLevel1 + stage)] = 50;
    }
    // The number of a rate that falls so many dB in a second
    const auto rate_of = [](double decibels) {
        const double wanted = decibels * 256.0 / 6.0206 * 65536.0 / 44100.0;
        int best = 0;
        double least = 1e9;
        for (int rate = 0; rate < 64; ++rate) {
            const double is = (4.0 + (rate & 3)) * static_cast<double>(1u << (2u + (static_cast<unsigned>(rate) >> 2u)));
            const double apart = std::fabs(std::log(is / std::max(wanted, 1e-6)));
            if (apart < least) {
                least = apart;
                best = rate;
            }
        }
        return std::min((best * 64 + 40) / 41, 99);
    };
    const FmAlgorithm& algorithm = fm_algorithm(patch.values[kAlgorithm]);
    constexpr int kFurther = 8; // 6 dB
    bright = 0;
    for (int number = 1; number <= 4; ++number) {
        if ((algorithm.heard >> (number - 1) & 1) == 0 && !(two && number <= 2)) {
            bright = std::max(bright, kFurther - tone.parts[static_cast<std::size_t>(4 - number)].softer);
        }
    }
    for (int number = 1; number <= kFmOperators; ++number) {
        const int part = number <= 4 ? 4 - number : -1; // of the chip
        for (int value : {kLeftDepth, kRightDepth, kRateScale, kAmpMod, kVelocity, kFixed, kFine}) {
            patch.set(number, value, 0);
        }
        if (part < 0 || (two && part >= 2)) {
            patch.set(number, kOutput, 0);
            continue;
        }
        const recca::FmTone::Part& from = tone.parts[static_cast<std::size_t>(part)];
        const bool heard = (algorithm.heard >> (number - 1) & 1) != 0;
        patch.set(number, kOutput, std::clamp(99 + (heard ? 0 : kFurther - bright) - from.softer, 0, 99));
        patch.set(number, kCoarse, from.times);
        patch.set(number, kDetune, 7 + from.detune);
        const double attack = recca::FmTone::decibels(from.attack);
        patch.set(number, kRate1, attack <= 0.0 ? 0 : attack > 9000.0 ? 99 : rate_of(4.375 * 6.0206 / 256.0 * attack));
        const int sustain = from.decay == 0u ? 99 : from.sustain >= 90u ? 0 : 99 - from.sustain * 4 / 3;
        patch.set(number, kRate2, from.decay == 0u ? 99 : rate_of(recca::FmTone::decibels(from.decay)));
        patch.set(number, kRate3, from.later == 0u ? 99 : rate_of(recca::FmTone::decibels(from.later)));
        patch.set(number, kRate4, rate_of(recca::FmTone::decibels(from.release)));
        patch.set(number, kLevel1, 99);
        patch.set(number, kLevel2, sustain);
        patch.set(number, kLevel3, from.later == 0u ? sustain : 0);
        patch.set(number, kLevel4, 0);
    }
    return patch;
}

FmPatch fm_random(std::uint32_t seed) {
    Noise noise{seed * 2654435761u | 1u};
    for (int i = 0; i < 8; ++i) {
        (void)noise.next();
    }
    const auto pick = [&](int count) {
        return std::clamp(static_cast<int>((0.5f + 0.5f * noise.next()) * static_cast<float>(count)), 0, count - 1);
    };
    // Envelopes from one that works, the rest by chance: so it is always music.
    FmPatch patch = fm_factory(pick(kFmFactory));
    const FmPatch other = fm_factory(pick(kFmFactory));
    patch.values[kAlgorithm] = static_cast<std::uint8_t>(pick(kSysexAlgorithms));
    patch.values[kFmFeedback] = static_cast<std::uint8_t>(pick(8));
    const FmAlgorithm& algorithm = fm_algorithm(patch.values[kAlgorithm]);
    for (int number = 1; number <= kFmOperators; ++number) {
        const bool heard = (algorithm.heard >> (number - 1) & 1) != 0;
        if (!heard && pick(2) == 0) {
            for (int value = kRate1; value <= kLevel4; ++value) {
                patch.set(number, value, other.get(number, value));
            }
        }
        patch.set(number, kCoarse, heard ? (pick(4) == 0 ? 2 : 1) : pick(3) == 0 ? pick(15) : 1 + pick(4));
        patch.set(number, kFine, !heard && pick(4) == 0 ? pick(100) : 0);
        patch.set(number, kDetune, 4 + pick(7));
        patch.set(number, kOutput, heard ? 88 + pick(12) : 45 + pick(42));
    }
    patch.set_name("RND " + std::to_string(seed % 10000u));
    return patch;
}

FmPatch fm_mutate(const FmPatch& from, std::uint32_t seed) {
    Noise noise{seed * 2654435761u | 1u};
    FmPatch patch = from;
    const FmAlgorithm& algorithm = fm_algorithm(patch.values[kAlgorithm]);
    for (int number = 1; number <= kFmOperators; ++number) {
        const bool heard = (algorithm.heard >> (number - 1) & 1) != 0;
        const auto move = [&](int value, float reach) {
            patch.set(number, value, patch.get(number, value) + static_cast<int>(std::lround(noise.next() * reach)));
        };
        if (!heard) {
            move(kOutput, 9.0f);
            if (noise.next() > 0.55f) {
                move(kCoarse, 2.0f);
            }
        }
        move(kDetune, 2.0f);
        for (int value = kRate1; value <= kRate4; ++value) {
            move(value, 6.0f);
        }
    }
    patch.set_name(from.name().substr(0, 8) + "*");
    return patch;
}

// --- Files --------------------------------------------------------------------------------

namespace {

FmPatch from_plain(const std::uint8_t* data) {
    FmPatch patch;
    for (int i = 0; i < kFmValues; ++i) {
        patch.values[static_cast<std::size_t>(i)] =
            static_cast<std::uint8_t>(std::min<int>(data[i] & 0x7F, fm_most(i)));
    }
    std::string name;
    for (std::size_t i = 0; i < kFmName; ++i) {
        name += static_cast<char>(data[kFmValues + static_cast<int>(i)] & 0x7F);
    }
    patch.set_name(name);
    return patch;
}

FmPatch from_packed(const std::uint8_t* data) {
    std::array<std::uint8_t, kVoiceBytes> plain{};
    for (std::size_t each = 0; each < kFmOperators; ++each) {
        const std::uint8_t* const from = data + 17u * each;
        std::uint8_t* const to = plain.data() + static_cast<std::size_t>(kOperatorValues) * each;
        std::copy(from, from + 11, to);
        to[kLeftCurve] = from[11] & 3u;
        to[kRightCurve] = (from[11] >> 2u) & 3u;
        to[kRateScale] = from[12] & 7u;
        to[kDetune] = (from[12] >> 3u) & 15u;
        to[kAmpMod] = from[13] & 3u;
        to[kVelocity] = (from[13] >> 2u) & 7u;
        to[kOutput] = from[14];
        to[kFixed] = from[15] & 1u;
        to[kCoarse] = (from[15] >> 1u) & 31u;
        to[kFine] = from[16];
    }
    std::copy(data + 102, data + 110, plain.begin() + kPitchRate1);
    plain[kAlgorithm] = data[110] & 31u;
    plain[kFmFeedback] = data[111] & 7u;
    plain[kKeySync] = (data[111] >> 3u) & 1u;
    std::copy(data + 112, data + 116, plain.begin() + kLfoSpeed);
    plain[kLfoSync] = data[116] & 1u;
    plain[kLfoWave] = (data[116] >> 1u) & 7u;
    plain[kPitchSense] = (data[116] >> 4u) & 7u;
    plain[kTranspose] = data[117];
    std::copy(data + 118, data + 128, plain.begin() + kFmValues);
    return from_plain(plain.data());
}

} // namespace

std::vector<FmPatch> read_sysex(const std::vector<std::uint8_t>& data) {
    std::vector<FmPatch> patches;
    const auto bank = [&](std::size_t at) {
        for (std::size_t i = 0; i < 32u; ++i) {
            patches.push_back(from_packed(data.data() + at + i * kPackedBytes));
        }
    };
    if (data.size() == kBankBytes) {
        bank(0u);
        return patches;
    }
    constexpr std::size_t kMost = 4096; // patches from one file
    for (std::size_t at = 0; at + 6u <= data.size() && patches.size() < kMost;) {
        if (data[at] != 0xF0u || data[at + 1u] != 0x43u || (data[at + 2u] & 0xF0u) != 0u) {
            ++at;
            continue;
        }
        if (data[at + 3u] == 9u && at + 6u + kBankBytes <= data.size()) {
            bank(at + 6u);
            at += 6u + kBankBytes;
        } else if (data[at + 3u] == 0u && at + 6u + kVoiceBytes <= data.size()) {
            patches.push_back(from_plain(data.data() + at + 6u));
            at += 6u + kVoiceBytes;
        } else {
            ++at;
        }
    }
    return patches;
}

std::vector<std::uint8_t> write_sysex(const FmPatch& patch) {
    std::vector<std::uint8_t> data{0xF0, 0x43, 0x00, 0x00, 0x01, 0x1B};
    data.insert(data.end(), patch.values.begin(), patch.values.end());
    std::uint8_t& algorithm = data[6u + kAlgorithm];
    if (algorithm >= kSysexAlgorithms) { // the nearest one that a DX7 has
        constexpr std::uint8_t kNear[8] = {0, 0, 6, 6, 4, 21, 28, 31};
        algorithm = kNear[(algorithm - kSysexAlgorithms) & 7];
    }
    for (const char c : patch.letters) {
        data.push_back(static_cast<std::uint8_t>(c));
    }
    unsigned sum = 0;
    for (std::size_t i = 6; i < data.size(); ++i) {
        sum += data[i];
    }
    data.push_back(static_cast<std::uint8_t>((128u - (sum & 127u)) & 127u));
    data.push_back(0xF7);
    return data;
}

std::string fm_to_hex(const FmPatch& patch) {
    constexpr char kDigits[] = "0123456789abcdef";
    std::string text;
    const auto add = [&](unsigned value) {
        text += kDigits[value >> 4u & 15u];
        text += kDigits[value & 15u];
    };
    for (const std::uint8_t value : patch.values) {
        add(value);
    }
    for (const char c : patch.letters) {
        add(static_cast<unsigned char>(c));
    }
    return text;
}

bool fm_from_hex(const std::string& text, FmPatch& patch) {
    if (text.size() != 2u * kVoiceBytes) {
        return false;
    }
    std::array<std::uint8_t, kVoiceBytes> data{};
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (digit < 0) {
            return false;
        }
        data[i / 2u] = static_cast<std::uint8_t>(data[i / 2u] * 16 + digit);
    }
    patch = from_plain(data.data());
    return true;
}

} // namespace chipisizer::synth
