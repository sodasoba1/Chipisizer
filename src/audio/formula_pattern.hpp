#ifndef RECCA_AUDIO_FORMULA_PATTERN_HPP
#define RECCA_AUDIO_FORMULA_PATTERN_HPP

#include <cstddef>
#include <string>
#include <vector>

// Patterns between slashes, such as /u(..)/g.
namespace recca::formula {

class TextPattern {
public:
    // As it is written, with both slashes gone but the last one: u(..)/g.  False if it has
    // something that this does not know.
    bool compile(const std::u16string& source);
    bool everywhere() const { return everywhere_; }

    // Start and end of the whole and of each group; npos where a group had no part in it.
    using Found = std::vector<std::size_t>;
    // The first place from start on.
    bool find(const std::u16string& text, std::size_t start, Found& found) const;

private:
    enum class Kind { kLetter, kAny, kSet, kSplit, kJump, kSave, kStart, kEnd, kEdge, kNoEdge,
                      kLook, kNotLook, kDone };
    struct Part {
        Kind kind;
        int a = 0; // letter, set, place to save, or where to go on first
        int b = 0; // where to go on otherwise
    };
    struct Set {
        std::vector<std::pair<char16_t, char16_t>> ranges;
        bool other = false; // all but these
        bool has(char16_t letter) const;
    };
    std::vector<Part> parts_;
    std::vector<Set> sets_;
    int groups_ = 1;
    bool everywhere_ = false;
    bool any_case_ = false;
    bool lines_ = false;
    std::u16string source_;
    std::size_t at_ = 0;
    int depth_ = 0;

    int add(Kind kind, int a = 0, int b = 0);
    bool choice();
    bool row();
    bool piece();
    bool atom();
    bool escape(Set& set);
    bool match(const std::u16string& text, std::size_t start, int part, Found& found) const;
};

} // namespace recca::formula

#endif // RECCA_AUDIO_FORMULA_PATTERN_HPP
