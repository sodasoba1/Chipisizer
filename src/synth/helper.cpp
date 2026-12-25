#include "synth/helper.hpp"

#include "synth/dsp.hpp"

#include <chrono>
#include <utility>

namespace chipisizer::synth {

Helper::Helper(std::function<void()> on_start)
    : thread_([this, on_start = std::move(on_start)] {
          if (on_start) {
              on_start();
          }
          live();
      }) {}

Helper::~Helper() {
    {
        const std::lock_guard<std::mutex> guard(lock_);
        stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

bool Helper::has_work() const {
    const std::uint64_t now = work_.load();
    return (now & 0xFFFFu) < ((now >> 16u) & 0xFFFFu);
}

// call_ and what_ stay as they are until all pieces of a round are done, so they belong to the
// piece if nobody changed work_ in between.
bool Helper::take_one() {
    std::uint64_t now = work_.load();
    while ((now & 0xFFFFu) < ((now >> 16u) & 0xFFFFu)) {
        const Call call = call_.load();
        const void* const what = what_.load();
        if (work_.compare_exchange_weak(now, now + 1u)) {
            call(what, static_cast<int>(now & 0xFFFFu));
            done_.fetch_add(1);
            return true;
        }
    }
    return false;
}

void Helper::share(int count, Call call, const void* what) {
    call_ = call;
    what_ = what;
    done_ = 0;
    work_ = (((work_.load() >> 32u) + 1u) << 32u) | (static_cast<std::uint64_t>(count) << 16u);
    if (sleeps_) {
        const std::lock_guard<std::mutex> guard(lock_);
        wake_.notify_one();
    }
    while (take_one()) {
    }
    while (done_.load() < count) { // the helper has the last one
        std::this_thread::yield();
    }
}

void Helper::live() {
    using Clock = std::chrono::steady_clock;
    drop_tiny_numbers();
    Clock::time_point last = Clock::now();
    while (!stop_) {
        if (take_one()) {
            last = Clock::now();
            continue;
        }
        // More comes soon while a sound is made, and then nothing for some milliseconds.
        if (Clock::now() - last < std::chrono::microseconds(150)) {
            std::this_thread::yield();
            continue;
        }
        std::unique_lock<std::mutex> guard(lock_);
        sleeps_ = true;
        wake_.wait(guard, [this] { return stop_ || has_work(); });
        sleeps_ = false;
        last = Clock::now();
    }
}

} // namespace chipisizer::synth
