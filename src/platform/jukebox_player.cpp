#include "platform/jukebox_player.hpp"

#include "platform/paths.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <utility>

namespace recca::platform {

void JukeboxPlayer::set_files(MusicFiles files) {
    files_ = files;
    list_.set_files(std::move(files));
}

void JukeboxPlayer::set_game(std::string name, std::vector<std::string> tracks,
                             std::function<recca::MusicStream*(int track)> start) {
    list_.set_game(std::move(name), std::move(tracks));
    start_game_track_ = std::move(start);
}

void JukeboxPlayer::set_made(std::string name, std::vector<std::string> tracks, std::function<Maker(int track)> plan) {
    list_.set_game(std::move(name), std::move(tracks));
    plan_ = std::move(plan);
}

void JukeboxPlayer::stop() {
    list_.stop();
    stream_ = nullptr;
    close_file();
}

// A card can take longer than a frame to open or close a file, so the loader does it.
void JukeboxPlayer::close_file() {
    opening_ = false;
    if (file_ != nullptr) {
        loader_.post([file = std::move(file_)]() mutable { file.reset(); });
        file_ = nullptr;
    }
}

void JukeboxPlayer::start(const Jukebox::Track& track) {
    stream_ = nullptr;
    finder_.begin();
    close_file();
    fade_.begin();
    if (track.game_track >= 0 && plan_) {
        opening_ = true;
        file_ = std::make_shared<File>();
        loader_.post([file = file_, make = plan_(track.game_track)] {
            file->stream = make ? make() : nullptr;
            file->opened = true;
        });
        return;
    }
    if (track.game_track >= 0) {
        stream_ = start_game_track_ ? start_game_track_(track.game_track) : nullptr;
        return;
    }
    opening_ = true;
    file_ = std::make_shared<File>();
    const std::string path = is_whole_path(track.choice.file) ? track.choice.file
        : join_path(files_ == nullptr ? std::string() : files_->directory, track.choice.file);
    loader_.post([file = file_, path, song = track.choice.song] {
        file->stream = open_music(path, song, false, file->number);
        file->opened = true;
    });
}

void JukeboxPlayer::render(std::vector<float>& samples, std::size_t frames,
                           const JukeboxOptions& options, const ChannelOptions& channels) {
    samples.assign(frames * 2u, 0.0f);
    silent_ = over_ = false;
    const Jukebox::Track* const track = list_.current();
    const bool sounds = track != nullptr && !list_.paused();
    if (sounds != sounded_) { // a pause, or the end of one
        sounded_ = sounds;
        fade_.begin();
    }
    if (sounds) {
        if (starts_ != list_.starts()) {
            starts_ = list_.starts();
            start(*track);
        }
        if (opening_ && file_->opened) {
            opening_ = false;
            stream_ = file_->stream.get();
            const auto chosen = beat_choices_.find(track->choice.file);
            if (bytebeat() != nullptr && chosen != beat_choices_.end()) {
                bytebeat()->set_settings(chosen->second);
            }
        }
        if (stream_ != nullptr) {
            stream_->set_channel_options(channels);
            over_ = !stream_->render(samples.data(), frames);
        } else {
            over_ = !opening_; // it cannot be played
        }
        if (!samples.empty()) {
            const auto range = std::minmax_element(samples.begin(), samples.end());
            silent_ = !opening_ && *range.second - *range.first < 0.002f;
        }
        look_for_end(samples, options);
        const float gain = list_.gain(options);
        for (float& sample : samples) {
            sample *= gain;
        }
    }
    fade_.apply(samples);
}

// Music that goes around for ever ends where its file says, or when it was heard twice.
void JukeboxPlayer::look_for_end(const std::vector<float>& samples, const JukeboxOptions& options) {
    if (stream_ == nullptr || !list_.goes_around() || stream_->length() > 0.0) {
        return;
    }
    if (options.endless || options.order == JukeboxOrder::kRepeatOne) {
        list_.set_end(0.0f);
        finder_.begin();
    } else if (const auto told = static_cast<float>(stream_->full_length()); told > list_.seconds()) {
        list_.set_end(told);
    } else if (list_.end() <= 0.0f && finder_.listen(samples.data(), samples.size() / 2u)) {
        list_.set_end(list_.seconds());
    }
}

void JukeboxPlayer::advance(const JukeboxOptions& options, float seconds) {
    if (!opening_) {
        if (file_ != nullptr && list_.playing_file()) {
            list_.set_number(file_->number);
        }
        list_.advance(options, seconds, silent_, over_);
    }
}

bool JukeboxPlayer::knows_length(const JukeboxOptions& options) const {
    return stream_ != nullptr && list_.current() != nullptr && list_.play_length(options, static_cast<float>(stream_->length())) > 0.0f;
}

float JukeboxPlayer::length(const JukeboxOptions& options) const {
    if (stream_ == nullptr || list_.current() == nullptr) {
        return 0.0f;
    }
    if (knows_length(options) || !stream_->can_seek()) {
        return list_.play_length(options, static_cast<float>(stream_->length()));
    }
    constexpr float kPiece = 60.0f;
    return kPiece * (std::floor(list_.seconds() / kPiece) + 2.0f);
}

bool JukeboxPlayer::seek(float seconds) {
    const double at = can_seek() ? stream_->seek(static_cast<double>(std::max(seconds, 0.0f))) : -1.0;
    if (at < 0.0) {
        return false;
    }
    list_.set_seconds(static_cast<float>(at));
    list_.set_end(0.0f); // the music before does not count any more
    finder_.begin();
    fade_.begin();
    return true;
}

recca::Bytebeat* JukeboxPlayer::bytebeat() const {
    return stream_ == nullptr || list_.current() == nullptr ? nullptr : stream_->bytebeat();
}

void JukeboxPlayer::choose_beat_settings(const recca::BeatSettings& settings) {
    if (recca::Bytebeat* const beat = bytebeat()) {
        beat->set_settings(settings);
        if (const std::string& file = list_.current()->choice.file; !file.empty()) {
            beat_choices_[file] = settings;
        }
    }
}

bool JukeboxPlayer::change_formula(const std::string& code, std::string& error) {
    recca::Bytebeat* const beat = bytebeat();
    return beat != nullptr && beat->set_code(code, error);
}

void JukeboxPlayer::save_formula() {
    const recca::Bytebeat* const beat = bytebeat();
    if (beat == nullptr || files_ == nullptr) {
        return;
    }
    const std::string folder = join_path(files_->directory, "My bytebeats");
    const std::string path = join_path(folder, list_.current()->name + ".js");
    loader_.post([folder, path, text = recca::write_bytebeat({beat->code(), beat->settings()})] {
        std::error_code code;
        std::filesystem::create_directory(folder, code);
        if (std::FILE* const file = std::fopen(path.c_str(), "wb")) {
            (void)std::fwrite(text.data(), 1u, text.size(), file);
            std::fclose(file);
        }
    });
}

JukeboxPlayer::BeatChoices load_beat_choices(const std::string& path) {
    JukeboxPlayer::BeatChoices choices;
    std::FILE* const file = std::fopen(path.c_str(), "rb");
    if (file == nullptr) {
        return choices;
    }
    char line[1100];
    while (std::fgets(line, sizeof(line), file) != nullptr) {
        char name[1024] = "";
        int rate = 0;
        int mode = 0;
        if (std::sscanf(line, "%d %d %1023[^\r\n]", &rate, &mode, name) == 3 && rate >= 1000
            && rate <= 192000 && mode >= 0 && mode < static_cast<int>(recca::BeatMode::kCount)) {
            choices[name] = {rate, static_cast<recca::BeatMode>(mode)};
        }
    }
    std::fclose(file);
    return choices;
}

bool save_beat_choices(const std::string& path, const JukeboxPlayer::BeatChoices& choices) {
    std::FILE* const file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) {
        return false;
    }
    bool good = true;
    for (const auto& choice : choices) {
        good = good && std::fprintf(file, "%d %d %s\n", choice.second.rate,
                                    static_cast<int>(choice.second.mode), choice.first.c_str()) > 0;
    }
    return std::fclose(file) == 0 && good;
}

} // namespace recca::platform
