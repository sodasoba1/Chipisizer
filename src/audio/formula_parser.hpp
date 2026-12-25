#ifndef RECCA_AUDIO_FORMULA_PARSER_HPP
#define RECCA_AUDIO_FORMULA_PARSER_HPP

#include <memory>
#include <string>
#include <vector>

// The part of JavaScript that music formulas are written in, as a tree.
namespace recca::formula {

struct Variable;
struct FunctionScope;

enum class Kind {
    // Expressions
    kNumber, kString, kTemplate, kRegex, kName, kThis, kArray, kObject, kFunction, kUnary,
    kUpdate, kBinary, kAnd, kOr, kNullish, kAssign, kConditional, kComma, kMember, kIndex,
    kCall, kNew, kSpread,
    kClass, // what it extends or nullptr, its constructor or nullptr, a function that sets the
            // values of a new object or nullptr, and its other parts with keys
    kYield,
    kSuper, // only in super(...) and super.name
    // Statements
    kDeclare, kExpression, kBlock, kIf, kFor, kForOf, kForIn, kWhile, kDoWhile, kReturn,
    kBreak, kContinue, kEmpty,
    kSwitch, // a value and cases
    kCase,   // a value, or nullptr for default, and statements
    kThrow,
    kTry, // a block, what to catch or nullptr, a block or nullptr, and one for afterwards or nullptr
};

enum class Operator {
    kNone, kAdd, kSubtract, kMultiply, kDivide, kRemainder, kPower, kShiftLeft, kShiftRight,
    kShiftRightUnsigned, kAnd, kOr, kXor, kEqual, kNotEqual, kSame, kNotSame, kLess,
    kLessEqual, kGreater, kGreaterEqual, kIn,
    kLogicalAnd, kLogicalOr, kNullish,                       // with = only
    kNegate, kPlus, kNot, kInvert, kTypeOf, kVoid, kDelete, // before a value
    kInstanceOf,
    kGet, kSet, // a part of an object that is a function
};

struct Node {
    Kind kind;
    Operator op = Operator::kNone;
    double number = 0.0;
    std::u16string text;                      // name, string, or property
    std::vector<std::u16string> texts;        // around the values of a template
    std::vector<std::unique_ptr<Node>> kids;  // nullptr for what was left out
    std::vector<std::unique_ptr<Node>> keys;  // of an object; nullptr = the kid is a spread
    std::vector<Operator> kinds;              // of its parts: kNone, kGet or kSet
    // kFunction: the last kid is the body, the others are the parameters.
    bool arrow = false;
    bool prefix = false;    // ++x; a function that stands before all else; static in a class
    bool optional = false;  // a?.b
    bool generator = false; // function*
    bool block = false;     // let and const, as opposed to var
    // Filled in by the compiler
    Variable* variable = nullptr;
    std::unique_ptr<FunctionScope> scope;
    std::vector<std::unique_ptr<Variable>> variables; // that a block or loop declares

    explicit Node(Kind what);
    ~Node();
};
using NodePtr = std::unique_ptr<Node>;

// A block with all statements, or nullptr and what is wrong.
NodePtr parse(const std::u16string& text, std::string& error);

std::u16string from_utf8(const std::string& text);
std::string to_utf8(const std::u16string& text);
// Like Number(text)
double to_number(const std::u16string& text);

} // namespace recca::formula

#endif // RECCA_AUDIO_FORMULA_PARSER_HPP
