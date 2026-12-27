#include "audio/beat_maker.hpp"

#include "audio/formula.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <set>

namespace recca {
namespace {

// Numbers by chance that are the same on every computer
class Dice {
public:
    explicit Dice(std::uint32_t seed) : state_(seed * 2654435761u + 0x9E3779B9u) {
        (void)next();
        (void)next();
    }
    std::uint32_t next() {
        state_ ^= state_ << 13u;
        state_ ^= state_ >> 17u;
        state_ ^= state_ << 5u;
        state_ = state_ == 0u ? 1u : state_;
        return state_;
    }
    int from(int first, int last) { return first + static_cast<int>((next() >> 4u) % static_cast<std::uint32_t>(last - first + 1)); }
    bool chance(int percent) { return from(1, 100) <= percent; }
    template <typename List>
    auto of(const List& list) { return list[static_cast<std::size_t>(from(0, static_cast<int>(std::size(list)) - 1))]; }

private:
    std::uint32_t state_;
};

std::string text(int number) { return std::to_string(number); }

std::string hex(int number) {
    char digits[16];
    std::snprintf(digits, sizeof(digits), "0x%04X", static_cast<unsigned>(number));
    return digits;
}

// Puts values where the text has $
template <typename... Values>
std::string fill(const std::string& pattern, const Values&... values) {
    const std::string all[] = {std::string(values)...};
    std::string result;
    std::size_t next = 0;
    for (const char c : pattern) {
        if (c == '$' && next < std::size(all)) {
            result += all[next++];
        } else {
            result += c;
        }
    }
    return result;
}

constexpr int kMinor[] = {0, 2, 3, 5, 7, 8, 10};
constexpr int kMajor[] = {0, 2, 4, 5, 7, 9, 11};
constexpr int kDorian[] = {0, 2, 3, 5, 7, 9, 10};
constexpr int kBlues[] = {0, 3, 5, 7, 10};

struct Scale {
    std::vector<int> notes;
    int at(int degree) const {
        const int count = static_cast<int>(notes.size());
        const int octave = degree >= 0 ? degree / count : -((count - 1 - degree) / count);
        return 12 * octave + notes[static_cast<std::size_t>(degree - octave * count)];
    }
};

Scale any_scale(Dice& dice) {
    switch (dice.from(0, 3)) {
    case 0: return {{std::begin(kMajor), std::end(kMajor)}};
    case 1: return {{std::begin(kDorian), std::end(kDorian)}};
    case 2: return {{std::begin(kBlues), std::end(kBlues)}};
    default: return {{std::begin(kMinor), std::end(kMinor)}};
    }
}

std::string list_of(const std::vector<int>& numbers) {
    std::string result = "[";
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        result += (i == 0u ? "" : ",") + text(numbers[i]);
    }
    return result + "]";
}

// A tune that goes in small steps and says its first half again
std::vector<int> tune(Dice& dice, const Scale& scale, int count, int lowest, int highest) {
    std::vector<int> notes;
    int degree = dice.from(0, 4);
    for (int i = 0; i < count; ++i) {
        const bool again = i >= count / 2 && i < count - 2;
        if (again) {
            notes.push_back(notes[static_cast<std::size_t>(i - count / 2)]);
            continue;
        }
        notes.push_back(scale.at(degree));
        degree = std::clamp(degree + dice.of(std::array<int, 9>{-3, -2, -1, -1, 0, 1, 1, 2, 4}), lowest, highest);
    }
    return notes;
}

int hat_bits(Dice& dice) { return dice.of(std::array<int, 6>{0x4444, 0x5555, 0xFFFF, 0xDDDD, 0x7777, 0xD5D5}); }

// Any formula at all, from t, shifts and signs
std::string wild(Dice& dice, int depth) {
    if (depth == 0 || dice.chance(18)) {
        switch (dice.from(0, 4)) {
        case 0: return "t";
        case 1: return "t*" + text(dice.from(2, 9));
        case 2: return "(t>>" + text(dice.from(3, 13)) + ")";
        case 3: return "(t>>" + text(dice.from(8, 13)) + "&" + text(dice.of(std::array<int, 6>{3, 5, 6, 7, 15, 31})) + ")";
        default: return "(t&t>>" + text(dice.from(4, 12)) + ")";
        }
    }
    static constexpr const char* kSigns[] = {"*", "&", "|", "^", "+", "-", "&", "|", "*", "%"};
    const std::string sign = dice.of(kSigns);
    const std::string right = wild(dice, depth - 1);
    return "(" + wild(dice, depth - 1) + sign + (sign == "%" ? "(1+(" + right + "&255))" : right) + ")";
}

// --- Whole beats ------------------------------------------------------------------

// x is a hit, the first step is the lowest bit.
constexpr int bits(const char* steps) {
    int result = 0;
    for (int i = 0; steps[i] != '\0'; ++i) {
        result |= steps[i] != '-' ? 1 << i : 0;
    }
    return result;
}

constexpr int kRest = 99;
constexpr int kNote = 40; // all below it are notes, so a rest that is turned a little is still one

enum class Drone { kSaw, kSquare, kSub, kTriangle, kAcid };           // of the bass
enum class Keys { kNone, kStabs, kSoft, kPad, kArpeggio };            // chords
enum class Lead { kNone, kPulse, kSaw, kBell };

struct Style {
    int tempo;
    double swing; // of two steps, how much the first one has
    std::vector<int> kick, snare, ghost, hat, open;
    double kick_low, kick_drop, kick_long; // Hz, Hz more at first, how fast it dies
    double snare_tone, snare_long;
    std::vector<std::vector<int>> bass;    // half tones over the root of the chord, or kRest
    Drone drone;
    Keys keys;
    Lead lead;
    std::vector<int> stabs; // when the chords sound
    double duck;            // how much the kick pushes the rest away
    double dirt;
    bool crackle;
    bool quick; // the chords change with each bar and not each second one
};

Style style_of(BeatKind kind, Dice& dice) {
    constexpr int R = kRest;
    const auto any = [&dice](std::initializer_list<int> list) { return dice.of(std::vector<int>(list)); };
    switch (kind) {
    case BeatKind::kHouse:
        return {dice.from(119, 127), dice.of(std::array<double, 3>{0.5, 0.54, 0.57}),
                {bits("x---x---x---x---")}, {bits("----x-------x---")}, {0, bits("-------x--------"), bits("--------------x-")},
                {bits("x-xxx-xxx-xxx-xx"), bits("xxxxxxxxxxxxxxxx"), bits("-x-x-x-x-x-x-x-x")}, {bits("--x---x---x---x-")},
                50, 190, 6.5, 180, 17,
                {{R, R, 0, R, R, R, 0, R, R, R, 0, R, R, 0, 12, R}, {0, R, R, 0, R, R, 12, R, R, 0, R, R, 10, R, 12, R}, {R, R, 0, 0, R, R, 0, 12, R, R, 0, 0, R, R, 7, 10},
                 {0, R, 0, R, R, 0, R, R, 7, R, R, 7, R, R, 10, R}},
                dice.chance(60) ? Drone::kSaw : Drone::kSquare, Keys::kStabs, dice.chance(45) ? Lead::kBell : Lead::kNone,
                {bits("---x--x-----x---"), bits("x--x--x---x--x--"), bits("--x---x---x---x-"), bits("---x------x--x--")}, 0.7, 1.2, false, dice.chance(50)};
    case BeatKind::kAcid:
        return {dice.from(126, 138), 0.5, {bits("x---x---x---x---")}, {bits("----x-------x---"), 0}, {0, bits("---------------x")},
                {bits("x-x-x-x-x-x-x-x-"), bits("xxxxxxxxxxxxxxxx")}, {bits("--x---x---x---x-")}, 47, 220, 7.0, 200, 20,
                {}, Drone::kAcid, dice.chance(35) ? Keys::kStabs : Keys::kNone, Lead::kNone, {bits("x-----------x---"), bits("------x---------")}, 0.45, 1.6, false, false};
    case BeatKind::kBreaks:
        return {dice.from(104, 138), dice.of(std::array<double, 3>{0.5, 0.53, 0.56}),
                {bits("x-----x---x-----"), bits("x-x-------x-----"), bits("x--x------x--x--"), bits("x-----x--xx-----"), bits("x-x---x---x-----")},
                {bits("----x-------x---")}, {bits("-------x-x------"), bits("--x----x-x-----x"), bits("-------x-------x"), bits("---------x----x-")},
                {bits("x-x-x-x-x-x-x-x-"), bits("x-xxx-x-x-xxx-x-")}, {bits("--------------x-"), bits("------x---------"), 0}, 52, 160, 9.0, 190, 15,
                {{0, R, R, 0, R, R, 3, R, 0, R, R, R, 10, R, 12, R}, {0, 0, R, R, R, R, 0, R, R, R, 3, R, 5, R, 3, R}, {0, R, 12, R, R, 0, R, 10, R, R, 0, R, R, 7, 5, 3},
                 {0, R, R, R, R, R, 0, 3, R, 5, R, R, 6, R, 5, 3}},
                dice.chance(65) ? Drone::kSaw : Drone::kSquare, dice.chance(60) ? Keys::kStabs : Keys::kArpeggio, dice.chance(35) ? Lead::kPulse : Lead::kNone,
                {bits("x---------------"), bits("---x--x---------"), bits("x-----x---------")}, 0.35, 1.9, false, false};
    case BeatKind::kJungle:
        return {dice.from(158, 174), 0.5, {bits("x-x-------xx----"), bits("x-x-------x-----"), bits("x---------x--x--")}, {bits("----x-------x---"), bits("----x---------x-")},
                {bits("-------x-x-----x"), bits("-------x-x------"), bits("--x----x-x--x--x")}, {bits("x-x-x-x-x-x-x-x-"), bits("xxx-x-xxx-xxx-x-")}, {bits("----------x-----"), 0},
                55, 150, 11.0, 210, 19,
                {{0, R, R, R, R, R, R, R, R, R, 0, R, R, R, 3, R}, {0, R, R, R, R, R, 7, R, R, R, R, R, 5, R, R, R}, {0, R, R, 0, R, R, R, R, 12, R, R, 10, R, R, R, R}},
                Drone::kSub, Keys::kPad, dice.chance(45) ? Lead::kBell : Lead::kNone, {1}, 0.3, 1.5, false, false};
    case BeatKind::kHipHop:
        return {dice.from(76, 94), dice.of(std::array<double, 4>{0.56, 0.58, 0.6, 0.62}),
                {bits("x------x--x-----"), bits("x-x----x-xx-----"), bits("x-----xx--x-----"), bits("x--x---x--x----x")}, {bits("----x-------x---")},
                {0, bits("---------------x"), bits("-------x--------")}, {bits("x-x-x-x-x-x-x-x-"), bits("x-x-x-xxx-x-x-x-")}, {bits("--------------x-"), 0}, 48, 110, 7.0, 170, 14,
                {{0, R, R, R, R, R, R, 0, R, R, 7, R, R, R, 10, R}, {0, R, R, 0, R, R, R, R, 12, R, 10, R, R, R, 7, R}, {0, R, R, R, R, R, 5, 7, R, R, 0, R, R, R, R, R}},
                Drone::kSub, Keys::kSoft, dice.chance(55) ? Lead::kBell : Lead::kNone, {bits("x-----x---------"), bits("x---------x-----"), bits("x--x------x-----")}, 0.35, 1.3, true, true};
    case BeatKind::kElectro:
        return {dice.from(116, 130), 0.5, {bits("x-----x---x-----"), bits("x--x------x-----"), bits("x-----x---x--x--")}, {bits("----x-------x---")}, {0, bits("--------------x-")},
                {bits("xxxxxxxxxxxxxxxx"), bits("x-x-x-xxx-x-x-xx")}, {bits("--x-------x-----"), 0}, 46, 90, 4.2, 200, 13,
                {{0, R, 0, 0, R, 0, R, 12, 0, R, 0, 0, R, 10, R, 12}, {0, 0, R, 0, 12, R, 0, R, 0, 0, R, 3, R, 0, 5, R}, {0, R, 12, R, 0, 0, R, 12, R, 0, 0, R, 12, R, 10, 7}},
                Drone::kSquare, Keys::kArpeggio, dice.chance(50) ? Lead::kPulse : Lead::kNone, {1}, 0.3, 1.5, false, false};
    case BeatKind::kSynthwave:
        return {dice.from(84, 116), 0.5, {bits("x---x---x---x---"), bits("x-------x-------"), bits("x-----x-x-------")}, {bits("----x-------x---")}, {0},
                {bits("x-x-x-x-x-x-x-x-"), bits("xxxxxxxxxxxxxxxx")}, {bits("--------------x-"), 0}, 50, 130, 6.5, 175, 7,
                {{0, 0, 12, 0, 0, 0, 12, 0, 0, 0, 12, 0, 0, 0, 12, 0}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {0, R, 0, 12, 0, R, 0, 12, 0, R, 0, 12, 0, R, 7, 12}},
                Drone::kSaw, Keys::kPad, Lead::kSaw, {1}, 0.55, 1.2, false, true};
    case BeatKind::kChipSong:
        return {dice.from(118, 164), 0.5, {bits("x-----x-x-------"), bits("x---x---x---x---"), bits("x-------x-x-----")}, {bits("----x-------x---")}, {0, bits("--------------xx")},
                {bits("x-x-x-x-x-x-x-x-"), bits("x-xxx-xxx-xxx-xx")}, {0}, 55, 260, 14.0, 240, 22,
                {{0, R, 0, R, 12, R, 0, R, 0, R, 0, R, 12, R, 7, R}, {0, R, R, 0, R, R, 12, R, 0, R, R, 0, 7, R, 12, R}, {0, 0, 12, 12, 0, 0, 12, 12, 0, 0, 12, 12, 7, 7, 10, 12}},
                Drone::kTriangle, Keys::kArpeggio, Lead::kPulse, {1}, 0.0, 1.1, false, true};
    default: { // drums alone, of any of them
        Style style = style_of(static_cast<BeatKind>(any({0, 2, 2, 3, 4, 5})), dice);
        style.keys = Keys::kNone;
        style.lead = Lead::kNone;
        style.drone = Drone::kSub;
        style.bass = {{0, kRest, kRest, kRest, kRest, kRest, kRest, kRest, kRest, kRest, kRest, kRest, kRest, kRest, kRest, kRest}};
        return style;
    }
    }
}

// A number without zeros that say nothing
std::string part_text(double value, int decimals = 2) {
    char digits[48];
    std::snprintf(digits, sizeof(digits), "%.*f", decimals, value);
    std::string result = digits;
    while (result.find('.') != std::string::npos && (result.back() == '0' || result.back() == '.')) {
        const bool dot = result.back() == '.';
        result.pop_back();
        if (dot) {
            break;
        }
    }
    return result.size() > 1u && result[0] == '0' && result[1] == '.' ? result.substr(1u) : result;
}

// The line of a 303: sixteenths around one note, with jumps by an octave
std::vector<int> acid_line(Dice& dice) {
    std::vector<int> line;
    constexpr std::array<int, 12> kNotes = {0, 0, 0, 0, 12, 12, 3, 7, 10, -2, 5, 1};
    for (int i = 0; i < 16; ++i) {
        line.push_back(i > 0 && dice.chance(22) ? kRest : i == 0 ? 0 : i >= 8 && dice.chance(55) ? line[static_cast<std::size_t>(i - 8)] : dice.of(kNotes));
    }
    return line;
}

// Eighths for four bars.  The first bar is an idea, the third says it again over its own chord,
// and the second and the fourth answer.
std::vector<int> lead_line(Dice& dice, const Scale& scale, const std::vector<int>& roots) {
    static constexpr const char* kRhythms[] = {"x--x--x-", "x-x-xx--", "x--xx-x-", "xx-x--x-", "x---x-x-", "x-xx-x--"};
    const std::string idea = dice.of(kRhythms);
    const std::string answer = dice.chance(50) ? "x--x----" : dice.of(kRhythms);
    std::array<int, 8> way{};
    for (int& each : way) {
        each = dice.of(std::array<int, 8>{-2, -1, -1, 0, 1, 1, 2, 3});
    }
    std::vector<int> line;
    int at = dice.of(std::array<int, 3>{2, 4, 7});
    for (int bar = 0; bar < 4; ++bar) {
        const int root = roots[static_cast<std::size_t>(bar)];
        const std::string& rhythm = bar % 2 == 0 ? idea : answer;
        for (int i = 0; i < 8; ++i) {
            if (rhythm[static_cast<std::size_t>(i)] == '-') {
                line.push_back(kRest);
                continue;
            }
            at += bar == 3 && i > 3 ? -1 : way[static_cast<std::size_t>(i + (bar % 2 == 0 ? 0 : 3)) % way.size()];
            at = at > 11 ? at - 4 : at < 0 ? at + 4 : at;
            if (i % 4 == 0) { // heavy ones are in the chord
                for (const int near : {0, 1, -1, 2, -2, 3}) {
                    const int over = ((at + near - root) % 7 + 7) % 7;
                    if (over == 0 || over == 2 || over == 4) {
                        at += near;
                        break;
                    }
                }
            }
            line.push_back(scale.at(at));
        }
    }
    return line;
}

// Everything in one formula that remembers: lists and patterns at its start, then what happens at
// each step, then the sound.  Values from -1 to 1.
BeatFile compose(const Style& style, Dice& dice) {
    constexpr int kSpeed = 22050;
    BeatFile file;
    file.settings = {kSpeed, BeatMode::kFloat};
    const Scale scale = dice.chance(70) ? Scale{{std::begin(kMinor), std::end(kMinor)}} : Scale{{std::begin(kDorian), std::end(kDorian)}};
    const int key = dice.from(-5, 4); // from A on
    static constexpr int kWays[][4] = {{0, 5, 2, 6}, {0, 3, 4, 0}, {0, 0, 5, 6}, {0, 6, 5, 6}, {0, 2, 3, 5}, {0, 5, 3, 4}, {0, 0, 3, 5}, {0, 6, 3, 5}};
    const int* const way = kWays[dice.from(0, static_cast<int>(std::size(kWays)) - 1)];
    const bool stays = style.drone == Drone::kAcid || (style.drone == Drone::kSquare && dice.chance(50));
    std::vector<int> degrees;
    std::vector<int> roots;
    std::string chords;
    const bool sevenths = style.keys == Keys::kSoft || dice.chance(50);
    for (int bar = 0; bar < 4; ++bar) {
        const int degree = stays && bar < 3 ? 0 : stays ? dice.of(std::array<int, 3>{0, 5, 6}) : way[bar];
        degrees.push_back(degree);
        const int root = scale.at(degree);
        roots.push_back((key + root + 18) % 12 - 6); // from 39 Hz on
        std::vector<int> chord;
        for (const int third : {0, 2, 4, sevenths ? 6 : 7}) { // all in one octave, so that the voices move little
            chord.push_back(((scale.at(degree + third) + 2) % 12 + 12) % 12 - 2 + key + (third == 7 ? 12 : 0));
        }
        std::sort(chord.begin(), chord.end());
        chords += (bar == 0 ? "" : ",") + list_of(chord);
    }
    const double step = kSpeed * 15.0 / style.tempo;
    const int whole = static_cast<int>(std::lround(step));
    const std::string first = style.swing == 0.5 ? "S" : "S*" + part_text(2.0 * style.swing); // the first of two steps
    const bool bass = style.drone != Drone::kSub || style.keys != Keys::kNone;
    const bool keys = style.keys != Keys::kNone;
    const bool lead = style.lead != Lead::kNone;
    const auto fall = [](const char* since, double speed) { return std::string("exp(-") + since + "*" + part_text(speed / kSpeed, 6) + ")"; };

    std::string& code = file.code;
    code = fill("t||(S=$,K=$,N=$,G=$,H=$,O=$,\n", text(whole), hex(dice.of(style.kick)), hex(dice.of(style.snare)), hex(dice.of(style.ghost)), hex(dice.of(style.hat)),
                hex(dice.of(style.open)));
    if (bass || keys) {
        code += fill("R=$,\nB=$,\n", list_of(roots), list_of(style.drone == Drone::kAcid ? acid_line(dice) : dice.of(style.bass)));
    }
    if (keys) {
        code += fill("C=[$],P=$,c=[0,0,0,0],\n", chords, hex(dice.of(style.stabs)));
    }
    if (lead) {
        code += fill("L=$,D=[],\n", list_of(lead_line(dice, scale, degrees)));
    }
    code += "I=-1,k=n=h=o=m=q=l=-9e5,v=V=A=F=T=x=y=z=X=Y=0),\n";
    // The clock.  u: how far it is in this step
    code += fill("u=t%(2*S),i=(t/(2*S)|0)*2,u<$||(u-=$,i++),\n", first, first);
    // What begins now.  w: the bar.  Kicks rest in one bar of eight, and the snare rolls in another.
    code += "i==I||(I=i,b=t-u,p=i&15,w=i>>4,\n";
    code += "(w&15)==12||K>>p&1&&(k=b),\n";
    code += "N>>p&1?(n=b,v=1):(G>>p&1||(w&7)==7&&p>11)&&(n=b,v=.35),\n";
    code += "H>>p&1&&(h=b,V=p%4?.5:.9),O>>p&1&&(o=b)";
    const std::string bar = style.quick ? "w&3" : "w>>1&3";
    if (bass || keys) {
        code += fill(",\nr=R[$],B[p]<$&&(m=b,F=$*2**((r+B[p])/12))", bar, text(kNote), part_text(55.0 / kSpeed, 6));
    }
    if (keys) {
        const char* const height = style.keys == Keys::kArpeggio ? "440" : "220";
        code += fill(",\nP>>p&1&&(q=b),c=C[$].map(e=>$*2**(e/12))", bar, part_text(std::atof(height) / kSpeed, 6));
    }
    if (lead) {
        code += fill(",\nd=L[i>>1&31],w&4&&!(i&1)&&d<$&&(l=b,T=$*2**($d/12))", text(kNote), part_text(440.0 / kSpeed, 6),
                     key == 0 ? "" : key > 0 ? text(key) + "+" : "0" + text(key) + "+");
    }
    code += "),\n";
    // The drums
    code += fill("a=t-k,K0=sin(a*$+$*(1-$))*$,\n", part_text(6.28318 * style.kick_low / kSpeed, 5), part_text(6.28318 * style.kick_drop / 38.0, 1), fall("a", 38.0),
                 fall("a", style.kick_long));
    code += fill("j=random()-.5,J=j-z,z=j,g=t-n,\nN0=v*((J*.7+j*.8)*$+.5*sin(g*$)*$),\n", fall("g", style.snare_long), part_text(6.28318 * style.snare_tone / kSpeed, 5), fall("g", 24.0));
    code += fill("H0=J*(V*$+.6*$),\n", fall("(t-h)", 75.0), fall("(t-o)", 11.0));
    std::string mix = "K0*.72+N0*.55+H0*.24";
    const std::string pump = style.duck > 0.0 ? "*(1-" + part_text(style.duck) + "*" + fall("a", 9.0) + ")" : "";
    // The bass, through a filter of two parts that remembers in x and y
    if (bass) {
        code += "f=t-m,";
        switch (style.drone) {
        case Drone::kSub:
            code += fill("W=tanh(1.6*sin(6.283*t*F))*min(1,f/90)*$,\n", fall("f", 2.2 + 0.1 * dice.from(0, 12)));
            mix += "+W*.42" + pump;
            break;
        case Drone::kTriangle:
            code += fill("W=(abs((t*F*2%1)*4-2)-1)*min(1,f/40)*$,\n", fall("f", 5.0));
            mix += "+W*.32";
            break;
        default: {
            const bool acid = style.drone == Drone::kAcid;
            const std::string wave = style.drone == Drone::kSquare ? "(t*F%1<.5)-.5" : acid && dice.chance(40) ? "(t*F*2%1<.5)-.5" : acid ? "t*F*2%1-.5" : "(t*F%1+t*F*1.006%1)/1.5-.7";
            const std::string open = acid ? fill("$+$*(1+sin(t/$))*$", part_text(0.03 + 0.01 * dice.from(0, 4), 3), part_text(0.1 + 0.02 * dice.from(0, 6)), text(dice.from(60, 200) * 1000),
                                                 fall("f", 13.0))
                                          : fill("$+$*$", part_text(0.08 + 0.02 * dice.from(0, 5)), part_text(0.2 + 0.04 * dice.from(0, 7)), fall("f", 9.0));
            code += fill("Q=$,\nx+=Q*y,y+=Q*($-x-$*y),\nW=x*min(1,f/60)*$,\n", open, wave, acid ? part_text(0.13 + 0.02 * dice.from(0, 6)) : part_text(0.5 + 0.1 * dice.from(0, 5)),
                         fall("f", acid ? 5.0 : 4.0));
            mix += fill("+tanh($*W)*.38", acid ? "2.6" : "2") + pump;
            break;
        }
        }
    }
    switch (style.keys) {
    case Keys::kStabs:
        code += fill("s=t-q,U=(t*c[0]%1+t*c[1]%1+t*c[2]%1+t*c[3]%1-2)*$,\nX+=(.12+.5*$)*(U-X),\n", fall("s", 7.0), fall("s", 14.0));
        mix += "+X*.4" + pump;
        break;
    case Keys::kSoft: // a tine: a sine that shakes another one
        code += fill("s=t-q,e=$,\nX=(sin(6.283*t*c[0]+e*sin(6.283*t*c[0]))+sin(6.283*t*c[1])+sin(6.283*t*c[2]+e*sin(6.283*t*c[2]))+sin(6.283*t*c[3]))*$*min(1,s/80),\n",
                     fall("s", 6.0), fall("s", 1.8));
        mix += "+X*.15" + pump;
        break;
    case Keys::kPad:
        code += fill("U=t*c[0]%1+t*c[1]%1+t*c[2]%1+t*c[3]%1+t*c[0]*1.007%1+t*c[2]*.994%1-3,\nX+=$*(1+.7*sin(t/$))*(U-X),Y+=.4*(X-Y),\n", part_text(0.16 + 0.03 * dice.from(0, 4)),
                     text(dice.from(40, 120) * 1000));
        mix += "+Y*.24" + pump;
        break;
    case Keys::kArpeggio:
        code += fill("X=((t*c[i*$&3]*(i&$?2:1)%1<$)-.5)*(1-u/S)*(w&2?1:.6),\n", text(dice.of(std::array<int, 3>{1, 3, 1})), text(dice.of(std::array<int, 3>{4, 8, 2})),
                     dice.of(std::array<const char*, 3>{".5", ".25", ".125"}));
        mix += (style.drone == Drone::kTriangle ? "+X*.42" : "+X*.26") + pump;
        break;
    case Keys::kNone: break;
    }
    if (lead) { // with an echo of three steps, in a list that goes around
        const std::string bent = "t*T+.004*sin(t/600)";
        const std::string wave = style.lead == Lead::kPulse ? "((" + bent + ")%1<.25)-.5" : style.lead == Lead::kSaw ? "(" + bent + ")%1+t*T*1.005%1-1"
                                                                                       : "sin(6.283*t*T+1.5*" + fall("(t-l)", 9.0) + "*sin(18.85*t*T))";
        code += fill("M=($)*$*min(1,(t-l)/50),\nM+=(D[t%(3*S)]||0)*.42,D[t%(3*S)]=M,\n", wave, fall("(t-l)", style.lead == Lead::kSaw ? 2.5 : 4.0));
        mix += style.lead == Lead::kBell ? "+M*.22" : "+M*.26";
    }
    if (style.crackle) {
        mix += "+(random()>.9996)*(random()-.5)*.4+J*.012";
    }
    code += fill("tanh($*($))*.9", part_text(style.dirt), mix);
    return file;
}

BeatFile attempt(BeatKind kind, Dice& dice) {
    if (kind <= BeatKind::kDrums) {
        return compose(style_of(kind, dice), dice);
    }
    BeatFile file;
    std::string& code = file.code;
    const auto number = [&](int first, int last) { return text(dice.from(first, last)); };
    const Scale scale = any_scale(dice);
    switch (kind) {
    case BeatKind::kClassic:
        switch (dice.from(0, 5)) {
        case 0: code = fill("t*(t>>$&t>>$)", number(5, 9), number(8, 12)); break;
        case 1:
            code = fill("(t*$&t>>$|t*$&t>>$|t*$&t>>$)-1", number(3, 9), number(5, 8), number(2, 6), number(9, 11), number(2, 12), number(9, 13));
            break;
        case 2: code = fill("t*((t>>$|t>>$)&$&t>>$)", number(10, 13), number(6, 9), text(dice.of(std::array<int, 5>{31, 47, 63, 42, 55})), number(3, 5)); break;
        case 3: code = fill("(t>>$|t|t>>(t>>$))*$+(t>>$&$)", number(5, 7), number(14, 16), number(5, 12), number(10, 12), text(dice.of(std::array<int, 3>{3, 5, 7}))); break;
        case 4: code = fill("t*(($>>(t>>$&15))&$)|t>>$", hex(dice.from(0x1000, 0xFFFF)), number(9, 11), text(dice.of(std::array<int, 3>{7, 13, 15})), number(4, 8)); break;
        default: code = fill("t*(t^t+(t>>$|1)^(t-$^t)>>$)", number(13, 15), text(dice.from(4, 40) * 32), number(9, 11)); break;
        }
        break;
    case BeatKind::kSierpinski: {
        const int first = dice.from(1, 4);
        code = fill("((t*$&t>>$)+(t*$&t>>$)+(t*$&t>>$))/$", text(first), number(4, 8), text(first * dice.from(2, 3)), number(7, 10), number(3, 8), number(9, 12),
                    text(dice.of(std::array<int, 2>{2, 3})));
        break;
    }
    case BeatKind::kMelody: {
        const int count = dice.chance(50) ? 16 : 32;
        code = fill("m=$[t>>$&$],\nw=t*2**(m/12)*$,\ne=1-(t&$)/$,\n(w&127)*e+(w*$&63)*e*e+(t*2**($[t>>$&3]/12)*$&63)",
                    list_of(tune(dice, scale, count, -2, 9)), "$", text(count - 1), dice.of(std::array<const char*, 3>{"1", "1.5", "2"}), "$", "$",
                    dice.of(std::array<const char*, 4>{"2.01", "1.5", "3", "1.01"}), "$", "$", ".5");
        const int shift = dice.from(10, 11);
        code = fill(code, text(shift), text((1 << shift) - 1), text(1 << shift), list_of({0, scale.at(dice.of(std::array<int, 3>{3, 4, 5})), scale.at(dice.of(std::array<int, 3>{-2, 2, 4})), scale.at(-1)}),
                    text(shift + 3));
        break;
    }
    case BeatKind::kChip: {
        const int roots[4] = {0, dice.of(std::array<int, 4>{5, 3, 2, 4}), dice.of(std::array<int, 4>{3, 4, 5, -2}), dice.of(std::array<int, 3>{4, -1, 6})};
        std::string chords = "[";
        for (int chord = 0; chord < 4; ++chord) {
            chords += (chord == 0 ? "" : ",") + list_of({scale.at(roots[chord]), scale.at(roots[chord] + 2), scale.at(roots[chord] + 4), scale.at(roots[chord]) + 12});
        }
        code = fill("t||(C=$]),c=C[t>>14&3],\nq=(n,d)=>(t*2**(n/12)*$&255)<d,\na=q(c[t>>$&3]+12,$)*(60-(t>>5&31)),\n"
                    "l=q($[t>>11&15]+c[0]+12,$)*(50-(t>>6&31)),\nb=q(c[0]-12,128)*40,\na+l+b+random()*(($>>(t>>10&15)&1)*30*exp(-(t&1023)/120))",
                    chords, dice.of(std::array<const char*, 3>{"1", "1.25", "1.5"}), number(7, 9), text(dice.of(std::array<int, 3>{32, 64, 128})),
                    list_of(tune(dice, {{0, 0, 7, 12}}, 16, 0, 3)), text(dice.of(std::array<int, 3>{32, 64, 128})), hex(hat_bits(dice)));
        break;
    }
    case BeatKind::kChords: {
        std::string chords;
        for (int chord = 0; chord < 4; ++chord) {
            const int root = chord == 0 ? 0 : dice.from(-3, 5);
            chords += (chord == 0 ? "" : ",") + list_of({scale.at(root), scale.at(root + 2), scale.at(root + 4), scale.at(root + (dice.chance(50) ? 6 : 7))});
        }
        code = fill("t||(C=[$]),c=C[t>>$&3],\nf=n=>(t*2**(n/12)*$&127)*.4+(t*2**(n/12)*$&127)*.3,\ne=$,\n(f(c[0])+f(c[1])+f(c[2])+f(c[3]))*e+(t*2**(c[0]/12)*.5&64)*.6",
                    chords, number(13, 15), dice.of(std::array<const char*, 3>{"1", "1.5", "2"}), dice.of(std::array<const char*, 3>{"1.01", "2.01", "1.505"}),
                    dice.of(std::array<const char*, 3>{"1", "1-(t&2047)/4096", ".6+.4*sin(t/9e3)"}));
        break;
    }
    case BeatKind::kEuclid: {
        code = "e=(s,n,k,d,f)=>((t>>s)+d)*k%n<k&&(t*f&t*f/2&127)*exp(-(t&(1<<s)-1)/$),\n";
        code = fill(code, text(dice.from(3, 9) * 100));
        for (int voice = 0; voice < 4; ++voice) {
            const int steps = dice.of(std::array<int, 6>{8, 12, 16, 7, 9, 5});
            const double pitch = std::pow(2.0, (scale.at(dice.from(0, 6)) + 12 * (voice / 2)) / 12.0);
            char digits[16];
            std::snprintf(digits, sizeof(digits), "%.3f", pitch * (voice == 0 ? 0.5 : 1.0));
            code += fill("e($,$,$,$,$)$", number(10, 11), text(steps), text(dice.from(2, steps - 1)), number(0, 4), std::string(digits), voice < 3 ? "+\n" : "");
        }
        break;
    }
    case BeatKind::kAutomaton: {
        const char* const rule = dice.of(std::array<const char*, 3>{"c<<1^(c|c>>1)", "c<<1^c>>1^c", "(c|c<<1)^(c&c<<1&c>>1)"});
        code = fill("t||(c=$),\nt&$||(c=($)&65535||$),\nn=$[c&7],\n(t*2**(n/12)*$&127)*(1-(t&1023)/2048)+(t*2**($[c>>5&3]/12)*.5&63)+(c>>9&1)*random()*40*exp(-(t&1023)/150)",
                    text(dice.from(1, 65535)), text(dice.of(std::array<int, 2>{1023, 2047})), rule, text(dice.from(1, 65535)),
                    list_of({scale.at(0), scale.at(2), scale.at(4), scale.at(5), scale.at(7), scale.at(9), scale.at(1), scale.at(3)}),
                    dice.of(std::array<const char*, 3>{"1", "2", "1.5"}), list_of({0, scale.at(3), scale.at(4), scale.at(-2)}));
        break;
    }
    case BeatKind::kChaos: {
        code = fill("t||(x=.$),\nt&$||(x=3.$*x*(1-x)),\nn=$[x*8|0],\nw=t*2**(n/12)*$,\n(w&w*$&127)*(1-(t&1023)/1500)+(t*2**($[t>>14&3]/12)*.5&63)",
                    number(11, 49), text(dice.of(std::array<int, 3>{1023, 2047, 1023})), number(58, 99),
                    list_of({scale.at(0), scale.at(1), scale.at(2), scale.at(4), scale.at(5), scale.at(7), scale.at(8), scale.at(9)}),
                    dice.of(std::array<const char*, 3>{"1", "2", "1.5"}), dice.of(std::array<const char*, 3>{"2", "1.5", "3"}),
                    list_of({0, scale.at(dice.from(2, 5)), scale.at(dice.from(-2, 3)), scale.at(-1)}));
        break;
    }
    case BeatKind::kFractal:
        switch (dice.from(0, 2)) {
        case 0: code = fill("(t*$^t>>$)&(t*$|t>>$)&(t>>$)*$", number(1, 6), number(4, 8), number(2, 9), number(6, 10), number(8, 11), number(2, 7)); break;
        case 1: code = fill("t*((t&$?$:$)^(t>>$&$))&t>>$|t>>$", text(1 << dice.from(11, 14)), number(3, 7), number(2, 8), number(9, 12), text(dice.of(std::array<int, 3>{3, 5, 7})), number(3, 6), number(5, 9)); break;
        default: code = fill("((t^t>>$)*$&t>>$)+((t|t>>$)*$&t>>$)", number(5, 10), number(1, 5), number(4, 8), number(7, 12), number(2, 7), number(7, 10)); break;
        }
        break;
    default: code = wild(dice, 3); break;
    }
    return file;
}

bool is_name(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$' || static_cast<unsigned char>(c) >= 0x80u; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }

constexpr const char* kTurnedSigns[] = {"+", "-", "*", "/", "%", "&", "|", "^", "<<", ">>"};

bool compiles(const BeatFile& file) {
    std::string error;
    return Formula::compile(file.code, file.settings.rate, error) != nullptr;
}

} // namespace

const char* beat_kind_name(BeatKind kind) {
    switch (kind) {
    case BeatKind::kClassic: return "CLASSIC";
    case BeatKind::kSierpinski: return "SIERPINSKI";
    case BeatKind::kMelody: return "MELODY";
    case BeatKind::kChip: return "CHIP ARPEGGIO";
    case BeatKind::kChords: return "CHORDS";
    case BeatKind::kHouse: return "HOUSE";
    case BeatKind::kAcid: return "ACID";
    case BeatKind::kBreaks: return "BREAKBEAT";
    case BeatKind::kJungle: return "JUNGLE";
    case BeatKind::kHipHop: return "HIP HOP";
    case BeatKind::kElectro: return "ELECTRO";
    case BeatKind::kSynthwave: return "SYNTHWAVE";
    case BeatKind::kChipSong: return "CHIP SONG";
    case BeatKind::kDrums: return "DRUMS";
    case BeatKind::kEuclid: return "EUCLID";
    case BeatKind::kAutomaton: return "AUTOMATON";
    case BeatKind::kChaos: return "CHAOS THEORY";
    case BeatKind::kFractal: return "FRACTAL";
    case BeatKind::kWild: return "WILD";
    case BeatKind::kCount: break;
    }
    return "?";
}

const char* beat_kind_about(BeatKind kind) {
    switch (kind) {
    case BeatKind::kClassic: return "SHORT FORMULAS OF T, SHIFTS AND BITS, AS IN THE FIRST BYTEBEATS";
    case BeatKind::kSierpinski: return "T & T>>N DRAWS THE TRIANGLE OF SIERPINSKI, AND THAT IS A CHORD";
    case BeatKind::kMelody: return "A TUNE IN A LIST, IN A SCALE, OVER A BASS";
    case BeatKind::kChip: return "QUICK ARPEGGIOS AND PULSES, AS ON AN OLD SOUND CHIP";
    case BeatKind::kChords: return "FOUR CHORDS OF SAWS";
    case BeatKind::kHouse: return "FOUR ON THE FLOOR, A BASS BETWEEN THEM AND CHORDS THAT PUMP";
    case BeatKind::kAcid: return "A LINE OF SIXTEENTHS THROUGH A FILTER THAT SINGS";
    case BeatKind::kBreaks: return "BROKEN DRUMS WITH QUIET HITS IN BETWEEN, AND A DIRTY BASS";
    case BeatKind::kJungle: return "FAST BREAKS OVER A SLOW, DEEP BASS";
    case BeatKind::kHipHop: return "SLOW AND LATE, WITH SOFT KEYS AND A CRACKLE";
    case BeatKind::kElectro: return "MACHINE DRUMS, SQUARE BASS AND AN ARPEGGIO";
    case BeatKind::kSynthwave: return "OCTAVES IN THE BASS, WIDE CHORDS AND A LEAD WITH AN ECHO";
    case BeatKind::kChipSong: return "PULSES, A TRIANGLE BASS AND NOISE, IN PARTS";
    case BeatKind::kDrums: return "DRUMS ALONE. EACH HEX NUMBER IS A PATTERN OF 16 BITS";
    case BeatKind::kEuclid: return "HITS AS EVEN AS POSSIBLE: STEP*HITS%STEPS<HITS";
    case BeatKind::kAutomaton: return "A ROW OF CELLS THAT LIVE BY RULE 30, 150 OR 110 CHOOSES THE NOTES";
    case BeatKind::kChaos: return "X=R*X*(1-X) NEVER QUITE REPEATS, AND CHOOSES THE NOTES";
    case BeatKind::kFractal: return "PATTERNS IN PATTERNS OUT OF XOR";
    case BeatKind::kWild: return "ANY FORMULA AT ALL. MOST ARE NOISE, SOME ARE GOLD";
    case BeatKind::kCount: break;
    }
    return "";
}

namespace {

// At how many of eight moments it swings by more than so much
int lively_moments(const BeatFile& file, int swing) {
    std::string error;
    const std::unique_ptr<Formula> formula = Formula::compile(file.code, file.settings.rate, error);
    if (formula == nullptr) {
        return 0;
    }
    double left = 0.0;
    double right = 0.0;
    (void)formula->evaluate(0.0, left, right);
    constexpr int kMoments = 8;
    int good = 0;
    for (int moment = 0; moment < kMoments; ++moment) {
        const double start = std::floor(file.settings.rate / 8.0 * (1.0 + 6.37 * moment * moment));
        std::set<int> values;
        for (int i = 0; i < 160; ++i) {
            if (formula->evaluate(start + i, left, right) && std::isfinite(left)) {
                values.insert(file.settings.mode == BeatMode::kFloat ? static_cast<int>(std::clamp(left, -1.0, 1.0) * 127.0)
                                                                     : static_cast<int>(static_cast<std::int64_t>(std::fmod(left, 256.0)) & 255));
            }
        }
        // More than a click, and it swings far enough to be heard
        good += values.size() > 1u && *values.rbegin() - *values.begin() > swing ? 1 : 0;
    }
    return good;
}

} // namespace

bool is_lively(const BeatFile& file) { return lively_moments(file, 12) >= 4; }

namespace {

// How much a formula is like music, from what it does in its first minute: some rhythm, changes
// from part to part, tones and not only noise, and neither silence nor one long hum.
double charm(const BeatFile& file) {
    std::string error;
    const std::unique_ptr<Formula> formula = Formula::compile(file.code, file.settings.rate, error);
    if (formula == nullptr) {
        return -100.0;
    }
    constexpr int kParts = 10;
    constexpr int kSlices = 16; // of a part, each about 1/16 second
    constexpr int kLength = 128;
    double left = 0.0;
    double right = 0.0;
    (void)formula->evaluate(0.0, left, right);
    double beats = 0.0;
    double harsh = 0.0;
    double silent = 0.0;
    std::array<std::array<double, 2>, kParts> parts{};
    for (int part = 0; part < kParts; ++part) {
        double before = 0.0;
        double jumps = 0.0;
        double all = 0.0;
        for (int slice = 0; slice < kSlices; ++slice) {
            const double start = std::floor(file.settings.rate * (part * 6.1 + slice / 16.0));
            std::array<double, kLength> values{};
            double middle = 0.0;
            for (int i = 0; i < kLength; ++i) {
                const bool good = formula->evaluate(start + i, left, right) && std::isfinite(left);
                values[static_cast<std::size_t>(i)] = good ? static_cast<double>(static_cast<std::int64_t>(std::fmod(left, 256.0)) & 255) : 0.0;
                middle += values[static_cast<std::size_t>(i)] / kLength;
            }
            double power = 0.0;
            double edges = 0.0;
            for (int i = 0; i < kLength; ++i) {
                const double value = values[static_cast<std::size_t>(i)];
                power += (value - middle) * (value - middle) / kLength;
                edges += i > 0 ? std::pow(value - values[static_cast<std::size_t>(i - 1)], 2.0) / kLength : 0.0;
            }
            const double loud = std::sqrt(power);
            silent += loud < 4.0 ? 1.0 : 0.0;
            // 2 is white noise; a saw of some hundred Hz has about 0.2
            const double bright = edges / (power + 20.0);
            harsh += std::max(bright - 0.7, 0.0);
            jumps += std::fabs(loud - before) / 40.0 + std::fabs(bright - parts[static_cast<std::size_t>(part)][1] / std::max(slice, 1)) * 0.4;
            before = loud;
            all += loud / kSlices;
            parts[static_cast<std::size_t>(part)][1] += bright;
        }
        beats += std::min(jumps / kSlices, 0.6) / kParts;
        parts[static_cast<std::size_t>(part)][0] = all;
    }
    double change = 0.0;
    for (std::size_t part = 1; part < parts.size(); ++part) {
        change += std::min(std::fabs(parts[part][0] - parts[part - 1u][0]) / 30.0 + std::fabs(parts[part][1] - parts[part - 1u][1]) / 8.0, 0.5) / kParts;
    }
    constexpr double kAll = kParts * kSlices;
    return 2.0 * beats + 1.5 * change - 1.2 * harsh / kAll - 2.5 * std::max(silent / kAll - 0.2, 0.0);
}

} // namespace

BeatFile make_beat(BeatKind kind, int seed) {
    BeatFile best;
    double most = -1000.0;
    const int wanted = kind <= BeatKind::kDrums ? 1 : 6; // the formulas are mostly luck, so the best one of some
    for (int turn = 0, good = 0; turn < 40 && good < wanted; ++turn) { // chance also makes silent ones
        Dice dice(static_cast<std::uint32_t>(seed) * 64u + static_cast<std::uint32_t>(kind) * 2053u + static_cast<std::uint32_t>(turn) * 7919u + 1u);
        BeatFile file = attempt(kind, dice);
        if (!is_lively(file)) {
            continue;
        }
        ++good;
        const double now = wanted == 1 ? 0.0 : charm(file);
        if (now > most) {
            most = now;
            best = std::move(file);
        }
    }
    if (best.code.empty()) {
        best.code = "t*(t>>8&t>>10)";
    }
    return best;
}

std::vector<BeatToken> beat_tokens(const std::string& code) {
    std::vector<BeatToken> tokens;
    if (code.rfind("glitch:", 0) == 0) {
        return tokens;
    }
    const bool stack = code.rfind("rpn:", 0) == 0;
    char before = 0; // the last thing that was no space
    for (std::size_t i = stack ? 4u : 0u; i < code.size();) {
        const char c = code[i];
        const char next = i + 1u < code.size() ? code[i + 1u] : '\0';
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
            ++i;
            continue;
        }
        if (c == '/' && (next == '/' || next == '*')) {
            const std::size_t end = code.find(next == '/' ? "\n" : "*/", i + 2u);
            i = end == std::string::npos ? code.size() : end + (next == '/' ? 1u : 2u);
            continue;
        }
        if (c == '"' || c == '\'' || c == '`') {
            for (++i; i < code.size() && code[i] != c; ++i) {
                i += code[i] == '\\' ? 1u : 0u;
            }
            ++i;
            before = 'a';
            continue;
        }
        if (is_name(c)) {
            while (i < code.size() && (is_name(code[i]) || is_digit(code[i]))) {
                ++i;
            }
            before = 'a';
            continue;
        }
        if (is_digit(c) || (c == '.' && is_digit(next))) {
            const std::size_t start = i;
            if (c == '0' && (next == 'x' || next == 'X')) {
                for (i += 2u; i < code.size() && std::isxdigit(static_cast<unsigned char>(code[i])) != 0;) {
                    ++i;
                }
            } else {
                while (i < code.size() && (is_digit(code[i]) || code[i] == '.')) {
                    ++i;
                }
                if (i + 1u < code.size() && (code[i] == 'e' || code[i] == 'E')
                    && (is_digit(code[i + 1u]) || ((code[i + 1u] == '-' || code[i + 1u] == '+') && i + 2u < code.size() && is_digit(code[i + 2u])))) {
                    for (i += 2u; i < code.size() && is_digit(code[i]);) {
                        ++i;
                    }
                }
            }
            if (i < code.size() && is_name(code[i])) { // such as 5n
                while (i < code.size() && (is_name(code[i]) || is_digit(code[i]))) {
                    ++i;
                }
            } else {
                tokens.push_back({start, i - start, true});
            }
            before = 'a';
            continue;
        }
        // All signs that stand together
        const std::string signs = "+-*/%&|^<>=!?~";
        if (signs.find(c) == std::string::npos) {
            before = c;
            ++i;
            continue;
        }
        const std::size_t length = (c == '<' && next == '<') || (c == '>' && next == '>') ? 2u : 1u;
        const char after = i + length < code.size() ? code[i + length] : '\0';
        const bool alone = after != '=' && after != c && after != '>' && !(c == '=' || c == '!' || c == '?' || c == '~')
            && !(length == 1u && (c == '<' || c == '>'));
        if (alone && (stack || before == 'a' || before == ')' || before == ']')) {
            tokens.push_back({i, length, false});
        }
        std::size_t end = i + length;
        while (!alone && end < code.size() && std::string("*&|<>=+-/").find(code[end]) != std::string::npos
               && (code[end] == c || code[end] == '=' || code[end] == '>')) {
            ++end;
        }
        before = c;
        i = end;
    }
    return tokens;
}

namespace {

std::string with(const std::string& code, const BeatToken& token, const std::string& part) {
    return code.substr(0, token.at) + part + code.substr(token.at + token.length);
}

std::size_t decimals_of(const std::string& number) {
    const std::size_t dot = number.find('.');
    return dot == std::string::npos ? 0u : number.size() - dot - 1u;
}

std::string written(double value, std::size_t decimals, bool short_zero) {
    char digits[64];
    std::snprintf(digits, sizeof(digits), "%.*f", static_cast<int>(std::min<std::size_t>(decimals, 12u)), value);
    std::string result = digits;
    return short_zero && result.size() > 1u && result[0] == '0' ? result.substr(1u) : result;
}

} // namespace

std::string turn_token(const std::string& code, const BeatToken& token, int amount) {
    const std::string part = code.substr(token.at, token.length);
    if (!token.number) {
        constexpr int kCount = static_cast<int>(std::size(kTurnedSigns));
        for (int i = 0; i < kCount; ++i) {
            if (part == kTurnedSigns[i]) {
                return with(code, token, kTurnedSigns[((i + amount) % kCount + kCount) % kCount]);
            }
        }
        return code;
    }
    if (part.size() > 2u && (part[1] == 'x' || part[1] == 'X')) {
        const long long value = std::max(std::strtoll(part.c_str() + 2, nullptr, 16) + amount, 0LL);
        char digits[32];
        std::snprintf(digits, sizeof(digits), "%0*llX", static_cast<int>(std::min<std::size_t>(part.size() - 2u, 16u)), value);
        return with(code, token, part.substr(0, 2) + digits);
    }
    const std::size_t power = part.find_first_of("eE");
    const std::string front = part.substr(0, power);
    const std::size_t decimals = decimals_of(front);
    const double value = std::max(std::strtod(front.c_str(), nullptr) + amount * std::pow(10.0, -static_cast<double>(decimals)), 0.0);
    return with(code, token, written(value, decimals, front[0] == '.') + (power == std::string::npos ? "" : part.substr(power)));
}

std::string scale_token(const std::string& code, const BeatToken& token, bool twice) {
    const std::string part = code.substr(token.at, token.length);
    if (!token.number) {
        return turn_token(code, token, twice ? 1 : -1);
    }
    if (part.size() > 2u && (part[1] == 'x' || part[1] == 'X')) { // the pattern moves by one step
        const std::size_t digits = std::min<std::size_t>(part.size() - 2u, 8u);
        const unsigned long long all = (1ull << (4u * digits)) - 1ull;
        const unsigned long long value = std::strtoull(part.c_str() + 2, nullptr, 16) & all;
        const unsigned long long moved = twice ? (value << 1u | value >> (4u * digits - 1u)) & all : value >> 1u | (value & 1u) << (4u * digits - 1u);
        char out[32];
        std::snprintf(out, sizeof(out), "%0*llX", static_cast<int>(digits), moved);
        return with(code, token, part.substr(0, 2) + out);
    }
    const std::size_t power = part.find_first_of("eE");
    const std::string front = part.substr(0, power);
    const std::size_t decimals = decimals_of(front);
    double value = std::strtod(front.c_str(), nullptr) * (twice ? 2.0 : 0.5);
    value = decimals == 0u ? std::floor(value) : value;
    if (value > 1e15) {
        return code;
    }
    return with(code, token, written(value, decimals, front[0] == '.') + (power == std::string::npos ? "" : part.substr(power)));
}

std::string about_token(const std::string& code, const BeatToken& token) {
    const std::string part = code.substr(token.at, token.length);
    const auto beside = [&](bool front) {
        std::size_t at = front ? token.at : token.at + token.length;
        for (;;) {
            if (front ? at == 0u : at >= code.size()) {
                return '\0';
            }
            at -= front ? 1u : 0u;
            if (code[at] != ' ') {
                return code[at];
            }
            at += front ? 0u : 1u;
        }
    };
    if (!token.number) {
        return part == "+" || part == "-" ? "+ -  BOTH ARE HEARD, ONE ON TOP OF THE OTHER"
            : part == "*" ? "*  HIGHER: T*2 IS AN OCTAVE UP, T*3 A FIFTH MORE"
            : part == "/" ? "/  LOWER, OR QUIETER AT THE END"
            : part == "%" ? "%  STARTS AGAIN AFTER SO MANY: T%N IS A SAW THAT LASTS N"
            : part == "&" ? "&  ONLY THE BITS THAT BOTH HAVE: MAKES RHYTHMS AND GATES"
            : part == "|" ? "|  THE BITS OF BOTH: DENSER AND HARDER"
            : part == "^" ? "^  THE BITS THAT DIFFER: METAL AND FRACTALS"
            : part == ">>" ? ">>  SLOWER: EACH ONE MORE IS HALF THE SPEED" : "<<  FASTER: EACH ONE MORE IS TWICE AS HIGH";
    }
    const char front = beside(true);
    if (part.size() > 2u && (part[1] == 'x' || part[1] == 'X')) {
        return "A PATTERN: EACH BIT IS A STEP. x2 /2 MOVE IT BY ONE STEP";
    }
    if (front == '>') {
        return "HOW SLOW: ONE MORE LASTS TWICE AS LONG. AT 8000 HZ T>>13 CHANGES EACH SECOND";
    }
    if (front == '&' || beside(false) == '&') {
        return "WHICH BITS GO THROUGH: 1 3 7 15 31 63 127 KEEP ALL THE LOW ONES";
    }
    if (front == '%') {
        return "HOW LONG UNTIL IT STARTS AGAIN";
    }
    if (front == '*' || beside(false) == '*') {
        return "HOW HIGH OR HOW LOUD: 2 AN OCTAVE, 3 A FIFTH ABOVE, 1.5 A FIFTH";
    }
    if (front == ',' || front == '[') {
        return "IN A LIST THESE ARE OFTEN NOTES: 12 IS AN OCTAVE";
    }
    return "TURN IT AND LISTEN";
}

std::string mutate_beat(const BeatFile& file, std::uint32_t chance) {
    for (std::uint32_t turn = 0; turn < 12u; ++turn) {
        Dice dice(chance + turn * 977u);
        BeatFile now = file;
        const int changes = dice.from(1, 2);
        for (int change = 0; change < changes; ++change) {
            const std::vector<BeatToken> tokens = beat_tokens(now.code);
            if (tokens.empty()) {
                return {};
            }
            const BeatToken token = tokens[static_cast<std::size_t>(dice.from(0, static_cast<int>(tokens.size()) - 1))];
            now.code = token.number && dice.chance(35) ? scale_token(now.code, token, dice.chance(50))
                : turn_token(now.code, token, dice.of(std::array<int, 6>{-2, -1, -1, 1, 1, 2}));
        }
        if (now.code != file.code && compiles(now) && is_lively(now)) {
            return now.code;
        }
    }
    return {};
}

const std::vector<BeatLesson>& beat_lessons() {
    static const std::vector<BeatLesson> kLessons = {
        {"T ALONE", "T COUNTS UP, 8000 TIMES A SECOND. ONLY 0 TO 255 IS HEARD, SO IT STARTS AGAIN AND AGAIN: A SAW OF 31 HZ.", "t*4"},
        {"A SQUARE", "& 128 KEEPS ONE BIT. IT IS ON HALF OF THE TIME: A SQUARE WAVE.", "t*4&128"},
        {"A TRIANGLE", "FROM 128 ON IT GOES BACK DOWN.", "(t*8&256?~(t*8):t*8)&255"},
        {"TWO NOTES", "? AND : CHOOSE. T & 8192 CHANGES ABOUT EACH SECOND.", "t*(t&8192?5:4)"},
        {"A RHYTHM", "T>>10 IS SLOW, AND & LETS THE TONE THROUGH ONLY WHERE BOTH HAVE BITS.", "t*4&t>>5"},
        {"A TUNE IN A NUMBER", "EACH HEX DIGIT IS A NOTE. TURN THE NUMBER FOR ANOTHER TUNE.", "t*(0x8CA986>>(t>>10&5)*4&15)"},
        {"A TUNE IN A LIST", "2**(N/12) MAKES HALFTONES, SO THE LIST HAS THE NOTES OF A PIANO.", "t*2**([0,3,7,10,12,10,7,3][t>>11&7]/12)*2&127"},
        {"NOTES THAT FADE", "TIMES 1-(T&2047)/2048: EACH NOTE STARTS LOUD AND ENDS SILENT.", "(t*2**([0,3,7,10,12,10,7,3][t>>11&7]/12)*2&127)*(1-(t&2047)/2048)"},
        {"A KICK", "A SINE THAT FALLS QUICKLY.", "128+100*sin(30*(1-exp(-(t&4095)/140))+(t&4095)/26)*(1-(t&4095)/4096)"},
        {"NOISE AND A HAT", "RANDOM() IS NOISE. EXP(-X) LETS IT DIE AWAY.", "random()*120*exp(-(t&1023)/120)"},
        {"A BASS THAT BREATHES", "A SLOW SINE MOVES THE PLACE WHERE THE SAW IS CUT.", "(t*2&(64+60*sin(t/5e3)))*2"},
        {"AN ECHO", "THE SAME FUNCTION AGAIN, EARLIER AND QUIETER.", "f=t=>(t*2**([0,7,3,12][t>>11&3]/12)*2&127)*(1-(t&2047)/2048),\nf(t)+f(t-3000)*.5+f(t-6000)*.25"},
        {"STEREO", "A LIST OF TWO: LEFT AND RIGHT.", "[t*4&t>>6,t*4.02&t>>6]"},
    };
    return kLessons;
}

const char* beat_layer_name(BeatLayer layer) {
    switch (layer) {
    case BeatLayer::kKick: return "KICK";
    case BeatLayer::kSnare: return "SNARE";
    case BeatLayer::kHat: return "HAT";
    case BeatLayer::kBass: return "BASS";
    case BeatLayer::kEcho: return "ECHO";
    case BeatLayer::kCrush: return "CRUSH";
    case BeatLayer::kCount: break;
    }
    return "?";
}

std::string add_layer(const BeatFile& file, BeatLayer layer) {
    if (file.code.rfind("rpn:", 0) == 0 || file.code.rfind("glitch:", 0) == 0
        || (file.settings.mode != BeatMode::kByte && file.settings.mode != BeatMode::kSigned && file.settings.mode != BeatMode::kFloat)) {
        return {};
    }
    const bool floats = file.settings.mode == BeatMode::kFloat;
    // Half a second, as a power of two where the formula could count with shifts.
    // One of ours says how long a step is.
    const std::size_t ours = file.code.find("t||(S=");
    const std::size_t step = ours != std::string::npos ? std::strtoul(file.code.c_str() + ours + 6u, nullptr, 10) : 0u;
    const int beat = step >= 200u && step <= 50000u ? static_cast<int>(4u * step)
        : 1 << static_cast<int>(std::lround(std::log2(file.settings.rate * 0.512)));
    const std::string b = text(beat);
    const std::string old = floats ? "(" + file.code + "\n)*.75" : "((" + file.code + "\n)&255)*.75";
    const std::string part = [&]() -> std::string {
        switch (layer) {
        case BeatLayer::kKick:
            return fill("sin(30*(1-exp(-(t%$)/$))+(t%$)/$)*(1-t%$/$)*$", b, text(beat / 30), b, text(beat / 160), b, b, floats ? ".3" : "36");
        case BeatLayer::kSnare:
            return fill("(random()-.5)*(t/$&1)*(1-t%$/$)**3*$", b, b, b, floats ? ".5" : "64");
        case BeatLayer::kHat:
            return fill("(random()-.5)*exp(-(t%$)/$)*$", text(beat / 2), text(beat / 32), floats ? ".3" : "40");
        case BeatLayer::kBass:
            return floats ? fill("((t*$/$*2**([0,0,3,-2][t/$&3]/12)%1)-.5)*.3", "55", text(file.settings.rate), text(4 * beat))
                          : fill("(t*$*2**([0,0,3,-2][t/$&3]/12)&63)*.6", std::to_string(55.0 * 64.0 / file.settings.rate).substr(0, 5), text(4 * beat));
        default: return {};
        }
    }();
    BeatFile made = file;
    if (layer == BeatLayer::kCrush) {
        made.code = floats ? "floor((" + file.code + "\n)*6)/6" : "(" + file.code + "\n)&224";
    } else if (layer == BeatLayer::kEcho) {
        const std::string far = text(beat * 3 / 4);
        const std::string line = "e" + text(static_cast<int>(file.code.size())); // each echo has its own
        // One that remembers what was before cannot be asked for an earlier t.
        made.code = step != 0u ? fill("t||($=[]),\n$[t%$]=($\n)*.8+($[t%$]||0)*.4", line, line, far, file.code, line, far)
            : floats ? fill("f$=t=>($\n),f$(t)*.7+f$(t-$)*.35", "e", file.code, "e", "e", far)
                           : fill("f$=t=>($\n)&255,f$(t)*.6+f$(t-$)*.35", "e", file.code, "e", "e", far);
    } else {
        made.code = old + "+" + part;
    }
    return lively_moments(made, 3) >= 2 ? made.code : std::string();
}

} // namespace recca
