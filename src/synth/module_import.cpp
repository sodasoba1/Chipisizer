#include "synth/module_import.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <map>
#include <set>
#include <utility>

namespace chipisizer::synth {
namespace {

// --- What the four formats have in common ---------------------------------------

enum class Fx : std::uint8_t {
    kNone, kArpeggio, kUp, kDown, kGlide, kVibrato, kLouder, kAgain, kCut, kWait, kSpeed, kTempo, kBreak, kJump
};

constexpr int kOff = 255; // instead of a note

struct Cell {
    std::uint8_t note = 0; // 60 plays the sample at its own rate; 0 is none
    std::uint8_t instrument = 0;
    std::int8_t volume = -1; // 0..64
    Fx effect = Fx::kNone;
    int value = 0; // kLouder: change in a tick, times 1; kUp and kDown: sixteenths of a halftone in a tick
};

struct Sample {
    std::string name;
    std::vector<float> data; // empty if it is packed
    std::size_t length = 0;
    std::size_t loop = 0; // where it starts
    std::size_t around = 0; // length of the loop; 0 for none
    double rate = 8363.0;   // at note 60
    int volume = 64;
};

struct Module {
    std::string title;
    int channels = 0;
    int speed = 6;
    int tempo = 125;
    std::vector<int> order; // -1: nothing, -2: the end
    struct Rows {
        int count = 0;
        std::vector<Cell> cells; // row by row
    };
    std::vector<Rows> patterns;
    std::vector<Sample> samples;
    std::vector<std::array<std::uint8_t, 120>> maps; // of each instrument: the sample + 1 of a note
    std::vector<std::array<std::int8_t, 120>> shifts; // the same for how much higher it plays; empty for none
    std::vector<std::string> names;                  // of instruments
    std::vector<int> pans;                           // of channels, 0..127
};

// Reads zeros behind the end.
class Reader {
public:
    explicit Reader(const std::vector<std::uint8_t>& data) : data_(data) {}
    std::size_t size() const { return data_.size(); }
    unsigned byte(std::size_t at) const { return at < data_.size() ? data_[at] : 0u; }
    int small(std::size_t at) const { return static_cast<std::int8_t>(byte(at)); }
    unsigned word(std::size_t at) const { return byte(at) | byte(at + 1u) << 8u; }
    unsigned big(std::size_t at) const { return byte(at) << 8u | byte(at + 1u); }
    std::size_t lot(std::size_t at) const { return static_cast<std::size_t>(word(at)) | static_cast<std::size_t>(word(at + 2u)) << 16u; }
    bool is(std::size_t at, const char* text) const {
        const std::size_t length = std::strlen(text);
        return at + length <= data_.size() && std::memcmp(data_.data() + at, text, length) == 0;
    }
    std::string text(std::size_t at, std::size_t length) const {
        std::string result;
        for (std::size_t i = 0; i < length && byte(at + i) != 0u; ++i) {
            const auto c = static_cast<char>(byte(at + i));
            result += c >= 32 && c < 127 ? c : ' ';
        }
        while (!result.empty() && result.back() == ' ') {
            result.pop_back();
        }
        return result.substr(std::min(result.find_first_not_of(' '), result.size()));
    }

private:
    const std::vector<std::uint8_t>& data_;
};

constexpr std::size_t kHeard = 65536; // of a sample

enum class Coding { kSigned, kUnsigned, kSteps };

void read_sample(const Reader& in, std::size_t at, Sample& sample, bool wide, Coding coding) {
    const std::size_t width = wide ? 2u : 1u;
    const std::size_t count = std::min({sample.length, kHeard, at < in.size() ? (in.size() - at) / width : 0u});
    sample.data.reserve(count);
    int last = 0;
    for (std::size_t i = 0; i < count; ++i) {
        int value = wide ? static_cast<int>(in.word(at + 2u * i)) : static_cast<int>(in.byte(at + i) << 8u);
        if (coding == Coding::kSteps) {
            value = last = (last + value) & 0xFFFF; // 8 bits are the upper half here, so they add up right, too
        } else if (coding == Coding::kUnsigned) {
            value ^= 0x8000;
        }
        sample.data.push_back(static_cast<float>(static_cast<std::int16_t>(value)) / 32768.0f);
    }
    if (sample.loop >= sample.length || sample.around < 2u) {
        sample.loop = sample.around = 0u;
    }
    sample.around = std::min(sample.around, sample.length - sample.loop);
}

// The commands of MOD and XM
void set_effect(Cell& cell, unsigned command, unsigned value, bool even) {
    const int x = static_cast<int>(value >> 4u);
    const int y = static_cast<int>(value & 15u);
    // How far a period goes at this note, if the pitch does not go in even steps
    const double period = 428.0 * std::pow(2.0, (60.0 - (cell.note == 0 || cell.note == kOff ? 60.0 : cell.note)) / 12.0);
    const int slide = even ? static_cast<int>(value)
                           : static_cast<int>(16.0 * 12.0 * std::log2(period / std::max(period - value, period / 4.0)));
    switch (command) {
    case 0x0: cell.effect = value != 0u ? Fx::kArpeggio : Fx::kNone; cell.value = static_cast<int>(value); break;
    case 0x1: cell.effect = Fx::kUp; cell.value = slide; break;
    case 0x2: cell.effect = Fx::kDown; cell.value = slide; break;
    case 0x3: case 0x5: cell.effect = Fx::kGlide; break;
    case 0x4: cell.effect = Fx::kVibrato; cell.value = static_cast<int>(value); break;
    case 0x6: case 0xA: cell.effect = Fx::kLouder; cell.value = x != 0 ? x : -y; break;
    case 0xB: cell.effect = Fx::kJump; cell.value = static_cast<int>(value); break;
    case 0xC: cell.volume = static_cast<std::int8_t>(std::min(value, 64u)); break;
    case 0xD: cell.effect = Fx::kBreak; cell.value = 10 * x + y; break;
    case 0xE:
        if (x == 0x9 || x == 0xC || x == 0xD) {
            cell.effect = x == 0x9 ? Fx::kAgain : x == 0xC ? Fx::kCut : Fx::kWait;
            cell.value = y;
        }
        break;
    case 0xF:
        cell.effect = value == 0u ? Fx::kNone : value < 32u ? Fx::kSpeed : Fx::kTempo;
        cell.value = static_cast<int>(value);
        break;
    case 0x14: cell.note = kOff; break;             // K
    case 0x1B: cell.effect = Fx::kAgain; cell.value = y; break; // R
    default: break;
    }
}

// Those of S3M and IT, as letters
void set_letter(Cell& cell, unsigned letter, unsigned value) {
    const int x = static_cast<int>(value >> 4u);
    const int y = static_cast<int>(value & 15u);
    switch (letter + 'A' - 1u) {
    case 'A': cell.effect = value != 0u ? Fx::kSpeed : Fx::kNone; cell.value = static_cast<int>(value); break;
    case 'B': cell.effect = Fx::kJump; cell.value = static_cast<int>(value); break;
    case 'C': cell.effect = Fx::kBreak; cell.value = 10 * x + y; break;
    case 'D': case 'K': case 'L':
        cell.effect = Fx::kLouder;
        cell.value = y == 0 ? x : x == 0 ? -y : 0;
        break;
    case 'E': case 'F':
        if (value < 0xE0u) {
            cell.effect = letter + 'A' - 1u == 'E' ? Fx::kDown : Fx::kUp;
            cell.value = static_cast<int>(value);
        }
        break;
    case 'G': cell.effect = Fx::kGlide; break;
    case 'H': case 'U': cell.effect = Fx::kVibrato; cell.value = static_cast<int>(value); break;
    case 'J': cell.effect = Fx::kArpeggio; cell.value = static_cast<int>(value); break;
    case 'Q': cell.effect = Fx::kAgain; cell.value = y; break;
    case 'S':
        if (x == 0xC || x == 0xD) {
            cell.effect = x == 0xC ? Fx::kCut : Fx::kWait;
            cell.value = y;
        }
        break;
    case 'T': cell.effect = value >= 32u ? Fx::kTempo : Fx::kNone; cell.value = static_cast<int>(value); break;
    default: break;
    }
}

void one_to_one(Module& module) { // each instrument is a sample
    for (std::size_t i = 0; i < module.samples.size(); ++i) {
        module.maps.emplace_back();
        module.maps.back().fill(static_cast<std::uint8_t>(std::min<std::size_t>(i + 1u, 255u)));
        module.names.push_back(module.samples[i].name);
    }
}

// --- MOD --------------------------------------------------------------------------

int mod_channels(const Reader& in) {
    for (const char* const four : {"M.K.", "M!K!", "FLT4", "N.T."}) {
        if (in.is(1080u, four)) {
            return 4;
        }
    }
    const auto digit = [&](std::size_t at) { return in.byte(at) >= '0' && in.byte(at) <= '9' ? static_cast<int>(in.byte(at)) - '0' : -1; };
    if (in.is(1081u, "CHN") && digit(1080u) > 0) {
        return digit(1080u);
    }
    if (in.is(1082u, "CH") && digit(1080u) >= 0 && digit(1081u) >= 0) {
        return 10 * digit(1080u) + digit(1081u);
    }
    return in.is(1080u, "CD81") || in.is(1080u, "OKTA") || in.is(1080u, "OCTA") ? 8 : 0;
}

bool read_mod(const Reader& in, Module& module) {
    module.channels = mod_channels(in);
    if (module.channels < 1 || module.channels > 32) {
        return false;
    }
    module.title = in.text(0u, 20u);
    int most = 0;
    for (std::size_t i = 0; i < 128u; ++i) {
        most = std::max(most, static_cast<int>(in.byte(952u + i)));
        if (i < std::clamp(in.byte(950u), 1u, 128u)) {
            module.order.push_back(static_cast<int>(in.byte(952u + i)));
        }
    }
    std::size_t at = 1084u;
    for (int pattern = 0; pattern <= most && at < in.size(); ++pattern) {
        Module::Rows rows;
        rows.count = 64;
        for (int cell = 0; cell < 64 * module.channels; ++cell, at += 4u) {
            Cell made;
            const unsigned period = (in.byte(at) & 15u) << 8u | in.byte(at + 1u);
            if (period > 0u) {
                made.note = static_cast<std::uint8_t>(std::clamp(std::lround(60.0 + 12.0 * std::log2(428.0 / period)), 1L, 119L));
            }
            made.instrument = static_cast<std::uint8_t>((in.byte(at) & 0xF0u) | in.byte(at + 2u) >> 4u);
            set_effect(made, in.byte(at + 2u) & 15u, in.byte(at + 3u), false);
            rows.cells.push_back(made);
        }
        module.patterns.push_back(std::move(rows));
    }
    for (std::size_t i = 0; i < 31u; ++i) {
        const std::size_t head = 20u + 30u * i;
        Sample sample;
        sample.name = in.text(head, 22u);
        sample.length = 2u * in.big(head + 22u);
        const int fine = static_cast<int>(in.byte(head + 24u) & 15u);
        sample.rate = 8287.0 * std::pow(2.0, (fine > 7 ? fine - 16 : fine) / 96.0);
        sample.volume = static_cast<int>(std::min(in.byte(head + 25u), 64u));
        sample.loop = 2u * in.big(head + 26u);
        sample.around = 2u * in.big(head + 28u);
        sample.around = sample.around <= 2u ? 0u : sample.around;
        read_sample(in, at, sample, false, Coding::kSigned);
        at += sample.length;
        module.samples.push_back(std::move(sample));
    }
    one_to_one(module);
    for (int channel = 0; channel < module.channels; ++channel) {
        module.pans.push_back(channel % 4 == 0 || channel % 4 == 3 ? 44 : 84);
    }
    return true;
}

// --- XM ---------------------------------------------------------------------------

bool read_xm(const Reader& in, Module& module) {
    if (!in.is(0u, "Extended Module: ")) {
        return false;
    }
    module.title = in.text(17u, 20u);
    module.channels = static_cast<int>(in.word(68u));
    const unsigned patterns = in.word(70u);
    const unsigned instruments = in.word(72u);
    const bool even = (in.word(74u) & 1u) != 0u;
    module.speed = static_cast<int>(in.word(76u));
    module.tempo = static_cast<int>(in.word(78u));
    if (module.channels < 1 || module.channels > 64 || patterns > 256u || instruments > 255u) {
        return false;
    }
    for (std::size_t i = 0; i < std::min(in.word(64u), 256u); ++i) {
        module.order.push_back(static_cast<int>(in.byte(80u + i)));
    }
    std::size_t at = 60u + in.lot(60u);
    for (unsigned pattern = 0; pattern < patterns; ++pattern) {
        Module::Rows rows;
        rows.count = static_cast<int>(std::clamp(in.word(at + 5u), 1u, 256u));
        rows.cells.resize(static_cast<std::size_t>(rows.count * module.channels));
        const std::size_t size = in.word(at + 7u);
        std::size_t from = at + in.lot(at);
        const std::size_t end = std::min(from + size, in.size());
        for (std::size_t cell = 0; cell < rows.cells.size() && from < end; ++cell) {
            const unsigned flags = (in.byte(from) & 0x80u) != 0u ? in.byte(from++) : 0x1Fu;
            const auto part = [&](unsigned bit) { return (flags & bit) != 0u ? in.byte(from++) : 0u; };
            Cell& made = rows.cells[cell];
            const unsigned note = part(1u);
            made.instrument = static_cast<std::uint8_t>(part(2u));
            const unsigned volume = part(4u);
            const unsigned command = part(8u);
            const unsigned value = part(16u);
            made.note = static_cast<std::uint8_t>(note == 97u ? kOff : note >= 1u && note <= 96u ? static_cast<int>(note) + 11 : 0);
            set_effect(made, command, value, even);
            if (volume >= 0x10u && volume <= 0x50u) {
                made.volume = static_cast<std::int8_t>(volume - 0x10u);
            } else if (volume >= 0xF0u && made.effect == Fx::kNone) {
                made.effect = Fx::kGlide;
            } else if (volume >= 0x60u && volume < 0x80u && made.effect == Fx::kNone) {
                made.effect = Fx::kLouder;
                made.value = (volume & 15u) * (volume < 0x70u ? -1 : 1);
            }
        }
        module.patterns.push_back(std::move(rows));
        if (end <= at) {
            return false;
        }
        at = from > end ? from : end;
        at = std::max(at, end);
    }
    for (unsigned number = 0; number < instruments && at < in.size(); ++number) {
        const std::size_t size = in.lot(at);
        const unsigned count = in.word(at + 27u);
        module.names.push_back(in.text(at + 4u, 22u));
        module.maps.emplace_back();
        module.maps.back().fill(0u);
        if (size < 29u || size > in.size() || count > 128u) {
            break;
        }
        const std::size_t map = at + 33u;
        std::size_t head = at + size;
        std::size_t data = head + 40u * count;
        const std::size_t first = module.samples.size();
        for (std::size_t note = 0; note < 96u && count > 0u; ++note) {
            const std::size_t sample = first + std::min(in.byte(map + note), count - 1u);
            module.maps.back()[note + 12u] = static_cast<std::uint8_t>(sample < 255u ? sample + 1u : 0u);
        }
        for (unsigned i = 0; i < count; ++i, head += 40u) {
            Sample sample;
            const unsigned type = in.byte(head + 14u);
            const bool wide = (type & 16u) != 0u;
            const std::size_t bytes = in.lot(head);
            const std::size_t width = wide ? 2u : 1u;
            sample.length = bytes / width;
            sample.loop = in.lot(head + 4u) / width;
            sample.around = (type & 3u) != 0u ? in.lot(head + 8u) / width : 0u;
            sample.volume = static_cast<int>(std::min(in.byte(head + 12u), 64u));
            sample.rate = 8363.0 * std::pow(2.0, (in.small(head + 16u) + in.small(head + 13u) / 128.0) / 12.0);
            sample.name = in.text(head + 18u, 22u);
            read_sample(in, data, sample, wide, Coding::kSteps);
            data += std::min(bytes, in.size());
            module.samples.push_back(std::move(sample));
        }
        at = data;
    }
    return true;
}

// --- S3M --------------------------------------------------------------------------

bool read_s3m(const Reader& in, Module& module) {
    if (!in.is(44u, "SCRM")) {
        return false;
    }
    module.title = in.text(0u, 28u);
    const unsigned orders = in.word(32u);
    const unsigned instruments = in.word(34u);
    const unsigned patterns = in.word(36u);
    const bool plain = in.word(42u) != 1u; // no signs
    module.speed = static_cast<int>(in.byte(49u));
    module.tempo = static_cast<int>(in.byte(50u));
    if (orders > 512u || instruments > 255u || patterns > 256u) {
        return false;
    }
    module.channels = 32;
    for (std::size_t channel = 0; channel < 32u; ++channel) {
        module.pans.push_back((in.byte(64u + channel) & 0x7Fu) < 8u ? 44 : (in.byte(64u + channel) & 0x7Fu) < 16u ? 84 : 64);
    }
    for (std::size_t i = 0; i < orders; ++i) {
        const unsigned order = in.byte(96u + i);
        module.order.push_back(order == 255u ? -2 : order == 254u ? -1 : static_cast<int>(order));
    }
    const std::size_t places = 96u + orders;
    for (unsigned number = 0; number < instruments; ++number) {
        const std::size_t head = 16u * in.word(places + 2u * number);
        Sample sample;
        sample.name = in.text(head + 48u, 28u);
        if (in.byte(head) == 1u) {
            const unsigned flags = in.byte(head + 31u);
            sample.length = in.lot(head + 16u);
            sample.loop = in.lot(head + 20u);
            const std::size_t end = in.lot(head + 24u);
            sample.around = (flags & 1u) != 0u && end > sample.loop ? end - sample.loop : 0u;
            sample.volume = static_cast<int>(std::min(in.byte(head + 28u), 64u));
            sample.rate = std::clamp(static_cast<double>(in.lot(head + 32u)), 500.0, 200000.0);
            const std::size_t data = 16u * (static_cast<std::size_t>(in.byte(head + 13u)) << 16u | in.word(head + 14u));
            if (in.byte(head + 30u) == 0u) {
                read_sample(in, data, sample, (flags & 4u) != 0u, plain ? Coding::kUnsigned : Coding::kSigned);
            }
        } else if (in.byte(head) == 2u) { // of an AdLib: a tone that goes on
            sample.length = 1u << 20u;
        }
        module.samples.push_back(std::move(sample));
    }
    one_to_one(module);
    for (unsigned number = 0; number < patterns; ++number) {
        Module::Rows rows;
        rows.count = 64;
        rows.cells.resize(64u * 32u);
        const std::size_t head = 16u * in.word(places + 2u * (instruments + number));
        std::size_t at = head + 2u;
        for (std::size_t row = 0; head != 0u && row < 64u && at < in.size();) {
            const unsigned what = in.byte(at++);
            if (what == 0u) {
                ++row;
                continue;
            }
            Cell& cell = rows.cells[32u * row + (what & 31u)];
            if ((what & 32u) != 0u) {
                const unsigned note = in.byte(at);
                cell.note = static_cast<std::uint8_t>(note == 254u ? kOff : note == 255u ? 0u : std::min(12u * (note >> 4u) + (note & 15u) + 12u, 119u));
                cell.instrument = static_cast<std::uint8_t>(in.byte(at + 1u));
                at += 2u;
            }
            if ((what & 64u) != 0u) {
                const unsigned volume = in.byte(at++);
                cell.volume = static_cast<std::int8_t>(volume <= 64u ? static_cast<int>(volume) : -1);
            }
            if ((what & 128u) != 0u) {
                set_letter(cell, in.byte(at), in.byte(at + 1u));
                at += 2u;
            }
        }
        module.patterns.push_back(std::move(rows));
    }
    return true;
}

// --- IT ---------------------------------------------------------------------------

// IT packs samples in blocks: differences with as few bits as they need just then.  twice: the
// differences of the differences.
void unpack_sample(const Reader& in, std::size_t at, Sample& sample, bool wide, bool twice) {
    const std::size_t wanted = std::min(sample.length, kHeard);
    const unsigned whole = wide ? 17u : 9u;
    const std::size_t in_block = wide ? 0x4000u : 0x8000u;
    while (sample.data.size() < wanted && at + 2u < in.size()) {
        const std::size_t bytes = in.word(at);
        const std::size_t end = 8u * bytes;
        const std::size_t start = at + 2u;
        std::size_t bit = 0;
        const auto take = [&](unsigned count) {
            unsigned value = 0;
            for (unsigned i = 0; i < count; ++i, ++bit) {
                value |= (in.byte(start + bit / 8u) >> (bit % 8u) & 1u) << i;
            }
            return value;
        };
        unsigned width = whole;
        int first = 0;
        int second = 0;
        for (std::size_t i = 0; i < in_block && sample.data.size() < wanted && bit < end;) {
            unsigned value = take(width);
            const unsigned top = 1u << (width - 1u);
            if (width < 7u) { // the highest bit alone: another width follows
                if (value == top) {
                    const unsigned next = take(wide ? 4u : 3u) + 1u;
                    width = next < width ? next : next + 1u;
                    continue;
                }
            } else if (width < whole) {
                const unsigned border = ((wide ? 0xFFFFu : 0xFFu) >> (whole - width)) - (wide ? 8u : 4u);
                if (value > border && value <= border + (wide ? 16u : 8u)) {
                    value -= border;
                    width = value < width ? value : value + 1u;
                    continue;
                }
            } else if ((value & top) != 0u) {
                width = (value + 1u) & 0xFFu;
                if (width == 0u || width > whole) {
                    return;
                }
                continue;
            }
            int step = static_cast<int>(value);
            if (width < whole && (value & top) != 0u) {
                step -= static_cast<int>(2u * top);
            }
            first += step;
            second += first;
            const int now = twice ? second : first;
            sample.data.push_back(wide ? static_cast<float>(static_cast<std::int16_t>(now)) / 32768.0f
                                       : static_cast<float>(static_cast<std::int8_t>(now)) / 128.0f);
            ++i;
        }
        at = start + bytes;
    }
    if (sample.loop >= sample.length || sample.around < 2u) {
        sample.loop = sample.around = 0u;
    }
    sample.around = std::min(sample.around, sample.length - sample.loop);
}

bool read_it(const Reader& in, Module& module) {
    if (!in.is(0u, "IMPM")) {
        return false;
    }
    module.title = in.text(4u, 26u);
    const unsigned orders = in.word(32u);
    const unsigned instruments = in.word(34u);
    const unsigned samples = in.word(36u);
    const unsigned patterns = in.word(38u);
    const bool by_instrument = (in.word(44u) & 4u) != 0u;
    module.speed = static_cast<int>(in.byte(50u));
    module.tempo = static_cast<int>(in.byte(51u));
    if (orders > 512u || instruments > 255u || samples > 4000u || patterns > 256u) {
        return false;
    }
    module.channels = 64;
    for (std::size_t channel = 0; channel < 64u; ++channel) {
        const unsigned pan = in.byte(64u + channel) & 0x7Fu;
        module.pans.push_back(pan <= 64u ? 24 + static_cast<int>(pan) * 5 / 4 : 64);
    }
    for (std::size_t i = 0; i < orders; ++i) {
        const unsigned order = in.byte(192u + i);
        module.order.push_back(order == 255u ? -2 : order == 254u ? -1 : static_cast<int>(order));
    }
    const std::size_t places = 192u + orders;
    for (unsigned number = 0; number < samples; ++number) {
        const std::size_t head = in.lot(places + 4u * (instruments + number));
        Sample sample;
        const unsigned flags = in.byte(head + 18u);
        sample.name = in.text(head + 20u, 26u);
        if (in.is(head, "IMPS") && (flags & 1u) != 0u) {
            sample.volume = static_cast<int>(std::min(in.byte(head + 19u), 64u));
            sample.length = in.lot(head + 48u);
            sample.loop = in.lot(head + 52u);
            const std::size_t end = in.lot(head + 56u);
            sample.around = (flags & 16u) != 0u && end > sample.loop ? end - sample.loop : 0u;
            sample.rate = std::clamp(static_cast<double>(in.lot(head + 60u)), 500.0, 400000.0);
            if ((flags & 8u) != 0u) {
                unpack_sample(in, in.lot(head + 72u), sample, (flags & 2u) != 0u, (in.byte(head + 46u) & 4u) != 0u);
            } else {
                read_sample(in, in.lot(head + 72u), sample, (flags & 2u) != 0u, (in.byte(head + 46u) & 1u) != 0u ? Coding::kSigned : Coding::kUnsigned);
            }
        }
        module.samples.push_back(std::move(sample));
    }
    if (by_instrument) {
        for (unsigned number = 0; number < instruments; ++number) {
            const std::size_t head = in.lot(places + 4u * number);
            module.names.push_back(in.text(head + 32u, 26u));
            module.maps.emplace_back();
            module.shifts.emplace_back();
            for (std::size_t note = 0; note < 120u; ++note) {
                module.shifts.back()[note] = static_cast<std::int8_t>(static_cast<int>(std::min(in.byte(head + 64u + 2u * note), 119u)) - static_cast<int>(note));
                const unsigned sample = in.byte(head + 65u + 2u * note);
                module.maps.back()[note] = static_cast<std::uint8_t>(sample <= samples ? sample : 0u);
            }
        }
    } else {
        one_to_one(module);
    }
    for (unsigned number = 0; number < patterns; ++number) {
        Module::Rows rows;
        rows.count = 64;
        std::size_t at = in.lot(places + 4u * (instruments + samples + number));
        if (at != 0u) {
            rows.count = static_cast<int>(std::clamp(in.word(at + 2u), 1u, 256u));
        }
        rows.cells.resize(static_cast<std::size_t>(rows.count) * 64u);
        const std::size_t end = at == 0u ? 0u : std::min(at + 8u + in.word(at), in.size());
        at += 8u;
        std::array<unsigned, 64> masks{};
        struct Last {
            unsigned note = 253u;
            unsigned instrument = 0u;
            unsigned volume = 255u;
            unsigned command = 0u;
            unsigned value = 0u;
        };
        std::array<Last, 64> last{};
        for (std::size_t row = 0; row < static_cast<std::size_t>(rows.count) && at < end;) {
            const unsigned what = in.byte(at++);
            if (what == 0u) {
                ++row;
                continue;
            }
            const std::size_t channel = (what - 1u) & 63u;
            unsigned& mask = masks[channel];
            mask = (what & 128u) != 0u ? in.byte(at++) : mask;
            Last& now = last[channel];
            now.note = (mask & 1u) != 0u ? in.byte(at++) : now.note;
            now.instrument = (mask & 2u) != 0u ? in.byte(at++) : now.instrument;
            now.volume = (mask & 4u) != 0u ? in.byte(at++) : now.volume;
            if ((mask & 8u) != 0u) {
                now.command = in.byte(at);
                now.value = in.byte(at + 1u);
                at += 2u;
            }
            Cell& cell = rows.cells[64u * row + channel];
            if ((mask & 0x11u) != 0u) {
                cell.note = static_cast<std::uint8_t>(now.note >= 120u ? (now.note == 253u ? 0 : kOff) : std::max(now.note, 1u));
            }
            if ((mask & 0x22u) != 0u) {
                cell.instrument = static_cast<std::uint8_t>(now.instrument);
            }
            if ((mask & 0x88u) != 0u) {
                set_letter(cell, now.command, now.value);
            }
            if ((mask & 0x44u) != 0u) {
                if (now.volume <= 64u) {
                    cell.volume = static_cast<std::int8_t>(now.volume);
                } else if (now.volume >= 193u && now.volume <= 202u && cell.effect == Fx::kNone) {
                    cell.effect = Fx::kGlide;
                }
            }
        }
        module.patterns.push_back(std::move(rows));
    }
    return true;
}

// --- Listening to the samples ---------------------------------------------------------

// A kind of sound of a chip.  Its loudness over time comes from all notes that have it.
struct Timbre {
    recca::Tone tone; // one moment of it
    std::array<double, 60> curve{}; // hundredths of a second, 1 is the loudest
    std::array<double, 60> weight{};
    double width = 0.0; // of a pulse of the SID, 0..127
    int notes = 0;
};

struct Voice { // of a sample
    bool pitched = false;
    double shift = 0.0; // from its note to the note that is heard
    int drum = -1;      // 0..10, or no drum
    bool short_loop = false; // a wave of a sound chip
    double seconds = 1e9; // at note 60; long if it has a loop
    Machine machine = Machine::kCount; // that suits it; kCount: by its pitch and length
    const char* preset = "";
    const Timbre* timbre = nullptr; // of a sound chip
    bool has_wave = false; // one of a few steps
    std::array<std::int8_t, 32> wave{};
};

// How many samples a wave lasts, or 0 for noise
double period_of(const Sample& sample) {
    const std::vector<float>& data = sample.data;
    const bool wave = sample.around >= 4u && sample.around <= 2048u && sample.loop + sample.around <= data.size();
    if (sample.around >= 4u && sample.around <= 1024u && !wave) {
        return static_cast<double>(sample.around); // packed: the loop is all that is known
    }
    if (wave) { // it can hold the same wave some times
        double power = 1e-9;
        for (std::size_t i = 0; i < sample.around; ++i) {
            power += data[sample.loop + i] * data[sample.loop + i];
        }
        for (std::size_t parts = 32u; parts > 1u; --parts) {
            const std::size_t lag = sample.around / parts;
            if (lag < 4u || sample.around % parts != 0u) {
                continue;
            }
            double apart = 0.0;
            for (std::size_t i = 0; i < sample.around; ++i) {
                const double by = data[sample.loop + i] - data[sample.loop + (i + lag) % sample.around];
                apart += by * by;
            }
            if (apart < 0.12 * power) {
                return static_cast<double>(lag);
            }
        }
        if (sample.around <= 512u) {
            return static_cast<double>(sample.around);
        }
    }
    constexpr std::size_t kWindow = 1600;
    constexpr std::size_t kLongest = 1000;
    if (data.size() < kWindow / 2u) {
        return 0.0;
    }
    const std::size_t window = std::min(kWindow, data.size() / 2u);
    const std::size_t longest = std::min({kLongest, data.size() - window - 1u, window});
    const std::size_t start = std::min(data.size() / 5u, data.size() - window - longest - 1u); // behind the attack
    std::vector<double> same(longest + 1u, 0.0);
    double best = 0.0;
    double before = 1e-9;
    for (std::size_t i = 0; i < window; ++i) {
        before += data[start + i] * data[start + i];
    }
    for (std::size_t lag = 12; lag <= longest; ++lag) {
        double both = 0.0;
        double after = 1e-9;
        for (std::size_t i = 0; i < window; ++i) {
            both += data[start + i] * data[start + i + lag];
            after += data[start + i + lag] * data[start + i + lag];
        }
        same[lag] = both / std::sqrt(before * after);
    }
    std::size_t from = 12; // out of the peak around 0
    while (from < longest && same[from] > 0.3) {
        ++from;
    }
    for (std::size_t lag = from; lag <= longest; ++lag) {
        best = std::max(best, same[lag]);
    }
    if (best < 0.7) {
        return 0.0;
    }
    for (std::size_t lag = from; lag < longest; ++lag) {
        if (same[lag] > 0.92 * best && same[lag] >= same[lag - 1u] && same[lag] >= same[lag + 1u]) {
            const double bend = same[lag - 1u] - 2.0 * same[lag] + same[lag + 1u];
            return static_cast<double>(lag) + (bend < -1e-12 ? 0.5 * (same[lag - 1u] - same[lag + 1u]) / bend : 0.0);
        }
    }
    return 0.0;
}

// In the order of the drum machines: kick, snare, three toms, rim, clap, hats, crash, ride
int drum_by_name(const std::string& name) {
    std::string small;
    for (const char c : name) {
        small += c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    struct Word {
        const char* text;
        int drum;
    };
    static constexpr Word kWords[] = {
        {"kick", 0}, {"bassdrum", 0}, {"bass drum", 0}, {"bdrum", 0}, {"bd", 0}, {"snare", 1}, {"snr", 1}, {"sdrum", 1}, {"sd", 1},
        {"rimshot", 5}, {"rim", 5}, {"stick", 5}, {"clap", 6}, {"openhat", 8}, {"open hat", 8}, {"ohat", 8}, {"hho", 8}, {"ohh", 8}, {"hihat", 7}, {"hi-hat", 7},
        {"hi hat", 7}, {"hat", 7}, {"hh", 7}, {"crash", 9}, {"cymbal", 9}, {"cym", 9}, {"ride", 10}, {"tom", 3}, {"shaker", 7}, {"perc", 5}, {"drum", 0},
    };
    for (const Word& word : kWords) {
        const std::size_t at = small.find(word.text);
        const std::size_t end = at == std::string::npos ? 0u : at + std::strlen(word.text);
        const auto letter = [&](std::size_t place) { return place < small.size() && small[place] >= 'a' && small[place] <= 'z'; };
        // Short ones have to stand alone, so that "sd" is not found in "wisdom".
        if (at != std::string::npos && (std::strlen(word.text) > 3u || ((at == 0u || !letter(at - 1u)) && !letter(end)))) {
            return word.drum;
        }
    }
    return -1;
}

Voice listen(const Sample& sample, const std::string& instrument, std::size_t different_notes) {
    Voice voice;
    const double period = period_of(sample);
    voice.pitched = period > 0.0;
    voice.shift = period > 0.0 ? 9.0 + 12.0 * std::log2(sample.rate / period / 440.0) : 0.0;
    voice.short_loop = sample.around >= 4u && sample.around <= 256u;
    if (voice.short_loop && voice.pitched && sample.loop + static_cast<std::size_t>(period) <= sample.data.size()) { // that wave itself
        float most = 0.01f;
        const auto at = [&](std::size_t i) { return sample.data[sample.loop + i * static_cast<std::size_t>(period) / voice.wave.size()]; };
        float mean = 0.0f;
        for (std::size_t i = 0; i < voice.wave.size(); ++i) {
            mean += at(i) / static_cast<float>(voice.wave.size());
        }
        for (std::size_t i = 0; i < voice.wave.size(); ++i) {
            most = std::max(most, std::fabs(at(i) - mean));
        }
        for (std::size_t i = 0; i < voice.wave.size(); ++i) {
            voice.wave[i] = static_cast<std::int8_t>(std::lround(127.0f * (at(i) - mean) / most));
        }
        voice.has_wave = true;
    }
    voice.seconds = sample.around > 0u ? 1e9 : static_cast<double>(sample.length) / sample.rate;
    voice.drum = drum_by_name(sample.name);
    voice.drum = voice.drum < 0 ? drum_by_name(instrument) : voice.drum;
    if (voice.short_loop && different_notes > 3u) {
        voice.drum = -1; // a tune, whatever its name
    }
    if (voice.drum >= 0 || sample.around > 0u || sample.data.empty() || different_notes > 3u || voice.seconds > 1.5) {
        return voice;
    }
    // No name, but it is short and always on nearly the same note: how bright is it?
    int crossings = 0;
    const std::size_t count = std::min<std::size_t>(sample.data.size(), 6000u);
    for (std::size_t i = 1; i < count; ++i) {
        crossings += (sample.data[i - 1u] < 0.0f) != (sample.data[i] < 0.0f) ? 1 : 0;
    }
    const double bright = crossings * sample.rate / 2.0 / static_cast<double>(std::max<std::size_t>(count, 1u));
    if (!voice.pitched) {
        voice.drum = bright < 350.0 ? 0 : bright < 2200.0 ? 1 : voice.seconds > 0.6 ? 9 : 7;
    } else if (bright < 180.0 && voice.seconds < 0.6 && different_notes <= 1u) {
        voice.drum = 0;
    }
    return voice;
}

// --- From rows to steps ------------------------------------------------------------------

struct Heard { // a channel in one row
    bool starts = false;
    bool sounds = false;
    bool glides = false; // into this note
    int instrument = 0;
    int sample = -1;
    double note = 0.0;
    double volume = 0.0; // 0..64
    Fx effect = Fx::kNone;
    int value = 0;
    int speed = 6;
};

struct Played {
    std::vector<std::vector<Heard>> rows; // of all channels
    double seconds = 0.0;
};

Played play(const Module& module, const std::vector<Voice>& voices) {
    constexpr std::size_t kMostRows = kLongestSong * kSteps * 4u;
    Played played;
    const auto channels = static_cast<std::size_t>(module.channels);
    std::vector<Heard> now(channels);
    std::vector<double> left(channels, 0.0); // seconds of the sample
    std::vector<int> last_sample(channels, 0);
    int speed = std::clamp(module.speed, 1, 31);
    int tempo = std::clamp(module.tempo, 32, 255);
    std::set<std::pair<std::size_t, int>> seen;
    std::size_t place = 0;
    int row = 0;
    while (place < module.order.size() && played.rows.size() < kMostRows) {
        const int pattern = module.order[place];
        if (pattern == -2) {
            break;
        }
        if (pattern < 0 || pattern >= static_cast<int>(module.patterns.size())) {
            ++place;
            continue;
        }
        const Module::Rows& rows = module.patterns[static_cast<std::size_t>(pattern)];
        if (row >= rows.count) {
            row = 0;
            ++place;
            continue;
        }
        if (!seen.insert({place, row}).second) {
            break; // it goes around
        }
        const Cell* const cells = rows.cells.data() + static_cast<std::size_t>(row) * channels;
        int jump = -1;
        int next_row = -1;
        for (std::size_t channel = 0; channel < channels; ++channel) {
            const Cell& cell = cells[channel];
            speed = cell.effect == Fx::kSpeed ? std::clamp(cell.value, 1, 31) : speed;
            tempo = cell.effect == Fx::kTempo ? std::clamp(cell.value, 32, 255) : tempo;
            jump = cell.effect == Fx::kJump ? cell.value : jump;
            next_row = cell.effect == Fx::kBreak ? cell.value : next_row;
        }
        const double row_seconds = speed * 2.5 / tempo;
        for (std::size_t channel = 0; channel < channels; ++channel) {
            const Cell& cell = cells[channel];
            Heard& heard = now[channel];
            heard.starts = heard.glides = false;
            heard.effect = cell.effect;
            heard.value = cell.value;
            heard.speed = speed;
            if (cell.instrument > 0u) {
                last_sample[channel] = cell.instrument;
            }
            if (cell.note == kOff) {
                heard.sounds = false;
            } else if (cell.note > 0u) {
                const int instrument = last_sample[channel];
                const bool known = instrument >= 1 && instrument <= static_cast<int>(module.maps.size());
                const int sample = known ? module.maps[static_cast<std::size_t>(instrument - 1)][std::min<std::size_t>(cell.note, 119u)] - 1 : -1;
                if (sample >= 0 && sample < static_cast<int>(module.samples.size()) && module.samples[static_cast<std::size_t>(sample)].length > 0u) {
                    const Voice& voice = voices[static_cast<std::size_t>(sample)];
                    heard.glides = cell.effect == Fx::kGlide && heard.sounds;
                    heard.starts = heard.sounds = true;
                    heard.instrument = instrument;
                    heard.sample = sample;
                    const int moved = module.shifts.empty() ? 0
                        : module.shifts[static_cast<std::size_t>(instrument - 1)][std::min<std::size_t>(cell.note, 119u)];
                    heard.note = cell.note + moved + voice.shift;
                    if (cell.instrument > 0u) {
                        heard.volume = module.samples[static_cast<std::size_t>(sample)].volume;
                    }
                    left[channel] = voice.seconds * std::pow(2.0, (60.0 - cell.note) / 12.0);
                }
            } else if (cell.instrument > 0u && heard.sample >= 0) {
                heard.volume = module.samples[static_cast<std::size_t>(heard.sample)].volume;
            }
            heard.volume = cell.volume >= 0 ? cell.volume : heard.volume;
        }
        played.rows.push_back(now);
        played.seconds += row_seconds;
        for (std::size_t channel = 0; channel < channels; ++channel) {
            Heard& heard = now[channel];
            left[channel] -= row_seconds;
            heard.volume = heard.effect == Fx::kLouder ? std::clamp(heard.volume + heard.value * (speed - 1), 0.0, 64.0) : heard.volume;
            heard.sounds = heard.sounds && left[channel] > 0.0 && heard.effect != Fx::kCut;
        }
        ++row;
        if (jump >= 0 || next_row >= 0) {
            place = jump >= 0 ? static_cast<std::size_t>(jump) : place + 1u;
            row = std::max(next_row, 0);
            if (place < module.order.size() && module.order[place] >= 0 && module.order[place] < static_cast<int>(module.patterns.size())
                && row >= module.patterns[static_cast<std::size_t>(module.order[place])].count) {
                row = 0;
            }
        }
    }
    return played;
}

// One voice of a track: a channel while it plays one instrument
using Line = std::pair<std::size_t, int>;

struct Group {
    std::vector<Line> lines;
    std::set<std::size_t> starts; // steps
    double pitch = 0.0;           // sums
    double volume = 0.0;
    double loudest = 1.0;
    double held = 0.0;
    int count = 0;

    double share(double sum) const { return sum / std::max(count, 1); }
};

std::size_t shared_starts(const Group& a, const Group& b) {
    return static_cast<std::size_t>(std::count_if(b.starts.begin(), b.starts.end(), [&](std::size_t step) { return a.starts.count(step) != 0u; }));
}

void put_together(Group& into, const Group& other) {
    into.lines.insert(into.lines.end(), other.lines.begin(), other.lines.end());
    into.starts.insert(other.starts.begin(), other.starts.end());
    into.pitch += other.pitch;
    into.volume += other.volume;
    into.loudest = std::max(into.loudest, other.loudest);
    into.held += other.held;
    into.count += other.count;
}

int preset_with(Machine machine, const char* word) {
    for (int preset = 0; preset < preset_count(machine); ++preset) {
        if (std::string(preset_name(machine, preset)).find(word) != std::string::npos) {
            return preset;
        }
    }
    return 0;
}

// The knobs for a loudness that falls to a level and stays there
void fit_envelope(Track& track, const Timbre& timbre, int decay, double low, double high) {
    double least = 1e9;
    for (int fall = 0; fall <= kKnobMax; fall += 6) {
        const double time = low * std::pow(high / low, static_cast<double>(fall) / kKnobMax);
        for (int stay = 0; stay <= kKnobMax; stay += 6) {
            const double level = static_cast<double>(stay) / kKnobMax;
            double apart = 0.0;
            for (std::size_t i = 0; i < timbre.curve.size(); ++i) {
                if (timbre.weight[i] > 0.0) {
                    const double is = level + (1.0 - level) * std::exp(-6.9078 * static_cast<double>(i) / 100.0 / time);
                    apart += timbre.weight[i] * std::pow(is - timbre.curve[i] / timbre.weight[i], 2.0);
                }
            }
            if (apart < least) {
                least = apart;
                track.knobs[static_cast<std::size_t>(decay)] = static_cast<std::uint8_t>(fall);
                track.knobs[static_cast<std::size_t>(decay + 1)] = static_cast<std::uint8_t>(stay);
            }
        }
    }
    track.knobs[static_cast<std::size_t>(decay + 2)] = 12; // a chip is silent at once
}

// The machine that has this chip, set to the same sound
void choose_chip(Track& track, const Timbre& timbre) {
    using Chip = recca::Tone::Chip;
    using Kind = recca::Tone::Kind;
    const recca::Tone& tone = timbre.tone;
    if (tone.kind == Kind::kFm) {
        track.set_machine(Machine::kFm1);
        constexpr const char* kNames[10] = {"CHAIN", "TWO TO ONE", "SIDE", "BRANCH", "TWO PAIRS", "ONE TO ALL", "ONE PAIR", "ORGAN", "FM", "TWO SINES"};
        int bright = 0;
        track.fm = fm_from_chip(tone.fm, std::string("CHIP ") + std::string(kNames[std::min<unsigned>(tone.fm.algorithm, 9u)]).substr(0, 5), bright);
        track.knobs[0] = static_cast<std::uint8_t>(64 + 4 * bright);
        track.knobs[1] = 73; // one step more, as those chips have it
        track.knobs[10] = 0;
        return;
    }
    if (tone.kind == Kind::kWave) {
        track.set_machine(tone.chip == Chip::kN163 ? Machine::kN163 : tone.chip == Chip::kDisk ? Machine::kDisk : Machine::kScc);
        track.wave = tone.wave;
        track.knobs[0] = track.knobs[1] = 8; // OWN WAVE
        track.knobs[3] = 0;                  // no second voice
        track.knobs[4] = 0;                  // no whine, no bending
        track.knobs[5] = 0;
        track.knobs[6] = 0;
        fit_envelope(track, timbre, 7, 0.03, 7.0);
        return;
    }
    const bool saw = tone.kind == Kind::kSaw;
    const bool triangle = tone.kind == Kind::kTriangle;
    switch (tone.chip) {
    case Chip::kNone: // the SID
        track.set_machine(Machine::kSid);
        apply_preset(track, 0);
        track.knobs[0] = triangle ? 0 : saw ? 1 : 2;
        track.knobs[1] = static_cast<std::uint8_t>(std::clamp((std::min(timbre.width, 127.0 - timbre.width) / 127.0 - 0.05) / 0.45 * 127.0, 0.0, 127.0));
        track.knobs[2] = 12;
        track.knobs[3] = 110;
        track.knobs[4] = 10;
        fit_envelope(track, timbre, 5, 0.04, 5.0);
        track.knobs[10] = 0;
        break;
    case Chip::kAy:
        track.set_machine(Machine::kAy);
        track.knobs[0] = std::min<std::uint8_t>(tone.shape, 6);
        fit_envelope(track, timbre, 5, 0.03, 7.0);
        track.knobs[8] = 0;
        break;
    default:
        track.set_machine(tone.chip == Chip::kGameBoy ? Machine::kGameBoy : tone.chip == Chip::kSega ? Machine::kMasterSystem : Machine::kNes);
        track.knobs[0] = triangle ? 4 : saw ? 7 : tone.chip == Chip::kSega ? (tone.shape == 0u ? 2 : 0) : std::min<std::uint8_t>(tone.shape, 3);
        fit_envelope(track, timbre, 2, 0.04, 5.0);
        track.knobs[7] = 0;
        break;
    }
}

// A machine that is a little like the samples
void choose_machine(Track& track, const Group& group, const Voice& voice, int number) {
    const double pitch = group.share(group.pitch);
    const double held = group.share(group.held);
    constexpr Machine kChips[] = {Machine::kNes, Machine::kGameBoy, Machine::kPcEngine, Machine::kMasterSystem};
    const bool low = pitch < 47.0;
    if (voice.timbre != nullptr) {
        choose_chip(track, *voice.timbre);
        return;
    }
    if (voice.has_wave) {
        track.set_machine(Machine::kScc);
        track.wave = voice.wave;
        track.knobs[0] = track.knobs[1] = 8;
        track.knobs[3] = track.knobs[5] = track.knobs[6] = 0;
        track.knobs[7] = 110;
        track.knobs[8] = 110;
        track.knobs[9] = 15;
        return;
    }
    if (voice.machine != Machine::kCount) {
        track.set_machine(voice.machine);
        apply_preset(track, preset_with(voice.machine, low ? "BASS" : voice.preset));
        return;
    }
    const Machine machine = voice.short_loop ? (low ? Machine::kSid : kChips[number % 4])
        : low ? Machine::kAnalog : held > 7.0 ? Machine::kJuno : voice.seconds < 1.2 ? Machine::kPluck
        : number % 2 == 0 ? Machine::kSuperSaw : Machine::kAnalog;
    track.set_machine(machine);
    apply_preset(track, low ? preset_with(machine, "BASS") : 0);
}

bool same_step(const Step& a, const Step& b) {
    return a.note == b.note && a.accent == b.accent && a.slide == b.slide && a.hits == b.hits && a.accents == b.accents && a.effect == b.effect
        && a.value == b.value;
}

// What a row does, as an effect of the studio.  each: rows in a step
void set_step_effect(Step& step, const Heard& heard, double loudest, int each) {
    const auto ticks = [&](int value) { return static_cast<std::uint8_t>(std::clamp((value * kTicks + heard.speed / 2) / std::max(heard.speed * each, 1), 1, kTicks - 1)); };
    switch (heard.effect) {
    case Fx::kArpeggio: step.effect = StepEffect::kArpeggio; step.value = static_cast<std::uint8_t>(heard.value & 255); return;
    case Fx::kUp:
    case Fx::kDown:
        if (heard.value > 0) {
            step.effect = heard.effect == Fx::kUp ? StepEffect::kUp : StepEffect::kDown;
            step.value = static_cast<std::uint8_t>(std::clamp(heard.value * (heard.speed - 1), 1, 255));
            return;
        }
        break;
    case Fx::kVibrato:
        if ((heard.value & 15) != 0) {
            step.effect = StepEffect::kVibrato;
            step.value = static_cast<std::uint8_t>((std::clamp(heard.value >> 4, 1, 15) << 4) | std::clamp((heard.value & 15) / 2, 1, 15));
            return;
        }
        break;
    case Fx::kAgain:
        if (heard.value > 0 && heard.value < heard.speed) {
            step.effect = StepEffect::kAgain;
            step.value = ticks(heard.value);
            return;
        }
        break;
    case Fx::kCut: step.effect = StepEffect::kCut; step.value = ticks(heard.value); return;
    case Fx::kWait: step.effect = StepEffect::kWait; step.value = ticks(heard.value); return;
    default: break;
    }
    const double part = heard.volume / loudest;
    if (part < 0.9 && step.note != 0) {
        step.effect = StepEffect::kLoud;
        step.value = static_cast<std::uint8_t>(std::clamp(std::lround(part * 127.0), 0L, 127L));
    }
}

void write_down(const Module& module, const std::vector<Voice>& voices, const Played& played, std::size_t least_rows, ImportedSong& result) {
    result = {};
    Song& song = result.song;
    song.name = module.title.empty() ? "IMPORTED" : module.title;
    // A row is a step, or two rows are one if it is too fast for that.
    double tempo = 15.0 * static_cast<double>(played.rows.size()) / played.seconds;
    std::size_t each = 1;
    std::size_t times = 1; // steps for one row
    while (tempo > kFastest || each < least_rows) {
        tempo /= 2.0;
        each *= 2u;
    }
    while (tempo < kSlowest) {
        tempo *= 2.0;
        times *= 2u;
    }
    song.tempo = std::clamp(static_cast<int>(std::lround(tempo)), kSlowest, kFastest);
    const std::size_t steps = std::min(played.rows.size() * times / each, static_cast<std::size_t>(kLongestSong) * kSteps);
    result.cut = steps < played.rows.size() * times / each;
    // The row of a step where a note starts, if there is one
    const auto heard_at = [&](std::size_t step, std::size_t channel) -> std::pair<const Heard*, std::size_t> {
        const std::size_t row = step * each / times;
        for (std::size_t i = 0; i < each && row + i < played.rows.size(); ++i) {
            if (played.rows[row + i][channel].starts && step % times == 0u) {
                return {&played.rows[row + i][channel], i};
            }
        }
        return {&played.rows[row][channel], 0u};
    };

    // Which lines there are
    std::map<Line, Group> lines;
    std::vector<std::vector<std::pair<const Heard*, std::size_t>>> hits(steps);
    int drum_notes = 0;
    double drum_volume = 1.0;
    for (std::size_t channel = 0; channel < static_cast<std::size_t>(module.channels); ++channel) {
        Group* last = nullptr;
        for (std::size_t step = 0; step < steps; ++step) {
            const auto [heard, late] = heard_at(step, channel);
            const bool starts = heard->starts && step % times == 0u;
            if (starts && voices[static_cast<std::size_t>(heard->sample)].drum >= 0) {
                last = nullptr;
                if (heard->volume > 0.0) {
                    hits[step].push_back({heard, late});
                    drum_volume = std::max(drum_volume, heard->volume);
                    ++drum_notes;
                }
                continue;
            }
            if (starts) {
                last = &lines[{channel, heard->sample}];
                last->lines = {{channel, heard->sample}};
                last->starts.insert(step);
                last->pitch += heard->note;
                last->volume += heard->volume;
                last->loudest = std::max(last->loudest, heard->volume);
                ++last->count;
            } else if (last != nullptr && heard->sounds) {
                last->held += 1.0;
            }
        }
    }
    if (each > 1u) { // of two that start in one step only the first is heard
        for (std::size_t row = 0; row < std::min(played.rows.size(), steps * each); ++row) {
            for (std::size_t channel = 0; channel < static_cast<std::size_t>(module.channels); ++channel) {
                const auto [heard, late] = heard_at(row / each, channel);
                result.missed += played.rows[row][channel].starts && (!heard->starts || late != row % each) ? 1 : 0;
            }
        }
    }
    std::vector<Group> groups;
    for (auto& line : lines) {
        groups.push_back(std::move(line.second));
        result.notes += groups.back().count;
    }
    result.notes += drum_notes;
    if (result.notes == 0) {
        return;
    }
    const auto larger = [](const Group& a, const Group& b) { return a.count > b.count; };
    std::stable_sort(groups.begin(), groups.end(), larger);
    // The same sample on another channel can go into the same track if both hardly meet.
    for (std::size_t i = 0; i < groups.size(); ++i) {
        for (std::size_t other = i + 1u; other < groups.size();) {
            if (groups[i].lines.front().second == groups[other].lines.front().second
                && shared_starts(groups[i], groups[other]) * 25u <= groups[other].starts.size()) {
                put_together(groups[i], groups[other]);
                groups.erase(groups.begin() + static_cast<std::ptrdiff_t>(other));
            } else {
                ++other;
            }
        }
    }
    std::stable_sort(groups.begin(), groups.end(), larger);
    const std::size_t room = static_cast<std::size_t>(kTracks) - (drum_notes > 0 ? 1u : 0u);
    while (groups.size() > room) { // the smallest one goes to where it disturbs least
        const Group last = std::move(groups.back());
        groups.pop_back();
        std::size_t best = groups.size();
        double least = 0.2; // of its notes
        for (std::size_t i = 0; i < groups.size(); ++i) {
            const double far = std::fabs(groups[i].share(groups[i].pitch) - last.share(last.pitch)) / 240.0;
            const Timbre* const one = voices[static_cast<std::size_t>(groups[i].lines.front().second)].timbre;
            const Timbre* const two = voices[static_cast<std::size_t>(last.lines.front().second)].timbre;
            const bool unlike = one != nullptr && two != nullptr && (one->tone.chip != two->tone.chip || one->tone.kind != two->tone.kind);
            const double lost = (unlike ? 0.1 : 0.0) + static_cast<double>(shared_starts(groups[i], last)) / static_cast<double>(std::max<std::size_t>(last.starts.size(), 1u)) + far;
            if (lost < least) {
                least = lost;
                best = i;
            }
        }
        if (best < groups.size()) {
            result.left_out += static_cast<int>(shared_starts(groups[best], last));
            put_together(groups[best], last);
        } else {
            result.left_out += last.count;
        }
    }
    // Low ones first, as in a band
    std::stable_sort(groups.begin(), groups.end(), [](const Group& a, const Group& b) { return a.share(a.pitch) < b.share(b.pitch); });

    // Write it down, all steps in a row at first
    std::vector<std::vector<Step>> written(static_cast<std::size_t>(kTracks), std::vector<Step>(steps));
    const auto wait_of = [&](std::size_t late, Step& step) {
        if (late > 0u && step.effect == StepEffect::kNone) {
            step.effect = StepEffect::kWait;
            step.value = static_cast<std::uint8_t>(std::clamp<std::size_t>(late * kTicks / each, 1u, kTicks - 1u));
        }
    };
    std::size_t number = 0;
    if (drum_notes > 0) {
        Track& track = song.tracks[number];
        bool chip = false;
        for (std::size_t step = 0; step < steps; ++step) {
            Step& to = written[number][step];
            for (const auto& [heard, late] : hits[step]) {
                const auto bit = static_cast<std::uint16_t>(1u << voices[static_cast<std::size_t>(heard->sample)].drum);
                to.hits = static_cast<std::uint16_t>(to.hits | bit);
                chip = chip || module.samples[static_cast<std::size_t>(heard->sample)].around > 0u;
                if (heard->effect == Fx::kAgain || heard->effect == Fx::kWait) {
                    set_step_effect(to, *heard, drum_volume, static_cast<int>(each));
                }
                if (hits[step].size() == 1u) {
                    wait_of(late, to);
                }
            }
        }
        track.set_machine(chip ? Machine::kDrumsChip : Machine::kDrums909);
        apply_preset(track, 0);
        ++number;
    }
    for (const Group& group : groups) {
        Track& track = song.tracks[number];
        const Line& main = group.lines.front();
        choose_machine(track, group, voices[static_cast<std::size_t>(main.second)], static_cast<int>(number));
        track.knobs[kMachineKnobs + kPan] = static_cast<std::uint8_t>(main.first < module.pans.size() ? module.pans[main.first] : 64);
        std::uint8_t& loud = track.knobs[kMachineKnobs + kVolume];
        loud = static_cast<std::uint8_t>(std::clamp(static_cast<double>(loud) * (0.55 + 0.45 * std::min(group.share(group.volume) / 64.0, 1.0)), 24.0, 127.0));
        const std::set<Line> own(group.lines.begin(), group.lines.end());
        std::vector<Step>& to = written[number];
        std::size_t channel = 0; // that sounds here now
        int note = 0;
        for (std::size_t step = 0; step < steps; ++step) {
            const Heard* start = nullptr;
            std::size_t late = 0;
            for (const Line& line : group.lines) { // the loudest one that starts here
                const auto [heard, when] = heard_at(step, line.first);
                if (heard->starts && step % times == 0u && heard->sample == line.second && (start == nullptr || heard->volume > start->volume)) {
                    start = heard;
                    late = when;
                    channel = line.first;
                }
            }
            Step& now = to[step];
            if (start != nullptr) {
                note = std::clamp(static_cast<int>(std::lround(start->note)), 1, 127);
                now.note = static_cast<std::uint8_t>(note);
                set_step_effect(now, *start, group.loudest, static_cast<int>(each));
                wait_of(late, now);
                if (step > 0u && start->glides && to[step - 1u].note != 0) {
                    to[step - 1u].slide = true;
                }
                continue;
            }
            const Heard& goes_on = *heard_at(step, channel).first;
            if (note != 0 && step > 0u && goes_on.sounds && !goes_on.starts && goes_on.volume > 1.0 && own.count({channel, goes_on.sample}) != 0u) {
                now.note = static_cast<std::uint8_t>(note);
                to[step - 1u].slide = true;
                set_step_effect(now, goes_on, group.loudest, static_cast<int>(each));
            } else {
                note = 0;
            }
        }
        ++number;
    }

    // Sixteen steps are a pattern, and those that are the same are one.
    song.order.clear();
    int patterns = 0;
    for (std::size_t from = 0; from < steps; from += kSteps) {
        const auto step_at = [&](std::size_t track, std::size_t step) { return from + step < steps ? written[track][from + step] : Step{}; };
        int found = 0;
        for (; found < patterns; ++found) {
            bool same = true;
            for (std::size_t track = 0; track < static_cast<std::size_t>(kTracks) && same; ++track) {
                const Pattern& pattern = song.tracks[track].patterns[static_cast<std::size_t>(found)];
                for (std::size_t step = 0; step < static_cast<std::size_t>(kSteps) && same; ++step) {
                    same = same_step(pattern[step], step_at(track, step));
                }
            }
            if (same) {
                break;
            }
        }
        if (found == patterns) {
            if (patterns == kPatterns) {
                result.cut = true;
                break;
            }
            for (std::size_t track = 0; track < static_cast<std::size_t>(kTracks); ++track) {
                for (std::size_t step = 0; step < static_cast<std::size_t>(kSteps); ++step) {
                    song.tracks[track].patterns[static_cast<std::size_t>(patterns)][step] = step_at(track, step);
                }
            }
            ++patterns;
        }
        song.order.push_back(static_cast<std::uint8_t>(found));
    }
}

// --- Listening to a sound chip ----------------------------------------------------------

constexpr int kLooks = 100; // in a second
constexpr float kAudible = 0.09f; // one of fifteen is what is left of a note

struct Event {
    int start = 0; // in looks
    int end = 0;
    int drum = -1;
    int timbre = 0; // if it is no drum
    double note = 0.0;
    float volume = 0.0f;
    int chord = 0; // of an arpeggio, as in the tracker
};

bool same_sound(const recca::Tone& a, const recca::Tone& b) {
    using Kind = recca::Tone::Kind;
    if (a.chip != b.chip || a.kind != b.kind) {
        return false;
    }
    if (a.kind == Kind::kWave) {
        double product = 0.0;
        double one = 1.0;
        double two = 1.0;
        for (std::size_t i = 0; i < a.wave.size(); ++i) {
            product += a.wave[i] * b.wave[i];
            one += a.wave[i] * a.wave[i];
            two += b.wave[i] * b.wave[i];
        }
        return product > 0.93 * std::sqrt(one * two);
    }
    if (a.kind == Kind::kFm) { // drivers turn the first part a little brighter or duller
        bool same = a.fm.algorithm == b.fm.algorithm && a.fm.feedback == b.fm.feedback;
        for (std::size_t i = 0; i < a.fm.parts.size() && same; ++i) {
            recca::FmTone::Part part = b.fm.parts[i];
            const int apart = std::abs(static_cast<int>(part.softer) - static_cast<int>(a.fm.parts[i].softer));
            part.softer = a.fm.parts[i].softer;
            part.detune = a.fm.parts[i].detune;
            same = apart <= 5 && part == a.fm.parts[i];
        }
        return same;
    }
    return a.chip == recca::Tone::Chip::kNone || a.kind != Kind::kPulse || a.shape == b.shape || (a.chip == recca::Tone::Chip::kNes && a.shape + b.shape == 4); // 25 and 75 % sound the same
}

double note_of(double hertz) { return hertz > 8.0 ? 69.0 + 12.0 * std::log2(hertz / 440.0) : 0.0; }

int drum_of_noise(double hertz, int looks) {
    return hertz > 45000.0 ? (looks > 22 ? 8 : 7) : hertz > 9000.0 ? (looks > 60 ? 9 : 1) : 0;
}

// Cuts what one channel did into notes.
std::vector<Event> find_events(const std::vector<recca::Tone>& tones, std::vector<double>& samples, std::vector<Timbre>& timbres) {
    std::vector<Event> events;
    const int count = static_cast<int>(tones.size());
    const auto at = [&](int look) -> const recca::Tone& { return tones[static_cast<std::size_t>(std::clamp(look, 0, count - 1))]; };
    const auto pitch = [&](int look) { return note_of(at(look).hertz); };
    int start = -1;
    std::vector<double> known; // pitches of this note: of its arpeggio, or where it shook to
    const auto finish = [&](int end) {
        if (start < 0 || end <= start) {
            return;
        }
        Event event;
        event.start = start;
        event.end = end;
        std::array<int, 8> kinds{};
        std::vector<double> pitches;
        for (int look = start; look < std::min(end, start + 40); ++look) {
            const recca::Tone& tone = at(look);
            ++kinds[static_cast<std::size_t>(tone.kind)];
            event.volume = std::max(event.volume, tone.volume);
            if (tone.kind != recca::Tone::Kind::kNoise && tone.kind != recca::Tone::Kind::kSample) {
                pitches.push_back(note_of(tone.hertz));
            }
        }
        if (at(start).kind == recca::Tone::Kind::kDrum) {
            event.drum = std::clamp(static_cast<int>(at(start).hertz), 0, static_cast<int>(kDrums) - 1);
            events.push_back(event);
            return;
        }
        const auto kind = static_cast<recca::Tone::Kind>(std::max_element(kinds.begin(), kinds.end()) - kinds.begin());
        const int looks = end - start;
        if (kind == recca::Tone::Kind::kSample) {
            const double which = at(start).hertz;
            const auto found = std::find(samples.begin(), samples.end(), which);
            constexpr int kDrumsOfSamples[] = {0, 1, 3, 2, 6, 4, 5};
            event.drum = kDrumsOfSamples[static_cast<std::size_t>(found - samples.begin()) % std::size(kDrumsOfSamples)];
            if (found == samples.end()) {
                samples.push_back(which);
            }
            events.push_back(event);
            return;
        }
        // Many tunes make a drum from noise and a tone that falls.
        const int noisy = kinds[static_cast<std::size_t>(recca::Tone::Kind::kNoise)];
        if (kind == recca::Tone::Kind::kNoise || (noisy > 0 && looks <= 14)) {
            double hertz = 0.0;
            for (int look = start; look < std::min(end, start + 4); ++look) {
                hertz = at(look).kind == recca::Tone::Kind::kNoise ? std::max(hertz, at(look).hertz) : hertz;
            }
            event.drum = drum_of_noise(hertz, looks);
            events.push_back(event);
            return;
        }
        if (looks <= 16 && pitches.size() >= 4u && pitches.front() - pitches[std::min<std::size_t>(pitches.size() - 1u, 7u)] > 7.0) {
            event.drum = note_of(at(start).hertz) > 62.0 ? 3 : 0; // a tom or a kick
            events.push_back(event);
            return;
        }
        // Its sound: the one that it has for the longest time, as the first moment often has another
        std::array<int, 256> shapes{};
        for (int look = start; look < std::min(end, start + 40); ++look) {
            shapes[at(look).shape] += at(look).kind == kind ? 1 : 0;
        }
        const auto shape = static_cast<std::uint8_t>(std::max_element(shapes.begin(), shapes.end()) - shapes.begin());
        int typical = start;
        while (typical + 1 < end && (typical < start + 2 || at(typical).kind != kind || (kind == recca::Tone::Kind::kPulse && at(typical).shape != shape))) {
            ++typical;
        }
        recca::Tone sound = at(typical);
        sound.kind = kind;
        sound.shape = shape;
        const auto known_one = std::find_if(timbres.begin(), timbres.end(), [&](const Timbre& each) { return same_sound(each.tone, sound); });
        event.timbre = static_cast<int>(known_one - timbres.begin());
        if (known_one == timbres.end()) {
            timbres.emplace_back();
            timbres.back().tone = sound;
        }
        // An arpeggio has few pitches that take turns.
        std::map<int, int> often;
        int turns = 0;
        for (std::size_t i = 0; i < pitches.size(); ++i) {
            ++often[static_cast<int>(std::lround(pitches[i]))];
            turns += i > 0u && std::fabs(pitches[i] - pitches[i - 1u]) > 1.5 ? 1 : 0;
        }
        std::vector<int> chord;
        for (const auto& [note, times] : often) {
            if (times * 6 >= static_cast<int>(pitches.size()) && times >= 2) {
                chord.push_back(note);
            }
        }
        if (turns >= 3 && chord.size() >= 2u && chord.back() - chord.front() <= 27) {
            event.note = chord.front();
            const int second = std::min(chord[1] - chord[0], 15);
            const int third = chord.size() > 2u ? std::min(chord[2] - chord[0], 15) : 0;
            event.chord = second << 4 | third;
        } else {
            std::vector<double> sorted(pitches.begin() + (pitches.size() > 6u ? 2 : 0), pitches.end());
            std::sort(sorted.begin(), sorted.end());
            event.note = sorted.empty() ? 0.0 : sorted[sorted.size() / 2u];
        }
        if (event.note >= 12.0 && event.note < 127.0) {
            events.push_back(event);
            Timbre& timbre = timbres[static_cast<std::size_t>(event.timbre)];
            ++timbre.notes;
            timbre.width += (static_cast<double>(shape) - timbre.width) / timbre.notes;
            for (std::size_t i = 0; i < timbre.curve.size() && start + static_cast<int>(i) < end; ++i) {
                timbre.curve[i] += static_cast<double>(at(start + static_cast<int>(i)).volume) / static_cast<double>(std::max(event.volume, 0.01f));
                timbre.weight[i] += 1.0;
            }
        }
    };
    float lowest = 0.0f; // since the note began, and a moment ago
    for (int look = 0; look < count; ++look) {
        const recca::Tone& tone = at(look);
        const bool sounds = tone.volume > kAudible;
        if (!sounds) {
            finish(look);
            start = -1;
            continue;
        }
        const bool pitched = tone.kind != recca::Tone::Kind::kNoise && tone.kind != recca::Tone::Kind::kSample && tone.kind != recca::Tone::Kind::kDrum;
        const double now = pitched ? pitch(look) : 0.0;
        const bool tells = tone.strikes != 0u || at(0).strikes != at(count - 1).strikes; // the chip knows when a note starts
        bool begins = start < 0 || (look > 0 && tone.strikes != at(look - 1).strikes);
        if (!begins && look - start >= 4) {
            begins = !tells && tone.volume > lowest + 0.22f; // struck again
            const bool new_one = pitched && std::none_of(known.begin(), known.end(), [&](double each) { return std::fabs(each - now) < 0.8; });
            // Where a slide ends, not on its way
            const bool stands = std::fabs(pitch(look + 2) - now) < 0.35 || std::fabs(pitch(look + 1) - now) > 1.5;
            begins = begins || (new_one && look - start >= 8 && stands);
            begins = begins || (tone.kind == recca::Tone::Kind::kSample && tone.hertz != at(look - 1).hertz);
        }
        if (begins) {
            finish(look);
            start = look;
            known.clear();
            lowest = tone.volume;
        }
        lowest = std::min(lowest, tone.volume);
        if (pitched && look - start < 12 && known.size() < 12u) {
            known.push_back(now);
        }
    }
    finish(count);
    return events;
}

// How many looks a step takes, and when the first one starts
std::pair<double, double> find_beat(const std::vector<int>& starts) {
    if (starts.size() < 4u) {
        return {12.0, starts.empty() ? 0.0 : static_cast<double>(starts.front())};
    }
    const auto turn = [&](double length, std::size_t most) {
        double re = 0.0;
        double im = 0.0;
        for (std::size_t i = 0; i < most; ++i) {
            const double angle = 6.283185307179586 * (starts[i] - starts.front()) / length;
            re += std::cos(angle);
            im += std::sin(angle);
        }
        return std::pair<double, double>{std::sqrt(re * re + im * im) / static_cast<double>(most), std::atan2(im, re)};
    };
    // The first half minute, then all of it with finer and finer steps
    std::size_t most = 4;
    while (most < starts.size() && starts[most] - starts.front() < 30 * kLooks) {
        ++most;
    }
    constexpr double kShortest = 100.0 * 15.0 / kFastest; // looks
    constexpr double kLongest = 26.0;
    double span = std::max(static_cast<double>(starts[most - 1u] - starts.front()), 100.0);
    std::vector<std::pair<double, double>> all; // length and how well it fits
    double best = 0.0;
    for (double length = kShortest; length < kLongest; length += length * length / (6.0 * span)) {
        all.push_back({length, turn(length, most).first});
        best = std::max(best, all.back().second);
    }
    double step = 12.0;
    double fits = 0.0;
    for (const auto& [length, fit] : all) { // the longest of the good ones: half a step fits as well
        if (fit > 0.86 * best && (length > 1.2 * step || fit > fits)) {
            step = length;
            fits = fit;
        }
    }
    while (most < starts.size()) {
        const double before = span;
        while (most < starts.size() && starts[most] - starts.front() < 2.0 * before) {
            ++most;
        }
        span = std::max(static_cast<double>(starts[most - 1u] - starts.front()), before);
        double better = step;
        double score = 0.0;
        for (int i = -12; i <= 12; ++i) {
            const double length = step + i * step * step / (12.0 * span);
            if (const double fit = turn(length, most).first; fit > score) {
                score = fit;
                better = length;
            }
        }
        step = better;
    }
    const double late = turn(step, most).second / 6.283185307179586 * step;
    return {step, starts.front() + late};
}

// The music of a game goes around for ever.  Once is enough.
void cut_repeats(Song& song) {
    const std::vector<std::uint8_t>& order = song.order;
    const std::size_t count = order.size();
    for (std::size_t from = 0; from + 8u <= count; ++from) {
        for (std::size_t length = 2; from + 2u * length <= count; ++length) {
            bool same = true;
            for (std::size_t i = from; i + length < count && same; ++i) {
                same = order[i] == order[i + length];
            }
            const std::set<std::uint8_t> different(order.begin() + static_cast<std::ptrdiff_t>(from), order.begin() + static_cast<std::ptrdiff_t>(from + length));
            if (same && (different.size() > 1u || count - from > 8u)) {
                song.order.resize(from + std::max<std::size_t>(length, 1u));
                return;
            }
        }
    }
}

std::string ending(const std::string& file) {
    const std::size_t dot = file.rfind('.');
    std::string end = dot == std::string::npos ? std::string() : file.substr(dot + 1u);
    for (char& c : end) {
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return end;
}

} // namespace

bool can_import_chip(const std::string& file) {
    const std::string end = ending(file);
    return end == "nsf" || end == "sid" || end == "gbs" || end == "vgm" || end == "vgz" || end == "ay" || end == "kss" || end == "hes";
}

bool import_chip_music(recca::MusicStream& music, double seconds, const std::string& name, ImportedSong& result, std::string& error,
                       const std::function<bool(float done)>& on_progress) {
    constexpr std::size_t kFrames = 48000u / kLooks;
    std::vector<float> sound(2u * kFrames);
    std::vector<recca::Tone> now;
    std::vector<std::vector<recca::Tone>> channels;
    const int looks = static_cast<int>(seconds * kLooks);
    int silent = 0;
    for (int look = 0; look < looks && silent < 5 * kLooks; ++look) {
        const bool more = music.render(sound.data(), kFrames);
        if (!music.tones(now) || now.empty()) {
            error = "THIS KIND DOES NOT TELL ITS NOTES";
            return false;
        }
        channels.resize(now.size());
        bool any = false;
        for (std::size_t channel = 0; channel < now.size(); ++channel) {
            channels[channel].push_back(now[channel]);
            any = any || now[channel].volume > kAudible;
        }
        silent = any ? 0 : silent + 1;
        if (!more) {
            break;
        }
        if (on_progress && look % kLooks == 0 && !on_progress(static_cast<float>(look) / static_cast<float>(looks))) {
            error = "STOPPED";
            return false;
        }
    }
    std::vector<std::vector<Event>> events;
    std::vector<int> starts;
    std::vector<double> samples;
    std::vector<Timbre> timbres;
    for (const std::vector<recca::Tone>& channel : channels) {
        events.push_back(find_events(channel, samples, timbres));
        for (const Event& event : events.back()) {
            starts.push_back(event.start);
        }
    }
    std::sort(starts.begin(), starts.end());
    if (starts.empty()) {
        error = "THERE ARE NO NOTES IN IT";
        return false;
    }
    const auto [length, first] = find_beat(starts);

    // As a module with a step in each row.  Its samples are the kinds of sound.
    Module module;
    module.title = name;
    module.channels = static_cast<int>(channels.size());
    module.samples.resize(static_cast<std::size_t>(kDrums) + timbres.size());
    std::vector<Voice> voices(module.samples.size());
    for (std::size_t kind = 0; kind < voices.size(); ++kind) {
        const bool drum = kind < static_cast<std::size_t>(kDrums);
        module.samples[kind].around = 32u; // of a sound chip
        voices[kind].pitched = !drum;
        voices[kind].drum = drum ? static_cast<int>(kind) : -1;
        voices[kind].timbre = drum ? nullptr : &timbres[kind - static_cast<std::size_t>(kDrums)];
    }
    for (std::size_t channel = 0; channel < channels.size(); ++channel) {
        double pan = 0.0;
        double loud = 0.001;
        for (const recca::Tone& tone : channels[channel]) {
            pan += static_cast<double>(tone.volume * static_cast<float>(tone.pan));
            loud += static_cast<double>(tone.volume);
        }
        const bool pulses = channels[channel].front().chip == recca::Tone::Chip::kNes && channel < 2u; // of the console itself, a little apart
        module.pans.push_back(pulses ? (channel == 0u ? 48 : 80) : 64 + static_cast<int>(std::lround(pan / loud)));
    }
    const auto write_with = [&, first = first](double length, ImportedSong& to) {
        const auto step_of = [&](int look) { return std::max(static_cast<int>(std::lround((look - first) / length)), 0); };
        const std::size_t steps = std::min<std::size_t>(static_cast<std::size_t>(step_of(starts.back())) + 17u, static_cast<std::size_t>(kLongestSong) * kSteps);
        Played played;
        played.rows.assign(steps, std::vector<Heard>(channels.size()));
        played.seconds = static_cast<double>(steps) * length / kLooks;
        int missed = 0;
        for (std::size_t channel = 0; channel < events.size(); ++channel) {
            for (const Event& event : events[channel]) {
                const auto from = static_cast<std::size_t>(step_of(event.start));
                const std::size_t until = std::max(static_cast<std::size_t>(step_of(event.end)), from + 1u);
                if (from >= steps || played.rows[from][channel].starts) {
                    missed += from < steps ? 1 : 0;
                    continue;
                }
                for (std::size_t step = from; step < std::min(until, steps); ++step) {
                    Heard& heard = played.rows[step][channel];
                    heard = {};
                    heard.starts = step == from;
                    heard.sounds = true;
                    heard.sample = event.drum >= 0 ? event.drum : kDrums + event.timbre;
                    heard.instrument = heard.sample + 1;
                    heard.note = event.note;
                    heard.volume = 8.0 * std::ceil(8.0f * std::min(event.volume, 1.0f)); // eight steps are enough
                    if (event.chord != 0) {
                        heard.effect = Fx::kArpeggio;
                        heard.value = event.chord;
                    }
                }
            }
        }
        write_down(module, voices, played, 1u, to);
        to.missed += missed;
    };
    write_with(length, result);
    if (result.notes == 0) {
        error = "THERE ARE NO NOTES IN IT";
        return false;
    }
    // Too many notes that share a step: with twice as many steps they have their own.
    if (result.missed * 25 > result.notes && 2.0 * 15.0 * kLooks / length <= kFastest) {
        ImportedSong finer;
        write_with(0.5 * length, finer);
        if (!finer.cut && finer.missed * 3 < result.missed * 2) {
            result = std::move(finer);
        }
    }
    cut_repeats(result.song);
    return true;
}

bool can_import(const std::string& file) {
    const std::string end = ending(file);
    return end == "mod" || end == "xm" || end == "s3m" || end == "it";
}

bool import_module(const std::vector<std::uint8_t>& file, ImportedSong& result, std::string& error) {
    const Reader in(file);
    Module module;
    if (!read_xm(in, module) && !read_it(in, module = {}) && !read_s3m(in, module = {}) && !read_mod(in, module = {})) {
        error = "THIS IS NO MOD, XM, S3M OR IT";
        return false;
    }
    // Which notes each sample plays tells whether it is a drum.
    std::vector<std::set<int>> notes(module.samples.size());
    std::vector<std::string> names(module.samples.size());
    for (const Module::Rows& rows : module.patterns) {
        for (const Cell& cell : rows.cells) {
            if (cell.note > 0u && cell.note != kOff && cell.instrument >= 1u && cell.instrument <= module.maps.size()) {
                const std::size_t sample = module.maps[cell.instrument - 1u][std::min<std::size_t>(cell.note, 119u)];
                if (sample >= 1u && sample <= notes.size()) {
                    notes[sample - 1u].insert(cell.note);
                    names[sample - 1u] = cell.instrument <= module.names.size() ? module.names[cell.instrument - 1u] : std::string();
                }
            }
        }
    }
    std::vector<Voice> voices;
    for (std::size_t i = 0; i < module.samples.size(); ++i) {
        voices.push_back(listen(module.samples[i], names[i], notes[i].size()));
    }
    const Played played = play(module, voices);
    if (played.rows.empty()) {
        error = "THERE ARE NO NOTES IN IT";
        return false;
    }

    write_down(module, voices, played, 1u, result);
    if (result.cut && result.song.tempo >= 150) { // two rows in a step, and all of the song fits
        ImportedSong shorter;
        write_down(module, voices, played, 2u, shorter);
        if (shorter.notes - shorter.left_out > (result.notes - result.left_out) && shorter.missed * 8 < shorter.notes) {
            result = std::move(shorter);
        }
    }
    if (result.notes == 0) {
        error = "THERE ARE NO NOTES IN IT";
        return false;
    }
    return true;
}

} // namespace chipisizer::synth
