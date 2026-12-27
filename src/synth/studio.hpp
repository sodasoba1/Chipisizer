#ifndef CHIPISIZER_SYNTH_STUDIO_HPP
#define CHIPISIZER_SYNTH_STUDIO_HPP

#include "audio/effect_parts.hpp"
#include "audio/music_stream.hpp"
#include "synth/dsp.hpp"
#include "synth/helper.hpp"
#include "synth/machines.hpp"
#include "synth/song.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <vector>

namespace chipisizer::synth {

// Plays a song: the clock, the eight machines, the mixer and what all of them share.
class Studio {
public:
    Studio();

    Song& song() { return song_; }
    const Song& song() const { return song_; }
    void set_song(Song song);

    // One pattern again and again, or the whole order.
    void play_pattern(int pattern);
    void play_song(int place = 0);
    void stop();
    bool playing() const { return playing_; }
    double moved_steps() const { return moves_at_; } // how far the moves of the knobs are
    // Where a knob of a track is now
    int knob_now(int track, int knob) const { return moved(song_.tracks[static_cast<std::size_t>(track)])[static_cast<std::size_t>(knob)]; }
    // The step that something played by hand belongs to: the next one, if this is nearly over.
    bool nearly_over() const { return tick_ > kTicks / 2; }
    bool in_song() const { return in_song_; }
    // Another pattern when this one is over.
    void next_pattern(int pattern) { next_ = pattern; }
    int waiting_pattern() const { return next_; }
    int pattern() const { return pattern_; }
    int place() const { return place_; } // in the order
    int step() const { return step_; }   // -1 before the first one
    void set_once(bool once) { once_ = once; } // stop at the end of the order
    bool over() const { return over_; }

    // By hand: a step that is not in the pattern.  hold: until let_go().
    // glide: the last note goes over into this one.
    void touch(int track, const Step& step, bool hold, bool glide = false);
    void let_go(int track);
    // The same with as many keys as the machine can sound; on the others the last key counts,
    // and the notes glide.
    void key_down(int track, int note, bool accent);
    void key_up(int track, int note);
    void tap(int track, int note, bool accent, double frames); // goes up by itself
    void all_up(int track);
    void bend(int track, float halftones) { lanes_[static_cast<std::size_t>(track)].by_hand = halftones; }
    // Six times in each step, while it plays or the clock runs free.  From within render().
    std::function<void(int step, int tick)> on_tick;
    void run_free(bool runs) { free_ = runs; }
    bool runs_free() const { return free_; }
    // The free clock goes with another studio's, as long as that one runs.  Call it before both render.
    void follow_clock(const Studio& other);
    double step_length() const { return step_frames(0); }
    // Where a track is, as each can be shorter than the others.
    int step_of(int track) const;

    // Another core that does some of the machines; nullptr for none.  The sound is the same.
    void set_helper(Helper* helper) { helper_ = helper; }
    // The next frames, stereo; adds nothing to what is there.
    void render(float* stereo, std::size_t frames);
    // Nothing sounds and nothing plays, so render() can be left out.
    bool rests() const { return !playing_ && !free_ && quiet_ > 3u * 48000u; }
    float kick() const { return duck_; } // 1 when the kick drum sounds, then less
    // How loud a track was lately, 0..1, for a picture.
    float level(int track) const { return levels_[static_cast<std::size_t>(track)]; }

private:
    static constexpr std::size_t kBlock = 64;
    static constexpr std::size_t kDelayFrames = 96000;

    struct Lane {
        std::unique_ptr<Voice> voice;
        Machine machine = Machine::kCount;
        int until_release = -1; // frames
        bool glides = false;
        bool held = false; // by hand
        float volume = 0.0f; // follow their knobs, against clicks
        float pan = 0.5f;
        // The effect of its step
        Step now{};
        double since = 0.0; // frames
        double lasts = 0.0;
        int done = 0;       // of what comes more than once
        bool waits = false;
        float slid = 0.0f;  // halftones
        float loud = 1.0f;
        float by_hand = 0.0f; // halftones, from a stick
        std::size_t silent = 0; // frames since it sounded; it sleeps after a while, until the next note
        int hands = 0; // keys that are down: it stays awake, because a knob can bring it back
        std::array<float, 2u * kBlock> own{};
        std::array<std::uint8_t, kKnobs> knobs{}; // where they are now, with what moves them
        std::vector<int> keys;
        struct Timer {
            int note;
            double left;
        };
        std::vector<Timer> timers;
    };
    // Eight ways that feed each other
    struct Room {
        std::array<std::vector<float>, 8> lines;
        std::array<std::size_t, 8> at{};
        std::array<float, 8> dull{};
        recca::Diffuser<229, 83> first;
        Room();
        void next(float in, float& left, float& right);
    };

    Song song_;
    Helper* helper_ = nullptr;
    std::array<Lane, kTracks> lanes_;
    std::array<float, kTracks> levels_{};
    std::vector<float> delay_;
    std::size_t delay_at_ = 0;
    float delay_dull_[2] = {};
    Room room_;
    bool playing_ = false;
    bool in_song_ = false;
    bool once_ = false;
    bool over_ = false;
    int pattern_ = 0;
    int next_ = -1;
    int place_ = 0;
    int step_ = -1;
    double until_step_ = 0.0; // frames
    float duck_ = 0.0f;       // from the kick drum
    float squeeze_ = 0.0f;    // of the compressor
    float steady_[2] = {};
    std::size_t quiet_ = 0; // frames of silence
    bool free_ = false;
    long count_ = -1;  // steps since the start
    int tick_ = 0;     // the next one in this step
    double until_tick_ = 0.0;
    double tick_frames_ = 0.0;
    int free_step_ = -1;
    Noise dice_;
    double moves_at_ = 0.0; // steps

    void start_step();
    Lane& ready_lane(int track); // with the voice of its machine
    void begin_step(int track, const Step& step, double frames);
    void follow_effects(int track, double frames);
    void play_step(int track, const Step& step, double frames);
    void render_block(float* stereo, std::size_t frames);
    std::array<std::uint8_t, kKnobs> moved(const Track& track) const;
    double step_frames(int step) const;
};

// A song as a piece of music with an end.
class StudioStream : public recca::MusicStream {
public:
    explicit StudioStream(Song song);
    bool render(float* samples, std::size_t frames) override;
    double length() const override;
    bool can_seek() const override { return true; }
    double seek(double seconds) override; // to the start of a pattern

private:
    Studio studio_;
    double pattern_seconds() const { return kSteps * 15.0 / studio_.song().tempo; }
    std::size_t rest_ = 0; // for echoes after the end
};

} // namespace chipisizer::synth

#endif // CHIPISIZER_SYNTH_STUDIO_HPP
