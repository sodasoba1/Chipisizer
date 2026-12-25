#ifndef RECCA_AUDIO_FORMULA_COMPILER_HPP
#define RECCA_AUDIO_FORMULA_COMPILER_HPP

#include "audio/formula_parser.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Turns the tree into steps for a machine with a stack.
namespace recca::formula {

struct Variable {
    std::u16string name;
    FunctionScope* owner = nullptr;
    int slot = 0;
    bool shared = false; // a function inside uses it too, so it lives in a box
};

// While a function is compiled
struct FunctionScope {
    FunctionScope* outer = nullptr;
    std::vector<std::unique_ptr<Variable>> variables;
    std::vector<Variable*> from_outside; // boxes that the function brings along
    int slots = 0;
    bool uses_arguments = false;
    bool evaluates = false;
    std::vector<Variable*> visible; // where it evaluates
};

enum class Step : std::uint8_t {
    kNumber, kText, kUndefined, kNull, kTrue, kFalse, kPattern, kThis, kArguments,
    kPop, kCopy, kCopyTwo, kSwap,
    kGetLocal, kSetLocal, kGetBox, kSetBox, kGetOutside, kSetOutside, kGetGlobal, kSetGlobal,
    kNewBox, kCopyBox,
    // The most frequent ones of kBinary; value is the operator in all of them, and with a
    // number on the right its place comes above the lowest eight bits.
    kAdd, kSubtract, kMultiply, kDivide, kRemainder, kAnd, kShiftRight,
    kBinary, kBinaryNumber, kUnary, kAddOne, kToNumber,
    kJump, kJumpBack, kJumpIfNot, kJumpIfNotKeep, kJumpIfKeep, kJumpIfValueKeep,
    kJumpIfDefinedKeep, kJumpIfNothingKeep,
    kNewArray, kAppend, kAppendHole, kAppendAll, kNewObject, kPutMember, kPutIndex, kPutAll,
    kGetMember, kSetMember, kGetIndex, kSetIndex, kGetMethod, kGetIndexMethod, kDeleteMember,
    kDeleteIndex,
    kOnce, kKeepOnce, // jumps on if it has been made before
    kRest, kFunction, kCall, kCallAll, kNew, kNewAll, kReturn, kList, kNames,
    kClass, kPutPart, kSuper, kSuperAll, kSuperMethod, kThrow, kTry, kEndTry, kYield, kIterate,
    kNextOf, kJoin,
};

struct Instruction {
    Step step;
    std::int32_t value = 0;
};

struct Outside {
    bool local; // of the function around, or one that it has from outside itself
    int number;
};

struct LocalName {
    int global;   // the number of the same name there
    int number;   // its place, or that of its box
    bool outside; // the box comes from a function around
};

struct Function {
    std::vector<Instruction> code;
    std::vector<Outside> outside;
    int parameters = 0;
    int slots = 0;
    bool rest = false; // the last parameter takes all that are left
    bool arrow = false;
    bool generator = false;
    std::u16string name;
    std::vector<LocalName> names; // only if it evaluates texts
};

// In the value of kPutPart, with the Operator below
constexpr int kPartOfClass = 1 << 8;
constexpr int kPartIsValue = 1 << 9;

// What all functions of a formula share.  Numbers in Instruction::value point into these.
struct Program {
    std::vector<std::unique_ptr<Function>> functions;
    std::vector<double> numbers;
    std::vector<std::u16string> texts; // names of members, too
    std::vector<std::u16string> globals;
    int once = 0; // lists that never change, so making them once is enough
    bool by_function = false; // the last text has a return, so its result is a function

    int text(const std::u16string& value);
    int global(const std::u16string& name);
};

// Adds a text to a program and returns the number of the function that runs it, or -1.
int compile(const std::u16string& text, Program& program, std::string& error);

} // namespace recca::formula

#endif // RECCA_AUDIO_FORMULA_COMPILER_HPP
