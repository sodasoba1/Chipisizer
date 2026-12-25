#include "audio/bytebeat.hpp"

#include "audio/formula_machine.hpp"
#include "audio/formula_stack.hpp"
#include "audio/lzma.hpp"
#include "video/picture_file.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace recca {
namespace {

using Clock = std::chrono::steady_clock;
constexpr double kOutputRate = 48000.0;
constexpr float kLevel = 0.35f; // like that of a recording

double seconds_since(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

std::string lower(std::string text) {
    for (char& c : text) {
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return text;
}

bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_word(char c) {
    return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$';
}

bool known_rate(double rate) { return rate >= 1000.0 && rate <= 192000.0; }

// Such as 8khz, 44.1 kHz or 8000 Hz
int written_rate(const std::string& text) {
    const std::string all = lower(text);
    for (std::size_t at = all.find("hz"); at != std::string::npos; at = all.find("hz", at + 1u)) {
        std::size_t end = at;
        double times = 1.0;
        if (end > 0u && all[end - 1u] == 'k') {
            times = 1000.0;
            --end;
        }
        while (end > 0u && all[end - 1u] == ' ') {
            --end;
        }
        std::size_t start = end;
        while (start > 0u && (is_digit(all[start - 1u]) || all[start - 1u] == '.')) {
            --start;
        }
        const double rate = times * std::strtod(all.substr(start, end - start).c_str(), nullptr);
        if (known_rate(rate)) {
            return static_cast<int>(rate);
        }
    }
    return 0;
}

// Formulas that use notes and seconds say how many samples a second has.
int rate_in_code(const std::string& code) {
    struct Number {
        const char* text;
        int rate;
    };
    static constexpr Number kNumbers[] = {
        {"48000", 48000}, {"48e3", 48000}, {"44100", 44100}, {"441e2", 44100}, {"44.1e3", 44100},
        {"44000", 44000}, {"44e3", 44000}, {"32000", 32000}, {"32e3", 32000}, {"22050", 22050},
        {"11025", 11025},
    };
    const std::string all = lower(code);
    int rate = 0;
    std::size_t first = all.size();
    for (const Number& number : kNumbers) {
        const std::string text = number.text;
        for (std::size_t at = all.find(text); at < first; at = all.find(text, at + 1u)) {
            // t / 44100 or RATE = 44100, but not t > 44100, which is a moment
            std::size_t sign = at;
            while (sign > 0u && all[sign - 1u] == ' ') {
                --sign;
            }
            const char before = sign > 0u ? all[sign - 1u] : ' ';
            const char earlier = sign > 1u ? all[sign - 2u] : ' ';
            const char after = at + text.size() < all.size() ? all[at + text.size()] : ' ';
            if ((before == '/' || (before == '=' && earlier != '<' && earlier != '>'))
                && !is_word(after)) {
                first = at;
                rate = number.rate;
                break;
            }
        }
    }
    return rate;
}

std::vector<std::uint8_t> from_base64(const std::string& text, std::size_t from) {
    std::vector<std::uint8_t> bytes;
    unsigned bits = 0;
    int count = 0;
    for (std::size_t i = from; i < text.size(); ++i) {
        const char c = text[i];
        const int value = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26
            : is_digit(c) ? c - '0' + 52 : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1;
        if (value < 0) {
            break;
        }
        bits = (bits << 6u) | static_cast<unsigned>(value);
        count += 6;
        if (count >= 8) {
            count -= 8;
            bytes.push_back(static_cast<std::uint8_t>(bits >> static_cast<unsigned>(count)));
        }
    }
    return bytes;
}

// The rate and the mode stand before the code: #4 of dollchan.net and #EB3 of EnBeat.
bool unpack_short_link(const std::string& text, BeatFile& file) {
    const std::size_t enbeat = text.find("#EB3");
    const std::size_t dollchan = text.find("bytebeat/#4");
    const std::vector<std::uint8_t> data = enbeat != std::string::npos ? from_base64(text, enbeat + 4u)
        : dollchan != std::string::npos ? from_base64(text, dollchan + 11u)
        : text.rfind("#4", 0) == 0 ? from_base64(text, 2u) : std::vector<std::uint8_t>{};
    const std::size_t head = enbeat != std::string::npos ? 13u : 5u;
    if (data.size() <= head) {
        return false;
    }
    float rate = 0.0f;
    std::memcpy(&rate, data.data() + 1, sizeof(rate)); // all that this runs on has the small end first
    std::size_t end = data.size();
    if (head == 13u) {
        double length = 0.0;
        std::memcpy(&length, data.data() + 5, sizeof(length));
        end = length >= 1.0 && length < static_cast<double>(end - head) ? head + static_cast<std::size_t>(length) : end;
    }
    if (!inflate({data.begin() + static_cast<std::ptrdiff_t>(head), data.begin() + static_cast<std::ptrdiff_t>(end)}, file.code)) {
        return false;
    }
    constexpr BeatMode kModes[] = {BeatMode::kByte, BeatMode::kSigned, BeatMode::kFloat, BeatMode::kFloat, BeatMode::kBit,
                                   BeatMode::k2048, BeatMode::kLog, BeatMode::kLogHack, BeatMode::kLogHack2};
    file.settings.mode = data[0] < sizeof(kModes) / sizeof(kModes[0]) ? kModes[data[0]] : BeatMode::kByte;
    file.settings.rate = known_rate(static_cast<double>(rate)) ? static_cast<int>(rate) : 8000;
    return !file.code.empty();
}

// html5bytebeat: #t=0&e=0&s=8000&bb=5d00..., where e is the language and bb is packed
bool unpack_html5_link(const std::string& text, BeatFile& file) {
    const std::size_t start = text.find("bb=5d00");
    if (start == std::string::npos) {
        return false;
    }
    const auto value = [&](const std::string& name, double otherwise) {
        for (const char before : {'#', '&', '?'}) {
            const std::size_t at = text.find(before + name + "=");
            if (at != std::string::npos) {
                return std::strtod(text.c_str() + at + name.size() + 2u, nullptr);
            }
        }
        return otherwise;
    };
    std::vector<std::uint8_t> packed;
    const auto digit = [&](std::size_t at) {
        const char c = at < text.size() ? text[at] : ' ';
        return is_digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    };
    for (std::size_t i = start + 3u; digit(i) >= 0 && digit(i + 1u) >= 0; i += 2u) {
        packed.push_back(static_cast<std::uint8_t>(digit(i) * 16 + digit(i + 1u)));
    }
    constexpr std::size_t kMost = 1u << 20u;
    if (!unpack_lzma(packed, file.code, kMost)) {
        return false;
    }
    const double rate = value("s", 8000.0);
    file.settings.rate = known_rate(rate) ? static_cast<int>(rate) : 8000;
    const int mode = static_cast<int>(value("t", 1.0));
    file.settings.mode = mode == 1 ? BeatMode::kFloat : mode == 2 ? BeatMode::kSigned : BeatMode::kByte;
    switch (static_cast<int>(value("e", 0.0))) {
    case 1: file.code = "rpn: " + file.code; break;
    case 2: file.code = file.code.rfind("glitch:", 0) == 0 ? file.code : "glitch://" + file.code; break;
    case 3: // the body of a function, which can return another one
        file.code = "t||(beat$=(()=>{" + file.code + "\n})()),typeof beat$=='function'?beat$(t):beat$";
        break;
    default: break;
    }
    return !file.code.empty();
}

// The formula in a link of dollchan.net or EnBeat: base64 of packed JSON.
bool unpack_link(const std::string& text, BeatFile& file, bool& has_rate, bool& has_mode) {
    if (unpack_short_link(text, file) || unpack_html5_link(text, file)) {
        has_rate = has_mode = true;
        return true;
    }
    const std::string marks[] = {"#v3b64", "#EnBeat2-"};
    const std::size_t which = text.find(marks[0]) != std::string::npos ? 0u : 1u;
    const std::size_t found = text.find(marks[which]);
    if (found == std::string::npos) {
        return false;
    }
    std::string json;
    if (!inflate(from_base64(text, found + marks[which].size()), json)) {
        return false;
    }
    // JSON is also JavaScript.
    formula::Machine machine;
    const int function = machine.add(formula::from_utf8("(" + json + ")"));
    if (function < 0) {
        return false;
    }
    machine.set_limit(1000);
    machine.keep(machine.call(machine.closure(function), {}, nullptr, 0u));
    machine.set_global(machine.program.global(u"o"), machine.kept());
    const auto part = [&](const char16_t* what) {
        const int get = machine.add(what);
        return get < 0 ? std::string()
            : formula::to_utf8(machine.text_of(machine.call(machine.closure(get), {}, nullptr, 0u)));
    };
    file.code = part(u"o.code||o.formula||''");
    const double rate = std::strtod(part(u"o.sampleRate||0").c_str(), nullptr);
    const std::string mode = lower(part(u"o.mode||''"));
    has_rate = known_rate(rate);
    if (has_rate) {
        file.settings.rate = static_cast<int>(rate);
    }
    // Without them it is the page's own default.
    has_mode = true;
    constexpr BeatMode kMore[] = {BeatMode::kBit, BeatMode::k2048, BeatMode::kLog, BeatMode::kLogHack, BeatMode::kLogHack2};
    file.settings.mode = mode == "floatbeat" || mode == "funcbeat" ? BeatMode::kFloat
        : mode.rfind("signed", 0) == 0 ? BeatMode::kSigned : BeatMode::kByte;
    for (const BeatMode each : kMore) {
        file.settings.mode = mode == lower(beat_mode_name(each)) ? each : file.settings.mode;
    }
    has_rate = true;
    return !file.code.empty();
}

// Our own first line: // bytebeat rate=44100 mode=floatbeat
void read_first_line(const std::string& text, BeatFile& file, bool& has_rate, bool& has_mode) {
    const std::string line = lower(text.substr(0, text.find('\n')));
    if (line.rfind("// bytebeat ", 0) != 0) {
        return;
    }
    const std::size_t rate = line.find("rate=");
    if (rate != std::string::npos) {
        const double value = std::strtod(line.c_str() + rate + 5u, nullptr);
        if (known_rate(value)) {
            file.settings.rate = static_cast<int>(value);
            has_rate = true;
        }
    }
    for (int mode = 0; mode < static_cast<int>(BeatMode::kCount); ++mode) {
        // The later ones can begin like others and win then.
        if (line.find("mode=" + lower(beat_mode_name(static_cast<BeatMode>(mode))))
            != std::string::npos) {
            file.settings.mode = static_cast<BeatMode>(mode);
            has_mode = true;
        }
    }
}

bool works(const std::string& code, std::string& error) {
    if (code.find_first_not_of(" \t\r\n") == std::string::npos) {
        error = "it is empty";
        return false;
    }
    return Formula::compile(code, 8000.0, error) != nullptr;
}

// Looks for the formula between lines of notes: the longest part that works.
bool find_formula(const std::string& text, std::string& code) {
    std::vector<std::string> lines{""};
    for (const char c : text) {
        if (c == '\n') {
            lines.emplace_back();
        } else if (c != '\r') {
            lines.back() += c;
        }
    }
    constexpr std::size_t kMostLines = 40;
    if (lines.size() > kMostLines) {
        return false;
    }
    for (std::string& line : lines) { // Formula: t*3
        const std::size_t colon = line.find(':');
        bool plain = colon != std::string::npos && colon > 0u && colon < 24u;
        for (std::size_t i = 0; plain && i < colon; ++i) {
            plain = (is_word(line[i]) && !is_digit(line[i])) || line[i] == ' ';
        }
        if (plain && line.compare(colon, 3, "://") != 0) {
            line.erase(0, colon + 1u);
        }
    }
    std::string error;
    for (std::size_t count = lines.size(); count > 0u; --count) {
        for (std::size_t first = 0; first + count <= lines.size(); ++first) {
            std::string part;
            for (std::size_t i = first; i < first + count; ++i) {
                part += lines[i] + "\n";
            }
            // A word or a number is no music.
            if (part.find('t') != std::string::npos
                && part.find_first_of("*/&|+-%^<>") != std::string::npos && works(part, error)) {
                const std::size_t start = part.find_first_not_of(" \t\n");
                code = part.substr(start, part.find_last_not_of(" \t\n") + 1u - start);
                return true;
            }
        }
    }
    return false;
}

// Listens to moments all over the music.
BeatMode guess_mode(const std::string& code, int rate) {
    std::string error;
    const std::unique_ptr<Formula> formula = Formula::compile(code, rate, error);
    if (formula == nullptr) {
        return BeatMode::kByte;
    }
    const Clock::time_point start = Clock::now();
    double low = 1e9;
    double high = -1e9;
    bool parts = false;
    double left = 0.0;
    double right = 0.0;
    (void)formula->evaluate(0.0, left, right);
    for (int i = 0; i < 6000 && seconds_since(start) < 0.4; ++i) {
        // Not in steps that could always meet the same place of a wave
        const double t = std::floor(static_cast<double>(i % 200) * 1.3 * rate / 4.0) + 7.0 * i;
        for (const double value : {formula->evaluate(t, left, right) ? left : right, right}) {
            if (std::isfinite(value)) {
                low = std::min(low, value);
                high = std::max(high, value);
                parts = parts || value != std::floor(value);
            }
        }
    }
    return high < low ? BeatMode::kByte
        : low >= -2.5 && high <= 2.5 && parts ? BeatMode::kFloat
        : low < -8.0 && low >= -160.0 && high <= 160.0 && -low > 0.4 * high ? BeatMode::kSigned : BeatMode::kByte;
}

constexpr std::size_t kPhases = 256;
constexpr std::size_t kEdge = 16;
using EdgeTable = std::array<std::array<float, kEdge>, kPhases + 1u>;

// What an edge adds to each of the next samples, for each place between two of them.
const EdgeTable& edge_table() {
    static const EdgeTable table = [] {
        EdgeTable made{};
        constexpr double kPi = 3.14159265358979;
        constexpr double kTop = 0.94; // of the highest tone that the output has
        for (std::size_t phase = 0; phase <= kPhases; ++phase) {
            double sum = 0.0;
            std::array<double, kEdge> values{};
            for (std::size_t tap = 0; tap < kEdge; ++tap) {
                const double x = static_cast<double>(tap) + static_cast<double>(phase) / kPhases - kEdge / 2.0;
                const double around = x / (kEdge / 2.0);
                const double window = std::fabs(around) >= 1.0 ? 0.0
                    : 0.42 + 0.5 * std::cos(kPi * around) + 0.08 * std::cos(2.0 * kPi * around);
                values[tap] = window * (std::fabs(x) < 1e-9 ? 1.0 : std::sin(kPi * kTop * x) / (kPi * kTop * x));
                sum += values[tap];
            }
            for (std::size_t tap = 0; tap < kEdge; ++tap) {
                made[phase][tap] = static_cast<float>(values[tap] / sum);
            }
        }
        return made;
    }();
    return table;
}

} // namespace

const char* beat_sound_name(BeatSound sound) {
    switch (sound) {
    case BeatSound::kClean: return "CLEAN";
    case BeatSound::kRaw: return "RAW";
    case BeatSound::kSoft: return "SOFT";
    case BeatSound::kCount: break;
    }
    return "?";
}

const char* beat_mode_name(BeatMode mode) {
    switch (mode) {
    case BeatMode::kByte: return "BYTEBEAT";
    case BeatMode::kSigned: return "SIGNED";
    case BeatMode::kFloat: return "FLOATBEAT";
    case BeatMode::kBit: return "BITBEAT";
    case BeatMode::k2048: return "2048";
    case BeatMode::kLog: return "LOGMODE";
    case BeatMode::kLogHack: return "LOGHACK";
    case BeatMode::kLogHack2: return "LOGHACK2";
    case BeatMode::kCount: break;
    }
    return "?";
}

bool has_beat_link(const std::string& text) {
    for (const char* const mark : {"#v3b64", "#EnBeat2-", "#EB3", "bytebeat/#4", "bb=5d00", "glitch://"}) {
        if (text.find(mark) != std::string::npos) {
            return true;
        }
    }
    return text.rfind("#4", 0) == 0;
}

bool read_bytebeat(const std::string& text, BeatFile& file, std::string& error) {
    file = {};
    bool has_rate = false;
    bool has_mode = false;
    if (!unpack_link(text, file, has_rate, has_mode)) {
        read_first_line(text, file, has_rate, has_mode);
        file.code = text;
        if (const std::size_t link = text.find("glitch://"); link != std::string::npos && text.rfind("// bytebeat ", 0) != 0) {
            file.code = text.substr(link, text.find_first_of(" \t\r\n\"'<>", link) - link); // on its own
        } else if (formula::StackFormula::looks_like_one(text)) {
            file.code = "rpn: " + text;
        }
        if (!works(file.code, error) && !find_formula(text, file.code)) {
            return false;
        }
    } else if (!works(file.code, error)) {
        return false;
    }
    if (!has_rate) {
        const int written = written_rate(text);
        const int used = rate_in_code(file.code);
        file.settings.rate = written != 0 ? written : used != 0 ? used : 8000;
    }
    if (!has_mode) {
        file.settings.mode = guess_mode(file.code, file.settings.rate);
    }
    return true;
}

std::string write_bytebeat(const BeatFile& file) {
    std::string code = file.code;
    if (code.rfind("// bytebeat ", 0) == 0) {
        code.erase(0, std::min(code.find('\n'), code.size() - 1u) + 1u);
    }
    return "// bytebeat rate=" + std::to_string(file.settings.rate) + " mode="
        + lower(beat_mode_name(file.settings.mode)) + "\n" + code;
}

std::unique_ptr<Bytebeat> Bytebeat::create(const BeatFile& file, std::string& error) {
    std::unique_ptr<Bytebeat> made(new Bytebeat());
    made->settings_ = file.settings;
    if (!made->set_code(file.code, error)) {
        return nullptr;
    }
    // The first value can take long, because many formulas prepare tables then.  This is on
    // the thread that opens files.
    made->next_value();
    (void)edge_table();
    return made;
}

bool Bytebeat::set_code(const std::string& code, std::string& error) {
    std::unique_ptr<Formula> made = Formula::compile(code, settings_.rate, error);
    if (made == nullptr) {
        return false;
    }
    if (t_ > 0.0) { // it starts in the middle
        double left = 0.0;
        double right = 0.0;
        (void)made->evaluate(0.0, left, right);
    }
    formula_ = std::move(made);
    code_ = code;
    step_ = 1;
    load_ = 0.0;
    return true;
}

void Bytebeat::set_settings(const BeatSettings& settings) {
    if (settings.rate != settings_.rate) {
        formula_->set_rate(settings.rate);
        step_ = 1;
    }
    settings_ = settings;
}

void Bytebeat::next_value() {
    if (step_ == 1 || std::fmod(t_, step_) == 0.0) {
        double values[2] = {};
        error_ = formula_->evaluate(t_, values[0], values[1]) ? std::string() : formula_->error();
        for (std::size_t side = 0; side < 2u; ++side) {
            const double value = values[side];
            if (std::isnan(value)) {
                continue; // stays where it was
            }
            switch (settings_.mode) {
            case BeatMode::kFloat:
                value_[side] = static_cast<float>(std::clamp(value, -1.0, 1.0));
                break;
            case BeatMode::kSigned:
                value_[side] =
                    static_cast<float>((formula::to_int32(value) + 128) & 255) / 127.5f - 1.0f;
                break;
            case BeatMode::kBit: value_[side] = static_cast<float>(formula::to_int32(value) & 1) - 0.5f; break;
            case BeatMode::k2048:
                value_[side] = static_cast<float>(formula::to_int32(value) & 2047) / 1023.5f - 1.0f;
                break;
            case BeatMode::kLog:
            case BeatMode::kLogHack:
            case BeatMode::kLogHack2: {
                const bool down = value < 0.0 && settings_.mode != BeatMode::kLog;
                const bool middle = settings_.mode == BeatMode::kLogHack2;
                const double log = std::log2(settings_.mode == BeatMode::kLog ? value : std::fabs(value)) * (middle ? 16.0 : 32.0);
                value_[side] = middle && value == 0.0 ? 0.0f
                    : static_cast<float>(formula::to_int32((down ? -log : log) + (!middle ? 0.0 : down ? -127.0 : 128.0)) & 255)
                        / 127.5f - 1.0f;
                break;
            }
            default:
                value_[side] = static_cast<float>(formula::to_int32(value) & 255) / 127.5f - 1.0f;
                break;
            }
        }
    }
    t_ += 1.0;
    const auto byte = [](float value) {
        return static_cast<std::uint8_t>((value + 1.0f) * 127.5f + 0.5f);
    };
    history_[history_at_] = {byte(value_[0]), byte(value_[1])};
    history_at_ = (history_at_ + 1u) % kHistory;
}

void Bytebeat::set_channel_options(const ChannelOptions& options) {
    const auto wanted = static_cast<BeatSound>(std::clamp(options.beat_sound, 0, static_cast<int>(BeatSound::kCount) - 1));
    if (wanted == sound_) {
        return;
    }
    sound_ = wanted;
    coming_ = {};
    edge_from_ = value_;
    level_ = {value_[0], value_[1]};
    dull_ = value_;
}

double Bytebeat::seek(double seconds) {
    t_ = std::floor(std::max(seconds, 0.0) * settings_.rate);
    return t_ / settings_.rate;
}

// The value changed so many samples ago, 0..1.
void Bytebeat::add_edge(double ago) {
    const float by[2] = {value_[0] - edge_from_[0], value_[1] - edge_from_[1]};
    if (by[0] == 0.0f && by[1] == 0.0f) {
        return;
    }
    edge_from_ = value_;
    const auto& taps = edge_table()[static_cast<std::size_t>(std::clamp(ago, 0.0, 1.0) * kPhases + 0.5)];
    for (std::size_t tap = 0; tap < kTaps; ++tap) {
        std::array<float, 2>& to = coming_[(coming_at_ + tap) % kTaps];
        to[0] += by[0] * taps[tap];
        to[1] += by[1] * taps[tap];
    }
}

bool Bytebeat::render(float* samples, std::size_t frames) {
    static_assert(kTaps == kEdge);
    const Clock::time_point start = Clock::now();
    constexpr float kSettle = 0.0007f; // about 5 Hz
    const double rate = settings_.rate / kOutputRate;
    for (std::size_t i = 0; i < frames; ++i) {
        for (; position_ >= 1.0; position_ -= 1.0) {
            next_value();
            if (sound_ != BeatSound::kRaw) {
                add_edge((position_ - 1.0) / rate);
            }
        }
        position_ += rate;
        std::array<float, 2> now = value_;
        if (sound_ != BeatSound::kRaw) {
            std::array<float, 2>& change = coming_[coming_at_];
            for (std::size_t side = 0; side < 2u; ++side) {
                level_[side] += static_cast<double>(change[side]);
                now[side] = static_cast<float>(level_[side]);
                dull_[side] += 0.42f * (now[side] - dull_[side]); // from 4 kHz on
                now[side] = sound_ == BeatSound::kSoft ? dull_[side] : now[side];
            }
            change = {};
            coming_at_ = (coming_at_ + 1u) % kTaps;
        }
        for (std::size_t side = 0; side < 2u; ++side) {
            steady_[side] += kSettle * (now[side] - steady_[side]);
            samples[2u * i + side] = kLevel * (now[side] - steady_[side]);
        }
    }
    watch_load(seconds_since(start), frames);
    return true;
}

// The other work of a frame needs time, too.
void Bytebeat::watch_load(double seconds, std::size_t frames) {
    constexpr double kMost = 0.55;
    constexpr double kLittle = 0.2;
    constexpr int kSlowest = 3000; // values in a second
    const double now = seconds * kOutputRate / static_cast<double>(std::max<std::size_t>(frames, 1u));
    load_ += 0.2 * (now - load_);
    if (load_ > kMost && settings_.rate / (step_ + 1) >= kSlowest) {
        const int next = std::max(static_cast<int>(std::ceil(step_ * load_ / kMost)), step_ + 1);
        step_ = std::min(next, std::max(settings_.rate / kSlowest, 1));
        load_ = 0.0;
        seconds_calm_ = 0;
    }
    frames_since_ += frames;
    if (frames_since_ >= static_cast<std::size_t>(kOutputRate)) {
        frames_since_ = 0;
        seconds_calm_ = load_ < kLittle ? seconds_calm_ + 1 : 0;
        if (seconds_calm_ >= 5 && step_ > 1) { // an easier part of the music
            --step_;
            seconds_calm_ = 0;
        }
    }
}

} // namespace recca
