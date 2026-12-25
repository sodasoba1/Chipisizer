#include "audio/lzma.hpp"

#include <algorithm>
#include <array>
#include <memory>

namespace recca {
namespace {

using Chance = std::uint16_t; // that the next bit is 0, of 2048
constexpr Chance kEven = 1024;

class Reader {
public:
    explicit Reader(const std::vector<std::uint8_t>& data) : data_(data) {
        for (int i = 0; i < 5; ++i) {
            code_ = code_ << 8u | byte();
        }
    }
    bool broken() const { return broken_; }

    unsigned bit(Chance& chance) {
        const std::uint32_t bound = (range_ >> 11u) * chance;
        if (code_ < bound) {
            range_ = bound;
            chance = static_cast<Chance>(chance + ((2048u - chance) >> 5u));
            narrow();
            return 0;
        }
        range_ -= bound;
        code_ -= bound;
        chance = static_cast<Chance>(chance - (chance >> 5u));
        narrow();
        return 1;
    }
    unsigned plain(unsigned count) {
        unsigned value = 0;
        for (; count > 0u; --count) {
            range_ >>= 1u;
            const bool one = code_ >= range_;
            code_ -= one ? range_ : 0u;
            value = value << 1u | (one ? 1u : 0u);
            narrow();
        }
        return value;
    }
    template <std::size_t kSize>
    unsigned tree(std::array<Chance, kSize>& chances, unsigned bits, std::size_t from = 0u) {
        unsigned at = 1;
        for (unsigned i = 0; i < bits; ++i) {
            at = at << 1u | bit(chances[from + at]);
        }
        return at - (1u << bits);
    }
    template <std::size_t kSize>
    unsigned tree_backward(std::array<Chance, kSize>& chances, unsigned bits, std::size_t from = 0u) {
        unsigned at = 1;
        unsigned value = 0;
        for (unsigned i = 0; i < bits; ++i) {
            const unsigned next = bit(chances[from + at]);
            at = at << 1u | next;
            value |= next << i;
        }
        return value;
    }

private:
    const std::vector<std::uint8_t>& data_;
    std::size_t at_ = 13;
    std::uint32_t range_ = 0xFFFFFFFFu;
    std::uint32_t code_ = 0;
    bool broken_ = false;

    std::uint32_t byte() {
        constexpr std::size_t kAfter = 8; // links leave out the last bytes
        broken_ = broken_ || at_ >= data_.size() + kAfter;
        return at_ < data_.size() ? data_[at_++] : (++at_, 0u);
    }
    void narrow() {
        if (range_ < 1u << 24u) {
            range_ <<= 8u;
            code_ = code_ << 8u | byte();
        }
    }
};

struct Lengths {
    std::array<Chance, 2> choice{kEven, kEven};
    std::array<Chance, 16 * 8> low;
    std::array<Chance, 16 * 8> middle;
    std::array<Chance, 256> high;

    Lengths() {
        low.fill(kEven);
        middle.fill(kEven);
        high.fill(kEven);
    }
    unsigned next(Reader& in, unsigned place) {
        if (in.bit(choice[0]) == 0u) {
            return 2u + in.tree(low, 3, place * 8u);
        }
        return in.bit(choice[1]) == 0u ? 10u + in.tree(middle, 3, place * 8u) : 18u + in.tree(high, 8);
    }
};

struct State {
    std::array<Chance, 12 * 16> match;
    std::array<Chance, 12> repeats;
    std::array<Chance, 12> repeat_0;
    std::array<Chance, 12 * 16> repeat_0_long;
    std::array<Chance, 12> repeat_1;
    std::array<Chance, 12> repeat_2;
    std::array<Chance, 4 * 64> slot;
    std::array<Chance, 128> special;
    std::array<Chance, 16> align;
    Lengths lengths;
    Lengths repeat_lengths;

    State() {
        match.fill(kEven);
        repeats.fill(kEven);
        repeat_0.fill(kEven);
        repeat_0_long.fill(kEven);
        repeat_1.fill(kEven);
        repeat_2.fill(kEven);
        slot.fill(kEven);
        special.fill(kEven);
        align.fill(kEven);
    }
};

} // namespace

bool unpack_lzma(const std::vector<std::uint8_t>& packed, std::string& out, std::size_t most) {
    out.clear();
    if (packed.size() < 18u || packed[0] >= 9u * 5u * 5u) {
        return false;
    }
    const unsigned lc = packed[0] % 9u;
    const unsigned lp = packed[0] / 9u % 5u;
    const unsigned pb = packed[0] / 45u;
    std::uint64_t size = 0;
    for (std::size_t i = 0; i < 8u; ++i) {
        size |= static_cast<std::uint64_t>(packed[5u + i]) << (8u * i);
    }
    const bool known = size != ~std::uint64_t{0};
    if (lc + lp > 4u || (known && size > most)) {
        return false;
    }
    Reader in(packed);
    std::vector<Chance> letters(std::size_t{0x300} << (lc + lp), kEven);
    const auto chances = std::make_unique<State>();
    State& s = *chances;
    std::array<std::uint32_t, 4> back{};
    unsigned state = 0;
    while (!known || out.size() < size) {
        if (in.broken() || out.size() > most) {
            return false;
        }
        const auto place = static_cast<unsigned>(out.size()) & ((1u << pb) - 1u);
        if (in.bit(s.match[state * 16u + place]) == 0u) {
            const unsigned before = out.empty() ? 0u : static_cast<unsigned char>(out.back());
            const std::size_t from = std::size_t{0x300}
                * (((out.size() & ((1u << lp) - 1u)) << lc) + (before >> (8u - lc)));
            unsigned letter = 1;
            if (state >= 7u) {
                unsigned match = static_cast<unsigned char>(out[out.size() - back[0] - 1u]);
                while (letter < 0x100u) {
                    match <<= 1u;
                    const unsigned expected = match & 0x100u;
                    const unsigned next = in.bit(letters[from + 0x100u + expected + letter]);
                    letter = letter << 1u | next;
                    if ((expected != 0u) != (next != 0u)) {
                        break;
                    }
                }
            }
            while (letter < 0x100u) {
                letter = letter << 1u | in.bit(letters[from + letter]);
            }
            out += static_cast<char>(letter & 0xFFu);
            state = state < 4u ? 0u : state < 10u ? state - 3u : state - 6u;
            continue;
        }
        unsigned length = 0;
        if (in.bit(s.repeats[state]) == 0u) {
            back = {0u, back[0], back[1], back[2]};
            length = s.lengths.next(in, place);
            state = state < 7u ? 7u : 10u;
            const unsigned slot = in.tree(s.slot, 6, std::min(length - 2u, 3u) * 64u);
            back[0] = slot;
            if (slot >= 4u) {
                const unsigned bits = (slot >> 1u) - 1u;
                back[0] = (2u | (slot & 1u)) << bits;
                if (slot < 14u) {
                    back[0] += in.tree_backward(s.special, bits, back[0] - slot);
                } else {
                    back[0] += in.plain(bits - 4u) << 4u;
                    back[0] += in.tree_backward(s.align, 4);
                }
            }
            if (back[0] == 0xFFFFFFFFu) { // the mark of the end
                return !known;
            }
        } else {
            if (out.empty()) {
                return false;
            }
            if (in.bit(s.repeat_0[state]) == 0u) {
                if (in.bit(s.repeat_0_long[state * 16u + place]) == 0u) {
                    state = state < 7u ? 9u : 11u;
                    if (back[0] >= out.size()) {
                        return false;
                    }
                    out += out[out.size() - back[0] - 1u];
                    continue;
                }
            } else {
                std::size_t which = 1;
                if (in.bit(s.repeat_1[state]) != 0u) {
                    which = 2u + in.bit(s.repeat_2[state]);
                }
                std::rotate(back.begin(), back.begin() + static_cast<std::ptrdiff_t>(which),
                            back.begin() + static_cast<std::ptrdiff_t>(which) + 1);
            }
            length = s.repeat_lengths.next(in, place);
            state = state < 7u ? 8u : 11u;
        }
        if (back[0] >= out.size()) {
            return false;
        }
        for (; length > 0u && (!known || out.size() < size); --length) {
            out += out[out.size() - back[0] - 1u];
        }
    }
    return true;
}

} // namespace recca
