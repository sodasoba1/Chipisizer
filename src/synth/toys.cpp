#include "synth/toys.hpp"

#include <algorithm>
#include <cmath>

namespace chipisizer::synth {

// --- The arpeggiator -----------------------------------------------------------------

const char* Arpeggiator::mode_name(Mode mode) {
    constexpr const char* kNames[] = {"OFF", "UP", "DOWN", "UP + DOWN", "RANDOM", "AS PLAYED", "CHORD"};
    return kNames[static_cast<std::size_t>(mode)];
}

namespace {
constexpr int kRateTicks[Arpeggiator::kRates] = {24, 12, 8, 6, 4, 3};
} // namespace

const char* Arpeggiator::rate_name(int rate) {
    constexpr const char* kNames[kRates] = {"1/4", "1/8", "1/8 T", "1/16", "1/16 T", "1/32"};
    return kNames[std::clamp(rate, 0, kRates - 1)];
}

void Arpeggiator::down(int note, bool accent) {
    // The first key after all were up begins a new chord.
    if (std::none_of(keys_.begin(), keys_.end(), [](const Key& key) { return key.held; })) {
        keys_.clear();
        at_ = 0;
    }
    keys_.erase(std::remove_if(keys_.begin(), keys_.end(), [note](const Key& key) { return key.note == note; }), keys_.end());
    keys_.push_back({note, accent, true});
}

void Arpeggiator::up(int note) {
    for (Key& key : keys_) {
        key.held = key.held && key.note != note;
    }
    if (!latch) {
        keys_.erase(std::remove_if(keys_.begin(), keys_.end(), [](const Key& key) { return !key.held; }), keys_.end());
    }
}

void Arpeggiator::clear() {
    keys_.clear();
    at_ = 0;
}

void Arpeggiator::tick(int step, int tick, const std::function<void(int, bool, float)>& play) {
    const int each = kRateTicks[std::clamp(rate, 0, kRates - 1)];
    if (!on() || keys_.empty() || (step * kTicks + tick) % each != 0) {
        return;
    }
    const float length = static_cast<float>(each) / kTicks * static_cast<float>(gate) / 100.0f;
    std::vector<Key> all;
    std::vector<Key> keys = keys_;
    if (mode != Mode::kAsPlayed) {
        std::sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) { return a.note < b.note; });
    }
    for (int octave = 0; octave < octaves; ++octave) {
        for (const Key& key : keys) {
            all.push_back({key.note + 12 * octave, key.accent, true});
        }
    }
    const std::size_t count = all.size();
    if (mode == Mode::kChord) {
        const std::size_t octave = at_++ % static_cast<std::size_t>(std::max(octaves, 1));
        for (std::size_t i = 0; i < keys.size(); ++i) {
            const Key& key = all[octave * keys.size() + i];
            play(key.note, key.accent, length);
        }
        return;
    }
    std::size_t place = at_++ % count;
    if (mode == Mode::kDown) {
        place = count - 1u - place;
    } else if (mode == Mode::kUpDown && count > 1u) {
        const std::size_t round = 2u * count - 2u;
        place = (at_ - 1u) % round;
        place = place < count ? place : round - place;
    } else if (mode == Mode::kRandom) {
        place = std::min(static_cast<std::size_t>((0.5f + 0.5f * dice_.next()) * static_cast<float>(count)), count - 1u);
    }
    play(all[place].note, all[place].accent, length);
}

// --- Toys --------------------------------------------------------------------------------

const char* toy_name(Toy toy) {
    constexpr const char* kNames[] = {"HARP", "GRID OF LIFE", "BOUNCE", "ORBITS", "EUCLID", "SHAPES"};
    return kNames[static_cast<std::size_t>(toy)];
}

const char* toy_about(Toy toy) {
    constexpr const char* kTexts[] = {
        "CHOOSE A CHORD, THEN STROKE THE STRINGS", "DRAW CELLS. WITH LIFE THEY BREED AND DIE",
        "EVERY WALL IS A NOTE. TILT THE CONSOLE TO ROLL THEM", "EACH PLANET SOUNDS WHEN IT PASSES THE TOP",
        "HITS AS EVEN AS THEY CAN BE, IN RINGS THAT DRIFT",
        "EACH DRUM IS A SHAPE ON A DIAL OF TWO BARS"};
    return kTexts[static_cast<std::size_t>(toy)];
}

bool Toys::any() const {
    return std::any_of(runs.begin(), runs.end(), [](bool each) { return each; });
}

void Toys::next_generation() {
    const auto before = cells;
    int alive = 0;
    for (int x = 0; x < kColumns; ++x) {
        for (int y = 0; y < kRows; ++y) {
            int near = 0;
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dy = -1; dy <= 1; ++dy) {
                    near += (dx != 0 || dy != 0)
                        && before[static_cast<std::size_t>((x + dx + kColumns) % kColumns)]
                                 [static_cast<std::size_t>((y + dy + kRows) % kRows)] ? 1 : 0;
                }
            }
            const bool was = before[static_cast<std::size_t>(x)][static_cast<std::size_t>(y)];
            const bool now = near == 3 || (was && near == 2);
            cells[static_cast<std::size_t>(x)][static_cast<std::size_t>(y)] = now;
            alive += now ? 1 : 0;
        }
    }
    if (alive == 0 || cells == before) { // nothing moves any more
        scatter(static_cast<std::uint32_t>(steps_) + 77u);
    }
}

void Toys::scatter(std::uint32_t seed) {
    Noise noise{seed * 2654435761u | 1u};
    for (int i = 0; i < 8; ++i) {
        (void)noise.next();
    }
    for (auto& column : cells) {
        for (bool& cell : column) {
            cell = noise.next() > 0.62f;
        }
    }
}

void Toys::throw_ball(float x, float y, std::uint32_t seed) {
    constexpr std::size_t kMost = 12;
    if (balls.size() >= kMost) {
        balls.erase(balls.begin());
    }
    Noise noise{seed * 2654435761u | 1u};
    (void)noise.next();
    const float turn = 0.5f + 0.5f * noise.next();
    const float speed = 0.09f + 0.05f * noise.next();
    balls.push_back({x, y, speed * sine(turn), speed * sine(turn + 0.25f), 0.0f});
}

bool Toys::euclid(const Ring& ring, long step) {
    const long at = ((step + ring.turned) % ring.steps + ring.steps) % ring.steps;
    return ring.hits > 0 && at * ring.hits % ring.steps < ring.hits;
}

namespace {

struct Beat {
    const char* name;
    std::array<int, Toys::kLanes> drums;
    std::array<const char*, Toys::kLanes> steps; // X is an accent
};
constexpr Beat kBeatList[Toys::kBeats] = {
    {"BIG BEAT", {0, 1, 8, 9},
     {"X-----x---x-----X--x--x---x-----", "----X-------X--x----X-------X-x-", "--x---x---x---x---x---x---x---x-",
      "X-------------------------------"}},
    {"HOUSE", {0, 6, 8, 7},
     {"X---X---X---X---X---X---X---X---", "----X-------X-------X-------X--x", "--X---X---X---X---X---X---X---X-",
      "x--x---x--x----xx--x---x--x--x--"}},
    {"ELECTRO", {0, 1, 7, 5},
     {"X-----x---x-----X--x------x-x---", "----X-------X-------X-------X---", "x-x-x-xxx-x-x-x-x-x-x-xxx-x-xxx-",
      "---x-----x----x----x-----x------"}},
    {"JUNGLE", {0, 1, 7, 10},
     {"X-x-------xx----X-x-------x-----", "----X--x-x--X--x----X--x-x----X-", "x-x-x-x-x-x-x-x-x-x-x-x-x-x-x-x-",
      "X-------x-------X-------x-----x-"}},
    {"HALF TIME", {0, 1, 7, 8},
     {"X--------x------X--x------x-----", "--------X---------------X-------", "x-x-x-x-x-xxx-x-x-x-x-x-x-x-xxxx",
      "--------------x---------------x-"}},
    {"POLYGONS", {0, 1, 7, 5}, // even shapes: a square, a triangle, five and seven corners
     {"X-------X-------X-------X-------", "x----------x---------x----------", "x-----x------x-----x------x-----",
      "x----x----x---x----x----x---x---"}},
};

} // namespace

const char* Toys::beat_name(int beat) { return kBeatList[std::clamp(beat, 0, kBeats - 1)].name; }

void Toys::use_beat(int beat) {
    beat_ = std::clamp(beat, 0, kBeats - 1);
    const Beat& from = kBeatList[beat_];
    for (std::size_t number = 0; number < lanes.size(); ++number) {
        Lane lane{from.drums[number], 0u, 0u, true};
        for (int step = 0; step < kDial; ++step) {
            const char what = from.steps[number][step];
            lane.hits |= what != '-' ? 1u << step : 0u;
            lane.accents |= what == 'X' ? 1u << step : 0u;
        }
        lanes[number] = lane;
    }
}

void Toys::mix_beat(std::uint32_t seed) {
    Noise noise{seed * 2654435761u | 1u};
    for (int i = 0; i < 8; ++i) {
        (void)noise.next();
    }
    // From the first lane on: kicks like the beat, snares two and four, the others what is between
    constexpr float kChance[kLanes][4] = {{0.75f, 0.06f, 0.3f, 0.12f}, {0.1f, 0.08f, 0.06f, 0.12f},
                                          {0.5f, 0.15f, 0.8f, 0.15f}, {0.05f, 0.12f, 0.1f, 0.18f}};
    for (std::size_t number = 0; number < lanes.size(); ++number) {
        Lane& lane = lanes[number];
        lane.hits = lane.accents = 0u;
        for (int step = 0; step < kDial; ++step) {
            const bool must = (number == 0 && step == 0) || (number == 1 && step % 8 == 4);
            if (must || 0.5f + 0.5f * noise.next() < kChance[number][step % 4]) {
                lane.hits |= 1u << step;
                lane.accents |= must ? 1u << step : 0u;
            }
        }
    }
}

void Toys::turn(Lane& lane) {
    lane.hits = lane.hits << 1u | lane.hits >> 31u;
    lane.accents = lane.accents << 1u | lane.accents >> 31u;
}

void Toys::tick(int step, int tick) {
    const auto on = [&](Toy toy) { return runs[static_cast<std::size_t>(toy)]; };
    if (tick == 0) {
        ++steps_;
        column_ = step;
        if (step == 0 && on(Toy::kGrid) && life > 0 && ++bars_ >= life) {
            bars_ = 0;
            next_generation();
        }
        for (int row = 0; on(Toy::kGrid) && row < kRows; ++row) {
            if (cells[static_cast<std::size_t>(step)][static_cast<std::size_t>(row)] && play) {
                play(row, step % 4 == 0, 0.9f);
            }
        }
        for (const Ring& ring : rings) {
            if (on(Toy::kEuclid) && euclid(ring, steps_) && hit) {
                hit(ring.drum, steps_ % 4 == 0);
            }
        }
    }
    constexpr float kPart = 1.0f / kTicks;
    if (!on(Toy::kShapes)) {
        dial_step_ = -1; // the next time from the first bar on
        dial_ = -1.0f;
    } else {
        for (Lane& lane : lanes) {
            lane.light *= 0.9f;
        }
        if (tick == 0) {
            // The other bar begins when the steps of the studio start again
            const int bar = dial_step_ < 0 ? 0 : step <= dial_step_ % kSteps ? 1 - dial_step_ / kSteps : dial_step_ / kSteps;
            dial_step_ = bar * kSteps + step;
            const std::uint32_t bit = 1u << dial_step_;
            for (Lane& lane : lanes) {
                if (lane.on && (lane.hits & bit) != 0u && hit) {
                    lane.light = 1.0f;
                    lane.lit = dial_step_;
                    hit(lane.drum, (lane.accents & bit) != 0u);
                }
            }
        }
        dial_ = dial_step_ < 0 ? -1.0f : static_cast<float>(dial_step_) + static_cast<float>(tick) * kPart;
    }
    if (on(Toy::kOrbits)) {
        for (Planet& planet : planets) {
            planet.light *= 0.93f;
            if (!planet.on) {
                continue;
            }
            // Counted in ticks, so that they never drift from the beat
            const long round = static_cast<long>(planet.steps) * kTicks;
            const long now = (steps_ * kTicks + tick) % round;
            planet.at = static_cast<float>(now) / static_cast<float>(round);
            if (now == 0 && play) {
                planet.light = 1.0f;
                play(planet.degree, planet.steps % 4 == 0, 1.5f);
            }
        }
    }
    if (on(Toy::kBounce)) {
        for (Ball& ball : balls) {
            ball.light *= 0.9f;
            ball.vy += kPart * (0.002f * static_cast<float>(gravity) + 0.02f * tilt_y);
            ball.vx += kPart * 0.02f * tilt_x;
            ball.vx = std::clamp(ball.vx, -0.25f, 0.25f);
            ball.vy = std::clamp(ball.vy, -0.25f, 0.25f);
            ball.x += ball.vx * kPart;
            ball.y += ball.vy * kPart;
            int note = -1;
            // Left and right walls are low and high; the others go along the scale.
            if (ball.x < 0.0f || ball.x > 1.0f) {
                note = (ball.x < 0.0f ? 0 : 7) + static_cast<int>((1.0f - std::clamp(ball.y, 0.0f, 0.999f)) * 5.0f);
                ball.x = std::clamp(ball.x, 0.0f, 1.0f);
                ball.vx = -ball.vx;
            }
            if (ball.y < 0.0f || ball.y > 1.0f) {
                note = (ball.y < 0.0f ? 7 : 0) + static_cast<int>(std::clamp(ball.x, 0.0f, 0.999f) * 7.0f);
                ball.y = std::clamp(ball.y, 0.0f, 1.0f);
                ball.vy = -ball.vy;
            }
            if (note >= 0 && std::hypot(ball.vx, ball.vy) > 0.004f && play) {
                ball.light = 1.0f;
                play(note, std::hypot(ball.vx, ball.vy) > 0.15f, 1.0f);
            }
        }
    }
}

} // namespace chipisizer::synth
