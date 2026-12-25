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

int kick_bits(Dice& dice) { return dice.of(std::array<int, 7>{0x1111, 0x1111, 0x0911, 0x4911, 0x0449, 0x2451, 0x1151}); }
int snare_bits(Dice& dice) { return dice.of(std::array<int, 5>{0x1010, 0x1010, 0x9010, 0x1210, 0x5010}); }
int hat_bits(Dice& dice) { return dice.of(std::array<int, 6>{0x4444, 0x5555, 0xFFFF, 0xDDDD, 0x7777, 0xD5D5}); }

std::string drums(Dice& dice, bool first_line) {
    return fill("i=t>>10&15,\nb=t&1023,\nk=($>>i&1)*sin($*(1-exp(-b/$))+b/$)*(1-b/1024)*$,\n"
                "s=($>>i&1)*(random()-.5)*(1-b/1024)**$*$,\nh=($>>i&1)*(random()-.5)*exp(-b/$)*$",
                hex(kick_bits(dice)), text(dice.from(18, 40)), text(dice.from(70, 160)), text(dice.from(18, 34)), text(first_line ? 58 : 44),
                hex(snare_bits(dice)), text(dice.from(1, 3)), text(first_line ? 90 : 62), hex(hat_bits(dice)), text(dice.from(50, 220)),
                text(first_line ? 50 : 34));
}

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

BeatFile attempt(BeatKind kind, Dice& dice) {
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
        code = fill("c=$][t>>14&3],\nq=(n,d)=>(t*2**(n/12)*$&255)<d,\na=q(c[t>>$&3]+12,$)*(60-(t>>5&31)),\n"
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
        code = fill("c=[$][t>>$&3],\nf=n=>(t*2**(n/12)*$&127)*.4+(t*2**(n/12)*$&127)*.3,\ne=$,\n(f(c[0])+f(c[1])+f(c[2])+f(c[3]))*e+(t*2**(c[0]/12)*.5&64)*.6",
                    chords, number(13, 15), dice.of(std::array<const char*, 3>{"1", "1.5", "2"}), dice.of(std::array<const char*, 3>{"1.01", "2.01", "1.505"}),
                    dice.of(std::array<const char*, 3>{"1", "1-(t&2047)/4096", ".6+.4*sin(t/9e3)"}));
        break;
    }
    case BeatKind::kDrums: code = drums(dice, true) + ",\n128+k+s+h"; break;
    case BeatKind::kSong: {
        const std::vector<int> bass = tune(dice, scale, 8, -2, 4);
        code = drums(dice, false)
            + fill(",\np=t>>16&7,\nr=$[t>>15&3],\nw=t*2**(($[t>>11&7]+r)/12)*$,\nu=t*2**(($[t>>10&31]+r)/12)*$,\n"
                   "a=((w&127)-64)*.7*(1-(t&2047)/3e3),\nv=((u&u>>$&127)-32)*.6*(1-(t&1023)/1400),\n128+(p!=0&&p!=4)*k+(p>1&&p!=4)*s+(p>0)*h+a+(p>1)*v",
                   list_of({0, scale.at(dice.of(std::array<int, 3>{3, 4, 5})), scale.at(dice.of(std::array<int, 3>{-2, 2, -1})), scale.at(dice.of(std::array<int, 3>{0, -1, 4}))}),
                   list_of(bass), dice.of(std::array<const char*, 2>{".5", "1"}), list_of(tune(dice, scale, 32, 0, 9)),
                   dice.of(std::array<const char*, 2>{"2", "4"}), number(3, 9));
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
    case BeatKind::kDrums: return "DRUMS";
    case BeatKind::kSong: return "WHOLE SONG";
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
    case BeatKind::kDrums: return "KICK, SNARE AND HAT. EACH HEX NUMBER IS A PATTERN OF 16 BITS";
    case BeatKind::kSong: return "DRUMS, BASS AND A LEAD THAT COME IN ONE AFTER THE OTHER";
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

BeatFile make_beat(BeatKind kind, int seed) {
    BeatFile file;
    for (int turn = 0; turn < 24; ++turn) { // chance also makes silent ones
        Dice dice(static_cast<std::uint32_t>(seed) * 64u + static_cast<std::uint32_t>(kind) * 2053u + static_cast<std::uint32_t>(turn) * 7919u + 1u);
        file = attempt(kind, dice);
        if (is_lively(file)) {
            return file;
        }
    }
    file.code = "t*(t>>8&t>>10)";
    return file;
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
    const int beat = 1 << static_cast<int>(std::lround(std::log2(file.settings.rate * 0.512)));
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
        made.code = floats ? fill("f$=t=>($\n),f$(t)*.7+f$(t-$)*.35", "e", file.code, "e", "e", far)
                           : fill("f$=t=>($\n)&255,f$(t)*.6+f$(t-$)*.35", "e", file.code, "e", "e", far);
    } else {
        made.code = old + "+" + part;
    }
    return lively_moments(made, 3) >= 2 ? made.code : std::string();
}

} // namespace recca
