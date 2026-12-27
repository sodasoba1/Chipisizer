#include "synth/studio.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace chipisizer::synth {

Studio::Studio() : delay_(2u * kDelayFrames, 0.0f) {
    prepare_machines();
}

Studio::Room::Room() {
    constexpr std::size_t kLengths[8] = {1123, 1291, 1481, 1657, 1873, 2069, 2293, 2503};
    for (std::size_t i = 0; i < lines.size(); ++i) {
        lines[i].assign(kLengths[i], 0.0f);
    }
}

void Studio::Room::next(float in, float& left, float& right) {
    in = first.next(in);
    float values[8];
    float sum = 0.0f;
    for (std::size_t i = 0; i < 8u; ++i) {
        dull[i] += 0.42f * (lines[i][at[i]] - dull[i]);
        values[i] = dull[i];
        sum += values[i];
    }
    left = right = 0.0f;
    for (std::size_t i = 0; i < 8u; ++i) {
        lines[i][at[i]] = 0.86f * (values[i] - 0.25f * sum) + (i % 2u == 0u ? in : -in);
        at[i] = (at[i] + 1u) % lines[i].size();
        (i % 2u == 0u ? left : right) += 0.5f * values[i];
    }
}

void Studio::set_song(Song song) {
    song_ = std::move(song);
    pattern_ = song_.order.empty() ? 0 : song_.order.front();
    place_ = 0;
    next_ = -1;
    for (Lane& lane : lanes_) {
        lane.machine = Machine::kCount; // makes new voices
    }
}

void Studio::play_pattern(int pattern) {
    pattern_ = std::clamp(pattern, 0, kPatterns - 1);
    next_ = -1;
    step_ = -1;
    until_step_ = 0.0;
    count_ = -1;
    in_song_ = over_ = false;
    moves_at_ = playing_ ? moves_at_ : 0.0;
    playing_ = true;
}

void Studio::play_song(int place) {
    place_ = std::clamp(place, 0, static_cast<int>(song_.order.size()) - 1);
    play_pattern(song_.order[static_cast<std::size_t>(place_)]);
    in_song_ = true;
}

void Studio::stop() {
    playing_ = false;
    step_ = -1;
    for (Lane& lane : lanes_) {
        if (lane.voice != nullptr && !lane.held) {
            lane.voice->release();
        }
        lane.glides = false;
        lane.until_release = -1;
        lane.now = {};
        lane.waits = false;
        lane.slid = 0.0f;
        lane.loud = 1.0f;
    }
}

int Studio::step_of(int track) const {
    const int length = song_.tracks[static_cast<std::size_t>(track)].length;
    return !playing_ || count_ < 0 ? -1 : length >= kSteps ? step_ : static_cast<int>(count_ % length);
}

double Studio::step_frames(int step) const {
    const double plain = kRate * 60.0 / song_.tempo / 4.0;
    const double late = plain * 0.33 * song_.swing / 100.0;
    return step % 2 == 0 ? plain + late : plain - late;
}

Studio::Lane& Studio::ready_lane(int track) {
    Lane& lane = lanes_[static_cast<std::size_t>(track)];
    const Track& what = song_.tracks[static_cast<std::size_t>(track)];
    if (lane.machine != what.machine || lane.voice == nullptr) {
        lane.voice = make_voice(what.machine);
        lane.machine = what.machine;
        lane.glides = lane.held = false;
        lane.keys.clear();
        lane.timers.clear();
        lane.silent = 0;
        lane.hands = 0;
    }
    lane.voice->use(what.fm);
    return lane;
}

// A step of the pattern, with what its effect does to it.
void Studio::begin_step(int track, const Step& step, double frames) {
    Lane& lane = step.empty() ? lanes_[static_cast<std::size_t>(track)] : ready_lane(track);
    lane.now = step;
    lane.since = 0.0;
    lane.lasts = frames;
    lane.done = 0;
    lane.waits = false;
    if (step.note != 0 || step.hits != 0) {
        lane.slid = 0.0f;
        lane.loud = 1.0f;
    }
    switch (step.effect) {
    case StepEffect::kChance:
        if ((0.5f + 0.5f * dice_.next()) * 255.0f > static_cast<float>(step.value)) {
            lane.now = {};
            play_step(track, {}, frames);
            return;
        }
        break;
    case StepEffect::kWait:
        if (step.value > 0) {
            lane.waits = true;
            return;
        }
        break;
    case StepEffect::kLoud: lane.loud = static_cast<float>(std::min<int>(step.value, 127)) / 127.0f; break;
    case StepEffect::kOff:
        if (lane.voice != nullptr) {
            lane.voice->release();
        }
        lane.glides = false;
        return;
    default: break;
    }
    play_step(track, step, frames);
}

void Studio::follow_effects(int track, double frames) {
    Lane& lane = lanes_[static_cast<std::size_t>(track)];
    if (lane.voice == nullptr) {
        return;
    }
    const Step step = lane.now;
    const double tick = lane.lasts / kTicks;
    const int x = step.value >> 4;
    const int y = step.value & 15;
    float moved = lane.slid + lane.by_hand;
    if (lane.lasts > 0.0) {
        const int ticks = static_cast<int>(lane.since / tick);
        switch (step.effect) {
        case StepEffect::kArpeggio: moved += static_cast<float>(ticks % 3 == 1 ? x : ticks % 3 == 2 ? y : 0); break;
        case StepEffect::kUp:
        case StepEffect::kDown:
            lane.slid = std::clamp(lane.slid + (step.effect == StepEffect::kUp ? 1.0f : -1.0f)
                                       * static_cast<float>(step.value / 16.0 * frames / lane.lasts), -60.0f, 60.0f);
            break;
        case StepEffect::kVibrato:
            moved += 0.12f * static_cast<float>(y)
                * sine(static_cast<float>(lane.since / kRate) * (1.0f + 0.8f * static_cast<float>(x)));
            break;
        case StepEffect::kCut:
            if (lane.done == 0 && ticks >= std::min<int>(step.value, kTicks)) {
                lane.done = 1;
                lane.loud = 0.0f;
                lane.voice->release();
            }
            break;
        case StepEffect::kAgain:
            if (const int each = std::clamp<int>(step.value, 1, kTicks); lane.done < ticks / each) {
                lane.done = ticks / each;
                play_step(track, step, tick * each);
            }
            break;
        case StepEffect::kWait:
            if (lane.waits && ticks >= std::min<int>(step.value, kTicks - 1)) {
                lane.waits = false;
                play_step(track, step, lane.lasts - lane.since);
            }
            break;
        default: break;
        }
        lane.since += frames;
    }
    lane.voice->bend(moved);
}

void Studio::key_down(int track, int note, bool accent) {
    if (is_drums(song_.tracks[static_cast<std::size_t>(track)].machine)) {
        return;
    }
    note = std::clamp(note, 1, 127);
    Lane& lane = ready_lane(track);
    quiet_ = 0;
    lane.loud = 1.0f;
    lane.silent = 0;
    ++lane.hands;
    if (lane.voice->many_keys()) {
        lane.voice->press(note, accent, moved(song_.tracks[static_cast<std::size_t>(track)]));
        return;
    }
    Step step;
    step.note = static_cast<std::uint8_t>(note);
    step.accent = accent;
    lane.voice->play(step, !lane.keys.empty(), moved(song_.tracks[static_cast<std::size_t>(track)]));
    lane.until_release = -1;
    lane.held = true;
    lane.keys.push_back(note);
}

void Studio::key_up(int track, int note) {
    note = std::clamp(note, 1, 127);
    Lane& lane = lanes_[static_cast<std::size_t>(track)];
    if (lane.voice == nullptr) {
        return;
    }
    lane.hands = std::max(lane.hands - 1, 0);
    if (lane.voice->many_keys()) {
        lane.voice->lift(note);
        return;
    }
    const auto found = std::find(lane.keys.rbegin(), lane.keys.rend(), note);
    if (found == lane.keys.rend()) {
        return;
    }
    const bool last = found == lane.keys.rbegin();
    lane.keys.erase(std::next(found).base());
    if (lane.keys.empty()) {
        lane.voice->release();
        lane.held = false;
    } else if (last) { // back to one that is still held
        Step step;
        step.note = static_cast<std::uint8_t>(lane.keys.back());
        lane.silent = 0;
        lane.voice->play(step, true, moved(song_.tracks[static_cast<std::size_t>(track)]));
    }
}

void Studio::tap(int track, int note, bool accent, double frames) {
    if (is_drums(song_.tracks[static_cast<std::size_t>(track)].machine)) {
        return;
    }
    constexpr std::size_t kMost = 32;
    key_down(track, note, accent);
    Lane& lane = lanes_[static_cast<std::size_t>(track)];
    if (lane.timers.size() >= kMost) {
        key_up(track, lane.timers.front().note);
        lane.timers.erase(lane.timers.begin());
    }
    lane.timers.push_back({note, frames});
}

void Studio::all_up(int track) {
    Lane& lane = lanes_[static_cast<std::size_t>(track)];
    lane.timers.clear();
    lane.keys.clear();
    lane.held = false;
    lane.hands = 0;
    if (lane.voice != nullptr) {
        for (int note = 1; note < 128 && lane.voice->many_keys(); ++note) {
            lane.voice->lift(note);
        }
        lane.voice->release();
    }
}

void Studio::play_step(int track, const Step& step, double frames) {
    Lane& lane = ready_lane(track);
    const Track& what = song_.tracks[static_cast<std::size_t>(track)];
    if (is_drums(what.machine)) {
        if (step.hits != 0) {
            lane.silent = 0;
            lane.voice->play(step, false, moved(what));
            duck_ = (step.hits & 1u) != 0u && !what.mute ? 1.0f : duck_;
        }
        return;
    }
    if (step.note == 0) {
        if (lane.glides) { // the slide went nowhere
            lane.voice->release();
        }
        lane.glides = false;
        return;
    }
    lane.silent = 0;
    lane.voice->play(step, lane.glides, moved(what));
    lane.glides = step.slide;
    lane.until_release = step.slide || frames <= 0.0
        ? -1 : static_cast<int>(frames * static_cast<double>(lane.voice->held()));
}

void Studio::touch(int track, const Step& step, bool hold, bool glide) {
    Lane& lane = lanes_[static_cast<std::size_t>(track)];
    quiet_ = 0;
    lane.glides = glide && lane.held;
    play_step(track, step, hold ? 0.0 : 9000.0);
    lane.held = hold;
}

void Studio::let_go(int track) {
    Lane& lane = lanes_[static_cast<std::size_t>(track)];
    if (lane.held && lane.voice != nullptr) {
        lane.voice->release();
    }
    lane.held = false;
}

void Studio::follow_clock(const Studio& other) {
    if (playing_ || !free_ || (!other.playing_ && !other.free_)) {
        return;
    }
    free_step_ = other.playing_ ? other.step_ : other.free_step_;
    until_step_ = other.until_step_;
    tick_ = other.tick_;
    until_tick_ = other.until_tick_;
    tick_frames_ = other.tick_frames_;
}

void Studio::start_step() {
    tick_ = 0;
    until_tick_ = 0.0;
    if (!playing_) { // only the clock
        free_step_ = (free_step_ + 1) % kSteps;
        const double frames = step_frames(free_step_);
        until_step_ += frames;
        tick_frames_ = frames / kTicks;
        return;
    }
    ++step_;
    ++count_;
    if (step_ >= kSteps) {
        step_ = 0;
        if (in_song_) {
            if (++place_ >= static_cast<int>(song_.order.size())) {
                place_ = 0;
                if (once_) {
                    over_ = true;
                    stop();
                    return;
                }
            }
            pattern_ = song_.order[static_cast<std::size_t>(place_)];
        } else if (next_ >= 0) {
            pattern_ = std::exchange(next_, -1);
        }
    }
    const double frames = step_frames(step_);
    until_step_ += frames;
    tick_frames_ = frames / kTicks;
    free_step_ = step_;
    for (int track = 0; track < kTracks; ++track) {
        if (!lanes_[static_cast<std::size_t>(track)].held) {
            begin_step(track, song_.tracks[static_cast<std::size_t>(track)]
                                 .patterns[static_cast<std::size_t>(pattern_)]
                                          [static_cast<std::size_t>(step_of(track))], frames);
        }
    }
}

void Studio::render(float* stereo, std::size_t frames) {
    while (frames > 0u) {
        const bool runs = playing_ || free_;
        if (runs && until_step_ < 1.0) {
            start_step();
        }
        if ((playing_ || free_) && tick_ < kTicks && until_tick_ < 1.0) {
            until_tick_ += tick_frames_;
            const int tick = tick_++;
            if (on_tick) {
                on_tick(free_step_, tick);
            }
        }
        std::size_t count = std::min(frames, kBlock);
        if (playing_ || free_) {
            count = std::min(count, static_cast<std::size_t>(std::max(until_step_, 1.0)));
            count = tick_ < kTicks ? std::min(count, static_cast<std::size_t>(std::max(until_tick_, 1.0))) : count;
        }
        for (const Lane& lane : lanes_) {
            if (lane.until_release > 0) {
                count = std::min(count, static_cast<std::size_t>(lane.until_release));
            }
        }
        render_block(stereo, count);
        for (Lane& lane : lanes_) {
            if (lane.until_release >= 0 && (lane.until_release -= static_cast<int>(count)) <= 0) {
                lane.until_release = -1;
                lane.voice->release();
            }
        }
        for (int track = 0; track < kTracks; ++track) {
            auto& timers = lanes_[static_cast<std::size_t>(track)].timers;
            for (std::size_t i = 0; i < timers.size();) {
                timers[i].left -= static_cast<double>(count);
                if (timers[i].left > 0.0) {
                    ++i;
                    continue;
                }
                const int note = timers[i].note;
                timers.erase(timers.begin() + static_cast<std::ptrdiff_t>(i));
                key_up(track, note);
            }
        }
        until_step_ -= playing_ || free_ ? static_cast<double>(count) : 0.0;
        until_tick_ -= playing_ || free_ ? static_cast<double>(count) : 0.0;
        stereo += 2u * count;
        frames -= count;
    }
}

std::array<std::uint8_t, kKnobs> Studio::moved(const Track& track) const {
    std::array<std::uint8_t, kKnobs> knobs = track.knobs;
    for (const Move& move : track.moves) {
        if (move.knob >= 0 && move.knob < kKnobs) {
            const int most = knob_most(track.machine, move.knob);
            std::uint8_t& knob = knobs[static_cast<std::size_t>(move.knob)];
            const float by = move.at(moves_at_) * static_cast<float>(move.depth * most) / 100.0f;
            knob = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(static_cast<float>(knob) + by)), 0, most));
        }
    }
    return knobs;
}

void Studio::render_block(float* stereo, std::size_t frames) {
    float sums[2u * kBlock] = {};
    float ducked[2u * kBlock] = {}; // all but the drums
    float to_delay[2u * kBlock] = {};
    float to_room[kBlock] = {};
    constexpr std::size_t kAwake = 48000; // frames of silence until a machine sleeps
    std::array<std::size_t, kTracks> awake{};
    int count = 0;
    for (std::size_t number = 0; number < lanes_.size(); ++number) {
        Lane& lane = lanes_[number];
        const Track& track = song_.tracks[number];
        levels_[number] *= 0.985f;
        if (lane.voice == nullptr || lane.machine != track.machine) {
            continue;
        }
        lane.voice->use(track.fm);
        lane.voice->use(track.wave);
        lane.knobs = moved(track);
        follow_effects(static_cast<int>(number), static_cast<double>(frames));
        if (lane.silent < kAwake) {
            awake[static_cast<std::size_t>(count++)] = number;
        }
    }
    moves_at_ += static_cast<double>(frames) * song_.tempo * 4.0 / 60.0 / kRate;
    // The machines know nothing of each other, so two cores can share them.
    const auto play_one = [&](int which) {
        const std::size_t number = awake[static_cast<std::size_t>(which)];
        Lane& lane = lanes_[number];
        std::fill_n(lane.own.begin(), 2u * frames, 0.0f);
        lane.voice->render(lane.own.data(), frames, lane.knobs);
        const bool sounds = std::any_of(lane.own.begin(), lane.own.begin() + static_cast<std::ptrdiff_t>(2u * frames),
                                        [](float sample) { return std::fabs(sample) > 1e-6f; });
        const bool down = lane.hands > 0 || lane.held || lane.glides || lane.until_release >= 0;
        lane.silent = sounds || down ? 0u : lane.silent + frames;
    };
    if (helper_ != nullptr && count > 1) {
        helper_->run(count, play_one);
    } else {
        for (int which = 0; which < count; ++which) {
            play_one(which);
        }
    }
    for (int which = 0; which < count; ++which) {
        const std::size_t number = awake[static_cast<std::size_t>(which)];
        Lane& lane = lanes_[number];
        const Track& track = song_.tracks[number];
        const auto& own = lane.own;
        const auto mix_of = [&](MixKnob knob) { return lane.knobs[static_cast<std::size_t>(kMachineKnobs + knob)]; };
        const float volume = track.mute ? 0.0f : 1.6f * machine_level(track.machine) * lane.loud * static_cast<float>(mix_of(kVolume))
            * static_cast<float>(mix_of(kVolume)) / (kKnobMax * kKnobMax);
        const float pan = static_cast<float>(mix_of(kPan)) / 128.0f;
        const float drive = 1.0f + 9.0f * static_cast<float>(mix_of(kDrive)) / kKnobMax;
        const float quiet = 1.0f / (1.0f + 0.32f * (drive - 1.0f));
        const float delay = static_cast<float>(mix_of(kDelay)) / kKnobMax;
        const float room = static_cast<float>(mix_of(kRoom)) / kKnobMax;
        float* const to = is_drums(track.machine) ? sums : ducked;
        for (std::size_t i = 0; i < frames; ++i) {
            lane.volume += 0.004f * (volume - lane.volume);
            lane.pan += 0.004f * (pan - lane.pan);
            float sides[2] = {own[2u * i], own[2u * i + 1u]};
            if (drive > 1.01f) {
                sides[0] = quiet * soft(drive * sides[0]) * 1.2f;
                sides[1] = quiet * soft(drive * sides[1]) * 1.2f;
            }
            sides[0] *= lane.volume * std::min(2.0f * (1.0f - lane.pan), 1.0f);
            sides[1] *= lane.volume * std::min(2.0f * lane.pan, 1.0f);
            to[2u * i] += sides[0];
            to[2u * i + 1u] += sides[1];
            to_delay[2u * i] += delay * sides[0];
            to_delay[2u * i + 1u] += delay * sides[1];
            to_room[i] += room * 0.5f * (sides[0] + sides[1]);
            levels_[number] = std::max(levels_[number], std::min(std::fabs(sides[0] + sides[1]), 1.0f));
        }
    }
    const double plain = kRate * 60.0 / song_.tempo / 4.0;
    const auto back = static_cast<std::size_t>(
        std::clamp(plain * song_.delay_steps, 200.0, static_cast<double>(kDelayFrames - 2u)));
    const float again = 0.9f * static_cast<float>(song_.delay_again) / 100.0f;
    const float duck_fall = fall(static_cast<float>(3.2 * plain / kRate));
    const float pump = 0.95f * static_cast<float>(song_.pump) / 100.0f;
    for (std::size_t i = 0; i < frames; ++i) {
        // The echo changes sides each time.
        const std::size_t from = (delay_at_ + kDelayFrames - back) % kDelayFrames;
        const float echo[2] = {delay_[2u * from], delay_[2u * from + 1u]};
        for (std::size_t side = 0; side < 2u; ++side) {
            delay_dull_[side] += 0.35f * (echo[1u - side] - delay_dull_[side]);
            delay_[2u * delay_at_ + side] = soft(to_delay[2u * i + side] + again * delay_dull_[side]);
        }
        delay_at_ = (delay_at_ + 1u) % kDelayFrames;
        float room[2];
        room_.next(to_room[i], room[0], room[1]);
        duck_ *= duck_fall;
        const float open = 1.0f - pump * std::min(duck_ * 1.3f, 1.0f);
        float mix[2];
        for (std::size_t side = 0; side < 2u; ++side) {
            mix[side] = sums[2u * i + side]
                + open * (ducked[2u * i + side] + 0.8f * echo[side] + 0.9f * room[side]);
            steady_[side] += 0.0012f * (mix[side] - steady_[side]); // under 10 Hz
            mix[side] -= steady_[side];
        }
        // Loud moments are pushed down a little, and the rest is rounded.
        const float loud = std::max(std::fabs(mix[0]), std::fabs(mix[1]));
        squeeze_ += (loud > squeeze_ ? 0.02f : 0.00012f) * (loud - squeeze_);
        const float gain = squeeze_ > 0.5f ? 1.0f / (1.0f + 1.1f * (squeeze_ - 0.5f)) : 1.0f;
        stereo[2u * i] = 0.9f * soft(1.1f * gain * mix[0]);
        stereo[2u * i + 1u] = 0.9f * soft(1.1f * gain * mix[1]);
        quiet_ = std::fabs(stereo[2u * i]) + std::fabs(stereo[2u * i + 1u]) > 0.0002f ? 0u : quiet_ + 1u;
    }
}

StudioStream::StudioStream(Song song) {
    studio_.set_song(std::move(song));
    studio_.set_once(true);
    studio_.play_song();
}

double StudioStream::length() const {
    return static_cast<double>(studio_.song().order.size()) * pattern_seconds() + 3.0;
}

double StudioStream::seek(double seconds) {
    const int last = static_cast<int>(studio_.song().order.size()) - 1;
    const int place = std::clamp(static_cast<int>(seconds / pattern_seconds() + 0.5), 0, last);
    rest_ = 0;
    studio_.play_song(place);
    return place * pattern_seconds();
}

bool StudioStream::render(float* samples, std::size_t frames) {
    constexpr float kLevel = 0.6f; // next to other music
    studio_.render(samples, frames);
    for (std::size_t i = 0; i < 2u * frames; ++i) {
        samples[i] *= kLevel;
    }
    rest_ += studio_.over() ? frames : 0u;
    return rest_ < 3u * 48000u;
}

} // namespace chipisizer::synth
