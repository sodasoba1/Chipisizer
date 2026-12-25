#include "audio/formula_pattern.hpp"

#include <algorithm>
#include <utility>

namespace recca::formula {
namespace {

constexpr std::size_t kNowhere = std::u16string::npos;

char16_t small(char16_t c) {
    return c >= u'A' && c <= u'Z' ? static_cast<char16_t>(c | 0x20) : c;
}
bool in_word(char16_t c) {
    return (c >= u'0' && c <= u'9') || (small(c) >= u'a' && small(c) <= u'z') || c == u'_';
}

} // namespace

bool TextPattern::Set::has(char16_t letter) const {
    const bool found = std::any_of(ranges.begin(), ranges.end(), [letter](const auto& range) {
        return letter >= range.first && letter <= range.second;
    });
    return found != other;
}

int TextPattern::add(Kind kind, int a, int b) {
    parts_.push_back({kind, a, b});
    return static_cast<int>(parts_.size()) - 1;
}

bool TextPattern::compile(const std::u16string& source) {
    const std::size_t end = source.rfind(u'/');
    if (end == kNowhere) {
        return false;
    }
    source_ = source.substr(0, end);
    for (const char16_t flag : source.substr(end + 1u)) {
        everywhere_ = everywhere_ || flag == u'g';
        any_case_ = any_case_ || flag == u'i';
        lines_ = lines_ || flag == u'm';
    }
    add(Kind::kSave, 0);
    const bool good = choice() && at_ == source_.size();
    add(Kind::kSave, 1);
    add(Kind::kDone);
    return good;
}

// a|b
bool TextPattern::choice() {
    if (++depth_ > 24) {
        return false;
    }
    const int split = add(Kind::kSplit);
    parts_[static_cast<std::size_t>(split)].a = split + 1;
    if (!row()) {
        return false;
    }
    if (at_ < source_.size() && source_[at_] == u'|') {
        ++at_;
        const int jump = add(Kind::kJump);
        parts_[static_cast<std::size_t>(split)].b = jump + 1;
        if (!choice()) {
            return false;
        }
        parts_[static_cast<std::size_t>(jump)].a = static_cast<int>(parts_.size());
    } else {
        parts_[static_cast<std::size_t>(split)].b = -1; // only one way
    }
    --depth_;
    return true;
}

bool TextPattern::row() {
    while (at_ < source_.size() && source_[at_] != u'|' && source_[at_] != u')') {
        if (!piece()) {
            return false;
        }
    }
    return true;
}

// Something and how often
bool TextPattern::piece() {
    const std::size_t first = parts_.size();
    const int groups = groups_;
    const std::size_t from = at_;
    if (!atom()) {
        return false;
    }
    const std::size_t after = at_;
    int least = 1;
    int most = 1;
    if (at_ < source_.size()) {
        const char16_t sign = source_[at_];
        if (sign == u'*' || sign == u'+' || sign == u'?') {
            least = sign == u'+' ? 1 : 0;
            most = sign == u'?' ? 1 : -1;
            ++at_;
        } else if (sign == u'{') {
            std::size_t place = at_ + 1u;
            const auto number = [&] {
                int value = -1;
                for (; place < source_.size() && source_[place] >= u'0' && source_[place] <= u'9'; ++place) {
                    value = std::min(std::max(value, 0) * 10 + (source_[place] - u'0'), 1000);
                }
                return value;
            };
            least = number();
            most = least;
            if (place < source_.size() && source_[place] == u',') {
                ++place;
                most = number();
            }
            if (least < 0 || least > 64 || most > 64 || place >= source_.size() || source_[place] != u'}') {
                return false;
            }
            at_ = place + 1u;
        }
    }
    if (least == 1 && most == 1) {
        return true;
    }
    const bool lazy = at_ < source_.size() && source_[at_] == u'?';
    at_ += lazy ? 1u : 0u;
    const std::size_t next = at_;
    // Write it again as often as it is needed.
    parts_.resize(first);
    const auto again = [&] {
        at_ = from;
        groups_ = groups;
        return atom() && at_ == after && parts_.size() < 4000u;
    };
    for (int i = 0; i < least; ++i) {
        if (!again()) {
            return false;
        }
    }
    const auto way = [&](int split, int inside, int outside) {
        Part& part = parts_[static_cast<std::size_t>(split)];
        part.a = lazy ? outside : inside;
        part.b = lazy ? inside : outside;
    };
    if (most < 0) {
        const int split = add(Kind::kSplit);
        if (!again()) {
            return false;
        }
        add(Kind::kJump, split);
        way(split, split + 1, static_cast<int>(parts_.size()));
    } else {
        std::vector<int> splits;
        for (int i = least; i < most; ++i) {
            splits.push_back(add(Kind::kSplit));
            if (!again()) {
                return false;
            }
        }
        for (const int split : splits) {
            way(split, split + 1, static_cast<int>(parts_.size()));
        }
    }
    at_ = next;
    return true;
}

bool TextPattern::escape(Set& set) {
    if (at_ >= source_.size()) {
        return false;
    }
    const char16_t c = source_[at_++];
    const char16_t kind = small(c);
    if (kind == u'd' || kind == u'w' || kind == u's') {
        std::vector<std::pair<char16_t, char16_t>> ranges;
        if (kind == u'd') {
            ranges = {{u'0', u'9'}};
        } else if (kind == u'w') {
            ranges = {{u'0', u'9'}, {u'A', u'Z'}, {u'_', u'_'}, {u'a', u'z'}};
        } else {
            ranges = {{u'\t', u'\r'}, {u' ', u' '}, {0xA0, 0xA0}};
        }
        if (c == kind) {
            set.ranges.insert(set.ranges.end(), ranges.begin(), ranges.end());
        } else { // what lies between them
            char16_t from = 0;
            for (const auto& range : ranges) {
                if (range.first > from) {
                    set.ranges.emplace_back(from, static_cast<char16_t>(range.first - 1));
                }
                from = static_cast<char16_t>(range.second + 1);
            }
            set.ranges.emplace_back(from, 0xFFFF);
        }
        return true;
    }
    char16_t letter = c;
    if (c == u'n' || c == u't' || c == u'r') {
        letter = c == u'n' ? u'\n' : c == u't' ? u'\t' : u'\r';
    } else if (c == u'x' || c == u'u') {
        unsigned value = 0;
        for (int i = 0; i < (c == u'x' ? 2 : 4) && at_ < source_.size(); ++i) {
            const char16_t digit = small(source_[at_++]);
            value = value * 16u + static_cast<unsigned>(digit <= u'9' ? digit - u'0' : digit - u'a' + 10);
        }
        letter = static_cast<char16_t>(value);
    } else if (c >= u'1' && c <= u'9') {
        return false; // a group again
    }
    set.ranges.emplace_back(letter, letter);
    return true;
}

bool TextPattern::atom() {
    const char16_t c = source_[at_++];
    const auto add_set = [&](Set set) {
        if (!set.other && set.ranges.size() == 1u && set.ranges[0].first == set.ranges[0].second) {
            add(Kind::kLetter, set.ranges[0].first);
        } else {
            sets_.push_back(std::move(set));
            add(Kind::kSet, static_cast<int>(sets_.size()) - 1);
        }
    };
    switch (c) {
    case u'.': add(Kind::kAny); return true;
    case u'^': add(Kind::kStart); return true;
    case u'$': add(Kind::kEnd); return true;
    case u'(': {
        int group = -1;
        int look = -1;
        if (source_.compare(at_, 2, u"?:") == 0) {
            at_ += 2u;
        } else if (source_.compare(at_, 2, u"?=") == 0 || source_.compare(at_, 2, u"?!") == 0) {
            look = add(source_[at_ + 1u] == u'=' ? Kind::kLook : Kind::kNotLook);
            at_ += 2u;
        } else if (source_.compare(at_, 1, u"?") == 0) {
            return false;
        } else {
            group = groups_++;
            add(Kind::kSave, 2 * group);
        }
        if (!choice() || at_ >= source_.size() || source_[at_++] != u')') {
            return false;
        }
        if (group >= 0) {
            add(Kind::kSave, 2 * group + 1);
        }
        if (look >= 0) {
            add(Kind::kDone);
            parts_[static_cast<std::size_t>(look)].a = static_cast<int>(parts_.size());
        }
        return true;
    }
    case u'[': {
        Set set;
        if (at_ < source_.size() && source_[at_] == u'^') {
            set.other = true;
            ++at_;
        }
        while (at_ < source_.size() && source_[at_] != u']') {
            const std::size_t before = set.ranges.size();
            if (source_[at_] == u'\\') {
                ++at_;
                if (!escape(set)) {
                    return false;
                }
            } else {
                set.ranges.emplace_back(source_[at_], source_[at_]);
                ++at_;
            }
            if (at_ + 1u < source_.size() && source_[at_] == u'-' && source_[at_ + 1u] != u']'
                && set.ranges.size() == before + 1u) {
                ++at_;
                Set end;
                if (source_[at_] == u'\\') {
                    ++at_;
                    if (!escape(end)) {
                        return false;
                    }
                } else {
                    end.ranges.emplace_back(source_[at_], source_[at_]);
                    ++at_;
                }
                set.ranges.back().second = end.ranges.back().second;
            }
        }
        if (at_++ >= source_.size()) {
            return false;
        }
        const bool other = set.other;
        if (set.ranges.empty()) {
            set.ranges.emplace_back(static_cast<char16_t>(1), static_cast<char16_t>(0));
        }
        set.other = other;
        add_set(std::move(set));
        return true;
    }
    case u'\\': {
        if (at_ < source_.size() && small(source_[at_]) == u'b') {
            add(source_[at_++] == u'b' ? Kind::kEdge : Kind::kNoEdge);
            return true;
        }
        Set set;
        if (!escape(set)) {
            return false;
        }
        add_set(std::move(set));
        return true;
    }
    case u'*': case u'+': case u'?': return false;
    default: add(Kind::kLetter, c); return true;
    }
}

bool TextPattern::match(const std::u16string& text, std::size_t start, int part, Found& found) const {
    struct Way {
        int part;
        std::size_t at;
        Found found;
    };
    std::vector<Way> others;
    std::size_t at = start;
    Found now = found;
    constexpr int kMostSteps = 200000;
    for (int steps = 0; steps < kMostSteps; ++steps) {
        const Part& here = parts_[static_cast<std::size_t>(part)];
        bool good = true;
        const bool more = at < text.size();
        const auto edge = [&] {
            return (at > 0u && in_word(text[at - 1u])) != (more && in_word(text[at]));
        };
        switch (here.kind) {
        case Kind::kLetter:
            good = more && (text[at] == here.a
                || (any_case_ && small(text[at]) == small(static_cast<char16_t>(here.a))));
            ++at;
            break;
        case Kind::kAny: good = more && text[at] != u'\n' && text[at] != u'\r'; ++at; break;
        case Kind::kSet: {
            const Set& set = sets_[static_cast<std::size_t>(here.a)];
            good = more && (set.has(text[at])
                || (any_case_ && !set.other
                    && (set.has(small(text[at])) || set.has(static_cast<char16_t>(text[at] & ~0x20)))));
            ++at;
            break;
        }
        case Kind::kSplit:
            if (here.b >= 0) {
                others.push_back({here.b, at, now});
            }
            part = here.a;
            continue;
        case Kind::kJump: part = here.a; continue;
        case Kind::kSave: now[static_cast<std::size_t>(here.a)] = at; break;
        case Kind::kStart: good = at == 0u || (lines_ && text[at - 1u] == u'\n'); break;
        case Kind::kEnd: good = !more || (lines_ && text[at] == u'\n'); break;
        case Kind::kEdge: good = edge(); break;
        case Kind::kNoEdge: good = !edge(); break;
        case Kind::kLook: case Kind::kNotLook: {
            Found inside = now;
            good = match(text, at, part + 1, inside) == (here.kind == Kind::kLook);
            if (good) {
                part = here.a;
                continue;
            }
            break;
        }
        case Kind::kDone: found = now; return true;
        }
        if (good) {
            ++part;
        } else if (others.empty()) {
            return false;
        } else {
            part = others.back().part;
            at = others.back().at;
            now = std::move(others.back().found);
            others.pop_back();
        }
    }
    return false;
}

bool TextPattern::find(const std::u16string& text, std::size_t start, Found& found) const {
    for (; start <= text.size(); ++start) {
        found.assign(2u * static_cast<std::size_t>(groups_), kNowhere);
        if (match(text, start, 0, found)) {
            return true;
        }
    }
    return false;
}

} // namespace recca::formula
