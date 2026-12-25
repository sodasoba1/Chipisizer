#include "app/beat_page.hpp"

#include "platform/jukebox_page.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace chipisizer {

using namespace recca;
using recca::platform::mix;
using recca::platform::with_opacity;

namespace {

enum Spot {
    kKind = 10, kSeed, kMake, kMutate, kUndo, kSave, kType,
    kMode = 20, kRate, kSound,
    kLesson = 30, kNextLesson, kCloseLessons, kOpenLessons,
    kLess = 40, kMore, kHalf, kTwice,
    kLayerSpot = 50,   // + layer
    kTokenSpot = 1000, // + token
};
constexpr int kMostTokens = 90000;
constexpr float kLine = 13.5f;
constexpr Color kWhite{255, 255, 255};
constexpr Color kBlack{0, 0, 0};

std::string four_digits(int number) {
    const std::string digits = std::to_string(number);
    return std::string(4u - std::min<std::size_t>(digits.size(), 4u), '0') + digits;
}

bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$'; }

} // namespace

int BeatPage::first_focus() const { return kMake; }

BeatFile BeatPage::now() const {
    const Bytebeat* const beat = player_.bytebeat();
    return beat == nullptr ? BeatFile{} : BeatFile{beat->code(), beat->settings()};
}

bool BeatPage::is_value(int id) const { return id == kKind || id == kSeed || (id >= kMode && id <= kSound) || id == kLesson || id >= kTokenSpot; }
bool BeatPage::taps_change(int id) const { return id < kTokenSpot && id != kSeed; }
bool BeatPage::grabs(int id) const { return is_value(id); }
float BeatPage::distance(int id) const { return id == kSeed ? 6.0f : id >= kTokenSpot ? 11.0f : 16.0f; }
float BeatPage::row_height(int id) const { return id == kCodeSpot ? kLine : 0.0f; }
void BeatPage::scroll(int, int rows) { first_line_ = std::clamp(first_line_ + rows, 0, std::max(line_count_ - lines_shown_, 0)); }

// Past the lines that are shown there can be others.
int BeatPage::edge(int id, int down) {
    const int number = id - kTokenSpot;
    if (number < 0 || number >= static_cast<int>(placed_.size())) {
        return -1;
    }
    const Placed& from = placed_[static_cast<std::size_t>(number)];
    int best = -1;
    int line = -1;
    for (int other = number + down; other >= 0 && other < static_cast<int>(placed_.size()); other += down) {
        const Placed& to = placed_[static_cast<std::size_t>(other)];
        if (to.line == from.line || (line >= 0 && to.line != line)) {
            if (line >= 0) {
                break;
            }
            continue;
        }
        line = to.line;
        if (best < 0 || std::fabs(to.x - from.x) < std::fabs(placed_[static_cast<std::size_t>(best)].x - from.x)) {
            best = other;
        }
    }
    if (best < 0) {
        return -1;
    }
    if (line < first_line_) {
        first_line_ = line;
    } else if (line >= first_line_ + lines_shown_) {
        first_line_ = line - lines_shown_ + 1;
    }
    return kTokenSpot + best;
}

void BeatPage::drag(std::int64_t finger, int id, Point) { // the cursor of a controller marks it
    token_ = finger < 0 && id >= kTokenSpot ? id - kTokenSpot : token_;
}

// token: the one that was turned, or -1 for any other change
bool BeatPage::apply(const std::string& code, int token) {
    const std::string before = now().code;
    if (code.empty() || code == before) {
        return false;
    }
    std::string error;
    if (!player_.change_formula(code, error)) {
        error_ = error;
        return false;
    }
    error_.clear();
    if (token < 0 || token != undo_token_) {
        constexpr std::size_t kMost = 60;
        if (undo_.size() >= kMost) {
            undo_.erase(undo_.begin());
        }
        undo_.push_back(before);
    }
    undo_token_ = token;
    return true;
}

void BeatPage::turn(int amount) {
    const BeatFile file = now();
    const std::vector<BeatToken> tokens = beat_tokens(file.code);
    if (token_ >= 0 && token_ < static_cast<int>(tokens.size())) {
        (void)apply(turn_token(file.code, tokens[static_cast<std::size_t>(token_)], amount), token_);
    }
}

void BeatPage::play_lesson(int number) {
    lesson_ = number;
    started_ = true;
    const BeatLesson& lesson = beat_lessons()[static_cast<std::size_t>(lesson_)];
    if (on_play) {
        on_play({lesson.code, {}}, std::string("LESSON: ") + lesson.name);
    }
}

void BeatPage::act(int id, Act act) {
    const BeatFile file = now();
    const bool plays = !file.code.empty();
    if (id >= kTokenSpot) {
        token_ = id - kTokenSpot;
        if (act != Act::kUse) {
            turn(act == Act::kThird ? 1 : -1);
        }
        return;
    }
    if (id >= kLayerSpot && id < kLayerSpot + static_cast<int>(BeatLayer::kCount)) {
        if (plays && !apply(add_layer(file, static_cast<BeatLayer>(id - kLayerSpot)), -1)) {
            session_.say("THIS DOES NOT FIT THE FORMULA");
        }
        return;
    }
    switch (id) {
    case kMake:
        seed_ = act == Act::kUse ? static_cast<int>((session_.chance() >> 7u) % static_cast<unsigned>(kBeatSeeds)) : seed_;
        if (on_make) {
            on_make(kind_, seed_);
        }
        break;
    case kSeed:
        if (session_.ask) {
            session_.ask(std::to_string(seed_), [this](const std::string& text) {
                int number = 0;
                for (const char c : text) { // a word makes a beat of its own, too
                    number = c >= '0' && c <= '9' ? number * 10 + c - '0' : number * 31 + static_cast<unsigned char>(c);
                    number %= kBeatSeeds;
                }
                seed_ = number;
                if (on_make) {
                    on_make(kind_, seed_);
                }
            });
        }
        break;
    case kMutate:
        if (plays && !apply(mutate_beat(file, session_.chance()), -1)) {
            session_.say("NOTHING IN HERE TO CHANGE");
        }
        break;
    case kUndo:
        if (!undo_.empty() && plays) {
            std::string error;
            (void)player_.change_formula(undo_.back(), error);
            undo_.pop_back();
            undo_token_ = -1;
            error_.clear();
        }
        break;
    case kSave:
        if (plays) {
            player_.save_formula();
            session_.say("SAVED IN MY BYTEBEATS: " + player_.list().current()->name);
        }
        break;
    case kType:
        if (on_type) {
            on_type();
        }
        break;
    case kNextLesson:
        if (!started_) {
            play_lesson(lesson_);
        } else if (lesson_ + 1 < static_cast<int>(beat_lessons().size())) {
            play_lesson(lesson_ + 1);
        } else { // that was the last one
            lessons_ = started_ = false;
            lesson_ = 0;
            focus_ = kOpenLessons;
        }
        break;
    case kCloseLessons:
        lessons_ = false;
        focus_ = kOpenLessons;
        break;
    case kOpenLessons:
        lessons_ = true;
        focus_ = kNextLesson;
        play_lesson(lesson_);
        break;
    case kLess: turn(-1); break;
    case kMore: turn(1); break;
    case kHalf:
    case kTwice: {
        const std::vector<BeatToken> tokens = beat_tokens(file.code);
        if (token_ >= 0 && token_ < static_cast<int>(tokens.size())) {
            (void)apply(scale_token(file.code, tokens[static_cast<std::size_t>(token_)], id == kTwice), token_);
        }
        break;
    }
    default: break;
    }
}

void BeatPage::change(int id, int amount) {
    const int one = amount > 0 ? 1 : -1;
    if (id >= kTokenSpot) {
        token_ = id - kTokenSpot;
        turn(amount);
        return;
    }
    BeatSettings settings = now().settings;
    const bool plays = player_.bytebeat() != nullptr;
    switch (id) {
    case kKind: {
        constexpr int kCount = static_cast<int>(BeatKind::kCount);
        kind_ = static_cast<BeatKind>((static_cast<int>(kind_) + one + kCount) % kCount);
        break;
    }
    case kSeed: seed_ = ((seed_ + amount) % kBeatSeeds + kBeatSeeds) % kBeatSeeds; break;
    case kLesson: {
        const int count = static_cast<int>(beat_lessons().size());
        play_lesson((lesson_ + one + count) % count);
        break;
    }
    case kSound:
        if (on_sound) {
            constexpr int kCount = static_cast<int>(BeatSound::kCount);
            on_sound((sound + one + kCount) % kCount);
        }
        break;
    case kMode:
    case kRate:
        if (!plays) {
            break;
        }
        if (id == kMode) {
            constexpr int kCount = static_cast<int>(BeatMode::kCount);
            settings.mode = static_cast<BeatMode>((static_cast<int>(settings.mode) + one + kCount) % kCount);
        } else {
            const auto next = one > 0 ? std::upper_bound(std::begin(kBeatRates), std::end(kBeatRates), settings.rate)
                                      : std::lower_bound(std::begin(kBeatRates), std::end(kBeatRates), settings.rate);
            if (one > 0 ? next == std::end(kBeatRates) : next == std::begin(kBeatRates)) {
                break;
            }
            settings.rate = one > 0 ? *next : *std::prev(next);
        }
        player_.choose_beat_settings(settings);
        if (on_chosen) {
            on_chosen();
        }
        break;
    default: break;
    }
}

std::string BeatPage::help(int id) const {
    const int number = id - kTokenSpot;
    if (number >= 0 && number < static_cast<int>(tokens_.size())) {
        return about_token(parsed_, tokens_[static_cast<std::size_t>(number)]);
    }
    if (id >= kLayerSpot && id < kLayerSpot + static_cast<int>(BeatLayer::kCount)) {
        return "ADDS IT TO THE FORMULA. UNDO TAKES IT BACK";
    }
    switch (id) {
    case kKind: return beat_kind_about(kind_);
    case kSeed: return "THE SAME NUMBER ALWAYS MAKES THE SAME BEAT. A: TYPE ONE";
    case kMake: return "A: A NEW BEAT BY CHANCE   X: THE ONE WITH THIS SEED";
    case kMutate: return "ONE OR TWO NUMBERS OR SIGNS CHANGE";
    case kSave: return "AS A FILE IN MY BYTEBEATS IN THE MUSIC FOLDER";
    case kType: return "WRITE THE FORMULA YOURSELF, OR PASTE A LINK";
    case kMode: return "WHAT ITS VALUES MEAN: 0..255, -128..127, -1..1 AND SOME MORE";
    case kRate: return "HOW MANY VALUES IN A SECOND: HIGHER AND FASTER";
    case kSound: return "CLEAN: NO FALSE TONES. RAW: AS IN A BROWSER. SOFT: AS FROM A SMALL SPEAKER";
    case kLesson: return "THE ONE BEFORE OR AFTER. IT PLAYS AT ONCE";
    case kNextLesson: return "THE NEXT ONE. IT PLAYS AT ONCE, AND YOU CAN TURN ITS NUMBERS";
    case kCloseLessons: return "MORE ROOM FOR THE FORMULA";
    case kOpenLessons: return "HOW BYTEBEATS WORK, IN SMALL STEPS";
    case kLess: case kMore: return "THE MARKED NUMBER OR SIGN. A FINGER ON IT CAN ALSO PULL IT";
    case kHalf: case kTwice: return "HALF OR TWICE AS MUCH. A HEX PATTERN MOVES BY ONE STEP";
    default: return "";
    }
}

void BeatPage::draw_code(Ui& ui, const Area& area, const std::string& code) {
    ui.canvas.box(area, 5.0f, with_opacity(kBlack, 0.42f));
    if (parsed_ != code) {
        parsed_ = code;
        tokens_ = beat_tokens(code);
        if (static_cast<int>(tokens_.size()) > kMostTokens) {
            tokens_.resize(static_cast<std::size_t>(kMostTokens));
        }
    }
    if (token_ < 0) { // of a new piece the first number
        const auto first = std::find_if(tokens_.begin(), tokens_.end(), [](const BeatToken& each) { return each.number; });
        token_ = first == tokens_.end() ? 0 : static_cast<int>(first - tokens_.begin());
    }
    token_ = std::clamp(token_, 0, std::max(static_cast<int>(tokens_.size()) - 1, 0));
    if (code.empty()) {
        (void)ui.paragraph({area.x + 14.0f, area.y + 12.0f, area.width - 28.0f, area.height}, Font::kBody, 18.0f,
                           "A BYTEBEAT IS MUSIC FROM ONE FORMULA. T COUNTS UP, AND EACH RESULT IS A SAMPLE.\n\n"
                           "NEW BEAT MAKES ONE BY CHANCE, THE LESSONS AT THE RIGHT SHOW HOW THEY WORK, AND ALL BYTEBEATS OF THE PLAYER CAN BE CHANGED HERE.",
                           ui.theme.dim);
        return;
    }
    // Where each part is.  A line ends at the edge or where the code has an end.
    const float letter = ui.canvas.text_width(Font::kOverlaySmall, "0");
    const float left = area.x + 8.0f;
    const auto across = static_cast<int>((area.width - 20.0f) / letter);
    lines_shown_ = std::max(static_cast<int>((area.height - 6.0f) / kLine), 1);
    placed_.assign(tokens_.size(), {});
    int line = 0;
    int column = 0;
    std::size_t token = 0;
    const int marked = token_;
    const auto middle_of = [&](int which) { return area.y + 4.0f + (static_cast<float>(which - first_line_) + 0.5f) * kLine; };
    ui.canvas.spot(area, kCodeSpot);
    std::vector<int> visible;
    for (std::size_t i = 0; i < code.size();) {
        const char c = code[i];
        if (c == '\n') {
            ++line;
            column = 0;
            ++i;
            continue;
        }
        const bool turns = token < tokens_.size() && tokens_[token].at == i;
        std::size_t length = 1;
        if (turns) {
            length = tokens_[token].length;
        } else if (is_letter(c)) {
            while (i + length < code.size() && (is_letter(code[i + length]) || (code[i + length] >= '0' && code[i + length] <= '9'))
                   && static_cast<int>(length) < across) {
                ++length;
            }
        } else {
            while (i + length < code.size() && (static_cast<unsigned char>(code[i + length]) & 0xC0u) == 0x80u) {
                ++length;
            }
        }
        const int wide = turns || is_letter(c) ? static_cast<int>(length) : 1;
        if (column > 0 && column + wide > across) {
            ++line;
            column = 0;
        }
        const float x = left + static_cast<float>(column) * letter;
        const bool shown = line >= first_line_ && line < first_line_ + lines_shown_;
        if (turns) {
            placed_[token] = {line, x, static_cast<float>(wide) * letter};
            if (shown) {
                visible.push_back(static_cast<int>(token));
            }
            ++token;
        } else if (shown && c != ' ' && c != '\t' && c != '\r') {
            const std::string word = code.substr(i, length);
            (void)ui.canvas.text(x, middle_of(line), Font::kOverlaySmall, word,
                                 word == "t" ? ui.theme.second : is_letter(c) ? ui.theme.text : ui.theme.dim);
        }
        column += c == '\t' ? 2 : wide;
        i += length;
    }
    line_count_ = line + 1;
    first_line_ = std::clamp(first_line_, 0, std::max(line_count_ - lines_shown_, 0));
    for (const int number : visible) {
        const BeatToken& what = tokens_[static_cast<std::size_t>(number)];
        const Placed& at = placed_[static_cast<std::size_t>(number)];
        const Color color = what.number ? mix(ui.theme.main, kWhite, 0.35f) : mix(ui.theme.second, kWhite, 0.15f);
        const Area place{at.x - 1.0f, middle_of(at.line) - kLine / 2.0f + 0.5f, at.width + 2.0f, kLine - 1.0f};
        ui.canvas.box(place, 2.5f, with_opacity(color, number == marked ? 0.9f : 0.22f));
        (void)ui.canvas.text(at.x, middle_of(at.line), Font::kOverlaySmall, code.substr(what.at, what.length), number == marked ? kBlack : color);
        ui.place(place, kTokenSpot + number, 2.5f);
    }
    if (line_count_ > lines_shown_) {
        const float part = std::max(area.height * static_cast<float>(lines_shown_) / static_cast<float>(line_count_), 10.0f);
        const float at = static_cast<float>(first_line_) / static_cast<float>(line_count_ - lines_shown_);
        ui.canvas.box({area.x + area.width - 5.0f, area.y + at * (area.height - part), 3.0f, part}, 1.5f, ui.theme.second);
    }
}

void BeatPage::draw(Ui& ui, const Area& area) {
    const Bytebeat* const beat = player_.bytebeat();
    if (starts_ != player_.list().starts()) { // another piece
        starts_ = player_.list().starts();
        undo_.clear();
        undo_token_ = -1;
        error_.clear();
        first_line_ = 0;
        token_ = beat == nullptr ? 0 : -1;
    }
    constexpr float kBar = 21.0f;
    float x = area.x;
    float y = area.y;
    const auto next = [&](float width) {
        const Area place{x, y, width, kBar};
        x += width + 4.0f;
        return place;
    };
    const float unit = (area.width - 6.0f * 4.0f) / 62.0f;
    ui.value(next(16.0f * unit), kKind, "KIND", beat_kind_name(kind_));
    ui.value(next(9.0f * unit), kSeed, "SEED", four_digits(seed_));
    ui.button(next(10.0f * unit), kMake, "NEW BEAT", true, ui.theme.main);
    ui.button(next(8.0f * unit), kMutate, "MUTATE", beat != nullptr);
    ui.button(next(6.0f * unit), kUndo, "UNDO", false);
    ui.button(next(6.0f * unit), kSave, "SAVE", false);
    ui.button(next(7.0f * unit), kType, "TYPE IT", false);
    x = area.x;
    y += kBar + 4.0f;
    ui.value(next(12.0f * unit), kMode, "MODE", beat == nullptr ? "-" : beat_mode_name(beat->settings().mode));
    ui.value(next(9.0f * unit), kRate, "HZ", beat == nullptr ? "-" : std::to_string(beat->settings().rate));
    ui.value(next(9.0f * unit), kSound, "SOUND", beat_sound_name(static_cast<BeatSound>(sound)));
    const float layers = area.x + area.width - x + 4.0f;
    for (int layer = 0; layer < static_cast<int>(BeatLayer::kCount); ++layer) {
        ui.button(next(layers / static_cast<float>(BeatLayer::kCount) - 4.0f), kLayerSpot + layer,
                  beat_layer_name(static_cast<BeatLayer>(layer)), false);
    }

    const float kLessons = lessons_ ? 176.0f : -6.0f;
    constexpr float kPictures = 52.0f;
    y += kBar + 5.0f;
    const float bottom = area.y + area.height - kPictures - 6.0f;
    const float code_width = area.width - kLessons - 6.0f;
    const Area code{area.x, y, code_width, bottom - y - kBar - 4.0f};
    draw_code(ui, code, beat == nullptr ? std::string() : beat->code());

    // The marked number
    const float knobs = bottom - kBar;
    x = area.x;
    y = knobs;
    const bool some = beat != nullptr && token_ < static_cast<int>(tokens_.size());
    const BeatToken marked = some ? tokens_[static_cast<std::size_t>(token_)] : BeatToken{0u, 0u, true};
    ui.button(next(44.0f), kLess, "-", false);
    ui.canvas.box({x, y, 84.0f, kBar}, 4.0f, with_opacity(kBlack, 0.4f));
    ui.label(next(84.0f), Font::kBody, some ? parsed_.substr(marked.at, marked.length) : "", ui.theme.second);
    ui.button(next(44.0f), kMore, "+", false);
    ui.button(next(38.0f), kHalf, marked.number ? "/2" : "<", false);
    ui.button(next(38.0f), kTwice, marked.number ? "x2" : ">", false);
    const std::string about = !error_.empty() ? error_ : beat != nullptr && !beat->error().empty() ? beat->error() : "";
    (void)ui.canvas.text(x + 6.0f, y + kBar / 2.0f, Font::kSmall, ui.canvas.fit(Font::kSmall, about, area.x + code_width - x - (lessons_ ? 6.0f : 96.0f), false), {255, 120, 100});

    // The lesson
    if (!lessons_) {
        ui.button({area.x + area.width - 84.0f, knobs, 84.0f, kBar}, kOpenLessons, "LESSONS", true);
    } else {
        const Area sheet{area.x + code_width + 6.0f, code.y, kLessons, bottom - code.y};
        const BeatLesson& lesson = beat_lessons()[static_cast<std::size_t>(lesson_)];
        const bool last = lesson_ + 1 == static_cast<int>(beat_lessons().size());
        ui.canvas.box(sheet, 6.0f, {with_opacity(ui.theme.second, 0.22f), with_opacity(ui.theme.second, 0.06f), true});
        ui.value({sheet.x + 5.0f, sheet.y + 5.0f, sheet.width - 38.0f, kBar}, kLesson, "LESSON", std::to_string(lesson_ + 1) + " OF " + std::to_string(beat_lessons().size()));
        ui.button({sheet.x + sheet.width - 29.0f, sheet.y + 5.0f, 24.0f, kBar}, kCloseLessons, "X", false);
        (void)ui.canvas.text(sheet.x + 9.0f, sheet.y + 38.0f, Font::kBody, lesson.name, kWhite);
        (void)ui.paragraph({sheet.x + 9.0f, sheet.y + 48.0f, sheet.width - 18.0f, sheet.height - 48.0f - kBar - 8.0f}, Font::kSmall, 12.5f, lesson.about, ui.theme.text);
        ui.button({sheet.x + 5.0f, sheet.y + sheet.height - kBar - 5.0f, sheet.width - 10.0f, kBar}, kNextLesson, !started_ ? "START" : last ? "DONE" : "NEXT LESSON", true);
    }

    // What it looks like: the wave, and columns of 256 values
    const float half = (area.width - 6.0f) / 2.0f;
    for (const bool wave : {true, false}) {
        const Area picture{area.x + (wave ? 0.0f : half + 6.0f), area.y + area.height - kPictures, half, kPictures};
        ui.canvas.box(picture, 4.0f, with_opacity(kBlack, 0.42f));
        const Area inside{picture.x + 4.0f, picture.y + 3.0f, picture.width - 8.0f, picture.height - 6.0f};
        if (beat != nullptr && wave) {
            recca::platform::draw_beat_wave(ui.canvas, ui.theme, *beat, inside);
        } else if (beat != nullptr) {
            recca::platform::draw_beat_diagram(ui.canvas, ui.theme, *beat, inside);
        }
    }
}

} // namespace chipisizer
