#include "audio/formula_compiler.hpp"

#include <algorithm>
#include <utility>

namespace recca::formula {
namespace {

// Finds out which variable each name means.
class Resolver {
public:
    void run(Node& block, FunctionScope& scope) {
        function_ = &scope;
        blocks_.push_back({});
        hoist(block);
        enter_block(block);
        for (const NodePtr& kid : block.kids) {
            visit(kid.get());
        }
        blocks_.pop_back();
        blocks_.pop_back();
    }

private:
    using Block = std::vector<Variable*>;
    FunctionScope* function_ = nullptr;
    std::vector<Block> blocks_;

    std::unique_ptr<Variable> declare(const std::u16string& name) {
        auto variable = std::make_unique<Variable>();
        variable->name = name;
        variable->owner = function_;
        variable->slot = function_->slots++;
        blocks_.back().push_back(variable.get());
        return variable;
    }

    // Calls found(name) for all names that a target sets.
    template <typename Found>
    static void for_each_name(const Node* target, const Found& found) {
        if (target == nullptr) {
            return;
        }
        switch (target->kind) {
        case Kind::kName: found(target->text); break;
        case Kind::kAssign: case Kind::kSpread: for_each_name(target->kids[0].get(), found); break;
        case Kind::kArray: case Kind::kObject:
            for (const NodePtr& kid : target->kids) {
                for_each_name(kid.get(), found);
            }
            break;
        default: break;
        }
    }

    // var belongs to the whole function.
    void hoist(const Node& node) {
        if (node.kind == Kind::kFunction) {
            return;
        }
        if (node.kind == Kind::kDeclare && !node.block && !node.prefix) {
            for (const NodePtr& kid : node.kids) {
                for_each_name(kid.get(), [this](const std::u16string& name) {
                    for (const Variable* const known : blocks_.back()) {
                        if (known->name == name) {
                            return;
                        }
                    }
                    function_->variables.push_back(declare(name));
                });
            }
        }
        switch (node.kind) {
        case Kind::kBlock: case Kind::kIf: case Kind::kFor: case Kind::kForOf: case Kind::kForIn:
        case Kind::kWhile: case Kind::kDoWhile: case Kind::kSwitch: case Kind::kCase:
        case Kind::kTry:
            for (const NodePtr& kid : node.kids) {
                if (kid != nullptr) {
                    hoist(*kid);
                }
            }
            break;
        default: break;
        }
    }

    // let, const and functions belong to the block.
    void enter_block(Node& block) {
        blocks_.push_back({});
        declare_all(block, block);
    }

    void declare_all(Node& block, const Node& part) {
        for (const NodePtr& kid : part.kids) {
            if (kid != nullptr && kid->kind == Kind::kCase) {
                declare_all(block, *kid);
            }
            if (kid != nullptr && kid->kind == Kind::kDeclare && (kid->block || kid->prefix)) {
                for (const NodePtr& target : kid->kids) {
                    for_each_name(target.get(), [&](const std::u16string& name) {
                        block.variables.push_back(declare(name));
                    });
                }
            }
        }
    }

    Variable* find(const std::u16string& name) const {
        for (auto block = blocks_.rbegin(); block != blocks_.rend(); ++block) {
            for (auto variable = block->rbegin(); variable != block->rend(); ++variable) {
                if ((*variable)->name == name) {
                    return *variable;
                }
            }
        }
        return nullptr;
    }

    void visit_all(const std::vector<NodePtr>& nodes) {
        for (const NodePtr& node : nodes) {
            visit(node.get());
        }
    }

    void visit(Node* node) {
        if (node == nullptr) {
            return;
        }
        switch (node->kind) {
        case Kind::kName:
            node->variable = find(node->text);
            if (node->variable != nullptr) {
                node->variable->shared |= node->variable->owner != function_;
            } else if (node->text == u"eval" && function_->outer != nullptr) {
                function_->evaluates = true;
                for (const Block& block : blocks_) {
                    for (Variable* const each : block) {
                        function_->visible.push_back(each);
                        each->shared |= each->owner != function_;
                    }
                }
            } else if (node->text == u"arguments" && function_->outer != nullptr) {
                function_->uses_arguments = true;
            }
            break;
        case Kind::kFunction: {
            node->scope = std::make_unique<FunctionScope>();
            node->scope->outer = function_;
            function_ = node->scope.get();
            blocks_.push_back({});
            // The places of the parameters come first, even if a pattern takes them apart.
            function_->slots = static_cast<int>(node->kids.size()) - 1;
            for (std::size_t i = 0; i + 1u < node->kids.size(); ++i) {
                const Node* target = node->kids[i].get();
                while (target->kind == Kind::kAssign || target->kind == Kind::kSpread) {
                    target = target->kids[0].get();
                }
                for_each_name(target, [&](const std::u16string& name) {
                    function_->variables.push_back(declare(name));
                    if (target->kind == Kind::kName) {
                        --function_->slots;
                        function_->variables.back()->slot = static_cast<int>(i);
                    }
                });
            }
            Node& body = *node->kids.back();
            hoist(body);
            for (std::size_t i = 0; i + 1u < node->kids.size(); ++i) {
                visit(node->kids[i].get());
            }
            if (body.kind == Kind::kBlock) {
                visit(&body);
            } else {
                visit(body.kids[0].get());
            }
            blocks_.pop_back();
            function_ = function_->outer;
            break;
        }
        case Kind::kTry:
            visit(node->kids[0].get());
            blocks_.push_back({}); // what is caught
            for_each_name(node->kids[1].get(), [&](const std::u16string& name) {
                node->variables.push_back(declare(name));
            });
            visit(node->kids[1].get());
            visit(node->kids[2].get());
            blocks_.pop_back();
            visit(node->kids[3].get());
            break;
        case Kind::kBlock:
        case Kind::kFor:
        case Kind::kForOf:
        case Kind::kForIn:
        case Kind::kSwitch:
            enter_block(*node);
            visit_all(node->kids);
            blocks_.pop_back();
            break;
        default:
            // The left end of a long a+b+c+... is far down; go there without calls.
            std::vector<Node*> chain;
            while (node->kind == Kind::kBinary && node->kids[0]->kind == Kind::kBinary) {
                chain.push_back(node);
                node = node->kids[0].get();
            }
            visit_all(node->keys);
            visit_all(node->kids);
            for (; !chain.empty(); chain.pop_back()) {
                visit(chain.back()->kids[1].get());
            }
            break;
        }
    }
};

class Compiler {
public:
    Compiler(Program& program, std::string& error) : program_(program), error_(error) {}

    int whole(const Node& block, FunctionScope& scope) {
        const int number = begin(scope, false);
        bool returns = false;
        const auto look = [&returns](const auto& self, const Node& node) -> void {
            if (node.kind == Kind::kReturn) {
                returns = true;
            } else if (node.kind == Kind::kBlock || node.kind == Kind::kIf
                       || node.kind == Kind::kFor) {
                for (const NodePtr& kid : node.kids) {
                    if (kid != nullptr) {
                        self(self, *kid);
                    }
                }
            }
        };
        look(look, block);
        program_.by_function = returns;
        for (const auto& variable : scope.variables) {
            new_box(*variable);
        }
        // Without return, the first statement is the result, as other players have it.  If that
        // has no value, it is the last one with a value.
        std::size_t last = returns ? block.kids.size() : 0u;
        const bool first = !block.kids.empty() && block.kids[0]->kind == Kind::kExpression;
        for (std::size_t i = 0; !returns && !first && i < block.kids.size(); ++i) {
            last = block.kids[i]->kind == Kind::kExpression ? i : last;
        }
        start_block(block);
        for (std::size_t i = 0; i < block.kids.size(); ++i) {
            if (i == last && block.kids[i]->kind == Kind::kExpression) {
                value(*block.kids[i]->kids[0]);
                emit(Step::kReturn);
            } else if (!(block.kids[i]->kind == Kind::kDeclare && block.kids[i]->prefix)) {
                statement(*block.kids[i]);
            }
        }
        emit(Step::kUndefined);
        emit(Step::kReturn);
        finish(scope);
        return number;
    }

private:
    struct Loop {
        std::vector<std::size_t> breaks;
        std::vector<std::size_t> continues;
        bool repeats = true; // and is no switch
        std::u16string name;
        int tries = 0; // around it
    };

    Program& program_;
    std::string& error_;
    FunctionScope* scope_ = nullptr;
    Function* function_ = nullptr;
    std::vector<Loop>* loops_ = nullptr;
    int tries_ = 0;             // around the place that is compiled now, in its function
    std::u16string next_name_; // for a function that is set as a variable

    std::vector<Instruction>& code() { return function_->code; }
    std::size_t emit(Step step, int number = 0) {
        code().push_back({step, number});
        return code().size() - 1u;
    }
    void land(std::size_t jump) { code()[jump].value = static_cast<int>(code().size()); }
    void fail(const char* what) {
        if (error_.empty()) {
            error_ = what;
        }
    }

    int begin(FunctionScope& scope, bool arrow) {
        program_.functions.push_back(std::make_unique<Function>());
        function_ = program_.functions.back().get();
        function_->arrow = arrow;
        scope_ = &scope;
        return static_cast<int>(program_.functions.size()) - 1;
    }

    void finish(const FunctionScope& scope) { function_->slots = scope.slots; }

    static int outside_number(FunctionScope& scope, Variable& variable) {
        const auto found =
            std::find(scope.from_outside.begin(), scope.from_outside.end(), &variable);
        if (found == scope.from_outside.end()) {
            if (scope.outer != variable.owner) {
                (void)outside_number(*scope.outer, variable);
            }
            scope.from_outside.push_back(&variable);
            return static_cast<int>(scope.from_outside.size()) - 1;
        }
        return static_cast<int>(found - scope.from_outside.begin());
    }

    void new_box(const Variable& variable) {
        if (variable.shared) {
            emit(Step::kNewBox, variable.slot);
        } else {
            emit(Step::kUndefined);
            emit(Step::kSetLocal, variable.slot);
        }
    }

    // --- Values

    // The value on the right and what happens with both.
    void right_side(Operator op, const Node& right) {
        const int number_of_op = static_cast<int>(op);
        value(right);
        if (code().back().step == Step::kNumber && right.kind == Kind::kNumber
            && code().back().value < (1 << 22)) {
            code().back() = {Step::kBinaryNumber, number_of_op | code().back().value << 8};
            return;
        }
        emit(op == Operator::kAdd ? Step::kAdd : op == Operator::kSubtract ? Step::kSubtract
            : op == Operator::kMultiply ? Step::kMultiply : op == Operator::kDivide ? Step::kDivide
            : op == Operator::kRemainder ? Step::kRemainder : op == Operator::kAnd ? Step::kAnd
            : op == Operator::kShiftRight ? Step::kShiftRight : Step::kBinary, number_of_op);
    }

    static bool is_constant(const NodePtr& node) {
        return node != nullptr
            && (node->kind == Kind::kNumber || node->kind == Kind::kString
                || (node->kind == Kind::kUnary && is_constant(node->kids[0])
                    && node->op == Operator::kNegate)
                || (node->kind == Kind::kBinary && is_constant(node->kids[0])
                    && is_constant(node->kids[1]))
                || (node->kind == Kind::kArray
                    && std::all_of(node->kids.begin(), node->kids.end(), is_constant)));
    }

    // A value of which only a part is taken, such as [0,3,7][t>>13&3].
    void taken_apart(const Node& node) {
        const bool once = node.kind == Kind::kArray
            && std::all_of(node.kids.begin(), node.kids.end(), is_constant)
            && std::none_of(node.kids.begin(), node.kids.end(),
                            [](const NodePtr& kid) { return kid->kind == Kind::kArray; });
        if (!once) {
            value(node);
            return;
        }
        const int number = program_.once++;
        emit(Step::kOnce, number);
        const std::size_t done = emit(Step::kJump);
        value(node);
        emit(Step::kKeepOnce, number);
        land(done);
    }

    void number(double value) {
        const auto found = std::find(program_.numbers.begin(), program_.numbers.end(), value);
        emit(Step::kNumber, static_cast<int>(found - program_.numbers.begin()));
        if (found == program_.numbers.end()) {
            program_.numbers.push_back(value);
        }
    }

    void get(const Node& name) {
        if (Variable* const variable = name.variable) {
            if (variable->owner != scope_) {
                emit(Step::kGetOutside, outside_number(*scope_, *variable));
            } else {
                emit(variable->shared ? Step::kGetBox : Step::kGetLocal, variable->slot);
            }
        } else if (name.text == u"arguments" && scope_->outer != nullptr) {
            emit(Step::kArguments);
        } else if (name.text == u"undefined") {
            emit(Step::kUndefined);
        } else if (name.text == u"true" || name.text == u"false" || name.text == u"null") {
            emit(name.text == u"true" ? Step::kTrue : name.text == u"false" ? Step::kFalse
                                                                            : Step::kNull);
        } else {
            emit(Step::kGetGlobal, program_.global(name.text));
        }
    }

    // Takes the value from the stack.
    void set_name(const Node& name) {
        if (Variable* const variable = name.variable) {
            if (variable->owner != scope_) {
                emit(Step::kSetOutside, outside_number(*scope_, *variable));
            } else {
                emit(variable->shared ? Step::kSetBox : Step::kSetLocal, variable->slot);
            }
        } else {
            emit(Step::kSetGlobal, program_.global(name.text));
        }
    }

    // Puts the value on top of the stack where target says, and takes it away.
    void set(const Node& target) {
        switch (target.kind) {
        case Kind::kName: set_name(target); break;
        case Kind::kAssign: { // with a value for when there is none
            const std::size_t defined = emit(Step::kJumpIfDefinedKeep);
            emit(Step::kPop);
            value(*target.kids[1]);
            land(defined);
            set(*target.kids[0]);
            break;
        }
        case Kind::kMember:
            value(*target.kids[0]);
            emit(Step::kSwap);
            emit(Step::kSetMember, program_.text(target.text));
            emit(Step::kPop);
            break;
        case Kind::kIndex:
            value(*target.kids[0]);
            emit(Step::kSwap);
            value(*target.kids[1]);
            emit(Step::kSwap);
            emit(Step::kSetIndex);
            emit(Step::kPop);
            break;
        case Kind::kArray:
            emit(Step::kList);
            for (std::size_t i = 0; i < target.kids.size(); ++i) {
                const Node* const kid = target.kids[i].get();
                if (kid == nullptr) {
                    continue;
                }
                emit(Step::kCopy);
                if (kid->kind == Kind::kSpread) {
                    emit(Step::kRest, static_cast<int>(i));
                    set(*kid->kids[0]);
                } else {
                    number(static_cast<double>(i));
                    emit(Step::kGetIndex);
                    set(*kid);
                }
            }
            emit(Step::kPop);
            break;
        case Kind::kObject:
            for (std::size_t i = 0; i < target.kids.size(); ++i) {
                if (target.keys[i] == nullptr) {
                    fail("... does not work in this pattern");
                    break;
                }
                emit(Step::kCopy);
                value(*target.keys[i]);
                emit(Step::kGetIndex);
                set(*target.kids[i]);
            }
            emit(Step::kPop);
            break;
        default: fail("nothing to set"); break;
        }
    }

    void function(const Node& node) {
        FunctionScope* const outer_scope = scope_;
        Function* const outer_function = function_;
        std::vector<Loop>* const outer_loops = std::exchange(loops_, nullptr);
        const int outer_tries = std::exchange(tries_, 0);
        const int number = begin(*node.scope, node.arrow);
        function_->name = std::exchange(next_name_, {});
        function_->generator = node.generator;
        const std::size_t count = node.kids.size() - 1u;
        function_->parameters = static_cast<int>(count);
        std::vector<const Variable*> boxed;
        for (const auto& variable : node.scope->variables) {
            if (variable->slot < static_cast<int>(count)) {
                if (variable->shared) {
                    emit(Step::kGetLocal, variable->slot);
                    emit(Step::kNewBox, variable->slot);
                    emit(Step::kSetBox, variable->slot);
                }
            } else {
                new_box(*variable);
            }
        }
        for (std::size_t i = 0; i < count; ++i) {
            const Node* target = node.kids[i].get();
            if (target->kind == Kind::kSpread) {
                function_->rest = true;
                target = target->kids[0].get();
            }
            if (target->kind != Kind::kName) {
                const Node* const inner =
                    target->kind == Kind::kAssign ? target->kids[0].get() : target;
                const bool boxed_name = inner->kind == Kind::kName && inner->variable != nullptr
                    && inner->variable->shared;
                emit(boxed_name ? Step::kGetBox : Step::kGetLocal, static_cast<int>(i));
                set(*target);
            }
        }
        const Node& body = *node.kids.back();
        if (body.kind == Kind::kReturn) {
            value(*body.kids[0]);
            emit(Step::kReturn);
        } else {
            statement(body);
            emit(Step::kUndefined);
            emit(Step::kReturn);
        }
        for (Variable* const each : node.scope->visible) {
            const bool outside = each->owner != scope_;
            function_->names.push_back({program_.global(each->name),
                                        outside ? outside_number(*scope_, *each) : each->slot, outside});
        }
        finish(*node.scope);
        Function& done = *function_;
        scope_ = outer_scope;
        function_ = outer_function;
        loops_ = outer_loops;
        tries_ = outer_tries;
        for (Variable* const variable : node.scope->from_outside) {
            const bool local = variable->owner == scope_;
            done.outside.push_back(
                {local, local ? variable->slot : outside_number(*scope_, *variable)});
        }
        emit(Step::kFunction, number);
    }

    // The arguments of a call.  True if they are in one array, because some are spread.
    bool arguments(const Node& call, int& count) {
        count = static_cast<int>(call.kids.size()) - 1;
        const bool spread = std::any_of(call.kids.begin() + 1, call.kids.end(),
            [](const NodePtr& kid) { return kid->kind == Kind::kSpread; });
        if (spread) {
            emit(Step::kNewArray);
        }
        for (std::size_t i = 1; i < call.kids.size(); ++i) {
            const bool all = call.kids[i]->kind == Kind::kSpread;
            value(all ? *call.kids[i]->kids[0] : *call.kids[i]);
            if (spread) {
                emit(all ? Step::kAppendAll : Step::kAppend);
            }
        }
        return spread;
    }

    void named_value(const Node& target, const Node& what) {
        if (target.kind == Kind::kName && (what.kind == Kind::kFunction || what.kind == Kind::kClass)) {
            next_name_ = target.text;
        }
        value(what);
        next_name_.clear();
    }

    void class_value(const Node& node) {
        const std::u16string name = std::exchange(next_name_, {});
        const auto part = [&](std::size_t number) {
            if (node.kids[number] != nullptr) {
                value(*node.kids[number]);
            } else {
                emit(Step::kUndefined);
            }
        };
        part(0);
        part(1);
        part(2);
        emit(Step::kClass, program_.text(name));
        for (std::size_t i = 0; i < node.keys.size(); ++i) {
            const Node& kid = *node.kids[i + 3u];
            const bool plain = kid.kind == Kind::kSpread;
            emit(Step::kCopy);
            value(*node.keys[i]);
            value(plain ? *kid.kids[0] : kid);
            emit(Step::kPutPart, static_cast<int>(node.kinds[i]) | (kid.prefix ? kPartOfClass : 0)
                                     | (plain ? kPartIsValue : 0));
        }
    }

    void assign(const Node& node) {
        const Node& target = *node.kids[0];
        if (node.op == Operator::kNone) {
            if (target.kind == Kind::kMember || target.kind == Kind::kIndex) {
                value(*target.kids[0]);
                if (target.kind == Kind::kIndex) {
                    value(*target.kids[1]);
                }
                value(*node.kids[1]);
                emit(target.kind == Kind::kIndex ? Step::kSetIndex : Step::kSetMember,
                     target.kind == Kind::kIndex ? 0 : program_.text(target.text));
                return;
            }
            named_value(target, *node.kids[1]);
            emit(Step::kCopy);
            set(target);
            return;
        }
        change(target, [&] {
            const bool logical = node.op == Operator::kLogicalAnd
                || node.op == Operator::kLogicalOr || node.op == Operator::kNullish;
            if (logical) {
                const std::size_t done = emit(node.op == Operator::kLogicalAnd
                    ? Step::kJumpIfNotKeep : node.op == Operator::kLogicalOr
                    ? Step::kJumpIfKeep : Step::kJumpIfValueKeep);
                emit(Step::kPop);
                value(*node.kids[1]);
                land(done);
            } else {
                right_side(node.op, *node.kids[1]);
            }
        });
    }

    // Reads target, lets make() change the value on top, and writes it.  It stays on top.
    template <typename Make>
    void change(const Node& target, const Make& make) {
        if (target.kind == Kind::kMember) {
            value(*target.kids[0]);
            emit(Step::kCopy);
            emit(Step::kGetMember, program_.text(target.text));
            make();
            emit(Step::kSetMember, program_.text(target.text));
        } else if (target.kind == Kind::kIndex) {
            value(*target.kids[0]);
            value(*target.kids[1]);
            emit(Step::kCopyTwo);
            emit(Step::kGetIndex);
            make();
            emit(Step::kSetIndex);
        } else {
            value(target);
            make();
            emit(Step::kCopy);
            set(target);
        }
    }

    void value(const Node& node) {
        switch (node.kind) {
        case Kind::kNumber: number(node.number); break;
        case Kind::kString: emit(Step::kText, program_.text(node.text)); break;
        case Kind::kRegex: emit(Step::kPattern, program_.text(node.text)); break;
        case Kind::kTemplate:
            emit(Step::kText, program_.text(node.texts[0]));
            for (std::size_t i = 0; i < node.kids.size(); ++i) {
                value(*node.kids[i]);
                emit(Step::kJoin);
                emit(Step::kText, program_.text(node.texts[i + 1u]));
                emit(Step::kJoin);
            }
            break;
        case Kind::kName: get(node); break;
        case Kind::kThis: emit(Step::kThis); break;
        case Kind::kArray:
            emit(Step::kNewArray);
            for (const NodePtr& kid : node.kids) {
                if (kid == nullptr) {
                    emit(Step::kAppendHole);
                } else {
                    const bool all = kid->kind == Kind::kSpread;
                    value(all ? *kid->kids[0] : *kid);
                    emit(all ? Step::kAppendAll : Step::kAppend);
                }
            }
            break;
        case Kind::kObject:
            emit(Step::kNewObject);
            for (std::size_t i = 0; i < node.kids.size(); ++i) {
                if (node.keys[i] == nullptr) {
                    value(*node.kids[i]);
                    emit(Step::kPutAll);
                } else if (i < node.kinds.size() && node.kinds[i] != Operator::kNone) {
                    emit(Step::kCopy);
                    value(*node.keys[i]);
                    value(*node.kids[i]);
                    emit(Step::kPutPart, static_cast<int>(node.kinds[i]) | kPartOfClass);
                } else if (node.keys[i]->kind == Kind::kString) {
                    value(*node.kids[i]);
                    emit(Step::kPutMember, program_.text(node.keys[i]->text));
                } else {
                    value(*node.keys[i]);
                    value(*node.kids[i]);
                    emit(Step::kPutIndex);
                }
            }
            break;
        case Kind::kFunction: function(node); break;
        case Kind::kClass: class_value(node); break;
        case Kind::kYield:
            if (node.prefix) { // all that another one gives
                const int list = scope_->slots++;
                const int at = scope_->slots++;
                value(*node.kids[0]);
                emit(Step::kIterate);
                emit(Step::kSetLocal, list);
                number(0.0);
                emit(Step::kSetLocal, at);
                const int start = static_cast<int>(code().size());
                emit(Step::kGetLocal, list);
                emit(Step::kGetLocal, at);
                const std::size_t done = emit(Step::kNextOf);
                emit(Step::kYield);
                emit(Step::kPop);
                emit(Step::kGetLocal, at);
                emit(Step::kAddOne, 1);
                emit(Step::kSetLocal, at);
                emit(Step::kJumpBack, start);
                land(done);
                emit(Step::kUndefined);
                break;
            }
            if (node.kids[0] != nullptr) {
                value(*node.kids[0]);
            } else {
                emit(Step::kUndefined);
            }
            emit(Step::kYield);
            break;
        case Kind::kUnary: {
            const Node& kid = *node.kids[0];
            if (node.op == Operator::kDelete
                && (kid.kind == Kind::kMember || kid.kind == Kind::kIndex)) {
                value(*kid.kids[0]);
                if (kid.kind == Kind::kIndex) {
                    value(*kid.kids[1]);
                }
                emit(kid.kind == Kind::kIndex ? Step::kDeleteIndex : Step::kDeleteMember,
                     kid.kind == Kind::kIndex ? 0 : program_.text(kid.text));
                break;
            }
            if (node.op == Operator::kNegate && kid.kind == Kind::kNumber) {
                number(-kid.number);
                break;
            }
            value(*node.kids[0]);
            emit(Step::kUnary, static_cast<int>(node.op));
            break;
        }
        case Kind::kUpdate: {
            const int step = node.op == Operator::kAdd ? 1 : -1;
            change(*node.kids[0], [&] {
                emit(Step::kToNumber);
                emit(Step::kAddOne, step);
            });
            if (!node.prefix) {
                emit(Step::kAddOne, -step); // the value before
            }
            break;
        }
        case Kind::kBinary: {
            std::vector<const Node*> chain; // see Resolver
            const Node* first = &node;
            while (first->kind == Kind::kBinary) {
                chain.push_back(first);
                first = first->kids[0].get();
            }
            value(*first);
            for (; !chain.empty(); chain.pop_back()) {
                right_side(chain.back()->op, *chain.back()->kids[1]);
            }
            break;
        }
        case Kind::kAnd:
        case Kind::kOr:
        case Kind::kNullish: {
            value(*node.kids[0]);
            const std::size_t done = emit(node.kind == Kind::kAnd ? Step::kJumpIfNotKeep
                : node.kind == Kind::kOr ? Step::kJumpIfKeep : Step::kJumpIfValueKeep);
            emit(Step::kPop);
            value(*node.kids[1]);
            land(done);
            break;
        }
        case Kind::kConditional: {
            value(*node.kids[0]);
            const std::size_t other = emit(Step::kJumpIfNot);
            value(*node.kids[1]);
            const std::size_t done = emit(Step::kJump);
            land(other);
            value(*node.kids[2]);
            land(done);
            break;
        }
        case Kind::kAssign: assign(node); break;
        case Kind::kComma:
            for (std::size_t i = 0; i < node.kids.size(); ++i) {
                if (i > 0u) {
                    emit(Step::kPop);
                }
                value(*node.kids[i]);
            }
            break;
        case Kind::kMember:
        case Kind::kIndex: {
            if (node.kind == Kind::kIndex) {
                taken_apart(*node.kids[0]);
            } else {
                value(*node.kids[0]);
            }
            const std::size_t nothing = node.optional ? emit(Step::kJumpIfNothingKeep) : 0u;
            if (node.kind == Kind::kMember) {
                emit(Step::kGetMember, program_.text(node.text));
            } else {
                value(*node.kids[1]);
                emit(Step::kGetIndex);
            }
            if (node.optional) {
                land(nothing);
            }
            break;
        }
        case Kind::kCall: {
            const Node& callee = *node.kids[0];
            if (callee.kind == Kind::kSuper) {
                int count = 0;
                const bool all = arguments(node, count);
                emit(all ? Step::kSuperAll : Step::kSuper, all ? 0 : count);
                break;
            }
            if (callee.kind == Kind::kMember && callee.kids[0]->kind == Kind::kSuper) {
                emit(Step::kSuperMethod, program_.text(callee.text));
            } else if (callee.kind == Kind::kMember) {
                value(*callee.kids[0]);
                emit(Step::kGetMethod, program_.text(callee.text));
            } else if (callee.kind == Kind::kIndex) {
                value(*callee.kids[0]);
                value(*callee.kids[1]);
                emit(Step::kGetIndexMethod);
            } else {
                value(callee);
                emit(Step::kUndefined); // this
            }
            int count = 0;
            const bool all = arguments(node, count);
            emit(all ? Step::kCallAll : Step::kCall, all ? 0 : count);
            break;
        }
        case Kind::kNew: {
            value(*node.kids[0]);
            emit(Step::kUndefined);
            int count = 0;
            const bool all = arguments(node, count);
            emit(all ? Step::kNewAll : Step::kNew, all ? 0 : count);
            break;
        }
        default: fail("... is not possible here"); break;
        }
    }

    // --- Statements

    void start_block(const Node& block) {
        for (const auto& variable : block.variables) {
            new_box(*variable);
        }
        for (const NodePtr& kid : block.kids) {
            if (kid != nullptr && kid->kind == Kind::kDeclare && kid->prefix) {
                statement(*kid);
            }
        }
    }

    template <typename Body>
    void inside(Loop& loop, bool repeats, const std::u16string& name, const Body& body) {
        std::vector<Loop> own;
        std::vector<Loop>* const outer = loops_;
        if (loops_ == nullptr) {
            loops_ = &own;
        }
        loops_->emplace_back();
        loops_->back().repeats = repeats;
        loops_->back().name = name;
        loops_->back().tries = tries_;
        body();
        loop = std::move(loops_->back());
        loops_->pop_back();
        loops_ = outer;
    }

    void loop_body(const Node& whole, const Node& body, Loop& loop) {
        inside(loop, true, whole.text, [&] { statement(body); });
    }

    void land_all(const std::vector<std::size_t>& jumps) {
        for (const std::size_t jump : jumps) {
            land(jump);
        }
    }

    void statement(const Node& node) {
        switch (node.kind) {
        case Kind::kDeclare:
            for (const NodePtr& kid : node.kids) {
                if (kid->kind == Kind::kAssign) {
                    named_value(*kid->kids[0], *kid->kids[1]);
                    set(*kid->kids[0]);
                }
            }
            break;
        case Kind::kExpression:
            value(*node.kids[0]);
            emit(Step::kPop);
            break;
        case Kind::kBlock:
            start_block(node);
            for (const NodePtr& kid : node.kids) {
                if (!(kid->kind == Kind::kDeclare && kid->prefix)) {
                    statement(*kid);
                }
            }
            break;
        case Kind::kIf: {
            value(*node.kids[0]);
            const std::size_t other = emit(Step::kJumpIfNot);
            statement(*node.kids[1]);
            if (node.kids[2] != nullptr) {
                const std::size_t done = emit(Step::kJump);
                land(other);
                statement(*node.kids[2]);
                land(done);
            } else {
                land(other);
            }
            break;
        }
        case Kind::kFor: {
            start_block(node);
            if (node.kids[0] != nullptr) {
                statement(*node.kids[0]);
            }
            const int start = static_cast<int>(code().size());
            const bool ends = node.kids[1] != nullptr;
            std::size_t done = 0;
            if (ends) {
                value(*node.kids[1]);
                done = emit(Step::kJumpIfNot);
            }
            Loop loop;
            loop_body(node, *node.kids[3], loop);
            land_all(loop.continues);
            for (const auto& variable : node.variables) {
                if (variable->shared) { // each round has its own
                    emit(Step::kCopyBox, variable->slot);
                }
            }
            if (node.kids[2] != nullptr) {
                value(*node.kids[2]);
                emit(Step::kPop);
            }
            emit(Step::kJumpBack, start);
            if (ends) {
                land(done);
            }
            land_all(loop.breaks);
            break;
        }
        case Kind::kForOf:
        case Kind::kForIn: {
            value(*node.kids[1]);
            emit(node.kind == Kind::kForOf ? Step::kIterate : Step::kNames);
            // Both stay in a place of their own, because return can leave from the middle.
            const int list = scope_->slots++;
            const int at = scope_->slots++;
            emit(Step::kSetLocal, list);
            number(0.0);
            emit(Step::kSetLocal, at);
            const int start = static_cast<int>(code().size());
            emit(Step::kGetLocal, list);
            emit(Step::kGetLocal, at);
            const std::size_t done = emit(Step::kNextOf); // jumps at the end
            start_block(node);
            const Node& first = *node.kids[0];
            set(*first.kids[0]);
            Loop loop;
            loop_body(node, *node.kids[2], loop);
            land_all(loop.continues);
            emit(Step::kGetLocal, at);
            emit(Step::kAddOne, 1);
            emit(Step::kSetLocal, at);
            emit(Step::kJumpBack, start);
            land(done);
            land_all(loop.breaks);
            break;
        }
        case Kind::kSwitch: {
            start_block(node);
            value(*node.kids[0]);
            std::vector<std::size_t> to_case(node.kids.size());
            for (std::size_t i = 1; i < node.kids.size(); ++i) {
                if (node.kids[i]->kids[0] != nullptr) {
                    emit(Step::kCopy);
                    value(*node.kids[i]->kids[0]);
                    emit(Step::kBinary, static_cast<int>(Operator::kSame));
                    const std::size_t other = emit(Step::kJumpIfNot);
                    emit(Step::kPop);
                    to_case[i] = emit(Step::kJump);
                    land(other);
                }
            }
            emit(Step::kPop);
            const std::size_t otherwise = emit(Step::kJump);
            bool has_default = false;
            Loop loop;
            inside(loop, false, node.text, [&] {
                for (std::size_t i = 1; i < node.kids.size(); ++i) {
                    const Node& each = *node.kids[i];
                    has_default = has_default || each.kids[0] == nullptr;
                    land(each.kids[0] == nullptr ? otherwise : to_case[i]);
                    for (std::size_t k = 1; k < each.kids.size(); ++k) {
                        if (!(each.kids[k]->kind == Kind::kDeclare && each.kids[k]->prefix)) {
                            statement(*each.kids[k]);
                        }
                    }
                }
            });
            if (!has_default) {
                land(otherwise);
            }
            land_all(loop.breaks);
            break;
        }
        case Kind::kWhile: {
            const int start = static_cast<int>(code().size());
            value(*node.kids[0]);
            const std::size_t done = emit(Step::kJumpIfNot);
            Loop loop;
            loop_body(node, *node.kids[1], loop);
            land_all(loop.continues);
            emit(Step::kJumpBack, start);
            land(done);
            land_all(loop.breaks);
            break;
        }
        case Kind::kDoWhile: {
            const int start = static_cast<int>(code().size());
            Loop loop;
            loop_body(node, *node.kids[0], loop);
            land_all(loop.continues);
            value(*node.kids[1]);
            const std::size_t done = emit(Step::kJumpIfNot);
            emit(Step::kJumpBack, start);
            land(done);
            land_all(loop.breaks);
            break;
        }
        case Kind::kReturn:
            if (node.kids[0] != nullptr) {
                value(*node.kids[0]);
            } else {
                emit(Step::kUndefined);
            }
            emit(Step::kReturn);
            break;
        case Kind::kBreak:
        case Kind::kContinue: {
            const bool on = node.kind == Kind::kContinue;
            if (loops_ != nullptr) {
                const auto loop = std::find_if(loops_->rbegin(), loops_->rend(), [&](const Loop& each) {
                    return (each.repeats || !on) && (node.text.empty() || each.name == node.text);
                });
                if (loop != loops_->rend()) {
                    for (int i = loop->tries; i < tries_; ++i) {
                        emit(Step::kEndTry);
                    }
                    (on ? loop->continues : loop->breaks).push_back(emit(Step::kJump));
                    break;
                }
            }
            fail("break outside of a loop");
            break;
        }
        case Kind::kThrow:
            value(*node.kids[0]);
            emit(Step::kThrow);
            break;
        case Kind::kTry: {
            const std::size_t start = emit(Step::kTry);
            ++tries_;
            statement(*node.kids[0]);
            --tries_;
            emit(Step::kEndTry);
            const std::size_t done = emit(Step::kJump);
            land(start); // with what was thrown on top
            for (const auto& variable : node.variables) {
                new_box(*variable);
            }
            if (node.kids[1] != nullptr) {
                set(*node.kids[1]);
            } else {
                emit(Step::kPop);
            }
            if (node.kids[2] != nullptr) {
                statement(*node.kids[2]);
            }
            land(done);
            if (node.kids[3] != nullptr) {
                statement(*node.kids[3]);
            }
            break;
        }
        default: break;
        }
    }
};

int find_or_add(std::vector<std::u16string>& list, const std::u16string& value) {
    const auto found = std::find(list.begin(), list.end(), value);
    const int number = static_cast<int>(found - list.begin());
    if (found == list.end()) {
        list.push_back(value);
    }
    return number;
}

} // namespace

int Program::text(const std::u16string& value) {
    return find_or_add(texts, value);
}

int Program::global(const std::u16string& name) {
    return find_or_add(globals, name);
}

int compile(const std::u16string& text, Program& program, std::string& error) {
    const NodePtr tree = parse(text, error);
    if (tree == nullptr) {
        return -1;
    }
    FunctionScope scope;
    Resolver().run(*tree, scope);
    const int number = Compiler(program, error).whole(*tree, scope);
    return error.empty() ? number : -1;
}

} // namespace recca::formula
