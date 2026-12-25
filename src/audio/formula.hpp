#ifndef RECCA_AUDIO_FORMULA_HPP
#define RECCA_AUDIO_FORMULA_HPP

#include <cstddef>
#include <memory>
#include <string>

namespace recca {

namespace formula {
class Machine;
class StackFormula;
}

// A piece of music that is a formula: its value for each t is one sample.  Formulas are
// written in JavaScript.  This runs the part of it that they use, without any access to
// files or anything else outside, and with limits on time and memory.  Formulas for a stack
// work, too.
class Formula {
public:
    // nullptr if it cannot be understood; error says why.  rate: samples in a second
    static std::unique_ptr<Formula> compile(const std::string& text, double rate,
                                            std::string& error);
    ~Formula();
    Formula(const Formula&) = delete;
    Formula& operator=(const Formula&) = delete;

    // The formula makes a function that takes seconds, and does not use t.
    void set_rate(double rate) { rate_ = rate; }
    bool by_seconds() const { return by_seconds_; }
    // The value or values for one sample.  A value that is no number is NaN.  False if it
    // went wrong; then error() says why, and the next t may work again.
    bool evaluate(double t, double& left, double& right);
    const std::string& error() const;

private:
    std::unique_ptr<formula::Machine> machine_;
    std::unique_ptr<formula::StackFormula> stack_; // instead, if it is one of those
    int function_ = -1;
    int t_ = -1; // number of that global
    double rate_ = 8000.0;
    bool by_seconds_ = false;

    Formula();
};

} // namespace recca

#endif // RECCA_AUDIO_FORMULA_HPP
