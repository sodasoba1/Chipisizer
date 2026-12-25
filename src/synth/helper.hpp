#ifndef CHIPISIZER_SYNTH_HELPER_HPP
#define CHIPISIZER_SYNTH_HELPER_HPP

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>

namespace chipisizer::synth {

// A second thread for the thread that makes the sound, on another core.  Both take pieces of
// the same work, so nothing waits for the helper to wake up: if it is late, there is less left.
class Helper {
public:
    // on_start runs once on the new thread, to choose its core.
    explicit Helper(std::function<void()> on_start);
    ~Helper();
    Helper(const Helper&) = delete;
    Helper& operator=(const Helper&) = delete;

    // Calls work(0) to work(count - 1), in any order and on both threads.  Returns when all are
    // done.  Only one thread at a time may call this.
    template <typename Work>
    void run(int count, const Work& work) {
        share(count, [](const void* what, int number) { (*static_cast<const Work*>(what))(number); }, &work);
    }

private:
    using Call = void (*)(const void*, int);
    std::atomic<Call> call_{nullptr};
    std::atomic<const void*> what_{nullptr};
    std::atomic<std::uint64_t> work_{0}; // round << 32 | count << 16 | the next piece
    std::atomic<int> done_{0};
    std::atomic<bool> sleeps_{false};
    std::atomic<bool> stop_{false};
    std::mutex lock_;
    std::condition_variable wake_;
    std::thread thread_;

    void share(int count, Call call, const void* what);
    bool take_one();
    bool has_work() const;
    void live();
};

} // namespace chipisizer::synth

#endif // CHIPISIZER_SYNTH_HELPER_HPP
