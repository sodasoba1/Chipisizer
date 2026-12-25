#include "audio/formula_stack.hpp"

#include "audio/formula_machine.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace recca::formula {
namespace {

constexpr double kAll = 4294967295.0; // what a comparison gives, if it is true

// Without notes in it: // to the end of a line, and /* */
std::string without_notes(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text.compare(i, 2, "//") == 0 && (i == 0u || text[i - 1u] != ':')) {
            i = std::min(text.find('\n', i), text.size());
            out += ' ';
        } else if (text.compare(i, 2, "/*") == 0) {
            const std::size_t end = text.find("*/", i + 2u);
            i = end == std::string::npos ? text.size() : end + 1u;
            out += ' ';
        } else {
            out += text[i];
        }
    }
    const std::size_t start = out.find_first_not_of(" \t\r\n");
    return start == std::string::npos ? "" : out.substr(start);
}

std::vector<std::string> split(const std::string& text) {
    std::vector<std::string> words{""};
    for (const char c : text) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (!words.back().empty()) {
                words.emplace_back();
            }
        } else {
            words.back() += c;
        }
    }
    if (words.back().empty()) {
        words.pop_back();
    }
    return words;
}

// Letters into words; capitals A to F belong to numbers.
std::vector<std::string> from_glitch(std::string text) {
    for (const char* const start : {"glitch://", "glitch:"}) {
        if (text.rfind(start, 0) == 0) {
            text.erase(0, std::string(start).size());
        }
    }
    const std::size_t name = text.find('!');
    text.erase(0, name == std::string::npos ? 0u : name + 1u);
    constexpr const char* kWords[26] = {"t", "put", "drop", "*", "/", "+", "-", "%", "", "<<", ">>", "&", "|",
                                        "^", "~", "dup", "pick", "swap", "<", ">", "=", "", "", "", "", ""};
    std::vector<std::string> words;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F')) {
            std::size_t end = i;
            while (end < text.size() && ((text[end] >= '0' && text[end] <= '9') || (text[end] >= 'A' && text[end] <= 'F'))) {
                ++end;
            }
            words.push_back("0x" + text.substr(i, end - i));
            i = end - 1u;
        } else if (c >= 'a' && c <= 'z') {
            words.emplace_back(kWords[c - 'a'][0] == '\0' ? std::string(1u, c) : kWords[c - 'a']);
        } else if (c != '!' && c != '.' && c != ' ' && c != '\r' && c != '\n') {
            words.emplace_back(1u, c);
        }
    }
    return words;
}

} // namespace

bool StackFormula::is_one(const std::string& text) {
    const std::string bare = without_notes(text);
    return bare.rfind("glitch:", 0) == 0 || bare.rfind("rpn:", 0) == 0;
}

bool StackFormula::looks_like_one(const std::string& text) {
    std::string error;
    const std::string bare = without_notes(text);
    if (bare.find('(') != std::string::npos) {
        return false;
    }
    const std::unique_ptr<StackFormula> made = compile("rpn: " + bare, error);
    if (made == nullptr || made->steps_.size() < 3u) {
        return false;
    }
    int depth = 0; // t * 2 has the same words, but nothing to multiply
    for (const Step& step : made->steps_) {
        const Word word = step.word;
        const bool adds = word == Word::kNumber || word == Word::kTime || word == Word::kDup || word == Word::kRandom;
        const bool same = word == Word::kPick || word == Word::kSwap || word == Word::kNot || word == Word::kAbs || word == Word::kSqrt
            || word == Word::kRound || word == Word::kTan || word == Word::kLog || word == Word::kExp || word == Word::kSin
            || word == Word::kCos || word == Word::kFloor || word == Word::kCeil || word == Word::kInt;
        if (!adds && depth < (same && word != Word::kSwap ? 1 : 2) && word != Word::kDrop) {
            return false;
        }
        depth += adds ? 1 : same ? 0 : -1;
    }
    return depth >= 1;
}

std::unique_ptr<StackFormula> StackFormula::compile(const std::string& text, std::string& error) {
    static const std::pair<const char*, Word> kNames[] = {
        {"t", Word::kTime}, {"put", Word::kPut}, {"drop", Word::kDrop}, {"dup", Word::kDup}, {"swap", Word::kSwap},
        {"pick", Word::kPick}, {"*", Word::kTimes}, {"/", Word::kOver}, {"+", Word::kPlus}, {"-", Word::kMinus},
        {"%", Word::kRest}, {"<<", Word::kLeft}, {">>", Word::kRight}, {"&", Word::kAnd}, {"|", Word::kOr},
        {"^", Word::kXor}, {"~", Word::kNot}, {"<", Word::kLess}, {">", Word::kMore}, {"=", Word::kSame},
        {"&&", Word::kBoth}, {"||", Word::kEither}, {"abs", Word::kAbs}, {"sqrt", Word::kSqrt}, {"round", Word::kRound},
        {"tan", Word::kTan}, {"log", Word::kLog}, {"exp", Word::kExp}, {"sin", Word::kSin}, {"cos", Word::kCos},
        {"floor", Word::kFloor}, {"ceil", Word::kCeil}, {"int", Word::kInt}, {"max", Word::kMax}, {"min", Word::kMin},
        {"pow", Word::kPow}, {"random", Word::kRandom},
    };
    std::string bare = without_notes(text);
    const bool glitch = bare.rfind("glitch:", 0) == 0;
    if (bare.rfind("rpn:", 0) == 0) {
        bare.erase(0, 4);
    }
    auto made = std::make_unique<StackFormula>();
    constexpr std::size_t kMost = 20000;
    for (const std::string& word : glitch ? from_glitch(bare) : split(bare)) {
        std::string small;
        for (const char c : word) {
            small += c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        }
        bool known = false;
        for (const auto& each : kNames) {
            if (small == each.first) {
                made->steps_.push_back({each.second, 0.0});
                known = true;
                break;
            }
        }
        if (!known) {
            char* end = nullptr;
            const bool digit = (small[0] >= '0' && small[0] <= '9') || small[0] == '.' || small[0] == '-';
            const double number = digit ? std::strtod(small.c_str(), &end) : 0.0;
            if (!digit || end == nullptr || *end != '\0') {
                error = "the stack does not know " + word;
                return nullptr;
            }
            made->steps_.push_back({Word::kNumber, number});
        }
        if (made->steps_.size() > kMost) {
            error = "it is too long";
            return nullptr;
        }
    }
    if (made->steps_.empty()) {
        error = "it is empty";
        return nullptr;
    }
    return made;
}

double StackFormula::evaluate(double t) {
    const auto whole = [](double value) { return static_cast<double>(to_int32(value)); };
    for (const Step& step : steps_) {
        switch (step.word) {
        case Word::kNumber: push(step.number); continue;
        case Word::kTime: push(t); continue;
        case Word::kDrop: (void)pop(); continue;
        case Word::kDup: push(stack_[static_cast<std::uint8_t>(at_ - 1u)]); continue;
        case Word::kPick: {
            const double back = std::floor(pop());
            push(stack_[static_cast<std::uint8_t>(at_ - 1 - to_int32(back))]);
            continue;
        }
        case Word::kPut: {
            const double back = std::floor(pop());
            stack_[static_cast<std::uint8_t>(at_ - to_int32(back))] = stack_[static_cast<std::uint8_t>(at_ - 1u)];
            continue;
        }
        case Word::kNot: push(~to_int32(pop())); continue;
        case Word::kAbs: push(std::fabs(pop())); continue;
        case Word::kSqrt: push(std::sqrt(pop())); continue;
        case Word::kRound: push(std::floor(pop() + 0.5)); continue;
        case Word::kTan: push(std::tan(pop())); continue;
        case Word::kLog: push(std::log(pop())); continue;
        case Word::kExp: push(std::exp(pop())); continue;
        case Word::kSin: push(std::sin(pop())); continue;
        case Word::kCos: push(std::cos(pop())); continue;
        case Word::kFloor: push(std::floor(pop())); continue;
        case Word::kCeil: push(std::ceil(pop())); continue;
        case Word::kInt: push(std::trunc(pop())); continue;
        case Word::kRandom:
            chance_ = chance_ * 1664525u + 1013904223u;
            push(static_cast<double>(chance_ >> 8u) / 16777216.0);
            continue;
        default: break;
        }
        const double b = pop();
        const double a = pop();
        const std::int32_t x = to_int32(a);
        const std::int32_t y = to_int32(b);
        const unsigned far = static_cast<unsigned>(y) & 31u;
        switch (step.word) {
        case Word::kSwap: push(b); push(a); break;
        case Word::kTimes: push(whole(a * b)); break;
        case Word::kOver: push(whole(a / b)); break;
        case Word::kPlus: push(whole(a + b)); break;
        case Word::kMinus: push(whole(a - b)); break;
        case Word::kRest: push(whole(std::fmod(a, b))); break;
        case Word::kLeft: push(static_cast<std::int32_t>(static_cast<std::uint32_t>(x) << far)); break;
        case Word::kRight: push(x >> far); break;
        case Word::kAnd: push(x & y); break;
        case Word::kOr: push(x | y); break;
        case Word::kXor: push(x ^ y); break;
        case Word::kLess: push(a < b ? kAll : 0.0); break;
        case Word::kMore: push(a > b ? kAll : 0.0); break;
        case Word::kSame: push(a == b ? kAll : 0.0); break;
        case Word::kBoth: push(whole(a != 0.0 && !std::isnan(a) ? b : a)); break;
        case Word::kEither: push(whole(a != 0.0 && !std::isnan(a) ? a : b)); break;
        case Word::kMax: push(std::max(a, b)); break;
        case Word::kMin: push(std::min(a, b)); break;
        default: push(std::pow(a, b)); break;
        }
    }
    return pop();
}

} // namespace recca::formula
