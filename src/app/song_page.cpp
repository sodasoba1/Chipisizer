#include "app/song_page.hpp"

#include <algorithm>

namespace chipisizer {

using namespace synth;
using recca::platform::mix;
using recca::platform::with_opacity;

namespace {

enum Spot {
    kPlay = 10, kName, kSave, kNew, kSound, kInsert, kRemove, kEarlier, kLater, kUndo, kSurprise, kImport, kBlock,
    kPlaceSpot = 100, // + place in the order
    kSongSpot = 1000, // + number: first the ones that come along, then the files
};

constexpr int kBlockSize = 64; // places on the page
constexpr Color kWhite{255, 255, 255};
constexpr Color kBlack{0, 0, 0};

// A whole song by chance: patterns that build up, and an order for them.
Song surprise(Session& session) {
    Song song;
    song.name = "SURPRISE " + std::to_string(session.chance() % 10000u);
    const auto pick = [&](int count) { return static_cast<int>(session.chance() >> 8u) % std::max(count, 1); };
    constexpr Machine kLeads[] = {Machine::kAnalog, Machine::kPluck, Machine::kFm, Machine::kNes,
                                  Machine::kGameBoy, Machine::kSid, Machine::kMegaDrive,
                                  Machine::kMasterSystem, Machine::kPcEngine, Machine::kPokey,
                                  Machine::kAdLib, Machine::kFm1, Machine::kWavetable, Machine::kPhase,
                                  Machine::kModal, Machine::kGrains, Machine::kJuno, Machine::kSnes,
                                  Machine::kOpm, Machine::kOpl3, Machine::kScc, Machine::kN163,
                                  Machine::kDisk, Machine::kAy, Machine::kPaula, Machine::kHoover};
    constexpr Machine kKits[] = {Machine::kDrums909, Machine::kDrums808, Machine::kDrumsFm, Machine::kDrumsChip};
    constexpr Machine kBasses[] = {Machine::kBassline, Machine::kMs20, Machine::kAnalog, Machine::kWrecker};
    constexpr Machine kPads[] = {Machine::kSuperSaw, Machine::kJuno, Machine::kChoir};
    const auto one_of = [&](const auto& list) { return list[pick(static_cast<int>(std::size(list)))]; };
    song.tempo = 100 + pick(60);
    song.swing = pick(3) == 0 ? 20 + pick(30) : 0;
    song.pump = pick(70);
    const int root = pick(12);
    const int scale = pick(5);
    for (int number = 0; number < kTracks; ++number) {
        Track& track = song.tracks[static_cast<std::size_t>(number)];
        track.set_machine(number == 0 ? one_of(kKits) : number == 1 ? one_of(kBasses)
                              : number == 2 ? one_of(kPads) : one_of(kLeads));
        apply_preset(track, pick(preset_count(track.machine)));
        track.knobs[kMachineKnobs + kVolume] = static_cast<std::uint8_t>(number < 2 ? 100 : 66);
        track.knobs[kMachineKnobs + kPan] = static_cast<std::uint8_t>(number < 3 ? 64 : 34 + pick(60));
        track.knobs[kMachineKnobs + kDelay] = static_cast<std::uint8_t>(number < 2 ? 0 : pick(60));
        track.knobs[kMachineKnobs + kRoom] = static_cast<std::uint8_t>(number == 0 ? 6 : pick(50));
        for (int pattern = 0; pattern < 4; ++pattern) {
            const int enters = number < 2 ? 0 : number < 4 ? 1 : 2; // more tracks each time
            if (pattern >= enters && (number < 4 || pick(3) != 0)) {
                make_random(track, pattern, root, scale, session.chance());
            }
        }
    }
    song.order = {0, 0, 1, 1, 2, 2, 3, 3, 1, 2, 3, 3};
    return song;
}

} // namespace

int SongPage::first_focus() const { return kSongSpot; }

int SongPage::song_count() const { return demo_count() + static_cast<int>(session_.files.size()); }

bool SongPage::is_value(int id) const { return id == kBlock || (id >= kPlaceSpot && id < kPlaceSpot + kLongestSong); }

void SongPage::act(int id, Act act) {
    Session& now = session_;
    auto& order = now.song().order;
    const int last = static_cast<int>(order.size()) - 1;
    place_ = std::clamp(place_, 0, last);
    if (id >= kSongSpot) {
        const int number = id - kSongSpot;
        if (number < demo_count()) {
            now.load(demo_song(number));
        } else if (number < song_count()) {
            (void)now.load_file(now.files[static_cast<std::size_t>(number - demo_count())]);
        }
        place_ = 0;
        return;
    }
    if (id >= kPlaceSpot && id < kPlaceSpot + kLongestSong) {
        const int place = id - kPlaceSpot;
        if (place > last) {
            if (order.size() < kLongestSong) {
                now.remember();
                order.push_back(order.back());
                place_ = last + 1;
            }
        } else if (act == Act::kThird) {
            now.studio.play_song(place);
        } else {
            place_ = place;
        }
        return;
    }
    switch (id) {
    case kPlay: now.toggle_play(true); break;
    case kName:
        if (now.ask) {
            now.ask(now.song().name, [&now](std::string text) {
                now.song().name = text.empty() ? "NEW SONG" : std::move(text);
            });
        }
        break;
    case kSave: now.save_file(); break;
    case kNew: now.load(Song()); break;
    case kSurprise: now.load(surprise(now)); break;
    case kSound: now.save_sound(); break;
    case kUndo: now.undo(); break;
    case kImport:
        if (on_import) {
            on_import();
        }
        break;
    case kBlock: change(kBlock, 1); break;
    case kInsert:
        if (order.size() < kLongestSong) {
            now.remember();
            order.insert(order.begin() + place_, order[static_cast<std::size_t>(place_)]);
            ++place_;
            block_ = place_ / kBlockSize;
        }
        break;
    case kRemove:
        if (order.size() > 1u) {
            now.remember();
            order.erase(order.begin() + place_);
            place_ = std::min(place_, last - 1);
        }
        break;
    case kEarlier: first_ = std::max(first_ - shown_, 0); break;
    case kLater:
        first_ = std::clamp(first_ + shown_, 0, std::max(song_count() - shown_, 0));
        break;
    default: break;
    }
}

void SongPage::change(int id, int amount) {
    auto& order = session_.song().order;
    if (id == kBlock) {
        const int blocks = std::min(static_cast<int>(order.size()), kLongestSong - 1) / kBlockSize + 1;
        block_ = (block_ + (amount > 0 ? 1 : blocks - 1)) % blocks;
        return;
    }
    const int place = id - kPlaceSpot;
    if (place >= 0 && place < static_cast<int>(order.size())) {
        std::uint8_t& pattern = order[static_cast<std::size_t>(place)];
        pattern = static_cast<std::uint8_t>((pattern + (amount > 0 ? 1 : kPatterns - 1)) % kPatterns);
        place_ = place;
    }
}

std::string SongPage::help(int id) const {
    if (id >= kPlaceSpot && id < kPlaceSpot + kLongestSong) {
        return "ZL ZR: ANOTHER PATTERN   X: PLAY FROM HERE";
    }
    switch (id) {
    case kSurprise: return "A WHOLE SONG BY CHANCE";
    case kSound: return "THE WHOLE SONG AS A WAV FILE";
    case kImport: return "A MODULE OR A CHIPTUNE BECOMES STEPS OF YOUR MACHINES";
    case kBlock: return "THE NEXT 64 PLACES OF A LONG SONG";
    default: return "";
    }
}

void SongPage::draw(Ui& ui, const Area& area) {
    const Song& song = session_.song();
    const Studio& studio = session_.studio;
    constexpr float kHeight = 22.0f;
    const float half = area.width * 0.42f;

    // The songs
    ui.canvas.box({area.x, area.y, half, area.height}, 6.0f, with_opacity(kBlack, 0.3f));
    constexpr float kRow = 21.0f;
    const float list_height = area.height - 28.0f;
    shown_ = static_cast<int>(list_height / kRow);
    first_ = std::clamp(first_, 0, std::max(song_count() - shown_, 0));
    for (int row = 0; row < shown_ && first_ + row < song_count(); ++row) {
        const int number = first_ + row;
        const bool own = number < demo_count();
        const std::string name = own ? demo_song(number).name
                                     : session_.files[static_cast<std::size_t>(number - demo_count())];
        const Area place{area.x + 4.0f, area.y + 4.0f + static_cast<float>(row) * kRow, half - 8.0f, kRow - 2.0f};
        const bool now = song.name == name;
        ui.canvas.box(place, 4.0f, now ? with_opacity(ui.theme.main, 0.6f) : with_opacity(ui.theme.dim, 0.1f));
        (void)ui.canvas.text(place.x + 7.0f, place.y + place.height / 2.0f, Font::kBody,
                             ui.canvas.fit(Font::kBody, name, place.width - 60.0f, false),
                             now ? kWhite : ui.theme.text);
        ui.canvas.text_right(place.x + place.width - 6.0f, place.y + place.height / 2.0f, Font::kTiny,
                             own ? "DEMO" : "MINE", own ? ui.theme.second : ui.theme.dim);
        ui.place(place, kSongSpot + number);
    }
    const float foot = area.y + area.height - 24.0f;
    ui.button({area.x + 4.0f, foot, 60.0f, 20.0f}, kEarlier, "UP", false);
    ui.button({area.x + 68.0f, foot, 60.0f, 20.0f}, kLater, "DOWN", false);
    ui.canvas.text_right(area.x + half - 8.0f, foot + 10.0f, Font::kSmall,
                         std::to_string(song_count()) + " SONGS", ui.theme.dim);

    // This song
    const float left = area.x + half + 10.0f;
    const float width = area.x + area.width - left;
    ui.canvas.box({left, area.y, width, kHeight + 4.0f}, 5.0f,
                  {with_opacity(ui.theme.main, 0.5f), with_opacity(ui.theme.main, 0.1f)});
    (void)ui.canvas.text(left + 9.0f, area.y + kHeight / 2.0f + 2.0f, Font::kLarge,
                         ui.canvas.fit(Font::kLarge, song.name, width - 16.0f, false), kWhite);
    ui.place({left, area.y, width, kHeight + 4.0f}, kName, 5.0f);
    constexpr int kButtons = 9;
    constexpr int kIds[kButtons] = {kPlay, kSave, kNew, kSurprise, kImport, kUndo, kSound, kInsert, kRemove};
    const char* const names[kButtons] = {studio.playing() ? "STOP" : "PLAY", "SAVE", "NEW", "SURPRISE", "IMPORT",
                                         "UNDO", "WAV FILE", "ADD", "REMOVE"};
    const float each = width / 5.0f;
    for (int number = 0; number < kButtons; ++number) {
        ui.button({left + static_cast<float>(number % 5) * each,
                   area.y + 32.0f + static_cast<float>(number / 5) * (kHeight + 4.0f), each - 4.0f, kHeight},
                  kIds[number], names[number], number == 0 ? studio.playing() : number == 3 || number == 4);
    }
    const int length = static_cast<int>(song.order.size());
    if (studio.playing() && studio.in_song() && studio.place() != followed_) {
        followed_ = studio.place();
        block_ = followed_ / kBlockSize;
    }
    block_ = std::clamp(block_, 0, std::min(length, kLongestSong - 1) / kBlockSize);
    if (length >= kBlockSize) {
        ui.value({left + 4.0f * each, area.y + 32.0f + kHeight + 4.0f, each - 4.0f, kHeight}, kBlock, "PART",
                 std::to_string(block_ + 1) + "/" + std::to_string(std::min(length, kLongestSong - 1) / kBlockSize + 1));
    }

    // The order of its patterns
    const float top = area.y + 90.0f;
    const auto seconds = static_cast<int>(static_cast<double>(song.order.size()) * kSteps * 15.0 / song.tempo);
    (void)ui.canvas.text(left, top, Font::kSmall, "ORDER OF THE PATTERNS", ui.theme.dim);
    ui.canvas.text_right(left + width - 4.0f, top, Font::kSmall,
                         std::to_string(seconds / 60) + ":" + (seconds % 60 < 10 ? "0" : "")
                             + std::to_string(seconds % 60), ui.theme.second);
    constexpr int kAcross = 8;
    const float cell = width / kAcross;
    const float down = (area.y + area.height - top - 12.0f) / static_cast<float>(kBlockSize / kAcross);
    for (int spot = 0; spot < kBlockSize; ++spot) {
        const int place = block_ * kBlockSize + spot;
        const Area box{left + static_cast<float>(spot % kAcross) * cell,
                       top + 12.0f + static_cast<float>(spot / kAcross) * down, cell - 3.0f, down - 3.0f};
        const bool used = place < static_cast<int>(song.order.size());
        const bool sounds = studio.playing() && studio.in_song() && studio.place() == place;
        const int pattern = used ? song.order[static_cast<std::size_t>(place)] : 0;
        const Color color = track_color(pattern);
        ui.canvas.box(box, 4.0f, !used ? with_opacity(ui.theme.dim, 0.07f)
                          : with_opacity(sounds ? mix(color, kWhite, 0.5f) : color,
                                         sounds ? 0.95f : place == place_ ? 0.7f : 0.35f));
        if (used) {
            ui.label(box, Font::kSmall, std::to_string(pattern + 1), sounds ? kBlack : kWhite);
        } else if (place == static_cast<int>(song.order.size())) {
            ui.label(box, Font::kSmall, "+", ui.theme.dim);
        }
        if (place <= static_cast<int>(song.order.size())) {
            ui.place(box, kPlaceSpot + place);
        }
    }
}

} // namespace chipisizer
