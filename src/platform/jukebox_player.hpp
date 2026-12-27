#ifndef RECCA_PLATFORM_JUKEBOX_PLAYER_HPP
#define RECCA_PLATFORM_JUKEBOX_PLAYER_HPP

#include "audio/bytebeat.hpp"
#include "audio/change_fade.hpp"
#include "audio/loop_finder.hpp"
#include "audio/music_stream.hpp"
#include "platform/background_writer.hpp"
#include "platform/jukebox.hpp"
#include "platform/sound_picture.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace recca::platform {

// The sound of the jukebox: opens what its list plays and makes the samples.  Nothing in
// here or in Jukebox knows the game, so that the jukebox can also be a program of its own.
// One thread calls render(), and the owner calls all the rest while that one rests.
class JukeboxPlayer {
public:
    Jukebox& list() { return list_; }
    const Jukebox& list() const { return list_; }
    void set_files(MusicFiles files);
    // For tracks of a game: starts one and returns what plays it.  See Jukebox::set_game().
    void set_game(std::string name, std::vector<std::string> tracks,
                  std::function<recca::MusicStream*(int track)> start);

    // The same for tracks that take a while to make.  plan is called when one starts and returns
    // what makes it, on the loader's thread.
    using Maker = std::function<std::unique_ptr<recca::MusicStream>()>;
    void set_made(std::string name, std::vector<std::string> tracks, std::function<Maker(int track)> plan);

    // The next frames, stereo.
    void render(std::vector<float>& samples, std::size_t frames, const JukeboxOptions& options,
                const ChannelOptions& channels);
    // After render(): the time went on.
    void advance(const JukeboxOptions& options, float seconds);
    void stop();

    // How long what plays goes on in all, in seconds; 0 if there is no end or it is not known.
    // Where one can go to any place, it is at least a minute more than what was heard.
    float length(const JukeboxOptions& options) const;
    bool knows_length(const JukeboxOptions& options) const;
    bool can_seek() const { return stream_ != nullptr && list_.current() != nullptr && stream_->can_seek(); }
    // False if this music cannot go to another place.
    bool seek(float seconds);

    // The formula that plays, or nullptr.
    recca::Bytebeat* bytebeat() const;
    // Rates and modes that were chosen by hand, for each file.
    using BeatChoices = std::map<std::string, recca::BeatSettings>;
    const BeatChoices& beat_choices() const { return beat_choices_; }
    void set_beat_choices(BeatChoices choices) { beat_choices_ = std::move(choices); }
    void choose_beat_settings(const recca::BeatSettings& settings); // for what plays

    // The formula that plays becomes another one, at once and as a file in MY BYTEBEATS.  If
    // it does not work, nothing changes and error says why.
    bool change_formula(const std::string& code, std::string& error);
    void save_formula();

    // The spectrum of what is heard; the owner add()s the samples, after the effects.
    SoundPicture& picture() { return picture_; }
    const SoundPicture& picture() const { return picture_; }

private:
    struct File {
        SongNumber number;
        std::unique_ptr<recca::MusicStream> stream; // nullptr if it cannot be played
        std::atomic<bool> opened{false};
    };

    Jukebox list_;
    MusicFiles files_;
    std::function<recca::MusicStream*(int)> start_game_track_;
    std::function<Maker(int)> plan_;
    std::shared_ptr<File> file_;           // also used by the loader until it is open
    recca::MusicStream* stream_ = nullptr; // what plays, from file_ or the game
    bool opening_ = false;
    BeatChoices beat_choices_;
    std::uint32_t starts_ = 0; // of the list, for the track that plays here
    bool silent_ = false;      // what the last frames were like
    bool over_ = false;
    bool sounded_ = false;
    recca::ChangeFade fade_;
    recca::LoopFinder finder_;
    SoundPicture picture_;
    BackgroundWriter loader_; // last, so that it finishes before the rest goes

    void close_file();
    void look_for_end(const std::vector<float>& samples, const JukeboxOptions& options);
    void start(const Jukebox::Track& track);
};

// A rate, a mode and a file name in each line.
JukeboxPlayer::BeatChoices load_beat_choices(const std::string& path);
bool save_beat_choices(const std::string& path, const JukeboxPlayer::BeatChoices& choices);

} // namespace recca::platform

#endif // RECCA_PLATFORM_JUKEBOX_PLAYER_HPP
