#include "audio/formula_machine.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <utility>

namespace recca::formula {

using Type = Value::Type;

namespace {
constexpr double kNone = std::numeric_limits<double>::quiet_NaN();
constexpr std::size_t kFewMembers = 12u;
constexpr std::size_t kCleanAfter = 16u << 20u; // bytes
} // namespace

std::int32_t to_int32(double value) {
    constexpr double kSafe = 9.2e18;
    if (value > -kSafe && value < kSafe) {
        return static_cast<std::int32_t>(static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(static_cast<std::int64_t>(value))));
    }
    if (!std::isfinite(value)) {
        return 0;
    }
    const double rest = std::fmod(value, 4294967296.0);
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(static_cast<std::int64_t>(rest)));
}

double remainder(double a, double b) {
    // Most are of whole numbers.
    if (a >= 0.0 && b >= 1.0 && a < 4294967296.0 && b < 4294967296.0) {
        const auto whole_a = static_cast<std::uint32_t>(a);
        const auto whole_b = static_cast<std::uint32_t>(b);
        if (static_cast<double>(whole_a) == a && static_cast<double>(whole_b) == b) {
            return whole_a % whole_b;
        }
    }
    return std::fmod(a, b);
}

std::u16string number_text(double value, int base) {
    if (std::isnan(value)) {
        return u"NaN";
    }
    if (std::isinf(value)) {
        return value > 0.0 ? u"Infinity" : u"-Infinity";
    }
    if (value == 0.0) {
        return u"0";
    }
    std::string out;
    if (base != 10) {
        double whole = std::floor(std::fabs(value));
        double part = std::fabs(value) - whole;
        do {
            const int digit = static_cast<int>(std::fmod(whole, base));
            out.insert(out.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[digit]);
            whole = std::floor(whole / base);
        } while (whole > 0.0);
        if (part > 0.0) {
            out += '.';
            for (int i = 0; i < 52 && part > 0.0; ++i) {
                part *= base;
                out += "0123456789abcdefghijklmnopqrstuvwxyz"[static_cast<int>(part)];
                part -= std::floor(part);
            }
        }
        return from_utf8((value < 0.0 ? "-" : "") + out);
    }
    char digits[40];
    if (std::fabs(value) < 1e15 && value == std::floor(value)) {
        std::snprintf(digits, sizeof(digits), "%.0f", value);
        return from_utf8(digits);
    }
    int precision = 0; // the shortest that reads the same
    do {
        std::snprintf(digits, sizeof(digits), "%.*e", precision, value);
    } while (std::strtod(digits, nullptr) != value && ++precision < 17);
    const std::string all = digits;
    const std::size_t e = all.find('e');
    const int exponent = std::atoi(all.c_str() + e + 1u);
    std::string number;
    for (const char c : all.substr(0, e)) {
        if (c >= '0' && c <= '9') {
            number += c;
        }
    }
    const int count = static_cast<int>(number.size());
    if (exponent >= 21 || exponent < -6) {
        out = number.substr(0, 1) + (count > 1 ? "." + number.substr(1) : "") + "e"
            + (exponent < 0 ? "-" : "+") + std::to_string(std::abs(exponent));
    } else if (exponent < 0) {
        out = "0." + std::string(static_cast<std::size_t>(-exponent - 1), '0') + number;
    } else if (count <= exponent + 1) {
        out = number + std::string(static_cast<std::size_t>(exponent + 1 - count), '0');
    } else {
        const auto point = static_cast<std::size_t>(exponent + 1);
        out = number.substr(0, point) + "." + number.substr(point);
    }
    return from_utf8((value < 0.0 ? "-" : "") + out);
}

// --- Memory ------------------------------------------------------------------

Value* Members::find(int name) {
    if (places != nullptr) {
        const auto found = places->find(name);
        return found == places->end() ? nullptr : &list[found->second].second;
    }
    for (auto& member : list) {
        if (member.first == name) {
            return &member.second;
        }
    }
    return nullptr;
}

void Members::set(int name, const Value& value) {
    if (Value* const found = find(name)) {
        *found = value;
        return;
    }
    list.emplace_back(name, value);
    if (places != nullptr) {
        (*places)[name] = list.size() - 1u;
    } else if (list.size() > kFewMembers) {
        places = std::make_unique<std::unordered_map<int, std::size_t>>();
        for (std::size_t i = 0; i < list.size(); ++i) {
            (*places)[list[i].first] = i;
        }
    }
}

void Members::remove(int name) {
    const auto found = std::find_if(list.begin(), list.end(),
                                    [name](const auto& member) { return member.first == name; });
    if (found != list.end()) {
        list.erase(found);
        if (places != nullptr) {
            places->clear();
        }
        for (std::size_t i = 0; places != nullptr && i < list.size(); ++i) {
            (*places)[list[i].first] = i;
        }
    }
}

Machine::Machine() : stack_(kStackSize), clean_at_(kCleanAfter) {
    frames_.reserve(kMostFrames + 1u); // so that they never move
    letters_.resize(256);
    methods_.resize(static_cast<std::size_t>(Type::kWindow) + 1u);
    length_ = name(std::u16string(u"length"));
    prototype_ = name(std::u16string(u"prototype"));
    name_ = name(std::u16string(u"name"));
    message_ = name(std::u16string(u"message"));
    define_globals();
}

void Machine::delete_item(Item* item) {
    switch (item->type) {
    case Type::kString: delete static_cast<Text*>(item); break;
    case Type::kFunction: delete static_cast<Closure*>(item); break;
    case Type::kBound: delete static_cast<Bound*>(item); break;
    case Type::kAccessor: delete static_cast<Accessor*>(item); break;
    case Type::kGenerator: delete static_cast<Generator*>(item); break;
    case Type::kBox: // needs no destructor
        spare_boxes_.push_back(item);
        break;
    default:
        static_cast<Object*>(item)->~Object();
        spare_objects_.push_back(item);
        break;
    }
}

namespace {

std::size_t size_of(const Item* item) {
    constexpr std::size_t kEach = 80u;
    switch (item->type) {
    case Type::kString: return kEach + 2u * static_cast<const Text*>(item)->value.capacity();
    case Type::kArray:
    case Type::kObject: {
        const Object* const object = static_cast<const Object*>(item);
        return kEach + sizeof(Value) * object->list.capacity()
            + 24u * object->members.list.capacity();
    }
    default: return kEach;
    }
}
} // namespace

Machine::~Machine() {
    while (items_ != nullptr) {
        Item* const next = items_->next;
        delete_item(items_);
        items_ = next;
    }
    for (void* const place : spare_boxes_) {
        ::operator delete(place);
    }
    for (void* const place : spare_objects_) {
        ::operator delete(place);
    }
}

void Machine::mark(const Value& value, std::vector<Item*>& waiting) {
    if (value.type >= Type::kString && value.type != Type::kWindow && !value.item->used) {
        value.item->used = true;
        if (value.type != Type::kString) {
            waiting.push_back(value.item);
        }
    }
}

void Machine::clean_up_if_full() {
    if (memory_ > clean_at_) {
        clean_up();
        clean_at_ = memory_ + std::max(kCleanAfter, memory_ / 2u);
    }
}

// Only between two samples, when nothing is on the stack.
void Machine::clean_up() {
    std::vector<Item*> waiting;
    for (const std::vector<Value>* const list : {&globals_, &texts_, &letters_, &once_}) {
        for (const Value& value : *list) {
            mark(value, waiting);
        }
    }
    mark(kept_, waiting);
    const auto mark_members = [&](const Members& members) {
        for (const auto& member : members.list) {
            mark(member.second, waiting);
        }
    };
    const auto mark_item = [&](Item* item) {
        if (item != nullptr) {
            mark({item->type, item}, waiting);
        }
    };
    mark(thrown_, waiting);
    while (!waiting.empty()) {
        Item* const item = waiting.back();
        waiting.pop_back();
        switch (item->type) {
        case Type::kArray:
        case Type::kObject:
            for (const Value& value : static_cast<Object*>(item)->list) {
                mark(value, waiting);
            }
            mark_members(static_cast<Object*>(item)->members);
            if (static_cast<Object*>(item)->table != nullptr) {
                for (const auto& each : static_cast<Object*>(item)->table->list) {
                    mark(each.first, waiting);
                    mark(each.second, waiting);
                }
            }
            if (static_cast<Object*>(item)->between != nullptr) {
                for (const auto& each : *static_cast<Object*>(item)->between) {
                    mark(each.second, waiting);
                }
            }
            mark_item(static_cast<Object*>(item)->proto);
            break;
        case Type::kGenerator:
            mark(static_cast<Generator*>(item)->self, waiting);
            for (const Value& value : static_cast<Generator*>(item)->stack) {
                mark(value, waiting);
            }
            break;
        case Type::kAccessor:
            mark(static_cast<Accessor*>(item)->get, waiting);
            mark(static_cast<Accessor*>(item)->set, waiting);
            break;
        case Type::kFunction:
            mark_item(static_cast<Closure*>(item)->prototype);
            mark_item(static_cast<Closure*>(item)->home);
            mark_item(static_cast<Closure*>(item)->parent);
            mark(static_cast<Closure*>(item)->values, waiting);
            for (Item* const box : static_cast<Closure*>(item)->boxes) {
                mark({Type::kBox, box}, waiting);
            }
            mark(static_cast<Closure*>(item)->self, waiting);
            mark_members(static_cast<Closure*>(item)->members);
            break;
        case Type::kBound: {
            const Bound& bound = *static_cast<Bound*>(item);
            mark(bound.target, waiting);
            mark(bound.self, waiting);
            for (const Value& value : bound.arguments) {
                mark(value, waiting);
            }
            break;
        }
        case Type::kBox: mark(static_cast<Box*>(item)->value, waiting); break;
        default: break;
        }
    }
    memory_ = 0;
    Item** place = &items_;
    while (*place != nullptr) {
        Item* const item = *place;
        if (item->used) {
            item->used = false;
            memory_ += size_of(item);
            place = &item->next;
        } else {
            *place = item->next;
            delete_item(item);
        }
    }
}

Value Machine::text(std::u16string value) {
    if (value.size() == 1u) {
        return letter(value[0]);
    }
    Text* const item = make<Text>(Type::kString, 2u * value.size());
    item->value = std::move(value);
    return {Type::kString, item};
}

Value Machine::letter(char16_t value) {
    if (value < letters_.size() && letters_[value].type == Type::kString) {
        return letters_[value];
    }
    Text* const item = make<Text>(Type::kString, 2u);
    item->value = std::u16string(1u, value);
    const Value result(Type::kString, item);
    if (value < letters_.size()) {
        letters_[value] = result;
    }
    return result;
}

Value Machine::pattern(const std::u16string& source) {
    Object* const made = make<Object>(Type::kObject, 0u);
    const auto known = known_patterns_.find(source);
    if (known != known_patterns_.end()) {
        made->pattern = known->second;
        return {Type::kObject, made};
    }
    constexpr std::size_t kMostPatterns = 2000;
    patterns_.emplace_back();
    made->pattern = static_cast<int>(patterns_.size()) - 1;
    known_patterns_[source] = made->pattern;
    if (!patterns_.back().compile(source) || patterns_.size() > kMostPatterns) {
        (void)fail("this pattern between / and / does not work here");
    }
    return {Type::kObject, made};
}

Value Machine::array(std::vector<Value> list) {
    Object* const item = make<Object>(Type::kArray, sizeof(Value) * list.size());
    item->list = std::move(list);
    return {Type::kArray, item};
}

Value Machine::program_text(int number) {
    const auto place = static_cast<std::size_t>(number);
    if (place >= texts_.size()) {
        texts_.resize(program.texts.size());
    }
    if (texts_[place].type != Type::kString) {
        const Value made = text(program.texts[place]);
        texts_[place] = made;
    }
    return texts_[place];
}

int Machine::name(const std::u16string& value) {
    const auto found = names_.find(value);
    if (found != names_.end()) {
        return found->second;
    }
    const int number = program.text(value);
    if (names_.size() < 100000u) {
        names_[value] = number;
    }
    return number;
}

int Machine::name(const Value& value) {
    return name(value.type == Type::kString ? chars(value) : string(value));
}

bool Machine::fail(const char* what) {
    if (error.empty()) {
        error = what;
    }
    return false;
}

// --- Values ------------------------------------------------------------------

bool Machine::truth(const Value& value) const {
    switch (value.type) {
    case Type::kUndefined: case Type::kNull: return false;
    case Type::kBool: return value.number != 0.0;
    case Type::kNumber: return value.number != 0.0 && !std::isnan(value.number);
    case Type::kString: return !chars(value).empty();
    default: return true;
    }
}

double Machine::number(const Value& value) {
    switch (value.type) {
    case Type::kNumber: case Type::kBool: return value.number;
    case Type::kNull: return 0.0;
    case Type::kString: {
        Text& text = *static_cast<Text*>(value.item);
        if (!text.number_known) {
            text.number = to_number(text.value);
            text.number_known = true;
        }
        return text.number;
    }
    case Type::kArray:
        return object(value).list.empty() ? 0.0
            : object(value).list.size() == 1u && object(value).list[0].type == Type::kNumber
            ? object(value).list[0].number : number(simple(value));
    default: return kNone;
    }
}

std::u16string Machine::string(const Value& value) {
    switch (value.type) {
    case Type::kUndefined: return u"undefined";
    case Type::kNull: return u"null";
    case Type::kBool: return value.number != 0.0 ? u"true" : u"false";
    case Type::kNumber: return number_text(value.number);
    case Type::kString: return chars(value);
    case Type::kArray: {
        std::u16string all;
        if (++nested_ > kMostNested) {
            (void)fail("a list inside itself");
        }
        for (std::size_t i = 0; i < object(value).list.size() && !failed(); ++i) {
            all += i > 0u ? u"," : u"";
            const Value& part = object(value).list[i];
            all += part.is_nothing() ? std::u16string() : string(part);
        }
        --nested_;
        return all;
    }
    case Type::kNative: case Type::kFunction: case Type::kBound: return u"function";
    default: return u"[object Object]";
    }
}

Value Machine::simple(const Value& value) {
    return value.type <= Type::kNumber || value.type == Type::kString ? value : text(string(value));
}

bool Machine::same(const Value& a, const Value& b) const {
    if (a.type != b.type) {
        return false;
    }
    switch (a.type) {
    case Type::kUndefined: case Type::kNull: case Type::kWindow: return true;
    case Type::kBool: case Type::kNumber: case Type::kNative: return a.number == b.number;
    case Type::kString: return a.item == b.item || chars(a) == chars(b);
    default: return a.item == b.item;
    }
}

bool Machine::equal(const Value& a, const Value& b) {
    if (a.type == b.type) {
        return same(a, b);
    }
    if (a.is_nothing() || b.is_nothing()) {
        return a.is_nothing() && b.is_nothing();
    }
    const Value left = simple(a);
    const Value right = simple(b);
    return left.type == right.type ? same(left, right) : number(left) == number(right);
}

Value Machine::binary(Operator op, const Value& a, const Value& b) {
    switch (op) {
    case Operator::kAdd: {
        if (a.type <= Type::kNumber && b.type <= Type::kNumber) {
            return number(a) + number(b);
        }
        std::u16string all = string(a);
        all += string(b);
        return all.size() > kMostItems ? Value() : text(std::move(all));
    }
    case Operator::kSubtract: return number(a) - number(b);
    case Operator::kMultiply: return number(a) * number(b);
    case Operator::kDivide: return number(a) / number(b);
    case Operator::kRemainder: return remainder(number(a), number(b));
    case Operator::kPower: {
        const double base = number(a);
        const double power = number(b);
        // Here C and JavaScript differ.
        return std::isnan(power) || (std::isinf(power) && std::fabs(base) == 1.0)
            ? kNone : std::pow(base, power);
    }
    case Operator::kShiftLeft:
        return static_cast<double>(static_cast<std::int32_t>(
            static_cast<std::uint32_t>(to_int32(number(a))) << (to_int32(number(b)) & 31)));
    case Operator::kShiftRight:
        return static_cast<double>(to_int32(number(a)) >> (to_int32(number(b)) & 31));
    case Operator::kShiftRightUnsigned:
        return static_cast<double>(static_cast<std::uint32_t>(to_int32(number(a)))
                                   >> (to_int32(number(b)) & 31));
    case Operator::kAnd: return static_cast<double>(to_int32(number(a)) & to_int32(number(b)));
    case Operator::kOr: return static_cast<double>(to_int32(number(a)) | to_int32(number(b)));
    case Operator::kXor: return static_cast<double>(to_int32(number(a)) ^ to_int32(number(b)));
    case Operator::kEqual: return Value::boolean(equal(a, b));
    case Operator::kNotEqual: return Value::boolean(!equal(a, b));
    case Operator::kSame: return Value::boolean(same(a, b));
    case Operator::kNotSame: return Value::boolean(!same(a, b));
    case Operator::kLess: case Operator::kLessEqual:
    case Operator::kGreater: case Operator::kGreaterEqual: {
        const Value left = simple(a);
        const Value right = simple(b);
        if (left.type == Type::kString && right.type == Type::kString) {
            const int order = chars(left).compare(chars(right));
            return Value::boolean(op == Operator::kLess ? order < 0
                : op == Operator::kLessEqual ? order <= 0
                : op == Operator::kGreater ? order > 0 : order >= 0);
        }
        const double x = number(left);
        const double y = number(right);
        return Value::boolean(op == Operator::kLess ? x < y : op == Operator::kLessEqual ? x <= y
            : op == Operator::kGreater ? x > y : x >= y);
    }
    case Operator::kInstanceOf: return Value::boolean(is_made_by(a, b));
    case Operator::kIn:
        if (b.type == Type::kArray && a.is_number()) {
            return Value::boolean(a.number >= 0.0
                && a.number < static_cast<double>(object(b).list.size()));
        }
        return Value::boolean(members(b) != nullptr && members(b)->find(name(a)) != nullptr);
    default: return {};
    }
}

Value Machine::unary(Operator op, const Value& a) {
    switch (op) {
    case Operator::kNegate: return -number(a);
    case Operator::kPlus: return number(a);
    case Operator::kNot: return Value::boolean(!truth(a));
    case Operator::kInvert: return static_cast<double>(~to_int32(number(a)));
    case Operator::kTypeOf:
        switch (a.type) {
        case Type::kUndefined: return text(u"undefined");
        case Type::kBool: return text(u"boolean");
        case Type::kNumber: return text(u"number");
        case Type::kString: return text(u"string");
        case Type::kNative: case Type::kFunction: case Type::kBound: return text(u"function");
        default: return text(u"object");
        }
    default: return {};
    }
}

std::u16string Machine::table_key(const Value& value) {
    if (value.type <= Type::kNative || value.type == Type::kString) {
        return static_cast<char16_t>(u'a' + static_cast<int>(value.type)) + string(value);
    }
    return u"#" + from_utf8(std::to_string(reinterpret_cast<std::uintptr_t>(value.item)));
}

void Machine::put_in_table(Table& table, const Value& key, const Value& value) {
    const auto put = table.places.emplace(table_key(key), table.list.size());
    if (put.second) {
        table.list.emplace_back(key, value);
        memory_ += 120u;
    } else {
        table.list[put.first->second].second = value;
    }
}

// What ... and for take apart.
Value Machine::list_of(const Value& value) {
    if (value.type == Type::kArray) {
        return value;
    }
    std::vector<Value> list;
    if (value.type == Type::kString) {
        const std::u16string all = chars(value);
        for (std::size_t i = 0; i < all.size(); ++i) {
            const bool two = all[i] >= 0xD800u && all[i] < 0xDC00u && i + 1u < all.size();
            list.push_back(two ? text(all.substr(i, 2)) : letter(all[i]));
            i += two ? 1u : 0u;
        }
    } else if (value.type == Type::kObject && object(value).table != nullptr) {
        const Table& table = *object(value).table;
        for (std::size_t i = 0; i < table.list.size(); ++i) {
            list.push_back(table.only_keys ? table.list[i].first
                                           : array({table.list[i].first, table.list[i].second}));
        }
    } else if (value.type == Type::kGenerator) {
        Value next;
        while (!failed() && go_on(*static_cast<Generator*>(value.item), {}, next)) {
            list.push_back(next);
            if (list.size() > kMostItems) {
                (void)fail("a list is too long");
            }
        }
    } else {
        (void)fail("this is not a list");
    }
    return array(std::move(list));
}

// --- Members -----------------------------------------------------------------

Members* Machine::members(const Value& value) {
    switch (value.type) {
    case Type::kArray: case Type::kObject: return &object(value).members;
    case Type::kFunction: return &static_cast<Closure*>(value.item)->members;
    default: return nullptr;
    }
}

Value Machine::member(const Value& value, int name) {
    const Value* found = nullptr;
    if (value.type == Type::kObject || value.type == Type::kArray) {
        for (Object* from = &object(value); from != nullptr && found == nullptr; from = from->proto) {
            found = from->members.find(name);
        }
    } else if (value.type == Type::kFunction) {
        Closure& closure = *static_cast<Closure*>(value.item);
        for (Closure* from = &closure; from != nullptr && found == nullptr; from = from->parent) {
            found = from->members.find(name);
        }
        if (found == nullptr && name == prototype_ && !(closure.function != nullptr && closure.function->arrow)) {
            return {Type::kObject, prototype_of(closure)};
        }
        if (found == nullptr && name == name_ && closure.function != nullptr) {
            return text(closure.function->name);
        }
    }
    if (found != nullptr) {
        if (found->type == Type::kAccessor) {
            const Value get = static_cast<Accessor*>(found->item)->get;
            return get.is_nothing() ? Value() : call(get, value, nullptr, 0u);
        }
        return *found;
    }
    if (value.type == Type::kObject && object(value).table != nullptr
        && program.texts[static_cast<std::size_t>(name)] == u"size") {
        return static_cast<double>(object(value).table->list.size());
    }
    const auto place = static_cast<std::size_t>(name);
    if (value.type == Type::kWindow) {
        const auto global = static_cast<std::size_t>(program.global(program.texts[place]));
        return global < globals_.size() ? globals_[global] : Value();
    }
    if (name == length_) {
        return value.type == Type::kArray ? Value(static_cast<double>(object(value).list.size()))
            : value.type == Type::kString ? Value(static_cast<double>(chars(value).size()))
            : value.type == Type::kFunction
            ? Value(static_cast<Closure*>(value.item)->function->parameters) : Value();
    }
    if (value.is_nothing()) {
        error = error.empty() ? "nothing has no " + to_utf8(program.texts[place]) : error;
        return {};
    }
    std::vector<int>& known = methods_[static_cast<std::size_t>(value.type)];
    constexpr int kUnknown = -2;
    if (place >= known.size()) {
        known.resize(program.texts.size(), kUnknown);
    }
    if (known[place] == kUnknown) {
        known[place] = Natives::find_method(value.type, program.texts[place]);
    }
    const int native = known[place];
    return native < 0 ? Value() : Value::native(native);
}

void Machine::set_member(const Value& value, int name, const Value& what) {
    if (value.type == Type::kWindow) {
        set_global(program.global(program.texts[static_cast<std::size_t>(name)]), what);
        return;
    }
    if (value.type == Type::kArray && name == length_) {
        const double size = number(what);
        if (size >= 0.0 && size <= static_cast<double>(kMostItems)) {
            object(value).list.resize(static_cast<std::size_t>(size));
        }
        return;
    }
    if (value.type == Type::kFunction && name == prototype_ && what.type == Type::kObject) {
        static_cast<Closure*>(value.item)->prototype = &object(what);
        return;
    }
    if (value.type == Type::kObject && accessors_) {
        for (Object* from = &object(value); from != nullptr; from = from->proto) {
            const Value* const found = from->members.find(name);
            if (found != nullptr && found->type == Type::kAccessor) {
                const Value set = static_cast<Accessor*>(found->item)->set;
                if (!set.is_nothing()) {
                    (void)call(set, value, &what, 1u);
                }
                return;
            }
        }
    }
    if (Members* const all = members(value)) {
        all->set(name, what);
        memory_ += 32u;
    } else if (value.is_nothing()) {
        (void)fail("nothing has no members");
    }
}

Value Machine::element(const Value& value, const Value& index) {
    if (index.is_number()) {
        const std::size_t size = value.type == Type::kArray ? object(value).list.size()
            : value.type == Type::kString ? chars(value).size() : 0u;
        if (index.number >= 0.0 && index.number < static_cast<double>(size)) {
            const auto place = static_cast<std::size_t>(index.number);
            if (static_cast<double>(place) == index.number) {
                return value.type == Type::kArray ? object(value).list[place]
                                                  : letter(chars(value)[place]);
            }
        }
        if (value.type == Type::kArray && object(value).between != nullptr) {
            const auto found = object(value).between->find(index.number);
            return found == object(value).between->end() ? Value() : found->second;
        }
        if (value.type == Type::kArray || value.type == Type::kString) {
            return {};
        }
    } else if ((value.type == Type::kArray || value.type == Type::kString)
               && index.type == Type::kString && !chars(index).empty()
               && chars(index)[0] >= u'0' && chars(index)[0] <= u'9') {
        return element(value, number(index));
    }
    if (value.is_nothing()) {
        (void)fail("nothing has no members");
        return {};
    }
    return member(value, name(index));
}

void Machine::set_element(const Value& value, const Value& index, const Value& what) {
    if (value.type == Type::kArray && (index.is_number() || index.type == Type::kString)) {
        const double at = number(index);
        std::vector<Value>& list = object(value).list;
        if (at >= 0.0 && at == std::floor(at)) {
            if (at >= static_cast<double>(kMostItems)) {
                (void)fail("a list is too long");
                return;
            }
            const auto place = static_cast<std::size_t>(at);
            if (place >= list.size()) {
                const std::size_t before = list.capacity();
                if (place >= before) {
                    list.reserve(std::max(place + 1u, before * 2u));
                }
                list.resize(place + 1u);
                memory_ += sizeof(Value) * (list.capacity() - before);
                if (memory_ > kMostMemory) {
                    (void)fail_for_good("it needs too much memory");
                }
            }
            list[place] = what;
            return;
        }
        if (index.is_number()) {
            // Few of them are read again, so the oldest are no loss.
            constexpr std::size_t kMost = 50000;
            auto& between = object(value).between;
            if (between == nullptr) {
                between = std::make_unique<std::unordered_map<double, Value>>();
            } else if (between->size() >= kMost) {
                between->clear();
            }
            (*between)[std::isnan(at) ? -0.5 : at] = what;
            return;
        }
    }
    set_member(value, name(index), what);
}

// --- Running -----------------------------------------------------------------

int Machine::add(const std::u16string& text) {
    const int function = compile(text, program, error);
    globals_.resize(std::max(globals_.size(), program.globals.size()));
    texts_.resize(std::max(texts_.size(), program.texts.size()));
    once_.resize(static_cast<std::size_t>(program.once));
    // Names of functions that nothing has set
    for (std::size_t i = 0; i < program.globals.size(); ++i) {
        if (globals_[i].type == Type::kUndefined) {
            const int native = Natives::find(program.globals[i]);
            if (native >= 0) {
                globals_[i] = Value::native(native);
            }
        }
    }
    return function;
}

void Machine::set_global(int number, const Value& value) {
    const auto place = static_cast<std::size_t>(number);
    if (place >= globals_.size()) {
        globals_.resize(place + 1u);
    }
    globals_[place] = value;
}

void Machine::define_globals() {
    const auto set = [this](const char16_t* name, const Value& value) {
        set_global(program.global(name), value);
    };
    Object* const math = make<Object>(Type::kObject, 0u);
    const Value math_value(Type::kObject, math);
    const std::pair<const char16_t*, double> constants[] = {
        {u"PI", 3.141592653589793},       {u"E", 2.718281828459045},
        {u"LN2", 0.6931471805599453},     {u"LN10", 2.302585092994046},
        {u"LOG2E", 1.4426950408889634},   {u"LOG10E", 0.4342944819032518},
        {u"SQRT2", 1.4142135623730951},   {u"SQRT1_2", 0.7071067811865476},
    };
    for (const auto& constant : constants) {
        set(constant.first, constant.second);
        math->members.set(name(std::u16string(constant.first)), constant.second);
    }
    // console has another one
    math->members.set(name(std::u16string(u"log")), Value::native(Natives::find(u"log")));
    set(u"Math", math_value);
    set(u"NaN", kNone);
    set(u"Infinity", std::numeric_limits<double>::infinity());
    for (const char16_t* const window : {u"window", u"globalThis", u"self"}) {
        set(window, {Type::kWindow, nullptr});
    }
    // They only write notes for the author.
    for (const char16_t* const object : {u"console", u"JSON", u"Date", u"performance"}) {
        set(object, {Type::kObject, make<Object>(Type::kObject, 0u)});
    }
}

Value Machine::closure(int function) {
    Closure* const made = make<Closure>(Type::kFunction, 0u);
    made->function = program.functions[static_cast<std::size_t>(function)].get();
    return {Type::kFunction, made};
}

Object* Machine::prototype_of(Closure& closure) {
    if (closure.prototype == nullptr) {
        closure.prototype = make<Object>(Type::kObject, 0u);
        closure.prototype->members.set(name(std::u16string(u"constructor")), {Type::kFunction, &closure});
        if (closure.parent != nullptr) {
            closure.prototype->proto = prototype_of(*closure.parent);
        }
    }
    return closure.prototype;
}

// Makes a new object what its class says.
void Machine::construct(Closure& closure, const Value& self, const Value* arguments,
                        std::size_t count) {
    if (++nested_ > kMostNested) {
        (void)fail_for_good("it calls itself too often");
    }
    const auto set_values = [&] {
        if (!failed() && !closure.values.is_nothing()) {
            (void)call(closure.values, self, nullptr, 0u);
        }
    };
    if (closure.parent == nullptr) {
        set_values();
    }
    if (!failed() && closure.function != nullptr) {
        (void)call({Type::kFunction, &closure}, self, arguments, count);
    } else if (!failed() && closure.parent != nullptr) {
        construct(*closure.parent, self, arguments, count);
        set_values();
    }
    --nested_;
}

void Machine::put_part(const Value& to, int name, const Value& what, int kind) {
    const auto op = static_cast<Operator>(kind & 0xFF);
    Closure* const owner = to.type == Type::kFunction ? static_cast<Closure*>(to.item) : nullptr;
    Members& all = owner == nullptr ? object(to).members
        : (kind & kPartOfClass) != 0 ? owner->members : prototype_of(*owner)->members;
    if (what.type == Type::kFunction && owner != nullptr) {
        static_cast<Closure*>(what.item)->home = owner;
    }
    if (op == Operator::kNone) {
        all.set(name, what);
        return;
    }
    accessors_ = true;
    const Value* const known = all.find(name);
    Accessor* accessor = known != nullptr && known->type == Type::kAccessor
        ? static_cast<Accessor*>(known->item) : make<Accessor>(Type::kAccessor, 0u);
    (op == Operator::kGet ? accessor->get : accessor->set) = what;
    all.set(name, {Type::kAccessor, accessor});
}

bool Machine::is_made_by(const Value& value, const Value& maker) {
    if (maker.type == Type::kNative) {
        return Natives::makes(static_cast<int>(maker.number), value.type);
    }
    if (maker.type != Type::kFunction || (value.type != Type::kObject && value.type != Type::kArray)) {
        return false;
    }
    const Object* const wanted = prototype_of(*static_cast<Closure*>(maker.item));
    for (const Object* from = object(value).proto; from != nullptr; from = from->proto) {
        if (from == wanted) {
            return true;
        }
    }
    return false;
}

// Goes on where a formula wants to be told that something went wrong.
bool Machine::caught(std::size_t until) {
    if (fatal_ || catches_.empty() || catches_.back().frame < until) {
        return false;
    }
    const Catch back = catches_.back();
    catches_.pop_back();
    frames_.resize(back.frame + 1u);
    frames_.back().at = back.at;
    top_ = back.top;
    if (!has_thrown_) {
        Object* const what = make<Object>(Type::kObject, 0u);
        what->members.set(message_, text(from_utf8(error)));
        thrown_ = {Type::kObject, what};
    }
    stack_[top_++] = thrown_;
    thrown_ = {};
    has_thrown_ = false;
    error.clear();
    return true;
}

// The stack holds the function, this, and the arguments.  True if steps have to run for it;
// otherwise its result is on the stack already.
bool Machine::start_call(std::size_t count, bool makes) {
    const std::size_t result = top_ - count - 2u;
    const Value callee = stack_[result];
    if (callee.type == Type::kFunction) {
        Closure* const closure = static_cast<Closure*>(callee.item);
        if (makes) {
            Object* const made = make<Object>(Type::kObject, 0u);
            made->proto = prototype_of(*closure);
            stack_[result + 1u] = {Type::kObject, made};
        }
        if (makes && closure->is_class) {
            const std::vector<Value> all(stack_.begin() + static_cast<std::ptrdiff_t>(result + 2u),
                                         stack_.begin() + static_cast<std::ptrdiff_t>(top_));
            const Value self = stack_[result + 1u];
            construct(*closure, self, all.data(), all.size());
            top_ = result;
            stack_[top_++] = self;
            return false;
        }
        if (closure->function == nullptr) {
            return fail("a class needs new");
        }
        const Function& function = *closure->function;
        if (function.generator && resuming_ == nullptr) { // it only starts with next()
            Generator* const made = make<Generator>(Type::kGenerator, 0u);
            made->self = callee;
            made->at = function.code.data();
            made->count = count;
            made->stack.assign(stack_.begin() + static_cast<std::ptrdiff_t>(result),
                               stack_.begin() + static_cast<std::ptrdiff_t>(top_));
            top_ = result;
            stack_[top_++] = {Type::kGenerator, made};
            return false;
        }
        const auto wanted = static_cast<std::size_t>(function.parameters);
        const auto slots = static_cast<std::size_t>(function.slots);
        if (top_ + slots + 64u > kStackSize || frames_.size() >= kMostFrames) {
            return fail_for_good("it calls itself too often");
        }
        Frame frame{&function, closure, function.code.data(), result + 2u, result, count, {}, makes};
        if (function.rest || count > wanted) {
            const std::size_t fixed = function.rest ? wanted - 1u : wanted;
            std::vector<Value> rest;
            if (function.rest && count > fixed) {
                rest.assign(stack_.begin() + static_cast<std::ptrdiff_t>(frame.base + fixed),
                            stack_.begin() + static_cast<std::ptrdiff_t>(top_));
            }
            if (count > wanted) {
                frame.extra = array({stack_.begin() + static_cast<std::ptrdiff_t>(frame.base),
                                     stack_.begin() + static_cast<std::ptrdiff_t>(top_)});
            }
            for (; count < wanted; ++count) {
                stack_[frame.base + count] = {};
            }
            if (function.rest) {
                stack_[frame.base + fixed] = array(std::move(rest));
            }
        } else {
            for (; count < wanted; ++count) {
                stack_[frame.base + count] = {};
            }
        }
        for (std::size_t i = wanted; i < slots; ++i) {
            stack_[frame.base + i] = {};
        }
        top_ = frame.base + slots;
        frames_.push_back(frame);
        return true;
    }
    Value value;
    called_ = callee.type == Type::kNative || callee.type == Type::kBound ? -1 : called_;
    if (callee.type == Type::kNative) {
        value = Natives::call(*this, static_cast<int>(callee.number), stack_[result + 1u],
                              &stack_[result + 2u], count);
    } else if (callee.type == Type::kBound) {
        const Bound& bound = *static_cast<const Bound*>(callee.item);
        std::vector<Value> all = bound.arguments;
        all.insert(all.end(), stack_.begin() + static_cast<std::ptrdiff_t>(result + 2u),
                   stack_.begin() + static_cast<std::ptrdiff_t>(top_));
        value = call(bound.target, bound.self, all.data(), all.size());
    } else {
        (void)fail((called_ < 0 ? std::string("this") : to_utf8(program.texts[static_cast<std::size_t>(called_)])).append(" is not a function").c_str());
    }
    top_ = result;
    stack_[top_++] = value;
    return false;
}

bool Machine::go_on(Generator& generator, const Value& sent, Value& value) {
    value = {};
    if (generator.at == nullptr || generator.runs) {
        return false;
    }
    if (++nested_ > kMostNested || top_ + generator.stack.size() + 64u > kStackSize) {
        (void)fail_for_good("it calls itself too often");
        --nested_;
        return false;
    }
    const std::size_t before = top_;
    const std::size_t frames = frames_.size();
    const Function& function = *static_cast<const Closure*>(generator.self.item)->function;
    std::copy(generator.stack.begin(), generator.stack.end(),
              stack_.begin() + static_cast<std::ptrdiff_t>(before));
    top_ = before + generator.stack.size();
    generator.runs = true;
    if (generator.at == function.code.data()) {
        resuming_ = &generator;
        (void)start_call(generator.count, false);
        resuming_ = nullptr;
    } else {
        const Closure* const closure = static_cast<const Closure*>(generator.self.item);
        frames_.push_back({&function, closure, generator.at, before + 2u, before, generator.count, {},
                           false, nullptr});
        stack_[top_++] = sent; // the value of yield
    }
    yielded_ = false;
    if (!failed()) {
        frames_.back().generator = &generator;
        run(frames);
    }
    const bool more = std::exchange(yielded_, false);
    generator.runs = false;
    if (failed()) {
        frames_.resize(std::min(frames, frames_.size()));
        generator.at = nullptr;
    } else {
        value = stack_[top_ - 1u];
        if (!more) {
            generator.at = nullptr;
            generator.stack.clear();
        }
    }
    top_ = before;
    --nested_;
    return more;
}

Value Machine::call(const Value& function, const Value& self, const Value* arguments,
                    std::size_t count) {
    if (++nested_ > kMostNested || top_ + count + 64u > kStackSize) {
        (void)fail_for_good("it calls itself too often");
    }
    Value result;
    if (!failed()) {
        const std::size_t before = top_;
        const std::size_t frames = frames_.size();
        stack_[top_++] = function;
        stack_[top_++] = self;
        for (std::size_t i = 0; i < count; ++i) {
            stack_[top_++] = arguments[i];
        }
        if (start_call(count, false)) {
            run(frames);
        }
        if (failed()) {
            frames_.resize(std::min(frames, frames_.size()));
            while (!catches_.empty() && catches_.back().frame >= frames) {
                catches_.pop_back();
            }
        } else {
            result = stack_[top_ - 1u];
        }
        top_ = before;
    }
    --nested_;
    return result;
}

// Names in the text can also be variables of the function that evaluates it.  They are put in
// the place of the globals for that long.
Value Machine::evaluate(const std::u16string& source) {
    std::vector<std::pair<int, Value>> before;
    if (!frames_.empty()) {
        const Frame& frame = frames_.back();
        for (const LocalName& local : frame.function->names) {
            const Value& here = local.outside
                ? static_cast<Box*>(frame.closure->boxes[static_cast<std::size_t>(local.number)])->value
                : stack_[frame.base + static_cast<std::size_t>(local.number)];
            before.emplace_back(local.global, globals_[static_cast<std::size_t>(local.global)]);
            globals_[static_cast<std::size_t>(local.global)] =
                here.type == Type::kBox ? static_cast<Box*>(here.item)->value : here;
        }
    }
    const Value result = evaluate_text(source);
    for (auto each = before.rbegin(); each != before.rend(); ++each) {
        globals_[static_cast<std::size_t>(each->first)] = each->second;
    }
    return result;
}

Value Machine::evaluate_text(const std::u16string& source) {
    int function = -1;
    for (const auto& known : evaluated_) {
        function = known.first == source ? known.second : function;
    }
    if (function < 0) {
        if (evaluated_.size() >= 64u) {
            (void)fail_for_good("too many texts to evaluate");
            return {};
        }
        // Running functions hold on to the code of the others, which does not move.
        function = add(source);
        if (function < 0) {
            return {};
        }
        evaluated_.emplace_back(source, function);
    }
    return call(closure(function), {}, nullptr, 0u);
}

// Until only that many functions are left.
void Machine::run(std::size_t until) {
    Frame* frame = &frames_.back();
    const Instruction* at = frame->at;
    Value* const stack = stack_.data(); // it never grows
    Value* base = stack + frame->base;
    std::size_t top = top_;

    const auto numbers = [&](Value*& a, const Value*& b) {
        a = &stack[top - 2u];
        b = &stack[top - 1u];
        return a->is_number() && b->is_number();
    };
    // What can change top_ or run other steps goes through here.
    const auto leave = [&] { top_ = top; };
    const auto enter = [&] {
        frame = &frames_.back();
        at = frame->at;
        base = stack + frame->base;
        top = top_;
    };

    const auto arithmetic = [&](const auto& make, const Instruction& now) {
        Value& a = stack[top - 2u];
        const Value& b = stack[top - 1u];
        --top;
        if (a.is_number() && b.is_number()) {
            a.number = make(a.number, b.number);
        } else {
            a = binary(static_cast<Operator>(now.value), Value(a), Value(b));
        }
    };
    const auto this_value = [&] {
        const Value self =
            frame->function->arrow ? frame->closure->self : stack[frame->result + 1u];
        return self.is_nothing() ? Value(Type::kWindow, nullptr) : self;
    };

    while (true) {
        const Instruction now = *at++;
        const int value = now.value;
        switch (now.step) {
        case Step::kNumber:
            stack[top++] = program.numbers[static_cast<std::size_t>(value)];
            break;
        case Step::kText: stack[top++] = program_text(value); break;
        case Step::kUndefined: stack[top++] = {}; break;
        case Step::kNull: stack[top++] = Value::null(); break;
        case Step::kTrue: stack[top++] = Value::boolean(true); break;
        case Step::kFalse: stack[top++] = Value::boolean(false); break;
        case Step::kPattern: {
            const Value made = pattern(program.texts[static_cast<std::size_t>(value)]);
            stack[top++] = made;
            break;
        }
        case Step::kThis:
            stack[top] = this_value();
            ++top;
            break;
        case Step::kArguments:
            if (frame->extra.type != Type::kArray) {
                frame->extra = array({base, base + std::min<std::size_t>(
                    frame->count, static_cast<std::size_t>(frame->function->parameters))});
            }
            stack[top++] = frame->extra;
            break;
        case Step::kPop: --top; break;
        case Step::kCopy: stack[top] = stack[top - 1u]; ++top; break;
        case Step::kCopyTwo:
            stack[top] = stack[top - 2u];
            stack[top + 1u] = stack[top - 1u];
            top += 2u;
            break;
        case Step::kSwap: std::swap(stack[top - 1u], stack[top - 2u]); break;
        case Step::kGetLocal: stack[top++] = base[value]; break;
        case Step::kSetLocal: base[value] = stack[--top]; break;
        case Step::kGetBox: stack[top++] = static_cast<Box*>(base[value].item)->value; break;
        case Step::kSetBox: static_cast<Box*>(base[value].item)->value = stack[--top]; break;
        case Step::kGetOutside:
            stack[top++] = static_cast<Box*>(
                frame->closure->boxes[static_cast<std::size_t>(value)])->value;
            break;
        case Step::kSetOutside:
            static_cast<Box*>(frame->closure->boxes[static_cast<std::size_t>(value)])->value =
                stack[--top];
            break;
        case Step::kGetGlobal: stack[top++] = globals_[static_cast<std::size_t>(value)]; break;
        case Step::kSetGlobal: globals_[static_cast<std::size_t>(value)] = stack[--top]; break;
        case Step::kNewBox: base[value] = {Type::kBox, make<Box>(Type::kBox, 0u)}; break;
        case Step::kCopyBox: {
            Box* const box = make<Box>(Type::kBox, 0u);
            box->value = static_cast<Box*>(base[value].item)->value;
            base[value] = {Type::kBox, box};
            break;
        }
        case Step::kAdd:
            arithmetic([](double x, double y) { return static_cast<double>(x + y); }, now);
            break;
        case Step::kSubtract:
            arithmetic([](double x, double y) { return static_cast<double>(x - y); }, now);
            break;
        case Step::kMultiply:
            arithmetic([](double x, double y) { return static_cast<double>(x * y); }, now);
            break;
        case Step::kDivide:
            arithmetic([](double x, double y) { return static_cast<double>(x / y); }, now);
            break;
        case Step::kRemainder:
            arithmetic([](double x, double y) { return static_cast<double>(remainder(x, y)); }, now);
            break;
        case Step::kAnd:
            arithmetic([](double x, double y) { return static_cast<double>(to_int32(x) & to_int32(y)); }, now);
            break;
        case Step::kShiftRight:
            arithmetic([](double x, double y) { return static_cast<double>(to_int32(x) >> (to_int32(y) & 31)); }, now);
            break;
        case Step::kBinary: {
            Value* a = nullptr;
            const Value* b = nullptr;
            if (numbers(a, b)) { // nearly always
                const double x = a->number;
                const double y = b->number;
                --top;
                switch (static_cast<Operator>(value)) {
                case Operator::kAdd: a->number = x + y; break;
                case Operator::kSubtract: a->number = x - y; break;
                case Operator::kMultiply: a->number = x * y; break;
                case Operator::kDivide: a->number = x / y; break;
                case Operator::kRemainder: a->number = remainder(x, y); break;
                case Operator::kAnd: a->number = to_int32(x) & to_int32(y); break;
                case Operator::kOr: a->number = to_int32(x) | to_int32(y); break;
                case Operator::kXor: a->number = to_int32(x) ^ to_int32(y); break;
                case Operator::kShiftRight: a->number = to_int32(x) >> (to_int32(y) & 31); break;
                case Operator::kLess: *a = Value::boolean(x < y); break;
                case Operator::kLessEqual: *a = Value::boolean(x <= y); break;
                case Operator::kGreater: *a = Value::boolean(x > y); break;
                case Operator::kGreaterEqual: *a = Value::boolean(x >= y); break;
                case Operator::kEqual: case Operator::kSame: *a = Value::boolean(x == y); break;
                default: *a = binary(static_cast<Operator>(value), Value(x), Value(y)); break;
                }
            } else {
                const Value result = binary(static_cast<Operator>(value), *a, *b);
                --top;
                *a = result;
            }
            break;
        }
        case Step::kBinaryNumber: {
            Value& a = stack[top - 1u];
            const double y = program.numbers[static_cast<std::size_t>(value >> 8)];
            const auto op = static_cast<Operator>(value & 0xFF);
            if (a.is_number()) {
                const double x = a.number;
                switch (op) {
                case Operator::kAdd: a.number = x + y; break;
                case Operator::kSubtract: a.number = x - y; break;
                case Operator::kMultiply: a.number = x * y; break;
                case Operator::kDivide: a.number = x / y; break;
                case Operator::kRemainder: a.number = remainder(x, y); break;
                case Operator::kAnd: a.number = to_int32(x) & to_int32(y); break;
                case Operator::kOr: a.number = to_int32(x) | to_int32(y); break;
                case Operator::kShiftRight: a.number = to_int32(x) >> (to_int32(y) & 31); break;
                case Operator::kLess: a = Value::boolean(x < y); break;
                case Operator::kGreater: a = Value::boolean(x > y); break;
                default: a = binary(op, Value(x), Value(y)); break;
                }
            } else {
                a = binary(op, Value(a), Value(y));
            }
            break;
        }
        case Step::kOnce: {
            const Value& known = once_[static_cast<std::size_t>(value)];
            if (known.type == Type::kArray) {
                stack[top++] = known;
            } else {
                ++at; // over the jump
            }
            break;
        }
        case Step::kKeepOnce: once_[static_cast<std::size_t>(value)] = stack[top - 1u]; break;
        case Step::kUnary: stack[top - 1u] = unary(static_cast<Operator>(value), stack[top - 1u]); break;
        case Step::kAddOne: stack[top - 1u] = number(stack[top - 1u]) + value; break;
        case Step::kToNumber: stack[top - 1u] = number(stack[top - 1u]); break;
        case Step::kJump: at = frame->function->code.data() + value; break;
        case Step::kJumpBack:
            at = frame->function->code.data() + value;
            if (--steps_left_ < 0) {
                (void)fail_for_good("it takes too long");
            }
            break;
        case Step::kJumpIfNot:
            at = truth(stack[--top]) ? at : frame->function->code.data() + value;
            break;
        case Step::kJumpIfNotKeep:
            at = truth(stack[top - 1u]) ? at : frame->function->code.data() + value;
            break;
        case Step::kJumpIfKeep:
            at = truth(stack[top - 1u]) ? frame->function->code.data() + value : at;
            break;
        case Step::kJumpIfValueKeep:
            at = stack[top - 1u].is_nothing() ? at : frame->function->code.data() + value;
            break;
        case Step::kJumpIfDefinedKeep:
            at = stack[top - 1u].type == Type::kUndefined ? at
                                                          : frame->function->code.data() + value;
            break;
        case Step::kJumpIfNothingKeep:
            at = stack[top - 1u].is_nothing() ? frame->function->code.data() + value : at;
            break;
        case Step::kNewArray: stack[top++] = array({}); break;
        case Step::kAppendHole: object(stack[top - 1u]).list.emplace_back(); break;
        case Step::kAppend:
            object(stack[top - 2u]).list.push_back(stack[top - 1u]);
            memory_ += sizeof(Value);
            --top;
            break;
        case Step::kAppendAll: {
            const std::vector<Value>& from = object(list_of(stack[top - 1u])).list;
            std::vector<Value>& to = object(stack[top - 2u]).list;
            if (to.size() + from.size() > kMostItems) {
                (void)fail("a list is too long");
                break;
            }
            to.insert(to.end(), from.begin(), from.end());
            memory_ += sizeof(Value) * from.size();
            --top;
            break;
        }
        case Step::kNewObject:
            stack[top++] = {Type::kObject, make<Object>(Type::kObject, 64u)};
            break;
        case Step::kPutMember: object(stack[top - 2u]).members.set(value, stack[top - 1u]); --top; break;
        case Step::kPutIndex:
            object(stack[top - 3u]).members.set(name(stack[top - 2u]), stack[top - 1u]);
            top -= 2u;
            break;
        case Step::kPutAll:
            if (Members* const from = members(stack[top - 1u])) {
                for (const auto& member : from->list) {
                    object(stack[top - 2u]).members.set(member.first, member.second);
                }
            }
            --top;
            break;
        case Step::kGetMember: {
            leave(); // it can be a function that gets it
            const Value found = member(stack[top - 1u], value);
            stack[top - 1u] = found;
            break;
        }
        case Step::kSetMember:
            leave();
            set_member(stack[top - 2u], value, stack[top - 1u]);
            stack[top - 2u] = stack[top - 1u];
            --top;
            break;
        case Step::kGetIndex: {
            leave();
            const Value found = element(stack[top - 2u], stack[top - 1u]);
            stack[top - 2u] = found;
            --top;
            break;
        }
        case Step::kSetIndex:
            leave();
            set_element(stack[top - 3u], stack[top - 2u], stack[top - 1u]);
            stack[top - 3u] = stack[top - 1u];
            top -= 2u;
            break;
        case Step::kGetMethod: // object -> function, this
            stack[top] = stack[top - 1u];
            ++top;
            called_ = value;
            leave();
            stack[top - 2u] = member(Value(stack[top - 1u]), value);
            break;
        case Step::kGetIndexMethod: {
            const Value self = stack[top - 2u];
            stack[top - 2u] = element(self, stack[top - 1u]);
            stack[top - 1u] = self;
            break;
        }
        case Step::kDeleteMember:
            if (Members* const all = members(stack[top - 1u])) {
                all->remove(value);
            }
            stack[top - 1u] = Value::boolean(true);
            break;
        case Step::kDeleteIndex:
            if (Members* const all = members(stack[top - 2u])) {
                all->remove(name(stack[top - 1u]));
            }
            stack[--top - 1u] = Value::boolean(true);
            break;
        case Step::kRest: {
            const std::vector<Value>& list = object(stack[top - 1u]).list;
            const auto from = std::min(static_cast<std::size_t>(value), list.size());
            stack[top - 1u] = array({list.begin() + static_cast<std::ptrdiff_t>(from), list.end()});
            break;
        }
        case Step::kFunction: {
            const Value made = closure(value);
            Closure& item = *static_cast<Closure*>(made.item);
            for (const Outside& outside : item.function->outside) {
                item.boxes.push_back(outside.local
                    ? base[outside.number].item
                    : frame->closure->boxes[static_cast<std::size_t>(outside.number)]);
            }
            if (item.function->arrow) {
                item.self = this_value();
                item.home = frame->closure->home;
            }
            stack[top++] = made;
            break;
        }
        case Step::kClass: {
            const Value parent = stack[top - 3u];
            const Value maker = stack[top - 2u];
            Closure* made = nullptr;
            if (maker.type == Type::kFunction) {
                made = static_cast<Closure*>(maker.item);
            } else {
                made = make<Closure>(Type::kFunction, 0u);
            }
            made->is_class = true;
            made->home = made;
            made->parent = parent.type == Type::kFunction ? static_cast<Closure*>(parent.item) : nullptr;
            made->values = stack[top - 1u];
            made->members.set(name_, program_text(value));
            if (made->values.type == Type::kFunction) {
                static_cast<Closure*>(made->values.item)->home = made;
            }
            top -= 2u;
            stack[top - 1u] = {Type::kFunction, made};
            break;
        }
        case Step::kPutPart:
            put_part(stack[top - 3u], name(stack[top - 2u]), stack[top - 1u], value);
            top -= 3u;
            break;
        case Step::kSuper:
        case Step::kSuperAll: {
            std::vector<Value> all;
            if (now.step == Step::kSuperAll) {
                all = object(stack[--top]).list;
            } else {
                all.assign(stack + top - static_cast<std::size_t>(value), stack + top);
                top -= static_cast<std::size_t>(value);
            }
            Closure* const own = frame->closure->home;
            const Value self = this_value();
            frame->at = at;
            leave();
            if (own == nullptr || own->parent == nullptr) {
                (void)fail("super without a class");
            } else {
                construct(*own->parent, self, all.data(), all.size());
                if (!failed() && !own->values.is_nothing()) {
                    (void)call(own->values, self, nullptr, 0u);
                }
            }
            enter();
            stack[top++] = {};
            break;
        }
        case Step::kSuperMethod: {
            Closure* const own = frame->closure->home;
            const Value self = this_value();
            if (own == nullptr || own->parent == nullptr) {
                (void)fail("super without a class");
                break;
            }
            leave();
            const Value found = self.type == Type::kFunction
                ? member({Type::kFunction, own->parent}, value)
                : member({Type::kObject, prototype_of(*own->parent)}, value);
            stack[top++] = found;
            stack[top++] = self;
            break;
        }
        case Step::kThrow: {
            const Value what = stack[--top];
            Value told = what;
            leave();
            if (what.type == Type::kObject) {
                const Value message = member(what, message_);
                told = message.is_nothing() ? what : message;
            }
            const std::string words = to_utf8(string(told));
            (void)fail(words.empty() ? "stopped" : words.c_str());
            thrown_ = what;
            has_thrown_ = true;
            break;
        }
        case Step::kTry: catches_.push_back({frames_.size() - 1u, frame->function->code.data() + value, top}); break;
        case Step::kEndTry: catches_.pop_back(); break;
        case Step::kIterate:
            if (stack[top - 1u].type != Type::kGenerator) {
                stack[top - 1u] = list_of(stack[top - 1u]);
            }
            break;
        case Step::kYield: {
            Generator* const generator = frame->generator;
            if (generator == nullptr) {
                (void)fail("yield outside of a function*");
                break;
            }
            const Value given = stack[--top];
            generator->at = at;
            generator->stack.assign(stack + frame->result, stack + top);
            const std::size_t place = frame->result;
            frames_.pop_back();
            top_ = place;
            stack[top_++] = given;
            yielded_ = true;
            return;
        }
        case Step::kList: stack[top - 1u] = list_of(stack[top - 1u]); break;
        case Step::kNames: {
            const Value from = stack[top - 1u];
            std::vector<Value> names;
            const std::size_t places = from.type == Type::kArray ? object(from).list.size() : 0u;
            for (std::size_t i = 0; i < places; ++i) {
                names.push_back(text(number_text(static_cast<double>(i))));
            }
            if (Members* const all = members(from)) {
                for (const auto& member : all->list) {
                    names.push_back(program_text(member.first));
                }
            }
            stack[top - 1u] = array(std::move(names));
            break;
        }
        case Step::kNextOf: {
            if (stack[top - 2u].type == Type::kGenerator) {
                Generator& generator = *static_cast<Generator*>(stack[top - 2u].item);
                Value next;
                leave();
                const bool more = go_on(generator, {}, next);
                top -= 2u;
                if (more) {
                    stack[top++] = next;
                } else {
                    at = frame->function->code.data() + value;
                }
                break;
            }
            const std::vector<Value>& list = object(stack[top - 2u]).list;
            const auto place = static_cast<std::size_t>(stack[top - 1u].number);
            top -= 2u;
            if (place >= list.size()) {
                at = frame->function->code.data() + value;
            } else {
                stack[top++] = list[place];
            }
            break;
        }
        case Step::kJoin: {
            std::u16string all = string(stack[top - 2u]);
            all += string(stack[top - 1u]);
            --top;
            stack[top - 1u] = text(std::move(all));
            break;
        }
        case Step::kCallAll:
        case Step::kNewAll: {
            const Value list = stack[--top];
            const std::vector<Value>& all = object(list).list;
            if (top + all.size() + 64u > kStackSize) {
                (void)fail("too many arguments");
                break;
            }
            std::copy(all.begin(), all.end(), stack + top);
            top += all.size();
            frame->at = at;
            leave();
            (void)start_call(all.size(), now.step == Step::kNewAll);
            enter();
            break;
        }
        case Step::kCall: {
            // Mathematics is worth a shorter way.
            Value& callee = stack[top - static_cast<std::size_t>(value) - 2u];
            if (callee.type == Type::kUndefined) {
                frame->at = at;
            }
            if (callee.type == Type::kNative && Natives::is_math(static_cast<int>(callee.number))) {
                const Value result =
                    Natives::call(*this, static_cast<int>(callee.number), {},
                                  &stack[top - static_cast<std::size_t>(value)],
                                  static_cast<std::size_t>(value));
                top -= static_cast<std::size_t>(value) + 1u;
                stack[top - 1u] = result;
                break;
            }
            if (--steps_left_ < 0) {
                (void)fail_for_good("it takes too long");
                break;
            }
            frame->at = at;
            leave();
            (void)start_call(static_cast<std::size_t>(value), false);
            enter();
            break;
        }
        case Step::kNew:
            frame->at = at;
            leave();
            (void)start_call(static_cast<std::size_t>(value), true);
            enter();
            break;
        case Step::kReturn: {
            Value result = stack[top - 1u];
            const std::size_t place = frame->result;
            if (frame->makes && result.type < Type::kArray) {
                result = stack[place + 1u];
            }
            frames_.pop_back();
            while (!catches_.empty() && catches_.back().frame >= frames_.size()) {
                catches_.pop_back();
            }
            top_ = place;
            stack[top_++] = result;
            if (frames_.size() == until) {
                return;
            }
            enter();
            break;
        }
        }
        if (failed()) {
            if (!caught(until)) {
                return;
            }
            enter();
        }
    }
}

} // namespace recca::formula
