#include "platform/music_choice.hpp"

#include "synth/studio.hpp"

#include "audio/bytebeat.hpp"
#include "audio/console_music.hpp"
#include "audio/more_formats.hpp"
#include "audio/mp3.hpp"
#include "audio/nsf.hpp"
#include "audio/pxtone_music.hpp"
#include "audio/retro_music.hpp"
#include "audio/sid.hpp"
#include "platform/music_library.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace recca::platform {
namespace {

std::vector<std::uint8_t> read_file(const std::string& path) {
    std::vector<std::uint8_t> data;
    std::FILE* file = std::fopen(path.c_str(), "rb");
    if (file == nullptr) {
        return data;
    }
    std::uint8_t buffer[4096];
    std::size_t size = 0;
    while ((size = std::fread(buffer, 1, sizeof(buffer), file)) > 0u) {
        data.insert(data.end(), buffer, buffer + size);
    }
    std::fclose(file);
    return data;
}

// See open_music().
int pick_song(int songs, int first, int wanted) {
    return wanted == 0 ? first : wanted < 0 ? 1 + -(wanted + 1) % songs : std::min(wanted, songs);
}

} // namespace

std::string choice_title(const MusicChoice& choice) {
    return choice.file.empty() ? "ORIGINAL"
        : choice.is_favorites() ? "ANY FAVORITE"
        : choice.file == kWholeFolder ? "ANY FILE"
        : choice.is_folder() ? "FOLDER " + choice.file.substr(0, choice.file.size() - 1u)
        : music_title(choice.file);
}

std::unique_ptr<recca::MusicStream> open_music(const std::string& path, int song, bool loop,
                                               SongNumber& number) {
    number = {};
    switch (music_kind(path)) {
    case MusicKind::kMp3: return recca::open_mp3(path, loop);
    case MusicKind::kVorbis: return recca::open_vorbis(path, loop);
    case MusicKind::kFlac: return recca::open_flac(path, loop);
    case MusicKind::kModule: return recca::open_module(path, loop);
    default: break;
    }
    const std::vector<std::uint8_t> file = read_file(path);
    if (music_kind(path) == MusicKind::kFormula) {
        constexpr std::size_t kLargest = 4u << 20u;
        recca::BeatFile beat;
        std::string error;
        return file.size() <= kLargest
                && recca::read_bytebeat({file.begin(), file.end()}, beat, error)
            ? recca::Bytebeat::create(beat, error) : nullptr;
    }
    if (music_kind(path) == MusicKind::kStudio) {
        chipisizer::synth::Song song_of_studio;
        return chipisizer::synth::from_text({file.begin(), file.end()}, song_of_studio)
            ? std::make_unique<chipisizer::synth::StudioStream>(std::move(song_of_studio)) : nullptr;
    }
    if (music_kind(path) == MusicKind::kPxtone) {
        return recca::open_pxtone(file, loop);
    }
    if (music_kind(path) == MusicKind::kYm) {
        return recca::open_ym(file, loop);
    }
    if (music_kind(path) == MusicKind::kHively) {
        number.songs = recca::hively_songs(file);
        number.song = pick_song(number.songs, 1, song);
        return recca::open_hively(file, number.song);
    }
    if (music_kind(path) == MusicKind::kConsole) {
        std::unique_ptr<recca::MusicStream> stream =
            recca::open_console_music(file, number.songs, pick_song, song);
        number.song = pick_song(number.songs, 1, song);
        return stream;
    }
    if (music_kind(path) == MusicKind::kSid) {
        recca::SidHeader about;
        if (!recca::SidHeader::parse(file, about)) {
            return nullptr;
        }
        number.songs = about.songs;
        number.song = pick_song(about.songs, about.first_song, song);
        return recca::SidPlayer::create(file, number.song);
    }
    recca::NsfHeader header;
    if (!recca::NsfHeader::parse(file.data(), file.size(), header)) {
        return nullptr;
    }
    number.songs = header.songs;
    number.song = pick_song(header.songs, header.first_song, song);
    return recca::NsfPlayer::create(file, number.song);
}

} // namespace recca::platform
