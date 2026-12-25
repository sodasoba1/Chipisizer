#ifndef RECCA_AUDIO_FORMULA_STACK_HPP
#define RECCA_AUDIO_FORMULA_STACK_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace recca::formula {

// Formulas for a stack, such as "t 2 * t 5 >> &", and the short form of them from the Glitch
// Machine, such as glitch://name!a2d!a5kl.  What a sample leaves on the stack is there for
// the next one, as in those programs.
class StackFormula {
public:
    // Whether a text says that it is one: it begins with glitch: or rpn:, after any notes.
    static bool is_one(const std::string& text);
    // Or whether it can only be one, because it is numbers and words with spaces.
    static bool looks_like_one(const std::string& text);
    // nullptr if there is a word that it does not know
    static std::unique_ptr<StackFormula> compile(const std::string& text, std::string& error);

    double evaluate(double t);

private:
    enum class Word : std::uint8_t {
        kNumber, kTime, kPut, kDrop, kDup, kSwap, kPick, kTimes, kOver, kPlus, kMinus, kRest, kLeft, kRight,
        kAnd, kOr, kXor, kNot, kLess, kMore, kSame, kBoth, kEither,
        kAbs, kSqrt, kRound, kTan, kLog, kExp, kSin, kCos, kFloor, kCeil, kInt, kMax, kMin, kPow, kRandom,
    };
    struct Step {
        Word word;
        double number;
    };
    std::vector<Step> steps_;
    std::array<double, 256> stack_{};
    std::uint8_t at_ = 0; // goes around
    std::uint32_t chance_ = 1;

    void push(double value) { stack_[at_++] = value; }
    double pop() { return stack_[--at_]; }
};

} // namespace recca::formula

#endif // RECCA_AUDIO_FORMULA_STACK_HPP
