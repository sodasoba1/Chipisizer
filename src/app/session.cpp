#include "app/session.hpp"

#include "platform/music_library.hpp"
#include "platform/paths.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <system_error>
#include <utility>

namespace chipisizer {
namespace {

using recca::platform::join_path;

constexpr char kSuffix[] = ".studio";

// The song from start to end, 16 bits, stereo.
void write_wav(const std::string& path, const synth::Song& song) {
    synth::drop_tiny_numbers();
    std::FILE* const file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) {
        return;
    }
    const auto header = [file](std::uint32_t bytes) {
        std::uint8_t data[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
                                 16, 0, 0, 0, 1, 0, 2, 0, 0x80, 0xBB, 0, 0, 0, 0xEE, 2, 0,
                                 4, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0};
        for (std::size_t i = 0; i < 4u; ++i) {
            data[4u + i] = static_cast<std::uint8_t>((bytes + 36u) >> (8u * i));
            data[40u + i] = static_cast<std::uint8_t>(bytes >> (8u * i));
        }
        (void)std::fwrite(data, 1u, sizeof(data), file);
    };
    header(0u);
    const auto stream = std::make_unique<synth::StudioStream>(song);
    std::vector<float> samples(1600u);
    std::vector<std::uint8_t> bytes(2u * samples.size());
    std::uint32_t written = 0;
    constexpr std::uint32_t kMost = 48000u * 4u * 60u * 20u; // twenty minutes
    for (bool more = true; more && written < kMost;) {
        more = stream->render(samples.data(), samples.size() / 2u);
        for (std::size_t i = 0; i < samples.size(); ++i) {
            const auto value = static_cast<std::int16_t>(
                std::lround(std::clamp(samples[i] * 1.5f, -1.0f, 1.0f) * 32767.0f));
            bytes[2u * i] = static_cast<std::uint8_t>(value & 0xFF);
            bytes[2u * i + 1u] = static_cast<std::uint8_t>((value >> 8) & 0xFF);
        }
        written += static_cast<std::uint32_t>(std::fwrite(bytes.data(), 1u, bytes.size(), file));
    }
    std::rewind(file);
    header(written);
    std::fclose(file);
}

// A song's name as the name of a file
std::string file_name(const std::string& name) {
    std::string result;
    for (const char c : name) {
        const auto byte = static_cast<unsigned char>(c);
        result += byte < 32u || std::string("\\/:*?\"<>|").find(c) != std::string::npos ? '_' : c;
    }
    return result.empty() ? "SONG" : result;
}

} // namespace

int Session::first_drums() const {
    const auto& tracks = studio.song().tracks;
    const auto found = std::find_if(tracks.begin(), tracks.end(), [](const synth::Track& each) {
        return synth::is_drums(each.machine);
    });
    return found == tracks.end() ? -1 : static_cast<int>(found - tracks.begin());
}

int Session::first_melody() const {
    const auto& tracks = studio.song().tracks;
    const auto found = std::find_if(tracks.begin(), tracks.end(), [](const synth::Track& each) {
        return !synth::is_drums(each.machine);
    });
    return found == tracks.end() ? -1 : static_cast<int>(found - tracks.begin());
}

void Session::toggle_play(bool song) {
    if (studio.playing()) {
        studio.stop();
    } else if (song) {
        studio.play_song();
    } else {
        studio.play_pattern(pattern);
    }
}

void Session::silence() {
    studio.stop();
    record = false;
    toys.runs = {};
    arp.clear();
    for (int number = 0; number < synth::kTracks; ++number) {
        studio.all_up(number);
    }
    hold = false;
    chaos.let_go();
    check_clock();
}

void Session::run_toy(int toy) {
    if (toy <= static_cast<int>(synth::Toy::kHarp) || toy >= static_cast<int>(synth::Toy::kCount)) {
        return; // the harp needs a hand
    }
    bool& runs = toys.runs[static_cast<std::size_t>(toy)];
    runs = !runs;
    if (runs && toy == static_cast<int>(synth::Toy::kGrid)
        && std::all_of(toys.cells.begin(), toys.cells.end(), [](const auto& column) {
               return std::none_of(column.begin(), column.end(), [](bool cell) { return cell; });
           })) {
        toys.scatter(chance()); // an empty one would be silent
    }
    if (runs && toy == static_cast<int>(synth::Toy::kBounce) && toys.balls.empty()) {
        toys.throw_ball(0.3f, 0.4f, chance());
        toys.throw_ball(0.7f, 0.6f, chance());
    }
}

void Session::next_machine(int on_track, int direction) {
    if (on_track < 0) {
        return;
    }
    synth::Track& what = song().tracks[static_cast<std::size_t>(on_track)];
    const bool drums = synth::is_drums(what.machine);
    constexpr int kCount = static_cast<int>(synth::Machine::kCount);
    int number = static_cast<int>(what.machine);
    do {
        number = (number + direction + kCount) % kCount;
    } while (!synth::is_offered(static_cast<synth::Machine>(number))
             || (!solo && synth::is_drums(static_cast<synth::Machine>(number)) != drums));
    keys_off(on_track);
    synth::carry_steps(song(), on_track, static_cast<synth::Machine>(number), root);
    what.set_machine(static_cast<synth::Machine>(number));
    what.moves = {};
    synth::apply_preset(what, 0);
}

void Session::next_preset(int direction) {
    const int count = synth::preset_count(current().machine);
    if (count > 0) {
        const int now = synth::find_preset(current());
        synth::apply_preset(current(), now < 0 ? (direction > 0 ? 0 : count - 1) : (now + direction + count) % count);
    }
}

void Session::show_pattern(int number) {
    pattern = (number + synth::kPatterns) % synth::kPatterns;
    if (studio.playing() && !studio.in_song()) {
        studio.next_pattern(pattern);
    }
}

void Session::follow() {
    check_clock();
    if (studio.playing() && studio.in_song()) {
        pattern = studio.pattern();
    }
}

void Session::remember() {
    constexpr std::size_t kMost = 24;
    if (undo_.size() >= kMost) {
        undo_.erase(undo_.begin());
    }
    undo_.push_back(song());
}

void Session::undo() {
    if (!undo_.empty()) {
        song() = std::move(undo_.back());
        undo_.pop_back();
        say("TAKEN BACK");
    }
}

void Session::load(synth::Song song) {
    remember();
    const bool played = studio.playing();
    studio.stop();
    say(song.name);
    studio.set_song(std::move(song));
    pattern = studio.pattern();
    if (played) {
        studio.play_song();
    }
}

void Session::list_files() {
    files.clear();
    std::error_code code;
    if (folder.empty()) {
        return;
    }
    for (std::filesystem::directory_iterator each(folder, code), end; !code && each != end;
         each.increment(code)) {
        const std::string name = each->path().filename().string();
        const std::size_t length = sizeof(kSuffix) - 1u;
        if (name.size() > length && name.compare(name.size() - length, length, kSuffix) == 0) {
            files.push_back(name.substr(0, name.size() - length));
        }
    }
    std::sort(files.begin(), files.end(), [](const std::string& a, const std::string& b) {
        return recca::platform::compare_text(a, b) < 0;
    });
}

bool Session::load_file(const std::string& name) {
    std::string text;
    if (std::FILE* const file = std::fopen(join_path(folder, name + kSuffix).c_str(), "rb")) {
        char part[1024];
        for (std::size_t count = 0; (count = std::fread(part, 1u, sizeof(part), file)) > 0u;) {
            text.append(part, count);
        }
        std::fclose(file);
    }
    synth::Song song;
    if (!synth::from_text(text, song)) {
        say("CANNOT READ " + name);
        return false;
    }
    load(std::move(song));
    return true;
}

void Session::save_file() {
    if (folder.empty()) {
        return;
    }
    std::error_code code;
    std::filesystem::create_directories(folder, code);
    const std::string name = file_name(song().name);
    const std::string text = synth::to_text(song());
    std::FILE* const file = std::fopen(join_path(folder, name + kSuffix).c_str(), "wb");
    bool good = false;
    if (file != nullptr) {
        good = std::fwrite(text.data(), 1u, text.size(), file) == text.size();
        good = std::fclose(file) == 0 && good;
    }
    say(good ? "SAVED " + name + kSuffix : "CANNOT SAVE " + name);
    list_files();
}

void Session::save_sound() {
    if (folder.empty() || !later) {
        return;
    }
    std::error_code code;
    std::filesystem::create_directories(folder, code);
    const std::string name = file_name(song().name) + ".wav";
    later([path = join_path(folder, name), song = song()] { write_wav(path, song); });
    say("WRITING " + name + ". THIS GOES ON IN THE BACKGROUND");
}

void Session::hit(int on_track, int drum, bool accent) {
    synth::Step step;
    step.hits = static_cast<std::uint16_t>(1u << drum);
    step.accents = accent ? step.hits : std::uint16_t{0};
    studio.touch(on_track, step, false);
    if (synth::Step* const here = step_by_hand(on_track)) {
        synth::Step& into = *here;
        into.hits = static_cast<std::uint16_t>(into.hits | step.hits);
        into.accents = static_cast<std::uint16_t>(into.accents | step.accents);
    }
}

Session::Session() {
    studio.on_tick = [this](int step, int tick) {
        if (loops && tick == 1) {
            hold_on();
        }
        arp.tick(step, tick, [this](int note, bool accent, float steps) { tap(arp_track_, note, accent, steps); });
        toys.tick(step, tick);
    };
    toys.play = [this](int degree, bool accent, float steps) {
        const int on = melody_for_toys();
        if (on >= 0) {
            const int low = synth::low_note(song().tracks[static_cast<std::size_t>(on)].machine);
            tap(on, low + root + 12 * toy_octave + synth::scale_note(scale, degree), accent, steps);
        }
    };
    toys.hit = [this](int drum, bool accent) {
        const int on = drums_for_toys();
        if (on >= 0) {
            hit(on, drum, accent);
        }
    };
}

int Session::melody_for_toys() {
    const auto fits = [&](int number) {
        return number >= 0 && !synth::is_drums(song().tracks[static_cast<std::size_t>(number)].machine);
    };
    return fits(toy_track) ? toy_track : fits(track) ? track : first_melody();
}

int Session::drums_for_toys() {
    return toy_drums >= 0 && synth::is_drums(song().tracks[static_cast<std::size_t>(toy_drums)].machine) ? toy_drums : first_drums();
}

synth::Step* Session::step_by_hand(int on_track) {
    if (!record || !studio.playing() || studio.step_of(on_track) < 0) {
        return nullptr;
    }
    synth::Track& to = song().tracks[static_cast<std::size_t>(on_track)];
    int in = studio.pattern();
    int step = studio.step_of(on_track);
    if (loops && studio.nearly_over()) { // it was meant for the next one
        if (++step >= synth::kSteps) {
            step = 0;
            in = song().order[static_cast<std::size_t>(studio.place() + 1) % song().order.size()];
        }
    }
    return &to.patterns[static_cast<std::size_t>(in)][static_cast<std::size_t>(step)];
}

// Once in each step: a key that is still down makes its note longer.
void Session::hold_on() {
    if (held_note_ == 0 || !record || !studio.playing() || studio.step() < 0) {
        return;
    }
    auto& patterns = song().tracks[static_cast<std::size_t>(held_track_)].patterns;
    const int step = studio.step();
    const int in = studio.pattern();
    const auto& order = song().order;
    const int before = step > 0 ? in
        : order[(static_cast<std::size_t>(studio.place()) + order.size() - 1u) % order.size()];
    synth::Step& last = patterns[static_cast<std::size_t>(before)][static_cast<std::size_t>((step + synth::kSteps - 1) % synth::kSteps)];
    synth::Step& now = patterns[static_cast<std::size_t>(in)][static_cast<std::size_t>(step)];
    if (last.note == held_note_ && now.note != held_note_) {
        last.slide = true;
        now = {};
        now.note = static_cast<std::uint8_t>(held_note_);
    }
}

void Session::write_note(int on_track, int note, bool accent) {
    if (synth::Step* const here = step_by_hand(on_track)) {
        synth::Step& into = *here;
        into.note = static_cast<std::uint8_t>(std::clamp(note, 1, 127));
        into.accent = accent;
        into.slide = false;
    }
}

// The clock goes on for the toys while the studio stands still.
void Session::check_clock() { studio.run_free(toys.any() || (arp.on() && arp.plays())); }

void Session::key(int on_track, int note, bool accent) {
    if (!arp.on()) {
        studio.key_down(on_track, note, accent);
        write_note(on_track, note, accent);
        held_note_ = std::clamp(note, 1, 127);
        held_track_ = on_track;
        return;
    }
    if (arp_track_ != on_track) {
        arp.clear();
        arp_track_ = on_track;
    }
    arp.down(note, accent);
    check_clock();
}

void Session::key_up(int on_track, int note) {
    held_note_ = held_note_ == note ? 0 : held_note_;
    arp.up(note);
    studio.key_up(on_track, note); // also if the arpeggiator came on in between
    check_clock();
}

void Session::keys_off(int on_track) {
    held_note_ = 0;
    arp.clear();
    studio.all_up(on_track);
    check_clock();
}

void Session::tap(int on_track, int note, bool accent, float steps) {
    studio.tap(on_track, note, accent, studio.step_length() * static_cast<double>(steps));
    write_note(on_track, note, accent);
}

// --- Sounds ---------------------------------------------------------------------

namespace {

std::vector<std::uint8_t> read_all(const std::string& path) {
    std::vector<std::uint8_t> data;
    constexpr std::size_t kMost = 4u << 20u;
    if (std::FILE* const file = std::fopen(path.c_str(), "rb")) {
        std::uint8_t part[2048];
        for (std::size_t count = 0; data.size() < kMost && (count = std::fread(part, 1u, sizeof(part), file)) > 0u;) {
            data.insert(data.end(), part, part + count);
        }
        std::fclose(file);
    }
    return data;
}

bool ends_with(const std::string& text, const std::string& end) {
    return text.size() > end.size()
        && recca::platform::compare_text(text.substr(text.size() - end.size()), end) == 0;
}

std::string name_of(const std::string& path) {
    const std::size_t slash = path.rfind('/');
    const std::string file = slash == std::string::npos ? path : path.substr(slash + 1u);
    return file.substr(0, file.rfind('.'));
}

} // namespace

std::string Session::sounds_folder() const { return folder.empty() ? "" : join_path(folder, "Sounds"); }

void Session::list_sounds() {
    sounds.clear();
    std::error_code code;
    if (folder.empty()) {
        return;
    }
    constexpr std::size_t kMost = 1000;
    for (std::filesystem::directory_iterator each(sounds_folder(), code), end; !code && each != end && sounds.size() < kMost;
         each.increment(code)) {
        const std::string path = join_path(sounds_folder(), each->path().filename().string());
        if (ends_with(path, ".patch")) {
            const std::vector<std::uint8_t> data = read_all(path);
            Sound sound;
            if (synth::patch_from_text({data.begin(), data.end()}, sound.track, sound.name)) {
                sounds.push_back(std::move(sound));
            }
        }
    }
    std::sort(sounds.begin(), sounds.end(), [](const Sound& a, const Sound& b) {
        return recca::platform::compare_text(a.name, b.name) < 0;
    });
}

void Session::save_sound_as(const std::string& name) {
    if (folder.empty() || name.empty()) {
        return;
    }
    std::error_code code;
    std::filesystem::create_directories(sounds_folder(), code);
    synth::Track& now = current();
    if (now.machine == synth::Machine::kFm1) {
        now.fm.set_name(name);
    }
    const std::string text = synth::patch_to_text(now, name);
    std::FILE* const file = std::fopen(join_path(sounds_folder(), file_name(name) + ".patch").c_str(), "wb");
    bool good = false;
    if (file != nullptr) {
        good = std::fwrite(text.data(), 1u, text.size(), file) == text.size();
        good = std::fclose(file) == 0 && good;
    }
    say(good ? "SAVED THE SOUND " + name : "CANNOT SAVE " + name);
    list_sounds();
}

void Session::use_sound(const synth::Track& from) {
    synth::Track& now = current();
    remember();
    synth::carry_steps(song(), track, from.machine, root);
    now.machine = from.machine;
    std::copy_n(from.knobs.begin(), synth::kMachineKnobs, now.knobs.begin());
    now.fm = from.fm;
    now.wave = from.wave;
    now.moves = from.moves;
}

bool Session::open_sound_file(const std::string& path) {
    const std::vector<std::uint8_t> data = read_all(path);
    if (ends_with(path, ".syx")) {
        std::vector<synth::FmPatch> found = synth::read_sysex(data);
        if (found.empty()) {
            say("NO SOUNDS FOR THE FM-1 IN THIS FILE");
            return false;
        }
        bank = std::move(found);
        bank_name = name_of(path);
        synth::Track sound = current();
        sound.set_machine(synth::Machine::kFm1);
        sound.fm = bank.front();
        use_sound(sound);
        say(std::to_string(bank.size()) + " SOUNDS FROM " + bank_name);
        return true;
    }
    synth::Track sound;
    std::string name;
    if (!synth::patch_from_text({data.begin(), data.end()}, sound, name)) {
        say("CANNOT READ " + name_of(path));
        return false;
    }
    use_sound(sound);
    say(name);
    return true;
}

void Session::say(std::string text) {
    message = std::move(text);
    message_left = 3.0f;
}

std::uint32_t Session::chance() {
    chance_ = chance_ * 1664525u + 1013904223u;
    return chance_ ^ static_cast<std::uint32_t>(
               std::chrono::steady_clock::now().time_since_epoch().count());
}

} // namespace chipisizer
