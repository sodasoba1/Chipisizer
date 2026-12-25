#ifndef RECCA_AUDIO_FORMULA_MACHINE_HPP
#define RECCA_AUDIO_FORMULA_MACHINE_HPP

#include "audio/formula_compiler.hpp"
#include "audio/formula_pattern.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <new>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

// Runs the steps that the compiler made.
namespace recca::formula {

struct Item;

struct Value {
    enum class Type : std::uint8_t {
        kUndefined, kNull, kBool, kNumber, kNative, // no memory of their own
        kString, kArray, kObject, kFunction, kBound, kBox,
        kGenerator, // a function that stops and goes on
        kAccessor, // in a list of members: functions that get and set it
        kWindow,
    };
    Type type = Type::kUndefined;
    union {
        double number;
        Item* item;
    };

    Value() : number(0.0) {}
    Value(double value) : type(Type::kNumber), number(value) {} // NOLINT
    Value(Type what, Item* where) : type(what), item(where) {}
    static Value boolean(bool on) {
        Value value(on ? 1.0 : 0.0);
        value.type = Type::kBool;
        return value;
    }
    static Value null() {
        Value value;
        value.type = Type::kNull;
        return value;
    }
    static Value native(int number) {
        Value value(static_cast<double>(number));
        value.type = Type::kNative;
        return value;
    }
    bool is_number() const { return type == Type::kNumber; }
    bool is_nothing() const { return type == Type::kUndefined || type == Type::kNull; }
};

// What lives in the machine's memory, in one list.  Between two samples clean_up() throws
// away what nothing refers to any more.
struct Item {
    Value::Type type;
    bool used = false;
    Item* next = nullptr;
};

struct Members {
    std::vector<std::pair<int, Value>> list; // by number of the name
    std::unique_ptr<std::unordered_map<int, std::size_t>> places; // once there are many

    Value* find(int name);
    void set(int name, const Value& value);
    void remove(int name);
};

struct Text : Item {
    std::u16string value;
    double number = 0.0; // it says, once that is known
    bool number_known = false;
};
// What new Map() and new Set() make
struct Table {
    std::vector<std::pair<Value, Value>> list; // in the order in which it came
    std::unordered_map<std::u16string, std::size_t> places;
    bool only_keys = false;
};
struct Object : Item { // arrays, too
    std::vector<Value> list;
    Members members;
    Object* proto = nullptr; // has the members that this has not
    int pattern = -1;        // of Machine
    // For places such as 1.5, which some echoes use
    std::unique_ptr<std::unordered_map<double, Value>> between;
    std::unique_ptr<Table> table;
};
struct Closure : Item {
    const Function* function = nullptr; // or nullptr for a class without a constructor
    std::vector<Item*> boxes;
    Value self; // what this is in an arrow function
    Members members;
    Object* prototype = nullptr; // of what it makes
    bool is_class = false;
    Closure* home = nullptr;   // the class that a function belongs to
    Closure* parent = nullptr; // of a class
    Value values;              // the function that sets the values of a new object
};
struct Generator : Item {
    Value self; // the function
    const Instruction* at = nullptr; // nullptr once it is over
    std::size_t count = 0;
    std::vector<Value> stack; // from this on
    bool runs = false;
};
struct Accessor : Item {
    Value get;
    Value set;
};
struct Bound : Item {
    Value target;
    Value self;
    std::vector<Value> arguments;
};
struct Box : Item {
    Value value;
};

class Machine {
public:
    Machine();
    ~Machine();
    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;

    Program program;
    std::string error;

    int add(const std::u16string& text); // see compile()
    void set_global(int number, const Value& value);
    Value call(const Value& function, const Value& self, const Value* arguments, std::size_t count);
    Value closure(int function);
    void set_limit(long long steps) { steps_left_ = steps; }
    void clean_up_if_full();
    void start_again() { // after something went wrong
        error.clear();
        fatal_ = has_thrown_ = false;
    }
    // Its result stays when memory is cleaned up.
    void keep(const Value& value) { kept_ = value; }
    const Value& kept() const { return kept_; }
    double number(const Value& value);
    std::u16string text_of(const Value& value) { return string(value); }

private:
    friend class Natives;
    struct Frame {
        const Function* function;
        const Closure* closure;
        const Instruction* at;
        std::size_t base;   // of its places on the stack
        std::size_t result; // where the caller wants it
        std::size_t count;  // of the arguments
        Value extra;        // all arguments, if it has asked for them
        bool makes = false; // called with new
        Generator* generator = nullptr;
    };

    static constexpr std::size_t kStackSize = 1u << 16u;
    static constexpr std::size_t kMostFrames = 10000u;
    static constexpr int kMostNested = 24; // calls from here back into the formula
    static constexpr std::size_t kMostMemory = 320u << 20u;
    static constexpr std::size_t kMostItems = 12u << 20u; // of one array

    std::vector<Value> stack_;
    std::size_t top_ = 0;
    std::vector<Frame> frames_;
    std::vector<Value> globals_;
    std::vector<Value> texts_; // of the program, made when they are needed
    std::vector<Value> letters_;
    std::vector<Value> once_;
    std::unordered_map<std::u16string, int> names_; // of members that are made while it runs
    std::vector<std::pair<std::u16string, int>> evaluated_;
    Value kept_;
    Item* items_ = nullptr;
    std::vector<void*> spare_boxes_;   // memory to use again
    std::vector<void*> spare_objects_;
    std::size_t memory_ = 0;
    std::size_t clean_at_ = 0;
    long long steps_left_ = 0;
    int nested_ = 0;
    // Numbers of names
    int length_ = 0;
    int prototype_ = 0;
    int name_ = 0;
    int message_ = 0;
    int called_ = -1; // the name of the function that is called next, for messages
    bool accessors_ = false; // there are some
    std::vector<std::vector<int>> methods_;   // for each type and name, once looked up
    std::uint64_t random_ = 0x9E3779B97F4A7C15ull;

    // Functions that catch what goes wrong, from outside to inside
    struct Catch {
        std::size_t frame;
        const Instruction* at;
        std::size_t top;
    };
    std::vector<Catch> catches_;
    Value thrown_;
    bool has_thrown_ = false;
    bool fatal_ = false; // nothing may catch it
    std::vector<TextPattern> patterns_;
    std::map<std::u16string, int> known_patterns_; // by their text

    bool fail(const char* what);
    bool fail_for_good(const char* what) {
        fatal_ = true;
        return fail(what);
    }
    bool failed() const { return !error.empty(); }

    template <typename Kind>
    Kind* make(Value::Type type, std::size_t size);
    void delete_item(Item* item);
    template <typename Kind>
    std::vector<void*>* spare();
    Value text(std::u16string value);
    Value letter(char16_t value);
    Value array(std::vector<Value> list);
    // From the text between / and /, with the letters after it.
    Value pattern(const std::u16string& source);
    Value program_text(int number);
    int name(const Value& value);
    int name(const std::u16string& value);

    bool truth(const Value& value) const;
    std::u16string string(const Value& value);
    Value simple(const Value& value); // without arrays and objects
    static const std::u16string& chars(const Value& value) {
        return static_cast<const Text*>(value.item)->value;
    }
    static Object& object(const Value& value) { return *static_cast<Object*>(value.item); }
    bool same(const Value& a, const Value& b) const;
    bool equal(const Value& a, const Value& b);
    Value binary(Operator op, const Value& a, const Value& b);
    Value unary(Operator op, const Value& a);
    Value list_of(const Value& value);
    std::u16string table_key(const Value& value);
    void put_in_table(Table& table, const Value& key, const Value& value);

    Members* members(const Value& value);
    Value member(const Value& value, int name);
    void set_member(const Value& value, int name, const Value& what);
    Value element(const Value& value, const Value& index);
    void set_element(const Value& value, const Value& index, const Value& what);

    bool start_call(std::size_t count, bool makes);
    Object* prototype_of(Closure& closure);
    void construct(Closure& closure, const Value& self, const Value* arguments, std::size_t count);
    void put_part(const Value& to, int name, const Value& what, int kind);
    bool is_made_by(const Value& value, const Value& maker);
    bool caught(std::size_t until);
    // What a generator gives next.  False when it is over; then the value is its result.
    bool go_on(Generator& generator, const Value& sent, Value& value);
    Generator* resuming_ = nullptr;
    bool yielded_ = false;
    void run(std::size_t until);
    Value evaluate(const std::u16string& text);
    Value evaluate_text(const std::u16string& text);
    void define_globals();
    void mark(const Value& value, std::vector<Item*>& waiting);
    void clean_up();
};

// The functions that come with the machine; in formula_natives.cpp.
class Natives {
public:
    static int find(const std::u16string& name);          // like sin, or -1
    static int find_method(Value::Type type, const std::u16string& name); // like charCodeAt
    static bool is_math(int native);
    static bool makes(int native, Value::Type type); // for instanceof
    static Value call(Machine& machine, int native, const Value& self, const Value* arguments,
                      std::size_t count);

private:
    static Value found_groups(Machine& machine, const std::u16string& text,
                              const std::vector<std::size_t>& found);
};

template <typename Kind>
std::vector<void*>* Machine::spare() {
    if constexpr (std::is_same_v<Kind, Box>) {
        return &spare_boxes_;
    } else if constexpr (std::is_same_v<Kind, Object>) {
        return &spare_objects_;
    } else {
        return nullptr;
    }
}

template <typename Kind>
Kind* Machine::make(Value::Type type, std::size_t size) {
    std::vector<void*>* const spares = spare<Kind>();
    void* place = nullptr;
    if (spares != nullptr && !spares->empty()) {
        place = spares->back();
        spares->pop_back();
    }
    Kind* const item = place != nullptr ? new (place) Kind() : new Kind();
    item->type = type;
    item->next = items_;
    items_ = item;
    memory_ += 80u + size;
    if (memory_ > kMostMemory) {
        (void)fail_for_good("it needs too much memory");
    }
    return item;
}

std::int32_t to_int32(double value);
std::u16string number_text(double value, int base = 10);
double remainder(double a, double b);

} // namespace recca::formula

#endif // RECCA_AUDIO_FORMULA_MACHINE_HPP
