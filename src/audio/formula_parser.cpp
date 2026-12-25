#include "audio/formula_parser.hpp"

#include "audio/formula_compiler.hpp"

#include <cmath>
#include <cstdlib>
#include <limits>
#include <utility>

namespace recca::formula {
namespace {

enum class Type { kEnd, kNumber, kString, kTemplate, kRegex, kName, kSign };

struct Token {
    Type type = Type::kEnd;
    std::u16string text; // of a sign or name, too
    double number = 0.0;
    bool new_line = false; // before it
    std::vector<std::u16string> texts;
    std::vector<std::u16string> codes; // between those
    std::size_t at = 0;
};

bool is_digit(char16_t c) { return c >= u'0' && c <= u'9'; }
bool is_letter(char16_t c) {
    return (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z') || c == u'_' || c == u'$'
        || (c >= 0xAAu && c != 0xD7u && c != 0xF7u && c != 0x2028u && c != 0x2029u
            && c != 0xFEFFu && c != 0x3000u);
}
bool is_space(char16_t c) {
    return c <= u' ' || c == 0xA0u || c == 0xFEFFu || c == 0x2028u || c == 0x2029u || c == 0x3000u;
}
int hex_digit(char16_t c) {
    return is_digit(c) ? c - u'0' : c >= u'a' && c <= u'f' ? c - u'a' + 10
        : c >= u'A' && c <= u'F' ? c - u'A' + 10 : -1;
}

// Cuts the text into tokens.
class Lexer {
public:
    Lexer(const std::u16string& text, std::string& error) : text_(text), error_(error) {}

    std::vector<Token> all() {
        std::vector<Token> tokens;
        while (error_.empty()) {
            Token token;
            token.new_line = skip_space();
            token.at = at_;
            if (at_ >= text_.size()) {
                tokens.push_back(std::move(token));
                break;
            }
            read(token, tokens);
            tokens.push_back(std::move(token));
        }
        return tokens;
    }

private:
    const std::u16string& text_;
    std::string& error_;
    std::size_t at_ = 0;

    char16_t peek(std::size_t ahead = 0) const {
        return at_ + ahead < text_.size() ? text_[at_ + ahead] : u'\0';
    }

    bool skip_space() {
        bool new_line = false;
        while (at_ < text_.size()) {
            if (is_space(peek())) {
                new_line = new_line || peek() == u'\n' || peek() == u'\r';
                ++at_;
            } else if (peek() == u'/' && peek(1) == u'/') {
                while (at_ < text_.size() && peek() != u'\n' && peek() != u'\r') {
                    ++at_;
                }
            } else if (peek() == u'/' && peek(1) == u'*') {
                at_ += 2u;
                while (at_ < text_.size() && !(peek() == u'*' && peek(1) == u'/')) {
                    new_line = new_line || peek() == u'\n';
                    ++at_;
                }
                at_ += 2u;
            } else {
                break;
            }
        }
        return new_line;
    }

    void read(Token& token, const std::vector<Token>& before) {
        const char16_t c = peek();
        if (is_digit(c) || (c == u'.' && is_digit(peek(1)))) {
            read_number(token);
        } else if (is_letter(c) || c == u'\\' || (c == u'#' && is_letter(peek(1)))) {
            token.type = Type::kName;
            if (c == u'#') { // private
                token.text += text_[at_++];
            }
            while (is_letter(peek()) || is_digit(peek())) {
                token.text += text_[at_++];
            }
            if (token.text.empty()) {
                error_ = "unknown letter";
            }
        } else if (c == u'"' || c == u'\'') {
            token.type = Type::kString;
            ++at_;
            while (at_ < text_.size() && peek() != c) {
                read_letter(token.text);
            }
            if (at_++ >= text_.size()) {
                error_ = "a text has no end";
            }
        } else if (c == u'`') {
            read_template(token);
        } else if (c == u'/' && starts_value(before)) {
            token.type = Type::kRegex;
            ++at_;
            for (bool set = false; at_ < text_.size() && (set || peek() != u'/');) {
                set = peek() == u'[' || (set && peek() != u']');
                if (peek() == u'\\') {
                    token.text += text_[at_++];
                }
                if (at_ < text_.size()) {
                    token.text += text_[at_++];
                }
            }
            ++at_;
            token.text += u'/';
            while (is_letter(peek())) {
                token.text += text_[at_++];
            }
        } else {
            read_sign(token);
        }
    }

    // Whether a / starts a pattern and does not divide.
    static bool starts_value(const std::vector<Token>& before) {
        if (before.empty()) {
            return true;
        }
        const Token& last = before.back();
        if (last.type == Type::kName) {
            return last.text == u"return" || last.text == u"typeof";
        }
        return last.type == Type::kSign && last.text != u")" && last.text != u"]"
            && last.text != u"}" && last.text != u"++" && last.text != u"--";
    }

    void read_number(Token& token) {
        token.type = Type::kNumber;
        const char16_t second = static_cast<char16_t>(peek(1) | 0x20);
        const int base = peek() != u'0' ? 10 : second == u'x' ? 16 : second == u'b' ? 2
            : second == u'o' ? 8 : 10;
        if (base != 10) {
            at_ += 2u;
            for (;; ++at_) {
                const int digit = hex_digit(peek());
                if (digit >= 0 && digit < base) {
                    token.number = token.number * base + digit;
                } else if (peek() != u'_') {
                    break;
                }
            }
            return;
        }
        std::string digits;
        const auto run = [&] {
            for (; is_digit(peek()) || (peek() == u'_' && is_digit(peek(1))); ++at_) {
                if (peek() != u'_') {
                    digits += static_cast<char>(peek());
                }
            }
        };
        run();
        if (peek() == u'.') {
            digits += '.';
            ++at_;
            run();
        }
        const std::size_t sign = peek(1) == u'+' || peek(1) == u'-' ? 1u : 0u;
        if ((peek() == u'e' || peek() == u'E') && is_digit(peek(1u + sign))) {
            digits += 'e';
            digits += sign != 0u ? static_cast<char>(peek(1)) : '+';
            at_ += 1u + sign;
            run();
        }
        token.number = std::strtod(digits.c_str(), nullptr);
        if ((peek() == u'f' || peek() == u'L') && !is_letter(peek(1)) && !is_digit(peek(1))) {
            ++at_; // 1.0f in C
        }
    }

    unsigned read_hex(int count) {
        unsigned value = 0;
        for (int i = 0; i < count && hex_digit(peek()) >= 0; ++i) {
            value = value * 16u + static_cast<unsigned>(hex_digit(text_[at_++]));
        }
        return value;
    }

    // One letter of a string, which can be written with a backslash.
    void read_letter(std::u16string& out) {
        const char16_t c = text_[at_++];
        if (c != u'\\' || at_ >= text_.size()) {
            out += c;
            return;
        }
        const char16_t escaped = text_[at_++];
        switch (escaped) {
        case u'n': out += u'\n'; break;
        case u't': out += u'\t'; break;
        case u'r': out += u'\r'; break;
        case u'b': out += u'\b'; break;
        case u'f': out += u'\f'; break;
        case u'v': out += u'\v'; break;
        case u'x': out += static_cast<char16_t>(read_hex(2)); break;
        case u'u':
            if (peek() == u'{') {
                ++at_;
                unsigned code = read_hex(8);
                ++at_;
                if (code >= 0x10000u) {
                    code -= 0x10000u;
                    out += static_cast<char16_t>(0xD800u + ((code >> 10u) & 0x3FFu));
                    code = 0xDC00u + (code & 0x3FFu);
                }
                out += static_cast<char16_t>(code);
            } else {
                out += static_cast<char16_t>(read_hex(4));
            }
            break;
        case u'\r':
            at_ += peek() == u'\n' ? 1u : 0u;
            break;
        case u'\n': break;
        default:
            if (escaped >= u'0' && escaped <= u'7') { // octal
                unsigned code = escaped - u'0';
                for (int i = 0; i < 2 && peek() >= u'0' && peek() <= u'7' && code < 32u; ++i) {
                    code = code * 8u + static_cast<unsigned>(text_[at_++] - u'0');
                }
                out += static_cast<char16_t>(code);
            } else {
                out += escaped;
            }
            break;
        }
    }

    void read_template(Token& token) {
        token.type = Type::kTemplate;
        token.texts.emplace_back();
        ++at_;
        while (at_ < text_.size() && peek() != u'`') {
            if (peek() != u'$' || peek(1) != u'{') {
                if (peek() == u'\r') { // counts as \n
                    ++at_;
                    if (peek() != u'\n') {
                        token.texts.back() += u'\n';
                    }
                } else {
                    read_letter(token.texts.back());
                }
                continue;
            }
            at_ += 2u;
            const std::size_t start = at_;
            int depth = 1;
            for (; at_ < text_.size(); ++at_) {
                depth += peek() == u'{' ? 1 : peek() == u'}' ? -1 : 0;
                if (depth == 0) {
                    break;
                }
            }
            token.codes.push_back(text_.substr(start, at_ - start));
            token.texts.emplace_back();
            ++at_;
        }
        if (at_++ >= text_.size()) {
            error_ = "a text has no end";
        }
    }

    void read_sign(Token& token) {
        static constexpr const char16_t* kSigns[] = { // long ones first
            u">>>=", u"...", u"===", u"!==", u"**=", u"<<=", u">>=", u">>>", u"&&=", u"||=",
            u"?\?=", u"=>", u"==", u"!=", u"<=", u">=", u"&&", u"||", u"??", u"++", u"--", u"+=",
            u"-=", u"*=", u"/=", u"%=", u"&=", u"|=", u"^=", u"<<", u">>", u"**", u"?.",
        };
        token.type = Type::kSign;
        for (const char16_t* const sign : kSigns) {
            const std::u16string text = sign;
            if (text_.compare(at_, text.size(), text) == 0
                && !(text == u"?." && is_digit(peek(2)))) {
                token.text = text;
                at_ += text.size();
                return;
            }
        }
        if (std::u16string(u"{}()[];,<>+-*/%&|^!~?:=.").find(peek()) == std::u16string::npos) {
            error_ = "unknown sign";
        }
        token.text = std::u16string(1u, text_[at_++]);
    }
};

struct BinaryOperator {
    const char16_t* sign;
    int level;
    Operator op;
};
constexpr BinaryOperator kBinaryOperators[] = {
    {u"??", 1, Operator::kNullish},     {u"||", 1, Operator::kLogicalOr},
    {u"&&", 2, Operator::kLogicalAnd},  {u"|", 3, Operator::kOr},
    {u"^", 4, Operator::kXor},          {u"&", 5, Operator::kAnd},
    {u"==", 6, Operator::kEqual},       {u"!=", 6, Operator::kNotEqual},
    {u"===", 6, Operator::kSame},       {u"!==", 6, Operator::kNotSame},
    {u"<", 7, Operator::kLess},         {u"<=", 7, Operator::kLessEqual},
    {u">", 7, Operator::kGreater},      {u">=", 7, Operator::kGreaterEqual},
    {u"instanceof", 7, Operator::kInstanceOf}, {u"in", 7, Operator::kIn},          {u"<<", 8, Operator::kShiftLeft},
    {u">>", 8, Operator::kShiftRight},  {u">>>", 8, Operator::kShiftRightUnsigned},
    {u"+", 9, Operator::kAdd},          {u"-", 9, Operator::kSubtract},
    {u"*", 10, Operator::kMultiply},    {u"/", 10, Operator::kDivide},
    {u"%", 10, Operator::kRemainder},   {u"**", 11, Operator::kPower},
};

NodePtr make(Kind kind) {
    return std::make_unique<Node>(kind);
}
NodePtr make(Kind kind, NodePtr first) {
    NodePtr node = make(kind);
    node->kids.push_back(std::move(first));
    return node;
}
NodePtr make(Kind kind, NodePtr first, NodePtr second) {
    NodePtr node = make(kind, std::move(first));
    node->kids.push_back(std::move(second));
    return node;
}

class Parser {
public:
    Parser(std::vector<Token> tokens, std::string& error, int depth)
        : tokens_(std::move(tokens)), error_(error), depth_(depth) {}

    NodePtr program() {
        NodePtr block = make(Kind::kBlock);
        if (is(now(), u"{")) { // what a formula begins with is a value
            block->kids.push_back(make(Kind::kExpression, expression()));
            end_statement();
        }
        while (ok() && now().type != Type::kEnd) {
            block->kids.push_back(statement());
        }
        return ok() ? std::move(block) : nullptr;
    }

    NodePtr whole_expression() {
        NodePtr node = expression();
        if (ok() && now().type != Type::kEnd) {
            fail();
        }
        return node;
    }

private:
    static constexpr int kDeepest = 64; // a Switch thread has a small stack

    std::vector<Token> tokens_;
    std::string& error_;
    std::size_t at_ = 0;
    int depth_;
    bool no_in_ = false; // in the head of a for

    bool ok() const { return error_.empty(); }
    const Token& now() const { return tokens_[at_]; }
    const Token& ahead(std::size_t count) const {
        return tokens_[std::min(at_ + count, tokens_.size() - 1u)];
    }
    void next() { at_ = std::min(at_ + 1u, tokens_.size() - 1u); }

    void fail(const char* what = nullptr) {
        if (ok()) {
            error_ = what != nullptr ? what
                : now().type == Type::kEnd ? "the end is missing"
                : "unexpected " + (now().text.empty() ? std::string("value") : to_utf8(now().text));
        }
    }
    static bool is(const Token& token, const char16_t* sign) {
        return token.type == Type::kSign && token.text == sign;
    }
    static bool is_word(const Token& token, const char16_t* word) {
        return token.type == Type::kName && token.text == word;
    }
    bool take(const char16_t* sign) {
        const bool here = is(now(), sign);
        if (here) {
            next();
        }
        return here;
    }
    bool take_word(const char16_t* word) {
        const bool here = is_word(now(), word);
        if (here) {
            next();
        }
        return here;
    }
    void want(const char16_t* sign) {
        if (!take(sign)) {
            fail();
        }
    }

    // --- Statements

    void end_statement() {
        if (!take(u";") && !is(now(), u"}") && now().type != Type::kEnd && !now().new_line) {
            fail();
        }
    }

    NodePtr block() {
        NodePtr node = make(Kind::kBlock);
        want(u"{");
        while (ok() && !take(u"}")) {
            node->kids.push_back(statement());
        }
        return node;
    }

    // var, let or const, without what ends it
    NodePtr declaration() {
        NodePtr node = make(Kind::kDeclare);
        node->block = now().text != u"var";
        next();
        do {
            NodePtr target = primary();
            if (take(u"=")) {
                target = make(Kind::kAssign, std::move(target), assignment());
            }
            node->kids.push_back(std::move(target));
        } while (ok() && take(u","));
        return node;
    }

    bool at_declaration() const {
        return is_word(now(), u"var") || is_word(now(), u"const")
            || (is_word(now(), u"let")
                && (ahead(1).type == Type::kName || is(ahead(1), u"[") || is(ahead(1), u"{")));
    }

    NodePtr statement() {
        if (++depth_ > kDeepest) {
            fail("nested too deeply");
        }
        NodePtr node = ok() ? statement_inside() : nullptr;
        --depth_;
        return node;
    }

    NodePtr statement_inside() {
        if (is(now(), u"{")) {
            return block();
        }
        if (take(u";")) {
            return make(Kind::kEmpty);
        }
        if (at_declaration()) {
            NodePtr node = declaration();
            end_statement();
            return node;
        }
        const bool star = is_word(now(), u"function") && is(ahead(1), u"*");
        if (is_word(now(), u"function") && ahead(star ? 2 : 1).type == Type::kName) {
            next();
            if (star) {
                next();
            }
            NodePtr name = make(Kind::kName);
            name->text = now().text;
            next();
            NodePtr node = make(Kind::kDeclare,
                                make(Kind::kAssign, std::move(name), function_rest()));
            node->kids[0]->kids[1]->generator = star;
            node->prefix = true; // before all other statements
            return node;
        }
        if (take_word(u"if")) {
            want(u"(");
            NodePtr node = make(Kind::kIf, expression());
            want(u")");
            node->kids.push_back(statement());
            node->kids.push_back(take_word(u"else") ? statement() : nullptr);
            return node;
        }
        if (take_word(u"for")) {
            return for_statement();
        }
        if (take_word(u"while")) {
            want(u"(");
            NodePtr condition = expression();
            want(u")");
            return make(Kind::kWhile, std::move(condition), statement());
        }
        if (take_word(u"switch")) {
            want(u"(");
            NodePtr node = make(Kind::kSwitch, expression());
            want(u")");
            want(u"{");
            while (ok() && !take(u"}")) {
                const bool otherwise = take_word(u"default");
                if (!otherwise && !take_word(u"case")) {
                    fail();
                    break;
                }
                NodePtr each = make(Kind::kCase, otherwise ? nullptr : expression());
                want(u":");
                while (ok() && !is(now(), u"}") && !is_word(now(), u"case")
                       && !is_word(now(), u"default")) {
                    each->kids.push_back(statement());
                }
                node->kids.push_back(std::move(each));
            }
            return node;
        }
        if (take_word(u"do")) {
            NodePtr body = statement();
            if (!take_word(u"while")) {
                fail();
            }
            want(u"(");
            NodePtr condition = expression();
            want(u")");
            (void)take(u";");
            return make(Kind::kDoWhile, std::move(body), std::move(condition));
        }
        if (take_word(u"return")) {
            NodePtr value;
            if (!is(now(), u";") && !is(now(), u"}") && now().type != Type::kEnd
                && !now().new_line) {
                value = expression();
            }
            end_statement();
            return make(Kind::kReturn, std::move(value));
        }
        if (is_word(now(), u"class") && ahead(1).type == Type::kName) {
            NodePtr name = make(Kind::kName);
            name->text = ahead(1).text;
            NodePtr node = make(Kind::kDeclare, make(Kind::kAssign, std::move(name), class_rest()));
            node->block = true;
            return node;
        }
        if (take_word(u"throw")) {
            NodePtr value = expression();
            end_statement();
            return make(Kind::kThrow, std::move(value));
        }
        if (take_word(u"try")) {
            NodePtr node = make(Kind::kTry, block());
            NodePtr target;
            NodePtr otherwise;
            if (take_word(u"catch")) {
                if (take(u"(")) {
                    target = primary();
                    want(u")");
                }
                otherwise = block();
            }
            node->kids.push_back(std::move(target));
            node->kids.push_back(std::move(otherwise));
            node->kids.push_back(take_word(u"finally") ? block() : nullptr);
            return node;
        }
        if (now().type == Type::kName && is(ahead(1), u":") && !is_word(now(), u"default")) {
            NodePtr label = make(Kind::kName);
            label->text = now().text;
            next();
            next();
            NodePtr loop = statement();
            if (loop != nullptr) {
                loop->text = label->text;
            }
            return loop;
        }
        if (take_word(u"break")) {
            NodePtr node = make(Kind::kBreak);
            if (now().type == Type::kName && !now().new_line) { // out of a loop with a name
                node->text = now().text;
                next();
            }
            end_statement();
            return node;
        }
        if (take_word(u"continue")) {
            NodePtr node = make(Kind::kContinue);
            if (now().type == Type::kName && !now().new_line) { // out of a loop with a name
                node->text = now().text;
                next();
            }
            end_statement();
            return node;
        }
        NodePtr node = make(Kind::kExpression, expression());
        end_statement();
        return node;
    }

    NodePtr for_statement() {
        want(u"(");
        NodePtr first;
        no_in_ = true;
        if (at_declaration()) {
            first = declaration();
        } else if (!is(now(), u";")) {
            first = make(Kind::kExpression, expression());
        }
        no_in_ = false;
        const bool of = take_word(u"of");
        if (of || take_word(u"in")) {
            NodePtr list = expression();
            want(u")");
            NodePtr node = make(of ? Kind::kForOf : Kind::kForIn, std::move(first), std::move(list));
            node->kids.push_back(statement());
            return node;
        }
        want(u";");
        NodePtr node = make(Kind::kFor, std::move(first));
        node->kids.push_back(is(now(), u";") ? nullptr : expression());
        want(u";");
        node->kids.push_back(is(now(), u")") ? nullptr : expression());
        want(u")");
        node->kids.push_back(statement());
        return node;
    }

    // --- Expressions

    NodePtr expression() {
        NodePtr node = assignment();
        while (ok() && take(u",")) {
            if (now().type == Type::kEnd) {
                break; // a comma too many at the end of a formula
            }
            if (node->kind != Kind::kComma) {
                node = make(Kind::kComma, std::move(node));
            }
            node->kids.push_back(assignment());
        }
        return node;
    }

    // Whether the ( here belongs to the parameters of an arrow function.
    bool at_arrow() const {
        int depth = 0;
        for (std::size_t i = at_; i < tokens_.size(); ++i) {
            const Token& token = tokens_[i];
            if (token.type != Type::kSign) {
                continue;
            }
            if (token.text == u"(" || token.text == u"[" || token.text == u"{") {
                ++depth;
            } else if (token.text == u")" || token.text == u"]" || token.text == u"}") {
                if (--depth == 0) {
                    return i + 1u < tokens_.size() && is(tokens_[i + 1u], u"=>");
                }
            }
        }
        return false;
    }

    void parameters(Node& function) {
        want(u"(");
        while (ok() && !take(u")")) {
            if (take(u"...")) {
                function.kids.push_back(make(Kind::kSpread, primary()));
            } else {
                NodePtr target = primary();
                if (take(u"=")) {
                    target = make(Kind::kAssign, std::move(target), assignment());
                }
                function.kids.push_back(std::move(target));
            }
            if (!is(now(), u")")) {
                want(u",");
            }
        }
    }

    // After the word function and its name
    NodePtr function_rest() {
        NodePtr node = make(Kind::kFunction);
        const bool no_in = std::exchange(no_in_, false);
        parameters(*node);
        node->kids.push_back(block());
        no_in_ = no_in;
        return node;
    }

    NodePtr arrow_function() {
        NodePtr node = make(Kind::kFunction);
        node->arrow = true;
        if (is(now(), u"(")) {
            parameters(*node);
        } else {
            node->kids.push_back(primary());
        }
        want(u"=>");
        if (is(now(), u"{")) {
            const bool no_in = std::exchange(no_in_, false);
            node->kids.push_back(block());
            no_in_ = no_in;
        } else {
            node->kids.push_back(make(Kind::kReturn, assignment()));
        }
        return node;
    }

    // From the word class on
    NodePtr class_rest() {
        next();
        if (now().type == Type::kName && !is_word(now(), u"extends")) {
            next();
        }
        NodePtr node = make(Kind::kClass, take_word(u"extends") ? postfix() : nullptr);
        node->kids.push_back(nullptr); // the constructor
        node->kids.push_back(nullptr); // the values
        NodePtr values = make(Kind::kBlock);
        want(u"{");
        while (ok() && !take(u"}")) {
            if (take(u";")) {
                continue;
            }
            const auto names_part = [&](const Token& token) {
                return is(token, u"(") || is(token, u"=") || is(token, u";") || is(token, u"}");
            };
            const bool fixed = is_word(now(), u"static") && !names_part(ahead(1));
            if (fixed) {
                next();
            }
            Operator kind = Operator::kNone;
            if ((is_word(now(), u"get") || is_word(now(), u"set")) && !names_part(ahead(1))) {
                kind = is_word(now(), u"get") ? Operator::kGet : Operator::kSet;
                next();
            }
            const bool named = now().type == Type::kName;
            const std::u16string word = now().text;
            NodePtr key = part_name();
            if (is(now(), u"(")) {
                NodePtr function = function_rest();
                if (named && word == u"constructor" && !fixed) {
                    node->kids[1] = std::move(function);
                    continue;
                }
                function->prefix = fixed;
                node->keys.push_back(std::move(key));
                node->kids.push_back(std::move(function));
                node->kinds.push_back(kind);
                continue;
            }
            NodePtr value = take(u"=") ? assignment() : make(Kind::kName);
            if (value->kind == Kind::kName && value->text.empty()) {
                value->text = u"undefined";
            }
            end_statement();
            if (fixed) {
                // A value of the class itself
                node->keys.push_back(std::move(key));
                node->kids.push_back(make(Kind::kSpread, std::move(value))); // marks a value
                node->kids.back()->prefix = true;
                node->kinds.push_back(Operator::kNone);
            } else {
                NodePtr place = make(Kind::kIndex, make(Kind::kThis), std::move(key));
                values->kids.push_back(make(
                    Kind::kExpression, make(Kind::kAssign, std::move(place), std::move(value))));
            }
        }
        if (!values->kids.empty()) {
            node->kids[2] = make(Kind::kFunction, std::move(values));
        }
        return node;
    }

    // The name of a part of an object or a class
    NodePtr part_name() {
        NodePtr key = make(Kind::kString);
        const Token token = now();
        if (take(u"[")) {
            key = assignment();
            want(u"]");
        } else if (token.type == Type::kNumber) {
            key->kind = Kind::kNumber;
            key->number = token.number;
            next();
        } else if (token.type == Type::kName || token.type == Type::kString) {
            key->text = token.text;
            next();
        } else {
            fail();
        }
        return key;
    }

    static bool can_be_target(const Node& node) {
        return node.kind == Kind::kName || node.kind == Kind::kMember || node.kind == Kind::kIndex
            || node.kind == Kind::kArray || node.kind == Kind::kObject;
    }

    NodePtr assignment() {
        if (++depth_ > kDeepest) {
            fail("nested too deeply");
        }
        NodePtr node = ok() ? assignment_inside() : make(Kind::kNumber);
        --depth_;
        return node;
    }

    NodePtr assignment_inside() {
        if (is_word(now(), u"yield") && !is(ahead(1), u"=")) {
            next();
            const bool nothing = now().type == Type::kEnd || now().new_line || is(now(), u")")
                || is(now(), u"]") || is(now(), u"}") || is(now(), u";") || is(now(), u",");
            const bool all = !nothing && take(u"*");
            NodePtr node = make(Kind::kYield, nothing ? nullptr : assignment());
            node->prefix = all;
            return node;
        }
        if ((now().type == Type::kName && is(ahead(1), u"=>")) || (is(now(), u"(") && at_arrow())) {
            return arrow_function();
        }
        NodePtr node = binary(1);
        if (take(u"?")) {
            node = make(Kind::kConditional, std::move(node));
            const bool no_in = std::exchange(no_in_, false);
            node->kids.push_back(assignment());
            no_in_ = no_in;
            want(u":");
            node->kids.push_back(assignment());
            return node;
        }
        if (now().type != Type::kSign || now().text.back() != u'=' || !ok()) {
            return node;
        }
        const std::u16string sign = now().text.substr(0, now().text.size() - 1u);
        Operator op = Operator::kNone;
        for (const BinaryOperator& known : kBinaryOperators) {
            if (sign == known.sign && known.level != 6 && known.level != 7) {
                op = known.op;
            }
        }
        if ((op == Operator::kNone && !sign.empty()) || !can_be_target(*node)) {
            fail();
            return node;
        }
        next();
        node = make(Kind::kAssign, std::move(node), assignment());
        node->op = op;
        return node;
    }

    const BinaryOperator* binary_operator() const {
        const Token& token = now();
        if (token.type != Type::kSign && !(is_word(token, u"in") && !no_in_)
            && !is_word(token, u"instanceof")) {
            return nullptr;
        }
        for (const BinaryOperator& known : kBinaryOperators) {
            if (token.text == known.sign) {
                return &known;
            }
        }
        return nullptr;
    }

    NodePtr binary(int level) {
        NodePtr left = unary();
        while (ok()) {
            const BinaryOperator* const found = binary_operator();
            if (found == nullptr || found->level < level) {
                break;
            }
            next();
            const bool to_the_right = found->op == Operator::kPower;
            NodePtr right = binary(found->level + (to_the_right ? 0 : 1));
            const Kind kind = found->op == Operator::kLogicalAnd ? Kind::kAnd
                : found->op == Operator::kLogicalOr ? Kind::kOr
                : found->op == Operator::kNullish ? Kind::kNullish : Kind::kBinary;
            left = make(kind, std::move(left), std::move(right));
            left->op = found->op;
        }
        return left;
    }

    NodePtr unary() {
        struct Sign {
            const char16_t* text;
            Operator op;
        };
        static constexpr Sign kSigns[] = {
            {u"-", Operator::kNegate},  {u"+", Operator::kPlus},      {u"!", Operator::kNot},
            {u"~", Operator::kInvert},  {u"typeof", Operator::kTypeOf}, {u"void", Operator::kVoid},
            {u"delete", Operator::kDelete},
        };
        // Without a call for each sign: there can be many in a row.
        std::vector<Operator> before;
        for (bool found = true; found && ok();) {
            found = false;
            for (const Sign& sign : kSigns) {
                if ((now().type == Type::kSign || now().type == Type::kName)
                    && now().text == sign.text) {
                    before.push_back(sign.op);
                    next();
                    found = true;
                    break;
                }
            }
        }
        NodePtr node;
        if (is(now(), u"++") || is(now(), u"--")) {
            const Operator op = now().text == u"++" ? Operator::kAdd : Operator::kSubtract;
            next();
            node = make(Kind::kUpdate, postfix());
            node->op = op;
            node->prefix = true;
        } else {
            node = postfix();
            if ((is(now(), u"++") || is(now(), u"--")) && !now().new_line) {
                node = make(Kind::kUpdate, std::move(node));
                node->op = now().text == u"++" ? Operator::kAdd : Operator::kSubtract;
                next();
            }
        }
        if (ok() && node->kind == Kind::kUpdate && !can_be_target(*node->kids[0])) {
            fail("nothing to count up");
        }
        for (; !before.empty(); before.pop_back()) {
            node = make(Kind::kUnary, std::move(node));
            node->op = before.back();
        }
        return node;
    }

    void arguments(Node& call) {
        while (ok() && !take(u")")) {
            call.kids.push_back(take(u"...") ? make(Kind::kSpread, assignment()) : assignment());
            if (!is(now(), u")")) {
                want(u",");
            }
        }
    }

    NodePtr postfix() {
        const bool no_in = std::exchange(no_in_, false);
        NodePtr node;
        if (take_word(u"new")) {
            node = primary();
            while (take(u".")) { // new a.b()
                node = make(Kind::kMember, std::move(node));
                node->text = now().text;
                next();
            }
            node = make(Kind::kNew, std::move(node));
            if (take(u"(")) {
                arguments(*node);
            }
        } else {
            no_in_ = no_in;
            node = primary();
            no_in_ = false;
        }
        while (ok()) {
            const bool optional = take(u"?.");
            if (take(u".") || (optional && now().type == Type::kName)) {
                node = make(Kind::kMember, std::move(node));
                node->text = now().text;
                node->optional = optional;
                if (now().type != Type::kName) {
                    fail();
                }
                next();
            } else if (take(u"[")) {
                node = make(Kind::kIndex, std::move(node), expression());
                node->optional = optional;
                want(u"]");
            } else if (take(u"(")) {
                node = make(Kind::kCall, std::move(node));
                node->optional = optional;
                arguments(*node);
            } else if (now().type == Type::kTemplate) { // f`text`
                node = make(Kind::kCall, std::move(node), primary());
            } else {
                break;
            }
        }
        no_in_ = no_in;
        return node;
    }

    NodePtr primary() {
        const Token& token = now();
        NodePtr node;
        switch (token.type) {
        case Type::kNumber:
            node = make(Kind::kNumber);
            node->number = token.number;
            next();
            return node;
        case Type::kString:
        case Type::kRegex:
            node = make(token.type == Type::kString ? Kind::kString : Kind::kRegex);
            node->text = token.text;
            next();
            return node;
        case Type::kTemplate:
            node = make(Kind::kTemplate);
            node->texts = token.texts;
            for (const std::u16string& code : token.codes) {
                std::vector<Token> tokens = Lexer(code, error_).all();
                if (!ok() || depth_ > kDeepest / 2) {
                    fail("nested too deeply");
                    break;
                }
                node->kids.push_back(Parser(std::move(tokens), error_, depth_ + 8).whole_expression());
            }
            next();
            return node;
        case Type::kName:
            if (take_word(u"function")) {
                const bool star = take(u"*");
                if (now().type == Type::kName) {
                    next(); // a name that only the function itself knows
                }
                node = function_rest();
                node->generator = star;
                return node;
            }
            if (take_word(u"this")) {
                return make(Kind::kThis);
            }
            if (is_word(token, u"class")) {
                return class_rest();
            }
            if (is_word(token, u"super")) {
                next();
                return make(Kind::kSuper);
            }
            if (is_word(token, u"try") || is_word(token, u"throw") || is_word(token, u"async")
                || is_word(token, u"switch")) {
                fail();
            }
            node = make(Kind::kName);
            node->text = token.text;
            next();
            return node;
        case Type::kSign: break;
        case Type::kEnd: fail(); return make(Kind::kNumber);
        }
        if (take(u"(")) {
            node = expression();
            want(u")");
            return node;
        }
        if (take(u"[")) {
            node = make(Kind::kArray);
            while (ok() && !take(u"]")) {
                if (take(u",")) {
                    node->kids.push_back(nullptr);
                    continue;
                }
                node->kids.push_back(take(u"...") ? make(Kind::kSpread, assignment())
                                                  : assignment());
                if (!is(now(), u"]")) {
                    want(u",");
                }
            }
            return node;
        }
        if (take(u"{")) {
            return object();
        }
        fail();
        return make(Kind::kNumber);
    }

    NodePtr object() {
        NodePtr node = make(Kind::kObject);
        while (ok() && !take(u"}")) {
            if (take(u"...")) {
                node->keys.push_back(nullptr);
                node->kids.push_back(assignment());
            } else {
                Operator kind = Operator::kNone;
                if ((is_word(now(), u"get") || is_word(now(), u"set"))
                    && (ahead(1).type == Type::kName || ahead(1).type == Type::kString
                        || is(ahead(1), u"["))) {
                    kind = is_word(now(), u"get") ? Operator::kGet : Operator::kSet;
                    next();
                }
                const Token token = now();
                NodePtr key = part_name();
                node->kinds.resize(node->keys.size(), Operator::kNone);
                node->kinds.push_back(kind);
                node->keys.push_back(std::move(key));
                if (take(u":")) {
                    node->kids.push_back(assignment());
                } else if (is(now(), u"(")) {
                    node->kids.push_back(function_rest());
                } else {
                    NodePtr name = make(Kind::kName);
                    name->text = token.text;
                    if (take(u"=")) { // only in patterns
                        name = make(Kind::kAssign, std::move(name), assignment());
                    }
                    node->kids.push_back(std::move(name));
                }
            }
            if (!is(now(), u"}")) {
                want(u",");
            }
        }
        return node;
    }
};

} // namespace

Node::Node(Kind what) : kind(what) {}

// Long chains such as a+b+c+... would otherwise need a call for each part.
Node::~Node() {
    std::vector<NodePtr> rest;
    const auto collect = [&rest](Node& node) {
        for (std::vector<NodePtr>* const list : {&node.kids, &node.keys}) {
            for (NodePtr& kid : *list) {
                if (kid != nullptr) {
                    rest.push_back(std::move(kid));
                }
            }
            list->clear();
        }
    };
    collect(*this);
    while (!rest.empty()) {
        const NodePtr node = std::move(rest.back());
        rest.pop_back();
        collect(*node);
    }
}

NodePtr parse(const std::u16string& text, std::string& error) {
    error.clear();
    std::vector<Token> tokens = Lexer(text, error).all();
    if (!error.empty()) {
        return nullptr;
    }
    return Parser(std::move(tokens), error, 0).program();
}

std::u16string from_utf8(const std::string& text) {
    std::u16string out;
    for (std::size_t i = 0; i < text.size();) {
        const auto byte = [&](std::size_t at) {
            return at < text.size() ? static_cast<unsigned char>(text[at]) : 0u;
        };
        const unsigned first = byte(i);
        const int more = first >= 0xF0u ? 3 : first >= 0xE0u ? 2 : first >= 0xC2u ? 1 : 0;
        unsigned code = more == 3 ? first & 7u : more == 2 ? first & 15u : more == 1 ? first & 31u
                                                                                    : first;
        bool good = true;
        for (int k = 1; k <= more; ++k) {
            good = good && (byte(i + static_cast<std::size_t>(k)) & 0xC0u) == 0x80u;
            code = code << 6u | (byte(i + static_cast<std::size_t>(k)) & 63u);
        }
        if (!good) { // from an old editor: each byte is a letter
            out += static_cast<char16_t>(first);
            ++i;
            continue;
        }
        i += static_cast<std::size_t>(more) + 1u;
        if (code >= 0x10000u) {
            code -= 0x10000u;
            out += static_cast<char16_t>(0xD800u + ((code >> 10u) & 0x3FFu));
            code = 0xDC00u + (code & 0x3FFu);
        }
        out += static_cast<char16_t>(code);
    }
    return out;
}

std::string to_utf8(const std::u16string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        unsigned code = text[i];
        if (code >= 0xD800u && code < 0xDC00u && i + 1u < text.size()) {
            code = 0x10000u + ((code & 0x3FFu) << 10u) + (text[++i] & 0x3FFu);
        }
        if (code < 0x80u) {
            out += static_cast<char>(code);
        } else if (code < 0x800u) {
            out += static_cast<char>(0xC0u | code >> 6u);
            out += static_cast<char>(0x80u | (code & 63u));
        } else if (code < 0x10000u) {
            out += static_cast<char>(0xE0u | code >> 12u);
            out += static_cast<char>(0x80u | (code >> 6u & 63u));
            out += static_cast<char>(0x80u | (code & 63u));
        } else {
            out += static_cast<char>(0xF0u | code >> 18u);
            out += static_cast<char>(0x80u | (code >> 12u & 63u));
            out += static_cast<char>(0x80u | (code >> 6u & 63u));
            out += static_cast<char>(0x80u | (code & 63u));
        }
    }
    return out;
}

double to_number(const std::u16string& text) {
    std::size_t from = 0;
    std::size_t to = text.size();
    while (from < to && is_space(text[from])) {
        ++from;
    }
    while (to > from && is_space(text[to - 1u])) {
        --to;
    }
    if (from == to) {
        return 0.0;
    }
    if (to - from == 1u && is_digit(text[from])) {
        return text[from] - u'0';
    }
    const double none = std::numeric_limits<double>::quiet_NaN();
    if (to - from > 2u && text[from] == u'0' && !is_digit(text[from + 1u])
        && text[from + 1u] != u'.' && (text[from + 1u] | 0x20) != u'e') {
        const char16_t mark = static_cast<char16_t>(text[from + 1u] | 0x20);
        const int base = mark == u'x' ? 16 : mark == u'b' ? 2 : mark == u'o' ? 8 : 0;
        double value = 0.0;
        for (std::size_t i = from + 2u; i < to; ++i) {
            const int digit = hex_digit(text[i]);
            if (digit < 0 || digit >= base) {
                return none;
            }
            value = value * base + digit;
        }
        return value;
    }
    std::string digits;
    for (std::size_t i = from; i < to; ++i) {
        const char16_t c = text[i];
        if (!is_digit(c) && c != u'.' && c != u'e' && c != u'E' && c != u'+' && c != u'-') {
            const std::u16string rest = text.substr(from, to - from);
            const double infinite = std::numeric_limits<double>::infinity();
            return rest == u"Infinity" || rest == u"+Infinity" ? infinite
                : rest == u"-Infinity" ? -infinite : none;
        }
        digits += static_cast<char>(c);
    }
    char* end = nullptr;
    const double value = std::strtod(digits.c_str(), &end);
    return end == digits.c_str() + digits.size() ? value : none;
}

} // namespace recca::formula
