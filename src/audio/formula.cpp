#include "audio/formula.hpp"

#include "audio/formula_machine.hpp"
#include "audio/formula_stack.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace recca {
namespace {

using formula::Value;

constexpr long long kFirstSteps = 30'000'000; // of calls and loops; many formulas prepare
constexpr long long kSteps = 300'000;         // tables first

// Many formulas are packed two letters into one:
// eval(unescape(escape`...`.replace(/u(..)/g,"$1%")))
std::u16string unpacked(const std::u16string& text) {
    std::size_t from = text.find_first_not_of(u" \t\r\n");
    while (from != std::u16string::npos && text.compare(from, 2, u"//") == 0) { // notes above it
        from = text.find_first_not_of(u" \t\r\n", std::min(text.find(u'\n', from), text.size()));
    }
    const std::u16string start = u"eval(unescape(escape";
    if (from == std::u16string::npos || text.compare(from, start.size(), start) != 0) {
        return text;
    }
    const std::size_t end = text.rfind(u".replace(/u(..)/g");
    const std::size_t open = text.find_first_of(u"`'\"", from + start.size());
    if (end == std::u16string::npos || open >= end) {
        return text;
    }
    const std::size_t close = text.rfind(text[open], end);
    if (close == std::u16string::npos || close <= open) {
        return text;
    }
    std::u16string out;
    for (std::size_t i = open + 1u; i < close; ++i) {
        if (text[i] > 0xFFu) {
            out += static_cast<char16_t>(text[i] >> 8u);
            out += static_cast<char16_t>(text[i] & 0xFFu);
        } else {
            out += text[i];
        }
    }
    return out;
}

// Functions that only the composer EnBeat has.  Other songs use such short names for
// something else, so they are there only if a song calls them and does not make them.
std::string with_functions(const std::string& text) {
    struct Function {
        const char* name;
        const char* code;
    };
    static constexpr Function kFunctions[] = {
        {"bitC", "bitC=(x,y,z)=>x&y?z:0"},
        {"br", "br=(x,size=8)=>{let r=0;for(let i=0;i<size;i++)r+=x&2**i?2**(size-i-1):0;return r}"},
        {"sinf", "sinf=x=>sin(x*PI/128)"}, {"cosf", "cosf=x=>cos(x*PI/128)"}, {"tanf", "tanf=x=>tan(x*PI/128)"},
    };
    const auto part_of_name = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '$' || c == '.';
    };
    std::string before;
    for (const Function& function : kFunctions) {
        const std::string name = function.name;
        bool calls = false;
        bool makes = false;
        for (std::size_t at = text.find(name); at != std::string::npos; at = text.find(name, at + 1u)) {
            const std::size_t end = text.find_first_not_of(" \t\r\n", at + name.size());
            if ((at > 0u && part_of_name(text[at - 1u])) || end == std::string::npos) {
                continue;
            }
            calls = calls || text[end] == '(';
            makes = makes || text[end] == '=' || text[end] == ',';
        }
        const bool function_word = text.find("function " + name) != std::string::npos;
        before += calls && !makes && !function_word ? std::string(function.code) + "," : "";
    }
    return before.empty() ? text : "t||(" + before + "0),\n" + text;
}

} // namespace

Formula::Formula() : machine_(std::make_unique<formula::Machine>()) {}
Formula::~Formula() = default;

const std::string& Formula::error() const {
    return machine_->error;
}

std::unique_ptr<Formula> Formula::compile(const std::string& text, double rate,
                                          std::string& error) {
    std::unique_ptr<Formula> made(new Formula());
    if (formula::StackFormula::is_one(text)) {
        made->stack_ = formula::StackFormula::compile(text, error);
        return made->stack_ == nullptr ? nullptr : std::move(made);
    }
    formula::Machine& machine = *made->machine_;
    made->rate_ = rate;
    made->t_ = machine.program.global(u"t");
    made->function_ = machine.add(unpacked(formula::from_utf8(with_functions(text))));
    if (made->function_ < 0) {
        error = machine.error;
        return nullptr;
    }
    made->by_seconds_ = machine.program.by_function;
    machine.set_global(made->t_, 0.0);
    machine.set_limit(kFirstSteps);
    machine.keep(machine.closure(made->function_));
    if (made->by_seconds_) {
        const Value maker = machine.kept();
        machine.keep(machine.call(maker, {}, nullptr, 0u));
        if (!machine.error.empty() || machine.kept().type != Value::Type::kFunction) {
            error = machine.error.empty() ? "it does not return a function" : machine.error;
            return nullptr;
        }
    }
    return made;
}

bool Formula::evaluate(double t, double& left, double& right) {
    if (stack_ != nullptr) {
        left = right = stack_->evaluate(t);
        return true;
    }
    formula::Machine& machine = *machine_;
    machine.start_again();
    machine.clean_up_if_full();
    Value result;
    if (by_seconds_) {
        const Value arguments[] = {t / rate_, rate_};
        result = machine.call(machine.kept(), {}, arguments, 2u);
    } else {
        machine.set_global(t_, t);
        result = machine.call(machine.kept(), {}, nullptr, 0u);
    }
    machine.set_limit(kSteps);
    if (machine.error.empty() && result.type == Value::Type::kArray) {
        const std::vector<Value>& both = static_cast<const formula::Object*>(result.item)->list;
        left = both.empty() ? std::numeric_limits<double>::quiet_NaN() : machine.number(both[0]);
        right = both.size() < 2u ? left : machine.number(both[1]);
    } else {
        left = right = machine.number(result);
    }
    if (!machine.error.empty()) {
        left = right = std::numeric_limits<double>::quiet_NaN();
        return false;
    }
    return true;
}

} // namespace recca
