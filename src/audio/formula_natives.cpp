#include "audio/formula_machine.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <utility>

namespace recca::formula {
namespace {

using Type = Value::Type;
constexpr double kNone = std::numeric_limits<double>::quiet_NaN();

enum Native : int {
    // Mathematics; no other native may stand before kLastMath
    kAbs, kAcos, kAcosh, kAsin, kAsinh, kAtan, kAtanh, kAtan2, kCbrt, kCeil, kClz32, kCos, kCosh,
    kExp, kExpm1, kFloor, kFround, kHypot, kImul, kLog, kLog10, kLog1p, kLog2, kMax, kMin, kPow,
    kRandom, kRound, kSign, kSin, kSinh, kSqrt, kTan, kTanh, kTrunc, kFmod,
    kLastMath,
    kParseInt = kLastMath, kParseFloat, kIsNan, kIsFinite, kIsInteger, kNumberOf, kStringOf,
    kBooleanOf, kArrayOf, kZeros, kObjectOf, kEvaluate, kEscape, kUnescape, kNothing,
    // Of arrays and texts
    kAt, kConcat, kEvery, kFill, kFilter, kFind, kFindIndex, kFlat, kFlatMap, kForEach, kIncludes,
    kIndexOf, kJoin, kLastIndexOf, kMap, kPop, kPush, kReduce, kReduceRight, kReverse, kShift,
    kSlice, kSome, kSort, kSplice, kUnshift, kEntriesOf, kKeysOf, kValuesOf,
    kCharAt, kCharCodeAt, kEndsWith, kPadEnd, kPadStart, kRepeat, kReplace, kReplaceAll, kSplit,
    kStartsWith, kSubstr, kSubstring, kToLowerCase, kToUpperCase, kTrim, kToString, kToFixed,
    // Of functions
    kBind, kCallWith, kApply,
    // Such as Array.from
    kMatch, kMatchAll, kSearch, kTest, kExec, kParseJson, kErrorOf, kZero, kGetPrototype, kSetPrototype,
    kCreate, kNext, kPatternOf, kMapOf, kSetOf, kTableGet, kTableSet, kTableAdd, kTableHas, kTableDelete,
    kFrom, kIsArray, kOf, kKeys, kValues, kEntries, kAssign, kFromCharCode, kSame, kHasOwn,
};

struct Name {
    const char16_t* name;
    int native;
};
constexpr Name kFunctions[] = {
    {u"abs", kAbs}, {u"acos", kAcos}, {u"acosh", kAcosh}, {u"asin", kAsin}, {u"asinh", kAsinh},
    {u"atan", kAtan}, {u"atanh", kAtanh}, {u"atan2", kAtan2}, {u"cbrt", kCbrt}, {u"ceil", kCeil},
    {u"clz32", kClz32}, {u"cos", kCos}, {u"cosh", kCosh}, {u"exp", kExp}, {u"expm1", kExpm1},
    {u"floor", kFloor}, {u"int", kTrunc}, {u"fround", kFround}, {u"hypot", kHypot},
    {u"imul", kImul}, {u"log", kLog}, {u"log10", kLog10}, {u"log1p", kLog1p}, {u"log2", kLog2},
    {u"max", kMax}, {u"min", kMin}, {u"pow", kPow}, {u"random", kRandom}, {u"round", kRound},
    {u"sign", kSign}, {u"sin", kSin}, {u"sinh", kSinh}, {u"sqrt", kSqrt}, {u"tan", kTan},
    {u"tanh", kTanh}, {u"trunc", kTrunc}, {u"fmod", kFmod},
    {u"parseInt", kParseInt}, {u"parseFloat", kParseFloat}, {u"isNaN", kIsNan},
    {u"isFinite", kIsFinite}, {u"Number", kNumberOf}, {u"String", kStringOf},
    {u"Boolean", kBooleanOf}, {u"Array", kArrayOf}, {u"Object", kObjectOf}, {u"eval", kEvaluate},
    {u"escape", kEscape}, {u"unescape", kUnescape}, {u"Float32Array", kZeros},
    {u"Float64Array", kZeros}, {u"Int8Array", kZeros}, {u"Int16Array", kZeros},
    {u"Int32Array", kZeros}, {u"Uint8Array", kZeros}, {u"Uint16Array", kZeros},
    {u"Uint32Array", kZeros}, {u"Uint8ClampedArray", kZeros}, {u"Error", kErrorOf},
    {u"RegExp", kPatternOf}, {u"Map", kMapOf}, {u"Set", kSetOf}, {u"WeakMap", kMapOf},
    {u"TypeError", kErrorOf}, {u"RangeError", kErrorOf}, {u"SyntaxError", kErrorOf},
    {u"ReferenceError", kErrorOf}, {u"decodeURIComponent", kStringOf},
};
constexpr Name kArrayMethods[] = {
    {u"at", kAt}, {u"concat", kConcat}, {u"every", kEvery}, {u"fill", kFill},
    {u"filter", kFilter}, {u"find", kFind}, {u"findIndex", kFindIndex}, {u"flat", kFlat},
    {u"flatMap", kFlatMap}, {u"forEach", kForEach}, {u"includes", kIncludes},
    {u"indexOf", kIndexOf}, {u"join", kJoin}, {u"lastIndexOf", kLastIndexOf}, {u"map", kMap},
    {u"pop", kPop}, {u"push", kPush}, {u"reduce", kReduce}, {u"reduceRight", kReduceRight},
    {u"reverse", kReverse}, {u"shift", kShift}, {u"slice", kSlice}, {u"subarray", kSlice}, {u"some", kSome},
    {u"sort", kSort}, {u"splice", kSplice}, {u"unshift", kUnshift}, {u"entries", kEntriesOf},
    {u"keys", kKeysOf}, {u"values", kValuesOf}, {u"toString", kToString},
    {u"hasOwnProperty", kHasOwn},
};
constexpr Name kTextMethods[] = {
    {u"at", kAt}, {u"charAt", kCharAt}, {u"charCodeAt", kCharCodeAt}, {u"codePointAt", kCharCodeAt},
    {u"concat", kConcat}, {u"endsWith", kEndsWith}, {u"includes", kIncludes},
    {u"indexOf", kIndexOf}, {u"lastIndexOf", kLastIndexOf}, {u"padEnd", kPadEnd},
    {u"padStart", kPadStart}, {u"repeat", kRepeat}, {u"replace", kReplace},
    {u"replaceAll", kReplaceAll}, {u"slice", kSlice}, {u"split", kSplit},
    {u"startsWith", kStartsWith}, {u"substr", kSubstr}, {u"substring", kSubstring},
    {u"toLowerCase", kToLowerCase}, {u"toUpperCase", kToUpperCase}, {u"trim", kTrim},
    {u"toString", kToString}, {u"match", kMatch}, {u"matchAll", kMatchAll}, {u"search", kSearch},
};
constexpr Name kFunctionMethods[] = {
    {u"bind", kBind}, {u"call", kCallWith}, {u"apply", kApply}, {u"toString", kToString},
};
constexpr Name kStaticMethods[] = {
    {u"from", kFrom}, {u"isArray", kIsArray}, {u"of", kOf}, {u"keys", kKeys},
    {u"values", kValues}, {u"entries", kEntries}, {u"assign", kAssign},
    {u"fromCharCode", kFromCharCode}, {u"fromCodePoint", kFromCharCode},
    {u"isInteger", kIsInteger}, {u"isNaN", kIsNan}, {u"isFinite", kIsFinite},
    {u"parseInt", kParseInt}, {u"parseFloat", kParseFloat}, {u"freeze", kSame},
    {u"raw", kStringOf}, {u"getPrototypeOf", kGetPrototype}, {u"setPrototypeOf", kSetPrototype},
    {u"create", kCreate}, {u"defineProperty", kSame}, {u"defineProperties", kSame},
};
constexpr Name kObjectMethods[] = {
    {u"hasOwnProperty", kHasOwn}, {u"toString", kToString}, {u"log", kNothing},
    {u"error", kNothing}, {u"warn", kNothing}, {u"info", kNothing}, {u"debug", kNothing},
    {u"clear", kNothing}, {u"test", kTest}, {u"exec", kExec}, {u"parse", kParseJson},
    {u"now", kZero}, {u"get", kTableGet}, {u"set", kTableSet}, {u"add", kTableAdd},
    {u"has", kTableHas}, {u"delete", kTableDelete}, {u"forEach", kForEach},
    {u"entries", kEntriesOf}, {u"keys", kKeysOf}, {u"values", kValuesOf},
};

template <std::size_t kCount>
int find_in(const Name (&names)[kCount], const std::u16string& name) {
    for (const Name& known : names) {
        if (name == known.name) {
            return known.native;
        }
    }
    return -1;
}

double parse_int(const std::u16string& text, int base) {
    std::size_t at = 0;
    while (at < text.size() && (text[at] <= u' ' || text[at] == 0xA0u)) {
        ++at;
    }
    double sign = 1.0;
    if (at < text.size() && (text[at] == u'-' || text[at] == u'+')) {
        sign = text[at++] == u'-' ? -1.0 : 1.0;
    }
    if ((base == 0 || base == 16) && at + 1u < text.size() && text[at] == u'0'
        && (text[at + 1u] | 0x20) == u'x') {
        at += 2u;
        base = 16;
    }
    base = base == 0 ? 10 : base;
    if (base < 2 || base > 36) {
        return kNone;
    }
    double value = 0.0;
    const std::size_t start = at;
    for (; at < text.size(); ++at) {
        const char16_t c = text[at];
        const int digit = c >= u'0' && c <= u'9' ? c - u'0'
            : c >= u'a' && c <= u'z' ? c - u'a' + 10 : c >= u'A' && c <= u'Z' ? c - u'A' + 10 : 99;
        if (digit >= base) {
            break;
        }
        value = value * base + digit;
    }
    return at == start ? kNone : sign * value;
}

double parse_float(const std::u16string& text) {
    std::size_t from = 0;
    while (from < text.size() && text[from] <= u' ') {
        ++from;
    }
    std::size_t to = from;
    bool point = false;
    bool power = false;
    for (; to < text.size(); ++to) {
        const char16_t c = text[to];
        const char16_t before = to > from ? text[to - 1u] : u'\0';
        const bool sign = (c == u'-' || c == u'+') && (to == from || (before | 0x20) == u'e');
        if (c == u'.' && !point && !power) {
            point = true;
        } else if ((c | 0x20) == u'e' && !power && to > from) {
            power = true;
        } else if (!sign && !(c >= u'0' && c <= u'9')) {
            break;
        }
    }
    for (; to > from; --to) { // such as 3e
        const double value = to_number(text.substr(from, to - from));
        if (!std::isnan(value)) {
            return value;
        }
    }
    return kNone;
}

std::u16string changed_case(std::u16string text, bool large) {
    for (char16_t& c : text) {
        if (large ? c >= u'a' && c <= u'z' : c >= u'A' && c <= u'Z') {
            c = static_cast<char16_t>(c ^ 0x20);
        }
    }
    return text;
}

std::u16string escaped(const std::u16string& text) {
    static constexpr char16_t kHex[] = u"0123456789ABCDEF";
    std::u16string out;
    for (const char16_t c : text) {
        const bool plain = (c >= u'0' && c <= u'9') || (c >= u'A' && c <= u'Z')
            || (c >= u'a' && c <= u'z') || std::u16string(u"@*_+-./").find(c) != std::u16string::npos;
        if (plain) {
            out += c;
            continue;
        }
        out += c > 0xFFu ? u"%u" : u"%";
        for (int shift = c > 0xFFu ? 12 : 4; shift >= 0; shift -= 4) {
            out += kHex[(c >> shift) & 15];
        }
    }
    return out;
}

std::u16string unescaped(const std::u16string& text) {
    std::u16string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const bool wide = text[i] == u'%' && i + 5u < text.size() && text[i + 1u] == u'u';
        const std::size_t digits = wide ? 4u : 2u;
        const std::size_t from = i + (wide ? 2u : 1u);
        const double code = text[i] == u'%' && from + digits <= text.size()
            ? parse_int(text.substr(from, digits), 16) : kNone;
        if (std::isnan(code)) {
            out += text[i];
        } else {
            out += static_cast<char16_t>(code);
            i = from + digits - 1u;
        }
    }
    return out;
}

double largest(const double* values, std::size_t count, double sign) {
    double best = -std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < count; ++i) {
        if (std::isnan(values[i])) {
            return kNone;
        }
        best = std::max(best, sign * values[i]);
    }
    return sign * best;
}

} // namespace

int Natives::find(const std::u16string& name) {
    return find_in(kFunctions, name);
}

int Natives::find_method(Type type, const std::u16string& name) {
    switch (type) {
    case Type::kArray: return find_in(kArrayMethods, name);
    case Type::kString: return find_in(kTextMethods, name);
    case Type::kNumber: case Type::kBool:
        return name == u"toString" ? kToString : name == u"toFixed" ? kToFixed : -1;
    case Type::kNative: {
        const int found = find_in(kStaticMethods, name);
        return found >= 0 ? found : find_in(kFunctionMethods, name);
    }
    case Type::kFunction: case Type::kBound: return find_in(kFunctionMethods, name);
    case Type::kGenerator: return name == u"next" ? kNext : -1;
    case Type::kObject: {
        // Math has the plain functions.  Its constants are members of it.
        const int found = find_in(kObjectMethods, name);
        const int math = find_in(kFunctions, name);
        return math >= 0 && math < kLastMath && name != u"log" ? math : found;
    }
    default: return -1;
    }
}

bool Natives::makes(int native, Type type) {
    return native == kArrayOf || native == kZeros ? type == Type::kArray
        : native == kObjectOf ? type == Type::kObject || type == Type::kArray
        : native == kErrorOf && type == Type::kObject;
}

bool Natives::is_math(int native) {
    return native < kLastMath;
}

Value Natives::found_groups(Machine& m, const std::u16string& text, const std::vector<std::size_t>& found) {
    std::vector<Value> list;
    for (std::size_t i = 0; i + 1u < found.size(); i += 2u) {
        list.push_back(found[i] == std::u16string::npos
            ? Value() : m.text(text.substr(found[i], found[i + 1u] - found[i])));
    }
    const Value all = m.array(std::move(list));
    m.set_member(all, m.name(std::u16string(u"index")), static_cast<double>(found[0]));
    return all;
}

Value Natives::call(Machine& m, int native, const Value& self, const Value* given,
                    std::size_t count) {
    const auto value = [&](std::size_t i) { return i < count ? given[i] : Value(); };
    const auto number = [&](std::size_t i) { return i < count ? m.number(given[i]) : kNone; };
    if (native < kLastMath) {
        const double x = count == 0u ? kNone
            : given[0].is_number() ? given[0].number : m.number(given[0]);
        switch (native) {
        case kAbs: return std::fabs(x);
        case kAcos: return std::acos(x);
        case kAcosh: return std::acosh(x);
        case kAsin: return std::asin(x);
        case kAsinh: return std::asinh(x);
        case kAtan: return std::atan(x);
        case kAtanh: return std::atanh(x);
        case kAtan2: return std::atan2(x, number(1));
        case kCbrt: return std::cbrt(x);
        case kCeil: return std::ceil(x);
        case kClz32: {
            const auto bits = static_cast<std::uint32_t>(to_int32(x));
            double zeros = 0.0;
            for (std::uint32_t bit = 0x80000000u; bit != 0u && (bits & bit) == 0u; bit >>= 1u) {
                zeros += 1.0;
            }
            return zeros;
        }
        case kCos: return std::cos(x);
        case kCosh: return std::cosh(x);
        case kExp: return std::exp(x);
        case kExpm1: return std::expm1(x);
        case kFloor: return std::floor(x);
        case kFround: return static_cast<double>(static_cast<float>(x));
        case kImul:
            return static_cast<double>(static_cast<std::int32_t>(
                static_cast<std::uint32_t>(to_int32(x))
                * static_cast<std::uint32_t>(to_int32(number(1)))));
        case kLog: return std::log(x);
        case kLog10: return std::log10(x);
        case kLog1p: return std::log1p(x);
        case kLog2: return std::log2(x);
        case kHypot: {
            double sum = 0.0;
            for (std::size_t i = 0; i < count; ++i) {
                sum += number(i) * number(i);
            }
            return std::sqrt(sum);
        }
        case kMax:
        case kMin: {
            const double sign = native == kMax ? 1.0 : -1.0;
            if (count <= 8u) {
                double values[8];
                for (std::size_t i = 0; i < count; ++i) {
                    values[i] = number(i);
                }
                return largest(values, count, sign);
            }
            std::vector<double> values(count);
            for (std::size_t i = 0; i < count; ++i) {
                values[i] = number(i);
            }
            return largest(values.data(), count, sign);
        }
        case kPow: return m.binary(Operator::kPower, Value(x), Value(number(1)));
        case kRandom:
            m.random_ ^= m.random_ << 13u;
            m.random_ ^= m.random_ >> 7u;
            m.random_ ^= m.random_ << 17u;
            return static_cast<double>(m.random_ >> 11u) / 9007199254740992.0;
        case kRound: return std::floor(x + 0.5);
        case kSign: return x > 0.0 ? 1.0 : x < 0.0 ? -1.0 : x;
        case kSin: return std::sin(x);
        case kSinh: return std::sinh(x);
        case kSqrt: return std::sqrt(x);
        case kTan: return std::tan(x);
        case kTanh: return std::tanh(x);
        case kTrunc: return std::trunc(x);
        case kFmod: return std::fmod(x, number(1));
        default: return {};
        }
    }

    // The place that a negative or missing number means
    const auto place = [&](std::size_t i, std::size_t size, std::size_t otherwise) {
        if (i >= count || given[i].type == Type::kUndefined) {
            return otherwise;
        }
        const double at = std::trunc(number(i));
        const auto end = static_cast<double>(size);
        return static_cast<std::size_t>(std::isnan(at) ? 0.0
            : at < 0.0 ? std::max(at + end, 0.0) : std::min(at, end));
    };
    const auto call = [&](const Value& what, std::size_t i) {
        const Value all[] = {what, static_cast<double>(i), self};
        return m.call(value(0), {}, all, 3u);
    };
    const auto sized = [&](double size, const Value& filled) {
        if (!(size >= 0.0 && size <= static_cast<double>(Machine::kMostItems))) {
            (void)m.fail("a list is too long");
            size = 0.0;
        }
        return m.array(std::vector<Value>(static_cast<std::size_t>(size), filled));
    };

    switch (native) {
    case kParseInt: {
        const double base = count > 1u ? number(1) : 0.0;
        return parse_int(m.string(value(0)), std::isnan(base) ? 0 : static_cast<int>(base));
    }
    case kParseFloat: return parse_float(m.string(value(0)));
    case kIsNan: return Value::boolean(std::isnan(number(0)));
    case kIsFinite: return Value::boolean(std::isfinite(number(0)));
    case kIsInteger:
        return Value::boolean(value(0).is_number() && std::isfinite(number(0))
                              && number(0) == std::floor(number(0)));
    case kNumberOf: return count == 0u ? 0.0 : number(0);
    case kStringOf: return m.text(count == 0u ? std::u16string() : m.string(value(0)));
    case kBooleanOf: return Value::boolean(m.truth(value(0)));
    case kArrayOf:
        return count == 1u && value(0).is_number() ? sized(number(0), {})
                                                   : m.array({given, given + count});
    case kZeros:
        return value(0).type == Type::kArray ? m.array(Machine::object(value(0)).list)
                                             : sized(count == 0u ? 0.0 : number(0), 0.0);
    case kObjectOf:
        return value(0).is_nothing()
            ? Value(Type::kObject, m.make<Object>(Type::kObject, 0u)) : value(0);
    case kEvaluate:
        return value(0).type == Type::kString ? m.evaluate(Machine::chars(value(0))) : value(0);
    case kEscape: return m.text(escaped(m.string(value(0))));
    case kUnescape: return m.text(unescaped(m.string(value(0))));
    case kNothing: return {};
    case kZero: return 0.0;
    case kNext: {
        Value given;
        const bool more = self.type == Type::kGenerator
            && m.go_on(*static_cast<Generator*>(self.item), value(0), given);
        Object* const made = m.make<Object>(Type::kObject, 0u);
        made->members.set(m.name(std::u16string(u"value")), given);
        made->members.set(m.name(std::u16string(u"done")), Value::boolean(!more));
        return {Type::kObject, made};
    }
    case kErrorOf: {
        Object* const made = m.make<Object>(Type::kObject, 0u);
        made->members.set(m.message_, m.text(count == 0u ? std::u16string() : m.string(value(0))));
        return {Type::kObject, made};
    }
    case kParseJson: return m.evaluate(u"(" + m.string(value(0)) + u")");
    case kGetPrototype:
        return value(0).type == Type::kObject && Machine::object(value(0)).proto != nullptr
            ? Value(Type::kObject, Machine::object(value(0)).proto) : Value::null();
    case kSetPrototype: case kCreate: {
        const Value to = native == kCreate ? Value(Type::kObject, m.make<Object>(Type::kObject, 0u)) : value(0);
        const Value from = value(native == kCreate ? 0 : 1);
        if (to.type == Type::kObject && (from.type == Type::kObject || from.is_nothing())) {
            Object* const proto = from.is_nothing() ? nullptr : &Machine::object(from);
            for (const Object* each = proto; each != nullptr; each = each->proto) {
                if (each == to.item) {
                    (void)m.fail("an object inside itself");
                    return {};
                }
            }
            Machine::object(to).proto = proto;
        }
        return to;
    }
    case kTest: case kExec: {
        if (self.type != Type::kObject || Machine::object(self).pattern < 0) {
            (void)m.fail("this has no such function");
            return {};
        }
        TextPattern::Found found;
        const std::u16string text = m.string(value(0));
        const TextPattern& pattern = m.patterns_[static_cast<std::size_t>(Machine::object(self).pattern)];
        const int last = m.name(std::u16string(u"lastIndex"));
        std::size_t from = 0;
        if (pattern.everywhere()) {
            const double at = m.number(m.member(self, last));
            from = at > 0.0 ? static_cast<std::size_t>(std::min(at, 1e9)) : 0u;
        }
        const bool good = from <= text.size() && pattern.find(text, from, found);
        if (pattern.everywhere()) {
            m.set_member(self, last, good ? static_cast<double>(found[1]) : 0.0);
        }
        return native == kTest ? Value::boolean(good) : good ? found_groups(m, text, found) : Value::null();
    }
    case kSame: return value(0);
    case kToString: {
        const double base = count > 0u ? number(0) : 10.0;
        return m.text(self.is_number() && base >= 2.0 && base <= 36.0
            ? number_text(self.number, static_cast<int>(base)) : m.string(self));
    }
    case kToFixed: {
        const int digits = static_cast<int>(std::clamp(count > 0u ? number(0) : 0.0, 0.0, 30.0));
        char out[380];
        std::snprintf(out, sizeof(out), "%.*f", digits, m.number(self));
        return m.text(from_utf8(out));
    }
    case kBind: {
        Bound* const bound = m.make<Bound>(Type::kBound, sizeof(Value) * count);
        bound->target = self;
        bound->self = value(0);
        bound->arguments.assign(given + std::min<std::size_t>(count, 1u), given + count);
        return {Type::kBound, bound};
    }
    case kCallWith:
        return m.call(self, value(0), given + std::min<std::size_t>(count, 1u),
                      count - std::min<std::size_t>(count, 1u));
    case kApply: {
        const std::vector<Value> all = value(1).type == Type::kArray
            ? Machine::object(value(1)).list : std::vector<Value>();
        return m.call(self, value(0), all.data(), all.size());
    }
    case kFrom: {
        std::vector<Value> list;
        if (value(0).type == Type::kObject) {
            const Value size = m.member(value(0), m.length_);
            list = Machine::object(sized(m.number(size), {})).list;
        } else {
            list = Machine::object(m.list_of(value(0))).list;
        }
        for (std::size_t i = 0; count > 1u && i < list.size() && !m.failed(); ++i) {
            const Value all[] = {list[i], static_cast<double>(i)};
            list[i] = m.call(value(1), {}, all, 2u);
        }
        return m.array(std::move(list));
    }
    case kIsArray: return Value::boolean(value(0).type == Type::kArray);
    case kOf: return m.array({given, given + count});
    case kFromCharCode: {
        std::u16string all;
        for (std::size_t i = 0; i < count; ++i) {
            all += static_cast<char16_t>(to_int32(number(i)));
        }
        return m.text(std::move(all));
    }
    case kKeys: case kValues: case kEntries: {
        std::vector<Value> list;
        const auto add = [&](const Value& key, const Value& what) {
            list.push_back(native == kKeys ? key : native == kValues ? what : m.array({key, what}));
        };
        if (value(0).type == Type::kArray) {
            const std::vector<Value> from = Machine::object(value(0)).list;
            for (std::size_t i = 0; i < from.size(); ++i) {
                add(m.text(number_text(static_cast<double>(i))), from[i]);
            }
        }
        if (const Members* const from = m.members(value(0))) {
            for (const auto& member : from->list) {
                add(m.program_text(member.first), member.second);
            }
        }
        return m.array(std::move(list));
    }
    case kAssign:
        for (std::size_t i = 1; i < count; ++i) {
            const Members* const from = m.members(given[i]);
            for (std::size_t k = 0; from != nullptr && k < from->list.size(); ++k) {
                m.set_member(value(0), from->list[k].first, from->list[k].second);
            }
        }
        return value(0);
    case kHasOwn: return m.binary(Operator::kIn, value(0), self);
    case kPatternOf: {
        if (value(0).type == Type::kObject) {
            return value(0); // it is one already
        }
        const Value made = m.pattern(m.string(value(0)) + u"/" + (count > 1u ? m.string(value(1)) : std::u16string()));
        return made;
    }
    case kMapOf: case kSetOf: {
        Object* const made = m.make<Object>(Type::kObject, 200u);
        const Value result(Type::kObject, made);
        made->table = std::make_unique<Table>();
        made->table->only_keys = native == kSetOf;
        if (!value(0).is_nothing()) {
            const Value from = m.list_of(value(0));
            for (const Value& each : Machine::object(from).list) {
                if (native == kSetOf) {
                    m.put_in_table(*made->table, each, each);
                } else if (each.type == Type::kArray) {
                    const std::vector<Value>& both = Machine::object(each).list;
                    m.put_in_table(*made->table, both.empty() ? Value() : both[0],
                                   both.size() < 2u ? Value() : both[1]);
                }
            }
        }
        return result;
    }
    default: break;
    }

    if (self.type == Type::kObject && Machine::object(self).table != nullptr) {
        Table& table = *Machine::object(self).table;
        const auto found = table.places.find(m.table_key(value(0)));
        const bool there = found != table.places.end();
        switch (native) {
        case kTableGet: return there ? table.list[found->second].second : Value();
        case kTableHas: return Value::boolean(there);
        case kTableSet: case kTableAdd:
            m.put_in_table(table, value(0), native == kTableAdd ? value(0) : value(1));
            return self;
        case kTableDelete:
            if (there) {
                table.list.erase(table.list.begin() + static_cast<std::ptrdiff_t>(found->second));
                table.places.clear();
                for (std::size_t i = 0; i < table.list.size(); ++i) {
                    table.places[m.table_key(table.list[i].first)] = i;
                }
            }
            return Value::boolean(there);
        case kNothing:
            table.list.clear();
            table.places.clear();
            return {};
        case kForEach: case kEntriesOf: case kKeysOf: case kValuesOf: {
            std::vector<Value> all;
            for (std::size_t i = 0; i < table.list.size() && !m.failed(); ++i) {
                const std::pair<Value, Value> each = table.list[i];
                if (native == kForEach) {
                    const Value both[] = {each.second, each.first, self};
                    (void)m.call(value(0), {}, both, 3u);
                } else {
                    all.push_back(native == kKeysOf ? each.first : native == kValuesOf ? each.second
                                                                 : m.array({each.first, each.second}));
                }
            }
            return native == kForEach ? Value() : m.array(std::move(all));
        }
        default: break;
        }
    }

    if (self.type == Type::kArray) {
        std::vector<Value>& list = Machine::object(self).list;
        // A function can change the list while it is called for its parts.
        const auto part = [&](std::size_t i) { return i < list.size() ? list[i] : Value(); };
        const std::size_t size = list.size();
        switch (native) {
        case kAt: {
            const double at = std::trunc(number(0));
            const double from = at < 0.0 ? at + static_cast<double>(size) : at;
            return from >= 0.0 ? part(static_cast<std::size_t>(from)) : Value();
        }
        case kConcat: {
            std::vector<Value> all = list;
            for (std::size_t i = 0; i < count; ++i) {
                if (given[i].type == Type::kArray) {
                    const std::vector<Value>& more = Machine::object(given[i]).list;
                    all.insert(all.end(), more.begin(), more.end());
                } else {
                    all.push_back(given[i]);
                }
            }
            return m.array(std::move(all));
        }
        case kFill:
            for (std::size_t i = place(1, size, 0u); i < place(2, size, size); ++i) {
                list[i] = value(0);
            }
            return self;
        case kEvery: case kSome:
            for (std::size_t i = 0; i < size && !m.failed(); ++i) {
                if (m.truth(call(part(i), i)) == (native == kSome)) {
                    return Value::boolean(native == kSome);
                }
            }
            return Value::boolean(native == kEvery);
        case kFind: case kFindIndex:
            for (std::size_t i = 0; i < size && !m.failed(); ++i) {
                if (m.truth(call(part(i), i))) {
                    return native == kFind ? part(i) : Value(static_cast<double>(i));
                }
            }
            return native == kFind ? Value() : Value(-1.0);
        case kFilter: case kMap: case kForEach: case kFlatMap: {
            std::vector<Value> all;
            for (std::size_t i = 0; i < size && !m.failed(); ++i) {
                const Value before = part(i);
                const Value result = call(before, i);
                if (native == kMap) {
                    all.push_back(result);
                } else if (native == kFilter && m.truth(result)) {
                    all.push_back(before);
                } else if (native == kFlatMap && result.type == Type::kArray) {
                    const std::vector<Value>& more = Machine::object(result).list;
                    all.insert(all.end(), more.begin(), more.end());
                } else if (native == kFlatMap) {
                    all.push_back(result);
                }
            }
            return native == kForEach ? Value() : m.array(std::move(all));
        }
        case kFlat: {
            std::vector<Value> all = list;
            const double depth = std::min(count > 0u ? number(0) : 1.0, 16.0);
            for (double level = 0.0; level < depth; level += 1.0) {
                std::vector<Value> next;
                for (const Value& each : all) {
                    if (each.type == Type::kArray) {
                        const std::vector<Value>& more = Machine::object(each).list;
                        next.insert(next.end(), more.begin(), more.end());
                    } else {
                        next.push_back(each);
                    }
                }
                if (next.size() > Machine::kMostItems) {
                    (void)m.fail("a list is too long");
                    break;
                }
                all = std::move(next);
            }
            return m.array(std::move(all));
        }
        case kIncludes: case kIndexOf:
            for (std::size_t i = 0; i < size; ++i) {
                if (m.same(list[i], value(0))) {
                    return native == kIncludes ? Value::boolean(true)
                                               : Value(static_cast<double>(i));
                }
            }
            return native == kIncludes ? Value::boolean(false) : Value(-1.0);
        case kLastIndexOf:
            for (std::size_t i = size; i > 0u; --i) {
                if (m.same(list[i - 1u], value(0))) {
                    return static_cast<double>(i - 1u);
                }
            }
            return -1.0;
        case kJoin: {
            const std::u16string between =
                value(0).type == Type::kUndefined ? u"," : m.string(value(0));
            std::u16string all;
            for (std::size_t i = 0; i < size && all.size() < Machine::kMostItems; ++i) {
                all += i > 0u ? between : std::u16string();
                all += list[i].is_nothing() ? std::u16string() : m.string(list[i]);
            }
            return m.text(std::move(all));
        }
        case kPop: case kShift: {
            if (list.empty()) {
                return {};
            }
            const Value gone = native == kPop ? list.back() : list.front();
            list.erase(native == kPop ? list.end() - 1 : list.begin());
            return gone;
        }
        case kPush: case kUnshift:
            if (size + count > Machine::kMostItems) {
                (void)m.fail("a list is too long");
                return {};
            }
            list.insert(native == kPush ? list.end() : list.begin(), given, given + count);
            m.memory_ += sizeof(Value) * count;
            return static_cast<double>(list.size());
        case kReduce: case kReduceRight: {
            const bool back = native == kReduceRight;
            std::size_t i = count > 1u ? 0u : 1u;
            if (size == 0u && count < 2u) {
                (void)m.fail("reduce of an empty list");
                return {};
            }
            Value sum = count > 1u ? value(1) : part(back ? size - 1u : 0u);
            for (; i < size && !m.failed(); ++i) {
                const std::size_t at = back ? size - 1u - i : i;
                const Value all[] = {sum, part(at), static_cast<double>(at), self};
                sum = m.call(value(0), {}, all, 4u);
            }
            return sum;
        }
        case kReverse: std::reverse(list.begin(), list.end()); return self;
        case kSlice: {
            const std::size_t from = place(0, size, 0u);
            const std::size_t to = std::max(place(1, size, size), from);
            return m.array({list.begin() + static_cast<std::ptrdiff_t>(from),
                            list.begin() + static_cast<std::ptrdiff_t>(to)});
        }
        case kSplice: {
            const std::size_t from = place(0, size, 0u);
            const double wanted = count > 1u ? std::max(number(1), 0.0) : static_cast<double>(size);
            const auto gone = static_cast<std::ptrdiff_t>(
                std::min(wanted, static_cast<double>(size - from)));
            const auto start = list.begin() + static_cast<std::ptrdiff_t>(from);
            std::vector<Value> out(start, start + gone);
            const auto next = list.erase(start, start + gone);
            if (count > 2u) {
                list.insert(next, given + 2, given + count);
            }
            return m.array(std::move(out));
        }
        case kSort: {
            // Of its own, because the order that a formula gives can make no sense.
            std::vector<Value> all = list;
            const auto after = [&](const Value& a, const Value& b) {
                if (value(0).type == Type::kUndefined) {
                    return m.string(a) > m.string(b);
                }
                const Value both[] = {a, b};
                return m.number(m.call(value(0), {}, both, 2u)) > 0.0;
            };
            std::vector<Value> other(all.size());
            for (std::size_t width = 1; width < all.size() && !m.failed(); width *= 2u) {
                for (std::size_t from = 0; from < all.size(); from += 2u * width) {
                    std::size_t a = from;
                    const std::size_t middle = std::min(from + width, all.size());
                    std::size_t b = middle;
                    const std::size_t end = std::min(from + 2u * width, all.size());
                    for (std::size_t to = from; to < end; ++to) {
                        const bool second = a >= middle || (b < end && after(all[a], all[b]));
                        other[to] = second ? all[b++] : all[a++];
                    }
                }
                all.swap(other);
            }
            Machine::object(self).list = std::move(all);
            return self;
        }
        case kEntriesOf: case kKeysOf: case kValuesOf: {
            std::vector<Value> all;
            for (std::size_t i = 0; i < size; ++i) {
                const Value at = static_cast<double>(i);
                all.push_back(native == kKeysOf ? at : native == kValuesOf ? list[i]
                                                                           : m.array({at, list[i]}));
            }
            return m.array(std::move(all));
        }
        default: break;
        }
        return {};
    }

    if (self.type != Type::kString) {
        (void)m.fail("this has no such function");
        return {};
    }
    const std::u16string& all = Machine::chars(self);
    const std::size_t size = all.size();
    switch (native) {
    case kCharCodeAt: case kCharAt: case kAt: {
        double at = count == 0u ? 0.0 : std::trunc(number(0));
        at = std::isnan(at) ? 0.0 : native == kAt && at < 0.0 ? at + static_cast<double>(size) : at;
        const bool there = at >= 0.0 && at < static_cast<double>(size);
        if (native == kCharCodeAt) {
            return there ? static_cast<double>(all[static_cast<std::size_t>(at)]) : kNone;
        }
        return there ? m.letter(all[static_cast<std::size_t>(at)])
            : native == kAt ? Value() : m.text(u"");
    }
    case kConcat: {
        std::u16string out = all;
        for (std::size_t i = 0; i < count; ++i) {
            out += m.string(given[i]);
        }
        return m.text(std::move(out));
    }
    case kIncludes: return Value::boolean(all.find(m.string(value(0))) != std::u16string::npos);
    case kIndexOf: {
        const std::size_t at = all.find(m.string(value(0)), place(1, size, 0u));
        return at == std::u16string::npos ? -1.0 : static_cast<double>(at);
    }
    case kLastIndexOf: {
        const std::size_t at = all.rfind(m.string(value(0)));
        return at == std::u16string::npos ? -1.0 : static_cast<double>(at);
    }
    case kStartsWith: return Value::boolean(all.rfind(m.string(value(0)), 0) == 0u);
    case kEndsWith: {
        const std::u16string end = m.string(value(0));
        return Value::boolean(end.size() <= size
                              && all.compare(size - end.size(), end.size(), end) == 0);
    }
    case kPadStart: case kPadEnd: {
        const std::u16string with = count > 1u ? m.string(value(1)) : u" ";
        const double wanted = std::min(number(0), static_cast<double>(Machine::kMostItems));
        std::u16string more;
        while (!with.empty() && static_cast<double>(size + more.size()) < wanted) {
            more += with[more.size() % with.size()];
        }
        return m.text(native == kPadStart ? more + all : all + more);
    }
    case kRepeat: {
        const double times = std::max(std::trunc(number(0)), 0.0);
        if (times * static_cast<double>(size) > static_cast<double>(Machine::kMostItems)) {
            (void)m.fail("a text is too long");
            return {};
        }
        std::u16string out;
        for (double i = 0.0; i < times; i += 1.0) {
            out += all;
        }
        return m.text(std::move(out));
    }
    case kSlice: {
        const std::size_t from = place(0, size, 0u);
        const std::size_t to = place(1, size, size);
        return m.text(to > from ? all.substr(from, to - from) : std::u16string());
    }
    case kSubstr: {
        const std::size_t from = place(0, size, 0u);
        const double wanted = count > 1u ? std::max(number(1), 0.0) : static_cast<double>(size);
        return m.text(all.substr(from, static_cast<std::size_t>(
            std::min(wanted, static_cast<double>(size)))));
    }
    case kSubstring: {
        const auto at = [&](std::size_t i, double otherwise) {
            const double wanted = i < count && given[i].type != Type::kUndefined ? number(i) : otherwise;
            return static_cast<std::size_t>(
                std::clamp(std::isnan(wanted) ? 0.0 : wanted, 0.0, static_cast<double>(size)));
        };
        const std::size_t a = at(0, 0.0);
        const std::size_t b = at(1, static_cast<double>(size));
        return m.text(all.substr(std::min(a, b), std::max(a, b) - std::min(a, b)));
    }
    case kToLowerCase: return m.text(changed_case(all, false));
    case kToUpperCase: return m.text(changed_case(all, true));
    case kTrim: {
        const std::u16string spaces = u" \t\r\n\v\f\u00A0";
        const std::size_t from = all.find_first_not_of(spaces);
        return m.text(from == std::u16string::npos
            ? std::u16string() : all.substr(from, all.find_last_not_of(spaces) - from + 1u));
    }
    case kSplit: case kReplace: case kReplaceAll: case kMatch: case kMatchAll: case kSearch: {
        const std::u16string from = all; // new texts can move nothing, but be safe
        const bool by_pattern = value(0).type == Type::kObject && Machine::object(value(0)).pattern >= 0;
        if (!by_pattern && native >= kMatch) {
            (void)m.fail("this needs a pattern between / and /");
            return {};
        }
        const std::u16string wanted = by_pattern ? std::u16string() : m.string(value(0));
        const bool every = native == kReplaceAll || native == kSplit || native == kMatchAll
            || (by_pattern && m.patterns_[static_cast<std::size_t>(Machine::object(value(0)).pattern)].everywhere());
        // The next place where it is, with its groups
        const auto next = [&](std::size_t start, TextPattern::Found& found) {
            if (by_pattern) {
                return m.patterns_[static_cast<std::size_t>(Machine::object(value(0)).pattern)]
                    .find(from, start, found);
            }
            const std::size_t at = from.find(wanted, start);
            found = {at, at + wanted.size()};
            return at != std::u16string::npos;
        };
        TextPattern::Found found;
        if (native == kSearch) {
            return next(0, found) ? static_cast<double>(found[0]) : -1.0;
        }
        if (native == kMatch || native == kMatchAll) {
            if (native == kMatch && !every) {
                return next(0, found) ? found_groups(m, from, found) : Value::null();
            }
            std::vector<Value> list;
            for (std::size_t start = 0; !m.failed() && next(start, found);) {
                list.push_back(native == kMatchAll ? found_groups(m, from, found)
                                                   : m.text(from.substr(found[0], found[1] - found[0])));
                start = found[1] > found[0] ? found[1] : found[1] + 1u;
            }
            return native == kMatch && list.empty() ? Value::null() : m.array(std::move(list));
        }
        if (native == kSplit) {
            std::vector<Value> parts;
            if (value(0).type == Type::kUndefined) {
                return m.array({self});
            }
            std::size_t start = 0;
            for (std::size_t look = 0; !m.failed() && look < from.size() && next(look, found);) {
                if (found[1] == found[0]) { // between two letters
                    if (found[0] == start) {
                        look = start + 1u;
                        if (look >= from.size() || !next(look, found)) {
                            break;
                        }
                    }
                    if (found[0] >= from.size()) {
                        break;
                    }
                }
                parts.push_back(m.text(from.substr(start, found[0] - start)));
                for (std::size_t group = 2; group + 1u < found.size(); group += 2u) {
                    parts.push_back(found[group] == std::u16string::npos
                        ? Value() : m.text(from.substr(found[group], found[group + 1u] - found[group])));
                }
                start = look = found[1];
            }
            if (!(from.empty() && next(0, found))) {
                parts.push_back(m.text(from.substr(start)));
            }
            const double most = count > 1u ? number(1) : -1.0;
            if (most >= 0.0 && most < static_cast<double>(parts.size())) {
                parts.resize(static_cast<std::size_t>(most));
            }
            return m.array(std::move(parts));
        }
        const bool calls = value(1).type == Type::kFunction || value(1).type == Type::kNative
            || value(1).type == Type::kBound;
        const std::u16string with = calls ? std::u16string() : m.string(value(1));
        std::u16string out;
        std::size_t done = 0;
        for (std::size_t start = 0; !m.failed() && start <= from.size() && next(start, found);) {
            out += from.substr(done, found[0] - done);
            const auto group = [&](std::size_t number) {
                return 2u * number + 1u >= found.size() || found[2u * number] == std::u16string::npos
                    ? std::u16string()
                    : from.substr(found[2u * number], found[2u * number + 1u] - found[2u * number]);
            };
            if (calls) {
                std::vector<Value> given_parts;
                for (std::size_t i = 0; 2u * i < found.size(); ++i) {
                    given_parts.push_back(found[2u * i] == std::u16string::npos ? Value() : m.text(group(i)));
                }
                given_parts.push_back(static_cast<double>(found[0]));
                out += m.string(m.call(value(1), {}, given_parts.data(), given_parts.size()));
            } else {
                for (std::size_t k = 0; k < with.size(); ++k) {
                    const char16_t after = k + 1u < with.size() ? with[k + 1u] : u'\0';
                    if (with[k] == u'$' && after >= u'1' && after <= u'9'
                        && 2u * static_cast<std::size_t>(after - u'0') < found.size()) {
                        out += group(static_cast<std::size_t>(after - u'0'));
                        ++k;
                    } else if (with[k] == u'$' && (after == u'&' || after == u'$')) {
                        out += after == u'&' ? group(0) : u"$";
                        ++k;
                    } else {
                        out += with[k];
                    }
                }
            }
            done = found[1];
            start = found[1] > found[0] ? found[1] : found[1] + 1u;
            if (!every || out.size() > Machine::kMostItems) {
                break;
            }
        }
        return m.text(out + (done < from.size() ? from.substr(done) : std::u16string()));
    }
    default: break;
    }
    return {};
}

} // namespace recca::formula
