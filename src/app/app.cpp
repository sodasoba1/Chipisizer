#include "app/app.hpp"

#include "platform/audio_output.hpp"
#include "platform/background_writer.hpp"
#include "platform/canvas.hpp"
#include "platform/canvas_renderer.hpp"
#include "platform/jukebox_page.hpp"
#include "platform/jukebox_player.hpp"
#include "platform/logger.hpp"
#include "platform/music_library.hpp"
#include "platform/paths.hpp"
#include "platform/system_fonts.hpp"
#include "platform/theme.hpp"
#include "platform/ui_parts.hpp"
#include "app/beat_page.hpp"
#include "app/chaos_page.hpp"
#include "app/files_page.hpp"
#include "app/fm_page.hpp"
#include "app/guide_page.hpp"
#include "app/home_page.hpp"
#include "app/joycon.hpp"
#include "app/keys.hpp"
#include "app/look_page.hpp"
#include "app/loop_page.hpp"
#include "app/menu_page.hpp"
#include "app/options_page.hpp"
#include "app/pads_page.hpp"
#include "app/session.hpp"
#include "audio/beat_maker.hpp"
#include "synth/helper.hpp"
#include "synth/module_import.hpp"
#include "app/settings.hpp"
#include "app/song_page.hpp"
#include "app/sound_page.hpp"
#include "app/sounds_page.hpp"
#include "app/studio_page.hpp"
#include "app/toys_page.hpp"
#include "platform/banner.hpp"
#include "app/tracker_page.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <system_error>
#include <thread>
#include <utility>

namespace chipisizer {
namespace {

using namespace recca::platform;
using recca::BeatFile;
using recca::read_bytebeat;

std::string read_text(const std::string& path) {
    std::string text;
    if (std::FILE* const file = std::fopen(path.c_str(), "rb")) {
        char part[1024];
        for (std::size_t count = 0; (count = std::fread(part, 1u, sizeof(part), file)) > 0u;) {
            text.append(part, count);
        }
        std::fclose(file);
    }
    return text;
}

bool write_text(const std::string& path, const std::string& text) {
    std::FILE* const file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) {
        return false;
    }
    const bool written = std::fwrite(text.data(), 1u, text.size(), file) == text.size();
    return std::fclose(file) == 0 && written;
}

// The menu and the pages, one section after the other.
enum Tab { kHome, kJukebox, kFiles, kBeats, kSounds, kKeys, kLoop, kFm, kStudio, kTracker, kPads, kSong, kJam, kGuide, kToys, kChaos, kOptions, kOutput, kLook, kTabs };
constexpr const char* kTabNames[kTabs] = {"MENU", "MUSIC", "FILES", "BYTEBEAT", "SYNTH", "KEYS", "LOOP", "FM-1", "STEPS", "TRACKER", "PADS", "SONG", "CHAOS", "GUIDE",
                                          "TOYS", "CHAOS PAD", "OPTIONS", "AMP", "THEME"};
// Each has a sound of its own, except for the menu and the options.
enum Section { kPlayer, kSynths, kRebirth, kToyBox, kSetup, kMenu, kSections };
constexpr const char* kSectionNames[kSections] = {"PLAYER", "SYNTHS", "REBIRTH", "TOYS", "OPTIONS", ""};
constexpr int kFirstTab[kSections] = {kJukebox, kSounds, kStudio, kToys, kOptions, kHome};
constexpr int kLastTab[kSections] = {kBeats, kFm, kGuide, kChaos, kLook, kHome};

Section section_of(int tab) {
    int section = 0;
    while (tab < kFirstTab[section] || tab > kLastTab[section]) {
        ++section;
    }
    return static_cast<Section>(section);
}

constexpr int kTabSpot = 150000; // + tab
// The chaos pad next to the list of the player
constexpr int kPadSpot = 160000;
enum PadSpot { kPadBefore = kPadSpot + 1, kPadAfter, kPadHold };
constexpr float kPadWidth = 244.0f;
constexpr float kLargePadWidth = 332.0f; // the list is narrow then

constexpr std::int64_t kController = -100; // fingers for the pages that are none
constexpr std::int64_t kMouse = 1000000;

std::string choose_directory(const std::vector<std::string>& directories) {
    std::error_code code;
    for (const std::string& directory : directories) {
        if (std::filesystem::is_directory(directory, code)) {
            return directory;
        }
    }
    if (directories.empty()) {
        return ".";
    }
    std::filesystem::create_directories(directories.front(), code);
    return directories.front();
}

bool starts_with(const std::string& text, const std::string& start) {
    return text.compare(0, start.size(), start) == 0;
}

// Marks are kept with the names of files in the home folder, and whole paths for all others,
// so they stay when the jukebox shows another folder.
struct Names {
    std::string home;
    std::string shown; // by the jukebox

    std::string kept(const std::string& file) const {
        const std::string whole = is_whole_path(file) ? file : join_path(shown, file);
        const std::string root = home.empty() || home.back() == '/' ? home : home + "/";
        return starts_with(whole, root) ? whole.substr(root.size()) : whole;
    }
    // As the jukebox calls it: a whole path if it does not show that file.
    std::string in_list(const std::string& name) const {
        std::string file;
        return listed(name, file) ? file : is_whole_path(name) ? name : join_path(home, name);
    }
    // False if the jukebox does not show that file.
    bool listed(const std::string& name, std::string& file) const {
        const std::string whole = is_whole_path(name) ? name : join_path(home, name);
        const std::string root = shown.empty() || shown.back() == '/' ? shown : shown + "/";
        if (!starts_with(whole, root)) {
            return false;
        }
        file = whole.substr(root.size());
        return !file.empty();
    }
};

class PlayerApp {
public:
    explicit PlayerApp(const PlayerSetup& setup) : setup_(setup), log_(setup.log_path) {}
    ~PlayerApp();
    PlayerApp(const PlayerApp&) = delete;
    PlayerApp& operator=(const PlayerApp&) = delete;

    bool open();
    void run();

private:
    const PlayerSetup& setup_;
    Logger log_;
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    CanvasRenderer canvases_;
    std::vector<std::string> title_; // of the menu, in large letters
    Canvas canvas_;
    JukeboxPage page_;
    PlayerKeys keys_;
    std::string directory_;
    Names names_;
    std::set<std::string> favorites_;                // all, as they are kept
    JukeboxPlayer::BeatChoices beat_choices_;
    std::string wanted_; // a file to play as soon as its folder is known
    std::unique_ptr<MusicScanner> scanner_; // until it is done
    std::string saved_;                     // the text of the settings file
    bool quit_ = false;
    std::unique_ptr<JukeboxPage::Editing> editing_; // the formula

    // Text that the user types in the program's own window, for FIND or a name.
    struct Typing {
        std::string text;
        std::function<void(std::string)> done;
        bool finds = false;
    };
    std::unique_ptr<Typing> typing_;
    std::unique_ptr<Typing> asked_; // starts after the lock is free

    int tab_ = kHome;
    std::array<int, kSections> shown_{kJukebox, kSounds, kStudio, kToys, kOptions, kHome}; // the last page of each section
    Section last_ = kPlayer; // the last one with a sound
    bool patched_ = false;   // what set_links() did
    int shared_tempo_ = 0;   // of all sections, with patching
    std::array<int, kTabs> focus_{}; // of each page, for a controller
    bool by_keys_ = true;            // the last one that did something was no finger
    bool grabbed_ = false;           // the directions change the value under the focus
    float time_ = 0.0f;
    float stick_[2] = {};
    bool playing_ = false; // what on_playing knows

    // A finger on the screen, or the mouse
    struct Finger {
        enum class Does { kTap, kPage, kValue, kScroll, kPad, kBar, kNothing };
        Does does = Does::kNothing;
        Canvas::Spot spot{}; // where it began
        Point start{};
        Point last{};
        float left_over = 0.0f; // of its way
        float since = 0.0f;
        bool long_ago = false;
    };
    std::map<std::int64_t, Finger> fingers_;
    Point pointer_{}; // of the mouse

    // The sound thread uses these too, one at a time.
    std::recursive_mutex lock_; // a page can ask for something that needs it, too
    PlayerSettings settings_;
    JukeboxPlayer player_;
    AudioOutput audio_;
    bool stays_ = false; // no next track while a formula is edited
    Session synths_;
    Session rebirth_;
    Session box_; // the toys

    HomePage home_{box_};
    FilesPage browser_{synths_};
    BeatPage beats_{synths_, player_};
    MenuPage menu_{synths_}; // over the player's list
    SoundsPage sounds_{synths_};
    PadsPage play_{synths_};
    LoopPage loop_{synths_};
    SoundPage output_{synths_, settings_};
    LookPage look_{synths_, settings_};
    FmPage fm_{synths_};
    StudioPage studio_{rebirth_};
    TrackerPage tracker_{rebirth_};
    PadsPage pads_{rebirth_};
    SongPage song_{rebirth_};
    ChaosPage jam_{rebirth_, true};
    GuidePage guide_{rebirth_};
    ChaosPage chaos_{box_};
    ToysPage toys_{box_, chaos_};
    OptionsPage options_{box_, settings_};
    JoyPlayer joy_{synths_};
    bool left_trigger_ = false;
    Motion moved_;        // the last time
    float shaken_ = 0.0f; // seconds until it can be again
    float rumbles_ = 0.0f;

    std::atomic<bool> live_{false}; // something is played by hand, so the sound has to be quick
    std::atomic<bool> stop_{false};
    // How much of its time the sound thread needs, 0..1, lately and at most, for the options
    std::atomic<float> load_{0.0f};
    std::atomic<float> most_load_{0.0f};
    bool events_ = false; // since the last picture
    bool skipped_ = false;
    float drawing_ = 0.0f; // seconds for a picture, averaged
    std::unique_ptr<synth::Helper> helper_;
    std::thread sound_;
    BackgroundWriter files_;

    std::vector<Playlist> playlists_; // with the names that files are kept with
    // The next random beat: a formula, or what makes one.  Without it chance decides.
    struct Beat {
        recca::BeatFile file;
        std::string name;
        int seed = -1;
    };
    std::unique_ptr<Beat> next_beat_;
    int made_track_ = -1; // the last one, which starts again as it was
    Beat made_;
    bool wants_edit_ = false; // the formula, as soon as the lock is free
    // A module on its way to ReBirth
    struct Import {
        synth::ImportedSong song;
        std::string error;
        std::string name;
        bool good = false;
        std::atomic<bool> done{false};
        std::atomic<int> percent{0};
    };
    std::shared_ptr<Import> import_;

    // While somebody works on a bytebeat, no other one comes.
    JukeboxOptions how_to_play() const {
        JukeboxOptions now = settings_.jukebox;
        now.endless = now.endless || tab_ == kBeats;
        return now;
    }
    Page* page() {
        Page* const pages[kTabs] = {&home_, menu_.is_open() ? &menu_ : nullptr, &browser_, &beats_, &sounds_, &play_, &loop_, &fm_, &studio_, &tracker_, &pads_, &song_, &jam_, &guide_,
                                     &toys_, &chaos_, &options_, &output_, &look_};
        return pages[tab_];
    }
    PageLayout layout() const { return PageLayout::whole(canvas_); }
    std::function<void()> thread_start(PlayerThread thread) const;
    void make_sound();
    void scan(std::string directory);
    void check_scan();
    void handle_event(const SDL_Event& event);
    void press(UiKey key);
    void press_page(Page& page, UiKey key);
    void release();
    void finish(PageAction action);
    void show(int tab);
    Section section() const { return section_of(tab_); }
    void next_view(int direction);
    void quiet_others(Section but);
    void set_links();
    void play_button();
    void next_thing(int direction);
    bool is_playing(Section section);
    bool pad_works() const {
        return section() == kToyBox || section() == kRebirth || settings_.patching || (section() == kPlayer && settings_.player_pad);
    }
    // The one that the right stick moves: ReBirth has one of its own.
    ChaosPage& pad() { return section() == kRebirth && !settings_.patching ? jam_ : chaos_; }
    bool pad_on_player() const { return !patched_ && section() == kPlayer && settings_.player_pad; }
    // With a chaos pad the third size is a large pad and not a large player, which would leave no room for it.
    int player_size() const { return settings_.player_pad ? std::min(settings_.player_size, 1) : settings_.player_size; }
    float pad_width() const { return !settings_.player_pad ? 0.0f : settings_.player_size == 2 ? kLargePadWidth : kPadWidth; }
    PageLayout player_layout() const { return JukeboxPage::with_size(layout(), player_size()); }
    JukeboxPlayer::Maker plan_beat(int track);
    void play_beat(int track, Beat beat);
    void load_lists();
    void show_lists();
    void keep_list(std::size_t number);
    void add_to_list(std::size_t number, const std::vector<std::string>& files);
    void new_list(std::vector<std::string> files);
    void drop_list(std::size_t number);
    void open_menu();
    void open_list_menu();
    MenuPage::Sheet menu_sheet();
    void import_song(const std::string& path, int song = 0);
    void check_import();
    void draw_player_pad(const Theme& theme);
    void say(std::string text) { box_.say(std::move(text)); }
    void find();
    void ask();
    void type(const SDL_Event& event);
    void end_typing();
    void finger_down(std::int64_t id, Point at);
    void finger_moves(std::int64_t id, Point at);
    void finger_up(std::int64_t id);
    void check_fingers(float elapsed);
    void choose_folder();
    void use_folder(const std::string& path);
    void play_from(const std::string& folder, const std::string& file);
    void open_song(const std::string& path);
    void show_marks();
    void move_joycon(float elapsed);
    bool joy_event(const SDL_Event& event);
    void set_live();
    void edit_formula();
    void edit(const SDL_Event& event);
    void paste(const std::string& text);
    void save_beat_settings();
    void mark_favorite();
    void keep_favorites();
    void save();
    void draw();
    const Session* message() const; // the one that said something last, or nullptr
    void draw_header(const Theme& theme);
    void draw_page(const Theme& theme, Page& page);
};

PlayerApp::~PlayerApp() {
    stop_ = true;
    if (sound_.joinable()) {
        sound_.join();
    }
    helper_.reset();
    log_.info("sound: load %d%%, at most %d%%, %lu dropouts, %lu times late", static_cast<int>(100.0f * load_),
              static_cast<int>(100.0f * most_load_), audio_.gaps(), audio_.late());
    canvases_.forget();
    if (renderer_ != nullptr) {
        SDL_DestroyRenderer(renderer_);
    }
    if (window_ != nullptr) {
        SDL_DestroyWindow(window_);
    }
}

std::function<void()> PlayerApp::thread_start(PlayerThread thread) const {
    return [&setup = setup_, thread] {
        if (setup.on_thread_start) {
            setup.on_thread_start(thread);
        }
    };
}

bool PlayerApp::open() {
    int width = 1280;
    int height = 720;
    if (setup_.window_size) {
        setup_.window_size(width, height);
    }
    Uint32 flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (setup_.fullscreen) {
        flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
    window_ = SDL_CreateWindow(setup_.name.c_str(), SDL_WINDOWPOS_CENTERED,
                               SDL_WINDOWPOS_CENTERED, width, height, flags);
    if (window_ != nullptr) {
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_PRESENTVSYNC);
    }
    if (renderer_ == nullptr) {
        log_.error("no window: %s", SDL_GetError());
        return false;
    }
    SDL_StopTextInput();
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0"); // fingers come as fingers
    canvas_.set_more_fonts(system_fonts);
    canvas_.set_overlay_face(kCodeFace);
    keys_.set_swapped_names(setup_.swapped_pad_names);
    if (!setup_.settings_path.empty()) {
        settings_ = settings_from_text(read_text(setup_.settings_path));
    }
    saved_ = settings_to_text(settings_);
    player_.list().set_can_find(true);
    if (!setup_.favorites_path.empty()) {
        favorites_ = load_favorites(setup_.favorites_path);
    }
    if (!setup_.beats_path.empty()) {
        beat_choices_ = load_beat_choices(setup_.beats_path);
    }
    (void)audio_.open(log_, thread_start(PlayerThread::kOutput));
    std::vector<std::string> folders;
    std::error_code code;
    for (const std::string& folder : setup_.music_directories) {
        if (std::filesystem::is_directory(folder, code)) {
            folders.push_back(folder);
        }
    }
    browser_.on_thread_start = thread_start(PlayerThread::kScanner);
    browser_.on_folder = [this](const std::string& path) { use_folder(path); };
    browser_.on_music = [this](const std::string& folder, const std::string& file) { play_from(folder, file); };
    browser_.on_sound = [this] { show(kSounds); };
    browser_.on_song = [this](const std::string& path) { open_song(path); };
    browser_.on_import = [this](const std::string& path) { import_song(path); };
    song_.on_import = [this] {
        show(kFiles);
        browser_.importing = true;
        say("CHOOSE A MODULE OR A CHIPTUNE");
    };
    std::vector<std::string> beats;
    for (int kind = 0; kind < static_cast<int>(recca::BeatKind::kCount); ++kind) {
        beats.emplace_back(recca::beat_kind_name(static_cast<recca::BeatKind>(kind)));
    }
    player_.set_made("RANDOM BEATS", std::move(beats), [this](int track) { return plan_beat(track); });
    player_.list().set_game_names("RANDOM BEATS", "BYTEBEAT");
    beats_.on_make = [this](recca::BeatKind kind, int seed) { play_beat(static_cast<int>(kind), {{}, "", seed}); };
    beats_.on_play = [this](const BeatFile& file, const std::string& name) { play_beat(0, {file, name, -1}); };
    beats_.on_type = [this] { wants_edit_ = true; };
    beats_.on_chosen = [this] { save_beat_settings(); };
    beats_.on_sound = [this](int sound) { settings_.channels.beat_sound = sound; };
    options_.set_folders(std::move(folders));
    options_.on_folder = [this] { choose_folder(); };
    options_.on_quit = [this] { quit_ = true; };
    home_.on_open = [this](int card) { show(shown_[static_cast<std::size_t>(card)]); };
    home_.on_exit = [this] { quit_ = true; };
    home_.on_patching = [this] { settings_.patching = !settings_.patching; };
    sounds_.on_send = [this](bool toys) {
        Session& to = toys ? box_ : rebirth_;
        const synth::Track& sound = synths_.current();
        if (toys) {
            to.track = synth::is_drums(sound.machine) ? to.toy_drums : to.toy_track;
        }
        to.keys_off(to.track);
        to.use_sound(sound);
        to.track = toys ? to.toy_track : to.track;
        say(std::string(synth::machine_name(sound.machine)) + (toys ? " PLAYS THE TOYS" : " IS ON TRACK " + std::to_string(to.track + 1) + " OF REBIRTH"));
    };
    for (Session* const each : {&synths_, &rebirth_, &box_}) {
        each->later = [this](std::function<void()> task) { files_.post(std::move(task)); };
        each->ask = [this](const std::string& text, std::function<void(std::string)> done) {
            asked_ = std::make_unique<Typing>(Typing{text, std::move(done), false});
        };
    }
    rebirth_.studio.set_song(synth::demo_song(0));
    synths_.solo = synths_.loops = true;
    LoopPage::prepare(synths_);
    loop_.on_send = [this] {
        const bool plays = synths_.studio.playing();
        rebirth_.load(synths_.song());
        rebirth_.track = synths_.track;
        show(kStudio);
        if (plays) {
            rebirth_.studio.play_song();
        }
        rebirth_.say("ALL LAYERS ARE IN REBIRTH. SAVE THEM ON THE PAGE SONG");
    };
    box_.track = box_.toy_track = 0;
    box_.toy_drums = 1;
    box_.song().tracks[0].set_machine(synth::Machine::kPluck);
    box_.song().tracks[1].set_machine(synth::Machine::kDrums909);
    synth::apply_preset(box_.song().tracks[0], 0);
    box_.song().tempo = 110;
    for (int tab = 0; tab < kTabs; ++tab) {
        tab_ = tab;
        if (page() != nullptr) {
            focus_[static_cast<std::size_t>(tab)] = page()->first_focus();
        }
    }
    tab_ = kHome;
    helper_ = std::make_unique<synth::Helper>(thread_start(PlayerThread::kHelper));
    for (Session* const each : {&synths_, &rebirth_, &box_}) {
        each->studio.set_helper(helper_.get());
    }
    choose_folder();
    sound_ = std::thread([this] {
        thread_start(PlayerThread::kSound)();
        make_sound();
    });
    return true;
}

// --- Sound -------------------------------------------------------------------

// The sound does not wait for the screen, so it goes on while the window is hidden.
void PlayerApp::make_sound() {
    synth::drop_tiny_numbers();
    std::vector<float> samples;
    std::vector<float> studio;
    recca::SoundStage stage;
    recca::SoundRack rack;
    recca::SpeedChanger speed_changer;
    // The queue has to hold what the device takes at once and more for the time until the next
    // piece is ready: the picture has the lock for some milliseconds.  It grows if that was not enough.
    constexpr std::size_t kSpare = 1152u;
    constexpr std::size_t kLiveSpare = 512u;
    constexpr std::size_t kMostSpare = 2112u;
    std::size_t spare = kLiveSpare;
    unsigned long gaps = 0;
    while (!stop_) {
        // Less of it follows a finger more quickly.
        const bool live = live_;
        const std::size_t frames = live ? 400u : 800u;
        const std::size_t enough = 2u * AudioOutput::kDeviceFrames + (live ? spare : std::max(spare, kSpare));
        if (!audio_.is_open() || audio_.waiting() >= enough) {
            SDL_Delay(live ? 1 : 4);
            continue;
        }
        if (const unsigned long now = audio_.gaps(); now != gaps) {
            gaps = now;
            spare = std::min(spare + 400u, kMostSpare);
        }
        audio_.set_lead(enough - AudioOutput::kDeviceFrames);
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        const Uint64 begin = SDL_GetPerformanceCounter();
        const double speed = recca::rack_speed(settings_.rack);
        speed_changer.render(samples, frames, speed, [this](std::vector<float>& into, std::size_t count) {
            player_.render(into, count, how_to_play(), settings_.channels);
        });
        stage.process(samples, settings_.stage);
        if (!settings_.rack.everything) {
            rack.process(samples, settings_.rack);
        }
        set_links();
        const bool on_player = pad_on_player();
        if (on_player) {
            box_.chaos.process(samples, static_cast<float>(box_.song().tempo));
        }
        // The toys first, because the chaos pad is theirs alone without patching.
        for (Session* const each : {&box_, &rebirth_, &synths_}) {
            // ReBirth has a pad of its own, too.
            const bool bends = !patched_ && ((each == &box_ && !on_player) || each == &rebirth_);
            if (each->studio.rests() && (!bends || (each == &rebirth_ && section() != kRebirth))) {
                continue;
            }
            studio.assign(samples.size(), 0.0f);
            if (!each->studio.rests()) {
                each->studio.render(studio.data(), frames);
            }
            if (bends) {
                each->chaos.process(studio, static_cast<float>(each->song().tempo));
            }
            for (std::size_t i = 0; i < samples.size(); ++i) {
                samples[i] += 0.75f * studio[i];
            }
        }
        if (patched_) {
            box_.chaos.process(samples, static_cast<float>(box_.song().tempo));
        }
        if (settings_.rack.everything) {
            rack.process(samples, settings_.rack);
        }
        for (float& sample : samples) { // two at once can be too loud
            constexpr float kFree = 0.8f;
            const float over = std::fabs(sample) - kFree;
            if (over > 0.0f) {
                sample = std::copysign(kFree + (1.0f - kFree) * std::tanh(over / (1.0f - kFree)), sample);
            }
        }
        const float load = static_cast<float>(SDL_GetPerformanceCounter() - begin) / static_cast<float>(SDL_GetPerformanceFrequency())
            * 48000.0f / static_cast<float>(frames);
        load_ = load_ + 0.02f * (load - load_);
        most_load_ = std::max(load, most_load_ * 0.9995f);
        player_.picture().add(samples);
        audio_.push(samples, settings_.volume);
        if (!stays_) {
            player_.advance(how_to_play(), static_cast<float>(static_cast<double>(frames) * speed) / 48000.0f);
        }
    }
}

// Without patching each section is alone.  With it they share a tempo and a clock.
void PlayerApp::set_links() {
    if (patched_ != settings_.patching) {
        patched_ = settings_.patching;
        shared_tempo_ = rebirth_.song().tempo;
        if (patched_) { // ReBirth sets it at first
            synths_.song().tempo = box_.song().tempo = shared_tempo_;
        }
        if (!patched_) {
            quiet_others(last_);
        }
    }
    if (!patched_) {
        return;
    }
    Session* const all[] = {&rebirth_, &box_, &synths_};
    for (const Session* const each : {&rebirth_, &box_, &synths_}) { // the one that changed counts
        if (each->studio.song().tempo != shared_tempo_) {
            shared_tempo_ = each->studio.song().tempo;
            break;
        }
    }
    const Session* leader = nullptr;
    for (Session* const each : all) {
        each->song().tempo = shared_tempo_;
        each->song().swing = rebirth_.song().swing;
        if (leader != nullptr) {
            each->studio.follow_clock(leader->studio);
        } else if (each->studio.playing() || each->studio.runs_free()) {
            leader = each;
        }
    }
}

bool PlayerApp::is_playing(Section section) {
    switch (section) {
    case kPlayer: return player_.list().current() != nullptr && !player_.list().paused();
    case kSynths: return synths_.sounds_alone();
    case kRebirth: return rebirth_.studio.playing();
    case kToyBox: return box_.toys.any();
    default: return false;
    }
}

void PlayerApp::quiet_others(Section but) {
    if (but != kPlayer && is_playing(kPlayer)) {
        player_.list().toggle(settings_.jukebox); // it can go on from here
    }
    if (but != kSynths) {
        synths_.silence();
    }
    if (but != kRebirth) {
        rebirth_.silence();
    }
    if (but != kToyBox) {
        box_.silence();
    }
}

// --- Files -------------------------------------------------------------------

void PlayerApp::scan(std::string directory) {
    directory_ = std::move(directory);
    log_.info("music folder: %s", directory_.c_str());
    scanner_ = std::make_unique<MusicScanner>(directory_, thread_start(PlayerThread::kScanner));
    names_.shown = directory_;
    show_marks();
}

// The marks of the files that the jukebox shows now
void PlayerApp::show_marks() {
    std::set<std::string> favorites;
    JukeboxPlayer::BeatChoices choices;
    std::string file;
    for (const std::string& name : favorites_) {
        favorites.insert(names_.in_list(name));
    }
    for (const auto& choice : beat_choices_) {
        if (names_.listed(choice.first, file)) {
            choices[file] = choice.second;
        }
    }
    const std::lock_guard<std::recursive_mutex> guard(lock_);
    player_.list().set_favorites(std::move(favorites));
    player_.set_beat_choices(std::move(choices));
    show_lists();
}

// Called with the lock, from the FILES page.
void PlayerApp::use_folder(const std::string& path) {
    settings_.music_path = path;
    save();
    if (path != directory_ || scanner_ != nullptr) {
        scan(path);
    }
    say("THE JUKEBOX SHOWS " + path);
    show(kJukebox);
}

void PlayerApp::play_from(const std::string& folder, const std::string& file) {
    const std::string whole = join_path(folder, file);
    const std::string root = directory_.empty() || directory_.back() == '/' ? directory_ : directory_ + "/";
    if (starts_with(whole, root) && scanner_ == nullptr
        && player_.list().play_file(settings_.jukebox, whole.substr(root.size()))) {
        say("PLAYING " + file);
        return;
    }
    wanted_ = whole; // only for now: the next start shows the music folder again
    scan(folder);
    say("READING THIS FOLDER");
}

void PlayerApp::open_song(const std::string& path) {
    synth::Song song;
    if (synth::from_text(read_text(path), song)) {
        rebirth_.load(std::move(song));
        show(kStudio);
    } else {
        say("CANNOT READ THIS SONG");
    }
}

void PlayerApp::choose_folder() {
    std::vector<std::string> folders;
    std::error_code code;
    for (const std::string& folder : setup_.music_directories) {
        if (std::filesystem::is_directory(folder, code)) {
            folders.push_back(folder);
        }
    }
    names_.home = settings_.folder > 0 && settings_.folder <= static_cast<int>(folders.size())
        ? folders[static_cast<std::size_t>(settings_.folder - 1)] : choose_directory(setup_.music_directories);
    browser_.set_places(setup_.roots.empty() ? std::vector<std::string>{"/"} : setup_.roots, names_.home);
    // Songs and sounds of the studio stay in one place, whatever the jukebox shows.
    const std::string songs = join_path(names_.home, "Chipisizer songs");
    if (songs != rebirth_.folder) {
        synths_.folder = rebirth_.folder = box_.folder = songs;
        rebirth_.list_files();
        synths_.list_sounds();
        load_lists();
    }
    const bool other = !settings_.music_path.empty() && std::filesystem::is_directory(settings_.music_path, code);
    const std::string wanted = other ? settings_.music_path : names_.home;
    if (wanted != directory_) {
        scan(wanted);
    }
}

void PlayerApp::check_scan() {
    const MusicFiles files = scanner_ == nullptr ? nullptr : scanner_->result();
    if (files == nullptr) {
        return;
    }
    scanner_.reset();
    log_.info("%zu files", files->files.size());
    const std::lock_guard<std::recursive_mutex> guard(lock_);
    player_.stop();
    player_.set_files(files);
    player_.list().open(settings_.jukebox);
    if (const std::string file = std::exchange(wanted_, {}); !file.empty()) {
        const std::string root = directory_.back() == '/' ? directory_ : directory_ + "/";
        if (starts_with(file, root) && player_.list().play_file(settings_.jukebox, file.substr(root.size()))) {
            say("PLAYING " + file.substr(root.size()));
        }
    }
}

void PlayerApp::save() {
    const std::string text = settings_to_text(settings_);
    if (setup_.settings_path.empty() || text == saved_) {
        return;
    }
    saved_ = text;
    files_.post([this, text] {
        if (!write_text(setup_.settings_path, text)) {
            log_.error("cannot write %s", setup_.settings_path.c_str());
        }
    });
}

void PlayerApp::mark_favorite() {
    if (player_.list().toggle_favorite(settings_.jukebox)) {
        keep_favorites();
    }
}

void PlayerApp::keep_favorites() {
    if (setup_.favorites_path.empty()) {
        return;
    }
    favorites_.clear(); // the list has all of them
    for (const std::string& now : player_.list().favorites()) {
        favorites_.insert(names_.kept(now));
    }
    files_.post([this, favorites = favorites_] {
        if (!save_favorites(setup_.favorites_path, favorites)) {
            log_.error("cannot write %s", setup_.favorites_path.c_str());
        }
    });
}

// --- Playlists -----------------------------------------------------------------

void PlayerApp::load_lists() {
    playlists_ = load_playlists(join_path(rebirth_.folder, "Playlists"));
    show_lists();
}

// The player's list gets them with the names that it has for its files.
void PlayerApp::show_lists() {
    std::vector<Playlist> lists = playlists_;
    for (Playlist& list : lists) {
        for (std::string& file : list.files) {
            file = names_.in_list(file);
        }
    }
    const std::lock_guard<std::recursive_mutex> guard(lock_);
    player_.list().set_playlists(std::move(lists));
    if (settings_.jukebox.show == JukeboxShow::kPlaylists) {
        player_.list().refresh(settings_.jukebox);
        if (player_.list().open_playlist() >= 0) {
            player_.list().requeue();
        }
    }
}

void PlayerApp::keep_list(std::size_t number) {
    show_lists();
    files_.post([this, folder = join_path(rebirth_.folder, "Playlists"), list = playlists_[number]] {
        if (!save_playlist(folder, list)) {
            log_.error("cannot write the playlist %s", list.name.c_str());
        }
    });
}

// files: as the player's list calls them
void PlayerApp::add_to_list(std::size_t number, const std::vector<std::string>& files) {
    if (number >= playlists_.size()) {
        return;
    }
    constexpr std::size_t kMost = 5000;
    std::vector<std::string>& into = playlists_[number].files;
    std::set<std::string> known(into.begin(), into.end());
    std::size_t added = 0;
    for (const std::string& file : files) {
        const std::string name = names_.kept(file);
        if (into.size() < kMost && known.insert(name).second) {
            into.push_back(name);
            ++added;
        }
    }
    say(added == 0u ? "ALREADY IN " + playlists_[number].name
                    : std::to_string(added) + (added == 1u ? " TRACK" : " TRACKS") + " ADDED TO " + playlists_[number].name);
    keep_list(number);
}

namespace {

// A name for a playlist that can be the name of a file.  Empty if there is nothing left of it.
std::string list_name(const std::string& text) {
    std::string name;
    for (const char c : text) {
        name += static_cast<unsigned char>(c) < 32u || std::string("\\/:*?\"<>|").find(c) != std::string::npos ? '_' : c;
    }
    while (!name.empty() && (name.back() == ' ' || name.back() == '.')) {
        name.pop_back();
    }
    while (!name.empty() && (name.front() == ' ' || name.front() == '.')) {
        name.erase(0u, 1u);
    }
    return name;
}

bool same_name(const std::vector<Playlist>& lists, const std::string& name) {
    return std::any_of(lists.begin(), lists.end(), [&](const Playlist& each) { return compare_text(each.name, name) == 0; });
}

} // namespace

void PlayerApp::new_list(std::vector<std::string> files) {
    int number = 1;
    while (same_name(playlists_, "PLAYLIST " + std::to_string(number))) {
        ++number;
    }
    asked_ = std::make_unique<Typing>(Typing{"PLAYLIST " + std::to_string(number), [this, files = std::move(files)](const std::string& text) {
        const std::string name = list_name(text);
        if (name.empty() || same_name(playlists_, name)) {
            say(name.empty() ? "NO NAME, NO PLAYLIST" : "THERE IS ONE WITH THIS NAME");
            return;
        }
        playlists_.push_back({name, {}});
        if (files.empty()) {
            say("MADE " + name);
            keep_list(playlists_.size() - 1u);
        } else {
            add_to_list(playlists_.size() - 1u, files);
        }
    }, false});
}

// Its file stays with another end, so nothing is lost.
void PlayerApp::drop_list(std::size_t number) {
    const std::string path = join_path(join_path(rebirth_.folder, "Playlists"), playlists_[number].name + ".m3u");
    say(playlists_[number].name + " IS GONE. ITS FILE ENDS WITH .OLD NOW");
    playlists_.erase(playlists_.begin() + static_cast<std::ptrdiff_t>(number));
    show_lists();
    files_.post([path] {
        std::error_code code;
        std::filesystem::remove(path + ".old", code);
        std::filesystem::rename(path, path + ".old", code);
    });
}

void PlayerApp::open_list_menu() {
    const std::vector<std::string> files = player_.list().chosen_files(settings_.jukebox);
    menu_.show([this, files] {
        MenuPage::Sheet sheet;
        sheet.title = files.size() == 1u ? "ADD " + music_title(files.front()) + " TO" : "ADD " + std::to_string(files.size()) + " TRACKS TO";
        sheet.items.push_back({"A NEW PLAYLIST", "", "", [this, files] {
            menu_.close();
            new_list(files);
        }, {}});
        for (std::size_t number = 0; number < playlists_.size(); ++number) {
            sheet.items.push_back({playlists_[number].name, std::to_string(playlists_[number].files.size()), "", [this, files, number] {
                menu_.close();
                add_to_list(number, files);
            }, {}});
        }
        return sheet;
    }, [this] { open_menu(); });
}

void PlayerApp::open_menu() {
    menu_.show([this] { return menu_sheet(); });
}

// What can be done with the row under the cursor, and how the player looks
MenuPage::Sheet PlayerApp::menu_sheet() {
    MenuPage::Sheet sheet;
    Jukebox& list = player_.list();
    const auto add = [&](std::string name, std::string value, std::string help, std::function<void()> use, std::function<void(int)> change = {}) {
        sheet.items.push_back({std::move(name), std::move(value), std::move(help), std::move(use), std::move(change)});
    };
    const bool lists = settings_.jukebox.show == JukeboxShow::kPlaylists;
    const bool in_view = page_.shows_view();
    const std::string file = in_view ? (list.current() == nullptr ? std::string() : list.current()->choice.file) : list.chosen_file();
    const int entry = in_view || !lists ? -1 : list.chosen_entry();
    const int number = in_view || !lists ? -1 : list.chosen_playlist();
    const bool on_list = number >= 0 && number < static_cast<int>(playlists_.size()) && list.open_playlist() < 0;
    sheet.title = !file.empty() ? music_title(file) : on_list ? playlists_[static_cast<std::size_t>(number)].name : "PLAYER";
    if (!file.empty()) {
        const bool marked = list.favorites().count(file) != 0u;
        add("FAVORITE", marked ? "YES" : "NO", "A FINGER THAT STAYS ON A TRACK DOES THE SAME", [this, file] {
            auto favorites = player_.list().favorites();
            if (favorites.erase(file) == 0u) {
                favorites.insert(file);
            }
            player_.list().set_favorites(std::move(favorites));
            keep_favorites();
        });
    }
    if (!in_view && !list.chosen_files(settings_.jukebox).empty() && !on_list) {
        add("ADD TO A PLAYLIST", "", "A TRACK, OR ALL IN A FOLDER", [this] { open_list_menu(); });
    }
    if (entry >= 0) {
        const auto place = static_cast<std::size_t>(entry);
        const auto which = static_cast<std::size_t>(number);
        const auto move = [this, place, which, file](int by) {
            std::vector<std::string>& files = playlists_[which].files;
            const std::size_t to = place + static_cast<std::size_t>(by);
            if (place < files.size() && to < files.size()) {
                std::swap(files[place], files[to]);
                keep_list(which);
                player_.list().show_file(file);
            }
        };
        add("MOVE IT", std::to_string(entry + 1), "LEFT: EARLIER   RIGHT: LATER", {}, move);
        add("TAKE IT OUT OF " + playlists_[which].name, "", "THE FILE ITSELF STAYS", [this, place, which] {
            menu_.close();
            std::vector<std::string>& files = playlists_[which].files;
            if (place < files.size()) {
                files.erase(files.begin() + static_cast<std::ptrdiff_t>(place));
                keep_list(which);
            }
        });
    }
    if (on_list) {
        const auto which = static_cast<std::size_t>(number);
        add("GIVE IT ANOTHER NAME", "", "", [this, which] {
            menu_.close();
            asked_ = std::make_unique<Typing>(Typing{playlists_[which].name, [this, which](const std::string& text) {
                const std::string name = list_name(text);
                if (which < playlists_.size() && !name.empty() && !same_name(playlists_, name)) {
                    const Playlist old = playlists_[which];
                    drop_list(which);
                    playlists_.insert(playlists_.begin() + static_cast<std::ptrdiff_t>(which), {name, old.files});
                    keep_list(which);
                    say(old.name + " IS " + name + " NOW");
                }
            }, false});
        });
        add("REMOVE THIS PLAYLIST", "", "THE MUSIC STAYS, AND SO DOES THE LIST, AS .M3U.OLD", [this, which] {
            menu_.show([this, which] {
                MenuPage::Sheet sure;
                sure.title = which < playlists_.size() ? "REMOVE " + playlists_[which].name + "?" : "";
                sure.items.push_back({"NO, KEEP IT", "", "", [this] { menu_.close(); }, {}});
                sure.items.push_back({"YES, REMOVE IT", "", "", [this, which] {
                    menu_.close();
                    if (which < playlists_.size()) {
                        drop_list(which);
                    }
                }, {}});
                return sure;
            }, [this] { open_menu(); });
        });
    }
    if (synth::can_import(file) || synth::can_import_chip(file)) {
        // The song of the file that plays
        const Jukebox::Track* const plays = list.current();
        const bool this_one = plays != nullptr && plays->choice.file == file && plays->number.songs > 1;
        const int song = this_one ? plays->number.song : 0;
        add("OPEN IN REBIRTH", this_one ? "SONG " + std::to_string(song) + " OF " + std::to_string(plays->number.songs) : "",
            "ITS NOTES BECOME STEPS IN THE TRACKER", [this, file, song] {
            menu_.close();
            import_song(is_whole_path(file) ? file : join_path(directory_, file), song);
        });
    }
    if (player_.bytebeat() != nullptr) {
        add("TURN ITS NUMBERS", "", "THE PAGE BYTEBEAT, FOR THE FORMULA THAT PLAYS", [this] { show(kBeats); });
    }
    if (!in_view) {
        add(lists ? "SHOW ALL MUSIC" : "SHOW THE PLAYLISTS", "", "", [this, lists] {
            menu_.close();
            settings_.jukebox.show = lists ? JukeboxShow::kAll : JukeboxShow::kPlaylists;
            player_.list().refresh(settings_.jukebox);
            player_.list().point(Jukebox::Focus::kTracks);
        });
        constexpr const char* kSizes[JukeboxPage::kSizes] = {"SMALL, A LONG LIST", "NORMAL", "LARGE PICTURES"};
        add("PLAYER", settings_.player_pad && settings_.player_size == 2 ? "A LARGE CHAOS PAD" : kSizes[settings_.player_size], "", {}, [this](int by) {
            settings_.player_size = (settings_.player_size + by + JukeboxPage::kSizes) % JukeboxPage::kSizes;
        });
        add("CHAOS PAD", settings_.player_pad ? chaos_.effect() : "OFF", "BENDS THE MUSIC. FINGER OR RIGHT STICK; PRESS THE STICK TO HOLD IT", [this] { finish(PageAction::kPad); },
            [this](int by) {
                if (!settings_.player_pad) {
                    finish(PageAction::kPad);
                } else {
                    chaos_.next_effect(by);
                }
            });
        if (settings_.player_pad) {
            add("TEMPO OF THE PAD", std::to_string(box_.song().tempo), "FOR STUTTER, GATE AND ECHO", {}, [this](int by) {
                box_.song().tempo = std::clamp(box_.song().tempo + by, synth::kSlowest, synth::kFastest);
            });
        }
    }
    add("TIME", settings_.time_left ? "THAT IS LEFT" : "THAT WENT BY", "A TAP ON THE TIME DOES THE SAME", {}, [this](int) { settings_.time_left = !settings_.time_left; });
    add(setting_label(SettingRow::kTracksEnd), setting_value(settings_, SettingRow::kTracksEnd), setting_help(SettingRow::kTracksEnd), {},
        [this](int by) { change_setting(settings_, SettingRow::kTracksEnd, by); });
    return sheet;
}

// --- Random beats -----------------------------------------------------------------

void PlayerApp::play_beat(int track, Beat beat) {
    next_beat_ = std::make_unique<Beat>(std::move(beat));
    player_.list().play_game(track);
}

// Called with the lock when one of them starts.
JukeboxPlayer::Maker PlayerApp::plan_beat(int track) {
    if (next_beat_ != nullptr) {
        made_ = std::move(*next_beat_);
        next_beat_.reset();
    } else if (track != made_track_) { // otherwise it starts again
        made_ = {{}, "", static_cast<int>((box_.chance() >> 7u) % static_cast<unsigned>(recca::kBeatSeeds))};
    }
    made_track_ = track;
    const auto kind = static_cast<recca::BeatKind>(track);
    if (made_.name.empty()) {
        const std::string digits = std::to_string(made_.seed);
        made_.name = std::string(recca::beat_kind_name(kind)) + " " + std::string(4u - std::min<std::size_t>(digits.size(), 4u), '0') + digits;
    }
    if (made_.seed >= 0) {
        beats_.show_made(kind, made_.seed);
    }
    player_.list().rename_current(made_.name);
    return [kind, beat = made_]() -> std::unique_ptr<recca::MusicStream> {
        std::string error;
        return recca::Bytebeat::create(beat.file.code.empty() ? recca::make_beat(kind, beat.seed) : beat.file, error);
    };
}

// --- Modules for ReBirth -------------------------------------------------------------

void PlayerApp::import_song(const std::string& path, int song) {
    if (import_ != nullptr) {
        say("STILL BUSY WITH ANOTHER ONE");
        return;
    }
    say("READING ITS NOTES");
    import_ = std::make_shared<Import>();
    import_->name = music_title(path);
    files_.post([this, import = import_, path, song] {
        if (synth::can_import_chip(path)) {
            SongNumber number;
            const std::unique_ptr<recca::MusicStream> music = open_music(path, song, false, number);
            import->error = "CANNOT READ THIS FILE";
            constexpr double kSeconds = 150.0;
            import->good = music != nullptr
                && synth::import_chip_music(*music, kSeconds, import->name, import->song, import->error, [&](float part) {
                       import->percent = static_cast<int>(100.0f * part);
                       SDL_Delay(1); // the picture is on the same core
                       return !stop_;
                   });
            import->done = true;
            return;
        }
        std::vector<std::uint8_t> data;
        constexpr std::size_t kMost = 64u << 20u;
        if (std::FILE* const file = std::fopen(path.c_str(), "rb")) {
            std::vector<std::uint8_t> part(65536u);
            for (std::size_t count = 0; data.size() < kMost && (count = std::fread(part.data(), 1u, part.size(), file)) > 0u;) {
                data.insert(data.end(), part.begin(), part.begin() + static_cast<std::ptrdiff_t>(count));
            }
            std::fclose(file);
        }
        import->good = synth::import_module(data, import->song, import->error);
        import->done = true;
    });
}

void PlayerApp::check_import() {
    if (import_ != nullptr && !import_->done && import_->percent > 0) {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        say("LISTENING TO THE CHIP: " + std::to_string(import_->percent) + "%");
    }
    if (import_ == nullptr || !import_->done) {
        return;
    }
    const std::shared_ptr<Import> done = std::move(import_);
    import_ = nullptr;
    const std::lock_guard<std::recursive_mutex> guard(lock_);
    if (!done->good) {
        say(done->error);
        return;
    }
    synth::ImportedSong& made = done->song;
    made.song.name = made.song.name == "IMPORTED" ? done->name : made.song.name;
    if (tab_ == kFiles) {
        shown_[kPlayer] = kJukebox;
    }
    rebirth_.load(std::move(made.song));
    rebirth_.track = 0;
    show(kTracker);
    // Heard at once, and at a track that has something
    for (int track = 0; track < synth::kTracks; ++track) {
        const auto& steps = rebirth_.song().tracks[static_cast<std::size_t>(track)].patterns[rebirth_.song().order.front()];
        if (std::any_of(steps.begin(), steps.end(), [](const synth::Step& step) { return !step.empty(); })) {
            rebirth_.track = track;
            break;
        }
    }
    rebirth_.studio.play_song();
    std::string text = std::to_string(made.notes - made.left_out) + " NOTES";
    text += made.left_out > 0 ? ", " + std::to_string(made.left_out) + " LEFT OUT" : "";
    rebirth_.say(text + (made.cut ? ". IT IS LONGER THAN 128 PATTERNS, SO THE END IS MISSING" : ". IT PLAYS FROM THE START NOW"));
}

// --- Keys --------------------------------------------------------------------

void PlayerApp::find() {
    asked_ = std::make_unique<Typing>(Typing{player_.list().found_text(), [this](std::string text) {
        player_.list().find(settings_.jukebox, text);
    }, true});
}

// Without the lock, because the system's keyboard takes its time.
void PlayerApp::ask() {
    if (std::exchange(wants_edit_, false)) {
        if (!setup_.ask_text) { // it is typed on the large picture
            const std::lock_guard<std::recursive_mutex> guard(lock_);
            if (player_.bytebeat() != nullptr) {
                show(kJukebox);
                page_.show_view(true);
            }
        }
        edit_formula();
    }
    if (asked_ == nullptr) {
        return;
    }
    const std::unique_ptr<Typing> now = std::move(asked_);
    if (!setup_.ask_text) {
        typing_ = std::make_unique<Typing>(std::move(*now));
        SDL_StartTextInput();
        return;
    }
    if (setup_.ask_text(now->text, now->finds ? "Part of a name" : "A name", 40)) {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        now->done(now->text);
    }
}

void PlayerApp::end_typing() {
    const std::unique_ptr<Typing> now = std::move(typing_);
    SDL_StopTextInput();
    const std::lock_guard<std::recursive_mutex> guard(lock_);
    now->done(now->text);
}

void PlayerApp::type(const SDL_Event& event) {
    std::string& text = typing_->text;
    if (event.type == SDL_TEXTINPUT) {
        text += event.text.text;
    } else if (event.key.keysym.sym == SDLK_BACKSPACE && !text.empty()) {
        // A letter can be more than one byte.
        while (text.size() > 1u && (static_cast<unsigned char>(text.back()) & 0xC0u) == 0x80u) {
            text.pop_back();
        }
        text.pop_back();
    } else if (event.key.keysym.sym == SDLK_RETURN || event.key.keysym.sym == SDLK_ESCAPE
               || (typing_->finds && event.key.keysym.sym == SDLK_DOWN)) {
        end_typing();
        return;
    } else {
        return;
    }
    if (typing_->finds) { // the list follows each letter
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        typing_->done(text);
    }
}

void PlayerApp::save_beat_settings() {
    if (setup_.beats_path.empty()) {
        return;
    }
    for (const auto& choice : player_.beat_choices()) {
        beat_choices_[names_.kept(choice.first)] = choice.second;
    }
    files_.post([this, choices = beat_choices_] {
        if (!save_beat_choices(setup_.beats_path, choices)) {
            log_.error("cannot write %s", setup_.beats_path.c_str());
        }
    });
}

void PlayerApp::edit_formula() {
    std::string text;
    {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        if (player_.bytebeat() == nullptr) {
            return;
        }
        text = player_.bytebeat()->code();
        stays_ = !setup_.ask_text;
    }
    if (!setup_.ask_text) {
        editing_ = std::make_unique<JukeboxPage::Editing>();
        editing_->cursor = text.size();
        editing_->text = std::move(text);
        SDL_StartTextInput();
        return;
    }
    constexpr int kMostLetters = 500; // of the system's keyboard
    if (text.size() > static_cast<std::size_t>(kMostLetters)) {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        say("TOO LONG FOR THE KEYBOARD. TURN ITS NUMBERS ON THE PAGE BYTEBEAT");
        return;
    }
    if (setup_.ask_text(text, "A formula with t", kMostLetters)) {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        std::string error;
        if (player_.change_formula(text, error)) {
            player_.save_formula();
        }
    }
}

// Each change is heard at once, as soon as the formula works again.
void PlayerApp::edit(const SDL_Event& event) {
    JukeboxPage::Editing& now = *editing_;
    const auto inside_letter = [&](std::size_t at) {
        return at < now.text.size() && (static_cast<unsigned char>(now.text[at]) & 0xC0u) == 0x80u;
    };
    const auto before = [&](std::size_t at) {
        do {
            at -= at > 0u ? 1u : 0u;
        } while (inside_letter(at));
        return at;
    };
    const auto after = [&](std::size_t at) {
        do {
            at += at < now.text.size() ? 1u : 0u;
        } while (inside_letter(at));
        return at;
    };
    const auto insert = [&](const std::string& text) {
        now.text.insert(now.cursor, text);
        now.cursor += text.size();
    };
    const std::string old = now.text;
    if (event.type == SDL_TEXTINPUT) {
        insert(event.text.text);
    } else {
        const bool control = (event.key.keysym.mod & (KMOD_CTRL | KMOD_GUI)) != 0;
        const auto line_start = [&](std::size_t at) {
            const std::size_t end = at == 0u ? std::string::npos : now.text.rfind('\n', at - 1u);
            return end == std::string::npos ? 0u : end + 1u;
        };
        const auto line_end = [&](std::size_t at) { return std::min(now.text.find('\n', at), now.text.size()); };
        switch (event.key.keysym.sym) {
        case SDLK_LEFT: now.cursor = before(now.cursor); break;
        case SDLK_RIGHT: now.cursor = after(now.cursor); break;
        case SDLK_HOME: now.cursor = control ? 0u : line_start(now.cursor); break;
        case SDLK_END: now.cursor = control ? now.text.size() : line_end(now.cursor); break;
        case SDLK_UP: {
            const std::size_t start = line_start(now.cursor);
            if (start > 0u) {
                const std::size_t above = line_start(start - 1u);
                now.cursor = std::min(above + (now.cursor - start), start - 1u);
            }
            break;
        }
        case SDLK_DOWN: {
            const std::size_t end = line_end(now.cursor);
            if (end < now.text.size()) {
                now.cursor = std::min(end + 1u + (now.cursor - line_start(now.cursor)), line_end(end + 1u));
            }
            break;
        }
        case SDLK_RETURN: insert("\n"); break;
        case SDLK_F5: case SDLK_AUDIOPLAY: {
            const std::lock_guard<std::recursive_mutex> guard(lock_);
            player_.list().toggle(settings_.jukebox);
            break;
        }
        case SDLK_BACKSPACE: {
            const std::size_t start = before(now.cursor);
            now.text.erase(start, now.cursor - start);
            now.cursor = start;
            break;
        }
        case SDLK_DELETE: now.text.erase(now.cursor, after(now.cursor) - now.cursor); break;
        case SDLK_c:
            if (control) {
                SDL_SetClipboardText(now.text.c_str());
            }
            break;
        case SDLK_a: // the whole text goes, for a new one
            if (control) {
                now.text.clear();
                now.cursor = 0u;
            }
            break;
        case SDLK_v:
            if (control) {
                if (char* const text = SDL_GetClipboardText()) {
                    paste(text);
                    SDL_free(text);
                }
            }
            break;
        case SDLK_ESCAPE: {
            editing_.reset();
            SDL_StopTextInput();
            const std::lock_guard<std::recursive_mutex> guard(lock_);
            player_.save_formula();
            stays_ = false;
            return;
        }
        default: break;
        }
    }
    while (inside_letter(now.cursor)) {
        --now.cursor;
    }
    if (now.text != old) {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        now.error.clear();
        (void)player_.change_formula(now.text, now.error);
    }
}

// A formula, or a link to one.
void PlayerApp::paste(const std::string& text) {
    BeatFile file;
    std::string error;
    if (recca::has_beat_link(text) && read_bytebeat(text, file, error)) {
        editing_->text = file.code;
        editing_->cursor = file.code.size();
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        player_.choose_beat_settings(file.settings);
        return;
    }
    for (const char c : text) {
        if (c != '\r') {
            editing_->text.insert(editing_->cursor++, 1u, c);
        }
    }
}

void PlayerApp::handle_event(const SDL_Event& event) {
    if (event.type == SDL_QUIT) {
        quit_ = true;
    } else if (event.type == SDL_DROPFILE) {
        std::error_code code;
        if (std::filesystem::is_directory(event.drop.file, code)) {
            scan(event.drop.file);
        }
        SDL_free(event.drop.file);
    } else if (editing_ != nullptr && (event.type == SDL_TEXTINPUT || event.type == SDL_KEYDOWN)) {
        edit(event);
    } else if (typing_ != nullptr && (event.type == SDL_TEXTINPUT || event.type == SDL_KEYDOWN)) {
        type(event);
    } else if (event.type == SDL_FINGERDOWN || event.type == SDL_FINGERMOTION || event.type == SDL_FINGERUP) {
        const Point at{event.tfinger.x * canvas_.width(), event.tfinger.y * canvas_.height()};
        if (event.type == SDL_FINGERDOWN) {
            finger_down(event.tfinger.fingerId, at);
        } else if (event.type == SDL_FINGERMOTION) {
            finger_moves(event.tfinger.fingerId, at);
        } else {
            finger_up(event.tfinger.fingerId);
        }
    } else if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP
               || event.type == SDL_MOUSEMOTION) {
        int width = 1;
        int height = 1;
        SDL_GetWindowSize(window_, &width, &height);
        const bool moves = event.type == SDL_MOUSEMOTION;
        const Point at{static_cast<float>(moves ? event.motion.x : event.button.x) * canvas_.width()
                           / static_cast<float>(std::max(width, 1)),
                       static_cast<float>(moves ? event.motion.y : event.button.y) * canvas_.height()
                           / static_cast<float>(std::max(height, 1))};
        pointer_ = at;
        if (moves) {
            finger_moves(kMouse, at);
        } else if (event.button.button == SDL_BUTTON_LEFT && event.type == SDL_MOUSEBUTTONDOWN) {
            finger_down(kMouse, at);
        } else if (event.button.button == SDL_BUTTON_LEFT) {
            finger_up(kMouse);
        }
    } else if (event.type == SDL_MOUSEWHEEL && page() != nullptr) {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        if (const Canvas::Spot* const spot = spot_at(canvas_.spots(), pointer_);
            spot != nullptr && page()->row_height(spot->what) > 0.0f) {
            page()->scroll(spot->what, -3 * event.wheel.y);
        }
    } else if (event.type == SDL_MOUSEWHEEL && tab_ == kJukebox) {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        if (page_.shows_view()) {
            page_.scroll_code(-3 * event.wheel.y);
        } else {
            player_.list().scroll(-3 * event.wheel.y);
        }
    } else if (event.type == SDL_CONTROLLERBUTTONDOWN && event.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSTICK) {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        joy_.set_on(!joy_.on());
        set_live();
    } else if (event.type == SDL_CONTROLLERBUTTONDOWN && event.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSTICK) {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        if (!pad_works()) {
            return;
        }
        pad().toggle_hold();
        say(pad().held() ? "THE CHAOS PAD HOLDS WHAT YOU DO" : "THE CHAOS PAD LETS GO");
    } else if (joy_event(event)) {
        return;
    } else if (event.type == SDL_CONTROLLERAXISMOTION && (event.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTX
                                                         || event.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTY)) {
        stick_[event.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTY] = static_cast<float>(event.caxis.value) / 32768.0f;
    } else {
        if ((event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) && page() != nullptr) {
            const bool pressed = event.type == SDL_KEYDOWN;
            const std::lock_guard<std::recursive_mutex> guard(lock_);
            if (page()->play_key(event.key.keysym.sym, pressed)) {
                return;
            }
            if (pressed && event.key.keysym.sym == SDLK_SPACE) {
                play_button();
                return;
            }
        }
        if (event.type == SDL_CONTROLLERBUTTONUP || event.type == SDL_KEYUP) {
            release();
        }
        press(keys_.handle_event(event));
    }
}

bool PlayerApp::joy_event(const SDL_Event& event) {
    if (event.type == SDL_CONTROLLERAXISMOTION && event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) {
        left_trigger_ = event.caxis.value > 16000;
    }
    if (editing_ != nullptr || typing_ != nullptr) {
        return false;
    }
    const std::lock_guard<std::recursive_mutex> guard(lock_);
    return joy_.event(event);
}

// While something is played by hand the sound follows more quickly.
void PlayerApp::set_live() {
    live_ = joy_.on() || (tab_ >= kSounds && tab_ < kStudio) || tab_ == kPads || tab_ == kJam || (tab_ == kJukebox && settings_.player_pad);
}

// What the Joy-Con feel, and what they make felt
void PlayerApp::move_joycon(float elapsed) {
    const std::lock_guard<std::recursive_mutex> guard(lock_);
    if (setup_.motion) {
        const bool balls = toys_.wants_tilt();
        const Motion now = setup_.motion(settings_.motion != kMotionOff || balls);
        const auto pressed = [&](bool Motion::*button) { return now.*button && !(moved_.*button); };
        if (pressed(&Motion::left_sl) || pressed(&Motion::left_sr)) {
            next_view(pressed(&Motion::left_sl) ? -1 : 1);
        }
        if (pressed(&Motion::right_sl) || pressed(&Motion::right_sr)) {
            joy_.silence();
            next_thing(pressed(&Motion::right_sl) ? -1 : 1);
        }
        const auto beyond = [](float x) { return std::fabs(x) < 0.08f ? 0.0f : x; };
        toys_.tilt(now.there && balls ? beyond(now.tilt_x) : 0.0f, now.there && balls ? beyond(now.tilt_y) : 0.0f);
        shaken_ -= elapsed;
        if (now.there) {
            switch (settings_.motion) {
            case kMotionPitch: joy_.bend(beyond(now.tilt_x)); break;
            case kMotionTone: joy_.brighten(beyond(now.tilt_x)); break;
            case kMotionChaos:
                if (pad_works()) {
                    pad().stick(beyond(now.tilt_x), beyond(now.tilt_y));
                }
                break;
            case kMotionShaker:
                if (Session& on = section() == kRebirth ? rebirth_ : box_;
                    now.shake > 0.7f && shaken_ <= 0.0f && on.first_drums() >= 0) {
                    on.hit(on.drums_for_toys(), 7, now.shake > 1.6f);
                    shaken_ = 0.07f;
                }
                break;
            default: break;
            }
        }
        moved_ = now;
    }
    if (setup_.rumble) {
        float strength = 0.0f;
        const synth::Studio& studio = rebirth_.studio;
        const float kick = std::max(studio.kick(), box_.studio.kick());
        if (settings_.rumble == kRumbleKick) {
            strength = kick > 0.45f ? kick : 0.0f;
        } else if (settings_.rumble == kRumbleBeat && studio.playing()) {
            strength = studio.step() >= 0 && studio.step() % 4 == 0 ? (studio.step() == 0 ? 0.9f : 0.5f) : 0.0f;
        }
        if (strength != rumbles_) {
            rumbles_ = strength;
            setup_.rumble(strength);
        }
    }
}

void PlayerApp::show(int tab) {
    if (tab == tab_) {
        return;
    }
    menu_.close();
    browser_.importing = false;
    if (Page* const old = page()) {
        old->up(kController);
        (void)old->back();
    }
    tab_ = tab;
    grabbed_ = false;
    set_live();
    const Section now_in = section();
    shown_[now_in] = tab;
    if (now_in < kSetup) {
        if (last_ != now_in && !settings_.patching) { // the pad of the toys and the player is the same one
            box_.hold = false;
            box_.chaos.let_go();
        }
        last_ = now_in;
        joy_.use(now_in == kRebirth ? rebirth_ : now_in == kToyBox ? box_ : synths_);
        if (!settings_.patching) {
            quiet_others(now_in);
        }
    }
    if (Page* const now = page()) {
        now->open();
    }
    save();
}

// To the next page of this section
void PlayerApp::next_view(int direction) {
    const Section now = section();
    const int first = kFirstTab[now];
    const int count = kLastTab[now] - first + 1;
    show(count == 1 ? (now == kMenu ? shown_[last_] : static_cast<int>(kHome)) : first + (tab_ - first + direction + count) % count);
}

// Only what belongs to this section; on the menu and in the options that of the last one
void PlayerApp::play_button() {
    switch (section() < kSetup ? section() : last_) {
    case kSynths: // the loop, if there is one
        if (tab_ == kLoop || synths_.studio.playing() || loop_.has_notes()) {
            loop_.toggle();
        } else {
            sounds_.hear();
        }
        break;
    case kRebirth: rebirth_.toggle_play(tab_ == kSong); break;
    case kToyBox: toys_.toggle(); break;
    default: player_.list().toggle(settings_.jukebox); break;
    }
}

// L and R: another synth, track, toy or piece of music
void PlayerApp::next_thing(int direction) {
    switch (section()) {
    case kSynths:
        synths_.next_machine(synths_.track, direction);
        sounds_.show_machine();
        say(synth::machine_name(synths_.current().machine));
        break;
    case kRebirth: studio_.next_track(direction); break;
    case kToyBox: toys_.next_toy(direction); break;
    default:
        if (player_.list().current() != nullptr) {
            player_.list().skip(settings_.jukebox, direction);
        }
        break;
    }
}

// A button or a key that a page still holds is up again.
void PlayerApp::release() {
    if (Page* const now = page()) {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        now->up(kController);
    }
}

void PlayerApp::finish(PageAction action) {
    switch (action) {
    case PageAction::kFavorite: mark_favorite(); break;
    case PageAction::kBeatChosen: save_beat_settings(); break;
    case PageAction::kFind: find(); break;
    case PageAction::kMenu: open_menu(); break;
    case PageAction::kSize: settings_.player_size = (settings_.player_size + 1) % JukeboxPage::kSizes; break;
    case PageAction::kPad:
        settings_.player_pad = !settings_.player_pad;
        box_.hold = false;
        box_.chaos.let_go();
        set_live();
        break;
    case PageAction::kTime: settings_.time_left = !settings_.time_left; break;
    default: break;
    }
}

void PlayerApp::press(UiKey key) {
    if (key == UiKey::kNone) {
        return;
    }
    if (editing_ != nullptr || typing_ != nullptr) {
        return; // a controller waits
    }
    by_keys_ = true;
    if (key == UiKey::kMenu) {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        next_view(left_trigger_ ? -1 : 1);
        return;
    }
    PageAction action = PageAction::kDone;
    {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        if (page() != nullptr) {
            press_page(*page(), key);
        } else if (key == UiKey::kPreviousMusic || key == UiKey::kNextMusic) {
            next_thing(key == UiKey::kNextMusic ? 1 : -1);
        } else {
            key = key == UiKey::kLarger && left_trigger_ ? UiKey::kLetterBefore : key;
            action = page_.press(player_, settings_.jukebox, key);
            finish(action);
            if (key == UiKey::kBack && action == PageAction::kNone) {
                show(kHome);
            }
        }
    }
    if (action == PageAction::kEdit) {
        edit_formula();
    }
}

void PlayerApp::press_page(Page& page, UiKey key) {
    int& focus = focus_[static_cast<std::size_t>(tab_)];
    if (find_spot(canvas_.spots(), focus) == nullptr) { // it is gone
        focus = next_spot(canvas_.spots(), -1, 0, 1);
    }
    const auto move = [&](int right, int down) {
        if (right != 0 && page.slides(focus)) {
            page.change(focus, right);
            return;
        }
        if (grabbed_ && page.is_value(focus)) {
            page.change(focus, right != 0 ? right : -8 * down);
            return;
        }
        if (const int other = down != 0 ? page.edge(focus, down) : -1; other >= 0) {
            focus = other;
            return;
        }
        const int next = next_spot(canvas_.spots(), focus, right, down);
        if (next != focus) {
            focus = next;
            page.drag(kController, focus, {0.5f, 0.5f});
        }
    };
    switch (key) {
    case UiKey::kUp: move(0, -1); break;
    case UiKey::kDown: move(0, 1); break;
    case UiKey::kLeft: move(-1, 0); break;
    case UiKey::kRight: move(1, 0); break;
    case UiKey::kAccept:
        if (page.grabs(focus)) {
            grabbed_ = !grabbed_;
        } else if (!page.down(kController, focus, {0.5f, 0.5f})) {
            page.act(focus, Act::kUse);
        }
        break;
    case UiKey::kSmaller: page.act(focus, Act::kSecond); break;
    case UiKey::kLarger: page.act(focus, Act::kThird); break;
    case UiKey::kBack:
        if (grabbed_) {
            grabbed_ = false;
        } else if (!page.back()) {
            show(tab_ == kHome ? shown_[last_] : static_cast<int>(kHome));
        }
        break;
    case UiKey::kPageUp:
    case UiKey::kPageDown: {
        const int direction = key == UiKey::kPageUp ? -1 : 1;
        if (page.is_value(focus)) {
            page.change(focus, page.distance(focus) < 10.0f ? 4 * direction : direction);
        } else if (page.row_height(focus) > 0.0f) { // a page of the list, and the cursor with it
            for (int row = 0; row < 10; ++row) {
                const int other = page.edge(focus, direction);
                focus = other >= 0 ? other : next_spot(canvas_.spots(), focus, 0, direction);
            }
        } else if (section() == kRebirth) {
            rebirth_.show_pattern(rebirth_.pattern + direction);
        }
        break;
    }
    case UiKey::kPreviousMusic:
    case UiKey::kNextMusic:
        next_thing(key == UiKey::kNextMusic ? 1 : -1);
        break;
    case UiKey::kJoin: play_button(); break;
    default: break;
    }
}

// --- Fingers -------------------------------------------------------------------

namespace {

// Where a point is in an area, 0..1 inside of it.
Point part_of(const Area& area, Point at) {
    return {(at.x - area.x) / std::max(area.width, 1.0f), (at.y - area.y) / std::max(area.height, 1.0f)};
}

} // namespace

void PlayerApp::finger_down(std::int64_t id, Point at) {
    if (typing_ != nullptr) {
        end_typing();
    }
    if (editing_ != nullptr) {
        return;
    }
    by_keys_ = grabbed_ = false;
    Finger& finger = fingers_[id];
    finger = {};
    finger.start = finger.last = at;
    const Canvas::Spot* const spot = spot_at(canvas_.spots(), at);
    if (spot == nullptr) {
        return;
    }
    finger.spot = *spot;
    const std::lock_guard<std::recursive_mutex> guard(lock_);
    if (spot->what >= kTabSpot && spot->what < kTabSpot + kTabs) {
        show(spot->what - kTabSpot);
        return;
    }
    finger.does = Finger::Does::kTap;
    Page* const now = page();
    if (now == nullptr && spot->what == kPadSpot) {
        finger.does = Finger::Does::kPad;
        (void)chaos_.down(id, ChaosPage::kPad, part_of(spot->area, at));
        return;
    }
    if (now == nullptr && spot->what == JukeboxPage::kBarSpot) {
        const bool moves = player_.can_seek() && player_.length(settings_.jukebox) > 0.0f;
        finger.does = moves ? Finger::Does::kBar : Finger::Does::kNothing;
        page_.set_slide(moves ? std::clamp(part_of(spot->area, at).x, 0.0f, 1.0f) : -1.0f);
        return;
    }
    if (now == nullptr || spot->what >= Ui::kPageSpots) {
        return;
    }
    focus_[static_cast<std::size_t>(tab_)] = spot->what;
    if (now->down(id, spot->what, part_of(spot->area, at))) {
        finger.does = Finger::Does::kPage;
    } else if (now->is_value(spot->what)) {
        finger.does = Finger::Does::kValue;
    }
}

void PlayerApp::finger_moves(std::int64_t id, Point at) {
    const auto found = fingers_.find(id);
    if (found == fingers_.end()) {
        return;
    }
    Finger& finger = found->second;
    const Point way{at.x - finger.last.x, at.y - finger.last.y};
    finger.last = at;
    const std::lock_guard<std::recursive_mutex> guard(lock_);
    Page* const now = page();
    if (finger.does == Finger::Does::kPad) {
        chaos_.drag(id, 0, part_of(finger.spot.area, at));
        return;
    }
    if (finger.does == Finger::Does::kBar) {
        page_.set_slide(std::clamp(part_of(finger.spot.area, at).x, 0.0f, 1.0f));
        return;
    }
    if (finger.does == Finger::Does::kPage && now != nullptr) {
        const Canvas::Spot* const spot = spot_at(canvas_.spots(), at);
        now->drag(id, spot == nullptr ? -1 : spot->what, part_of(finger.spot.area, at));
    } else if (finger.does == Finger::Does::kValue && now != nullptr) {
        finger.left_over += way.x - way.y; // right and up are more
        const int steps = static_cast<int>(finger.left_over / now->distance(finger.spot.what));
        if (steps != 0) {
            finger.left_over -= static_cast<float>(steps) * now->distance(finger.spot.what);
            finger.long_ago = true; // no tap any more
            now->change(finger.spot.what, steps);
        }
    } else if (finger.does == Finger::Does::kTap && now == nullptr
               && std::fabs(at.y - finger.start.y) > 7.0f
               && (finger.spot.what >= JukeboxPage::kRowSpot || finger.spot.what == JukeboxPage::kCodeSpot)) {
        finger.does = Finger::Does::kScroll;
    } else if (finger.does == Finger::Does::kTap && now != nullptr && now->row_height(finger.spot.what) > 0.0f
               && std::fabs(at.y - finger.start.y) > 7.0f) {
        finger.does = Finger::Does::kScroll;
    } else if (finger.does == Finger::Does::kTap
               && std::hypot(at.x - finger.start.x, at.y - finger.start.y) > 14.0f) {
        finger.does = Finger::Does::kNothing; // it went away
    }
    if (finger.does == Finger::Does::kScroll && now != nullptr) {
        const float row = std::max(now->row_height(finger.spot.what), 1.0f);
        finger.left_over -= way.y;
        const int rows = static_cast<int>(finger.left_over / row);
        finger.left_over -= static_cast<float>(rows) * row;
        now->scroll(finger.spot.what, rows);
    } else if (finger.does == Finger::Does::kScroll) {
        const bool code = finger.spot.what == JukeboxPage::kCodeSpot;
        const float row = code ? 10.5f : 18.5f;
        finger.left_over -= way.y;
        const int rows = static_cast<int>(finger.left_over / row);
        finger.left_over -= static_cast<float>(rows) * row;
        if (code) {
            page_.scroll_code(rows);
        } else if (rows != 0) {
            player_.list().scroll(rows);
        }
    }
}

void PlayerApp::finger_up(std::int64_t id) {
    const auto found = fingers_.find(id);
    if (found == fingers_.end()) {
        return;
    }
    const Finger finger = found->second;
    fingers_.erase(found);
    const int spot = finger.spot.what;
    Page* const now = page();
    if (finger.does == Finger::Does::kPad || finger.does == Finger::Does::kBar) {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        if (finger.does == Finger::Does::kPad) {
            chaos_.up(id);
        } else {
            (void)player_.seek(std::min(page_.slide(), 0.995f) * player_.length(settings_.jukebox));
            page_.set_slide(-1.0f);
        }
        return;
    }
    if (finger.does == Finger::Does::kPage) {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        if (now != nullptr) {
            now->up(id);
        }
        return;
    }
    if (finger.long_ago || (finger.does != Finger::Does::kTap && finger.does != Finger::Does::kValue)) {
        return;
    }
    if (spot >= platform::kKeySpot && spot < kTabSpot) {
        const bool keys = by_keys_;
        press(static_cast<UiKey>(spot - platform::kKeySpot));
        release();
        by_keys_ = keys;
        return;
    }
    PageAction action = PageAction::kDone;
    {
        const std::lock_guard<std::recursive_mutex> guard(lock_);
        if (now == nullptr && spot >= kPadBefore && spot <= kPadHold) {
            if (spot == kPadHold) {
                chaos_.toggle_hold();
            } else {
                chaos_.next_effect(spot == kPadBefore ? -1 : 1);
            }
        } else if (now == nullptr) {
            action = page_.tap(player_, settings_.jukebox, spot);
            finish(action);
        } else if (finger.does == Finger::Does::kValue && now->taps_change(spot)) {
            now->change(spot, part_of(finger.spot.area, finger.last).x < 0.5f ? -1 : 1);
        } else {
            now->act(spot, Act::kUse);
        }
    }
    if (action == PageAction::kEdit) {
        edit_formula();
    }
}

// A finger that stays on a track marks it as a favorite.
void PlayerApp::check_fingers(float elapsed) {
    for (auto& each : fingers_) {
        Finger& finger = each.second;
        finger.since += elapsed;
        if (finger.does == Finger::Does::kTap && finger.since > 0.6f && !finger.long_ago && page() == nullptr
            && finger.spot.what >= JukeboxPage::kRowSpot) {
            finger.long_ago = true;
            const std::lock_guard<std::recursive_mutex> guard(lock_);
            player_.list().point(Jukebox::Focus::kTracks,
                                 static_cast<std::size_t>(finger.spot.what - JukeboxPage::kRowSpot));
            mark_favorite();
        }
    }
}

// --- Picture -----------------------------------------------------------------

const Session* PlayerApp::message() const {
    const Session* last = nullptr;
    for (const Session* const each : {&synths_, &rebirth_, &box_}) {
        if (each->message_left > (last == nullptr ? 0.0f : last->message_left)) {
            last = each;
        }
    }
    return last;
}

void PlayerApp::draw_header(const Theme& theme) {
    const PageLayout place = layout();
    const Section now_in = section();
    const Jukebox& list = player_.list();
    float x = place.left;
    if (now_in == kMenu) {
        if (title_.empty()) {
            title_ = make_banner(setup_.name, kFigletStyle);
        }
        constexpr float kTitleHeight = 33.0f;
        const Area title{x, place.header - kTitleHeight / 2.0f, 330.0f, kTitleHeight};
        x = draw_banner(canvas_, theme.main, theme.second, title_, title, time_, true) + 14.0f;
    } else {
        const auto chip = [&](int tab, const std::string& name, bool now) {
            const float width = canvas_.text_width(Font::kSmall, name) + 18.0f;
            const Area area{x, place.header - 12.0f, width, 24.0f};
            canvas_.box(area, 6.0f, now ? Color{theme.second} : with_opacity(theme.dim, 0.2f));
            (void)canvas_.text(x + 9.0f, place.header, Font::kSmall, name, now ? theme.panel : theme.text);
            canvas_.spot({area.x - 2.0f, 0.0f, width + 4.0f, place.first_row - 9.0f}, kTabSpot + tab);
            x += width + 4.0f;
        };
        x -= 8.0f;
        chip(kHome, "< MENU", false);
        x = canvas_.text(x + 8.0f, place.header, Font::kTitle, kSectionNames[now_in], theme.main) + 14.0f;
        for (int tab = kFirstTab[now_in]; tab <= kLastTab[now_in] && now_in != kMenu; ++tab) {
            chip(tab, kTabNames[tab], tab == tab_);
        }
    }
    if (now_in == kSetup) {
        const std::string text = "SOUND " + std::to_string(static_cast<int>(100.0f * load_)) + "%, AT MOST "
            + std::to_string(static_cast<int>(100.0f * most_load_)) + "%.  DROPOUTS: " + std::to_string(audio_.gaps());
        canvas_.text_right(place.right, place.header, Font::kSmall, canvas_.fit(Font::kSmall, text, place.right - x - 10.0f, false), theme.dim);
        return;
    }
    if (now_in == kPlayer || now_in >= kSetup) {
        if (list.current() != nullptr) {
            page_.draw_title(canvas_, theme, place, list, "", x + 8.0f);
        }
        return;
    }
    const std::string name = now_in == kRebirth ? rebirth_.song().name : now_in == kSynths ? synth::machine_name(synths_.current().machine)
        : settings_.patching ? "PATCHED" : "";
    canvas_.text_right(place.right, place.header, Font::kBody, canvas_.fit(Font::kBody, name, place.right - x - 8.0f, false), theme.dim);
}

void PlayerApp::draw_page(const Theme& theme, Page& page) {
    const PageLayout place = layout();
    const int focus = focus_[static_cast<std::size_t>(tab_)];
    Ui ui(canvas_, theme, focus, by_keys_, grabbed_, time_);
    constexpr float kSide = 10.0f;
    page.draw(ui, {kSide, place.first_row - 3.0f, canvas_.width() - 2.0f * kSide,
                   place.footer - 13.0f - place.first_row + 3.0f});
    const Section now_in = section();
    const Session* const talks = message();
    std::string text = talks != nullptr ? talks->message : joy_.on() ? joy_.about() : page.help(focus);
    const bool tip = text.empty() && now_in == kRebirth && tab_ != kGuide; // nothing to say about this thing
    if (tip) {
        text = std::string("TIP: ") + GuidePage::tip(static_cast<int>(time_ / 12.0f));
    }
    float hint = draw_hint(canvas_, theme, place.right, "B", now_in == kMenu || tab_ == kJukebox ? "BACK" : tab_ == kFiles ? "UP" : "MENU", place.footer);
    if (kFirstTab[now_in] != kLastTab[now_in]) {
        hint = draw_hint(canvas_, theme, hint, "+", kTabNames[tab_ == kLastTab[now_in] ? kFirstTab[now_in] : tab_ + 1], place.footer);
    }
    if (now_in == kSynths || now_in == kRebirth || now_in == kToyBox) {
        hint = draw_hint(canvas_, theme, hint, "-", now_in == kSynths && tab_ != kLoop && !synths_.studio.playing() && !loop_.has_notes() ? "LISTEN" : is_playing(now_in) ? "STOP" : "PLAY", place.footer);
        hint = tip ? hint : draw_hint(canvas_, theme, hint, "L R", now_in == kSynths ? "SYNTH" : now_in == kRebirth ? "TRACK" : "TOY", place.footer);
    }
    if (page.is_value(focus) || page.row_height(focus) > 0.0f || (now_in == kRebirth && !tip)) {
        hint = draw_hint(canvas_, theme, hint, "ZL ZR", page.is_value(focus) ? "CHANGE" : page.row_height(focus) > 0.0f ? "PAGE" : "PATTERN",
                         place.footer);
    }
    if (const int wanted = page.take_focus(); wanted >= 0) {
        focus_[static_cast<std::size_t>(tab_)] = wanted;
    }
    (void)canvas_.text(place.left, place.footer, Font::kSmall,
                       canvas_.fit(Font::kSmall, text, hint - place.left, false),
                       talks != nullptr ? theme.second : theme.dim);
}

void PlayerApp::draw_player_pad(const Theme& theme) {
    const Area side = JukeboxPage::side_area(player_layout(), pad_width());
    Ui ui(canvas_, theme, -1, false, false, time_);
    constexpr float kBar = 21.0f;
    constexpr float kHoldWidth = 48.0f;
    const Area name{side.x, side.y, side.width - kHoldWidth - 4.0f, kBar};
    const float middle = name.y + kBar / 2.0f;
    canvas_.box(name, 4.0f, with_opacity(theme.dim, 0.22f));
    ui.label(name, Font::kSmall, chaos_.effect(), theme.text);
    draw_chevron(canvas_, name.x + 9.0f, middle, -1.0f, kWhite);
    draw_chevron(canvas_, name.x + name.width - 9.0f, middle, 1.0f, kWhite);
    canvas_.spot({name.x, name.y - 2.0f, name.width / 2.0f, kBar + 4.0f}, kPadBefore);
    canvas_.spot({name.x + name.width / 2.0f, name.y - 2.0f, name.width / 2.0f, kBar + 4.0f}, kPadAfter);
    ui.button({side.x + side.width - kHoldWidth, side.y, kHoldWidth, kBar}, kPadHold, "HOLD", box_.hold);
    chaos_.draw_pad(ui, {side.x, side.y + kBar + 4.0f, side.width, side.height - kBar - 4.0f}, kPadSpot);
}

void PlayerApp::draw() {
    int width = 0;
    int height = 0;
    SDL_GetRendererOutputSize(renderer_, &width, &height);
    const Theme theme = make_theme(settings_.colors, settings_.own_main, settings_.own_second, settings_.own_back, settings_.own_fade);
    canvas_.set_face(settings_.face);
    canvas_.begin(width, height);
    const PageLayout place = layout();
    draw_whole_page(canvas_, theme, place);
    for (Session* const each : {&synths_, &rebirth_, &box_}) {
        each->follow();
    }
    beats_.sound = settings_.channels.beat_sound;
    page_.set_look({player_size(), settings_.time_left, pad_width()});
    chaos_.linked = sounds_.linked = home_.patching = settings_.patching;
    home_.sounds = {is_playing(kPlayer) ? player_.list().current()->name : "", is_playing(kSynths) ? (synths_.studio.playing() ? "YOUR LOOP" : "ARPEGGIATOR") : "",
                    is_playing(kRebirth) ? rebirth_.song().name : "", is_playing(kToyBox) ? "THE TOYS RUN" : ""};
    draw_header(theme);
    if (typing_ != nullptr && !typing_->finds) {
        const Area box{canvas_.width() * 0.2f, 150.0f, canvas_.width() * 0.6f, 50.0f};
        canvas_.box(box, 8.0f, with_opacity(theme.main, 0.35f));
        (void)canvas_.text(box.x + 14.0f, box.y + 25.0f, Font::kLarge, typing_->text + "_", theme.text);
        (void)draw_hint(canvas_, theme, place.right, "ENTER", "DONE", place.footer);
        return;
    }
    if (Page* const now = tab_ == kJukebox ? nullptr : page()) {
        draw_page(theme, *now);
        return;
    }
    const PageLayout sized = player_layout();
    player_.list().set_page_rows(JukeboxPage::rows_shown(sized));
    page_.draw(canvas_, theme, page_.shows_view() ? place : sized, player_, settings_.jukebox, editing_.get());
    if (settings_.player_pad && !page_.shows_view()) {
        draw_player_pad(theme);
    }
    if (menu_.is_open()) {
        draw_page(theme, menu_);
        return;
    }
    if (editing_ != nullptr) {
        (void)draw_hint(canvas_, theme, place.right, "ESC", "DONE, KEEP IT IN MY BYTEBEATS", place.footer);
    } else {
        const float right = draw_hint(canvas_, theme, place.right, "+", "FILES", place.footer);
        PageLayout footer = place;
        footer.right = right;
        const Session* const talks = message();
        page_.draw_footer(canvas_, theme, footer, player_, "MENU", talks != nullptr ? talks->message : "");
    }
}

void PlayerApp::run() {
    Uint64 before = SDL_GetPerformanceCounter();
    while (!quit_) {
        for (SDL_Event event; SDL_PollEvent(&event) != 0;) {
            handle_event(event);
            events_ = true;
        }
        press(keys_.repeat(SDL_GetTicks()));
        ask();
        check_scan();
        check_import();

        const Uint64 now = SDL_GetPerformanceCounter();
        const float elapsed = std::min(
            static_cast<float>(now - before) / static_cast<float>(SDL_GetPerformanceFrequency()),
            0.1f);
        before = now;
        page_.advance(elapsed);
        time_ += elapsed;
        for (Session* const each : {&synths_, &rebirth_, &box_}) {
            each->message_left -= elapsed;
        }
        check_fingers(elapsed);
        move_joycon(elapsed);
        bool plays = false;
        {
            const std::lock_guard<std::recursive_mutex> guard(lock_);
            if (tab_ == kJukebox) { // the only page that shows it
                player_.picture().look(audio_.waiting(), elapsed);
            }
            plays = is_playing(kPlayer) || is_playing(kRebirth) || is_playing(kToyBox) || is_playing(kSynths);
            for (ChaosPage* const each : {&chaos_, &jam_}) {
                const bool moves = pad_works() && each == &pad();
                each->stick(moves ? stick_[0] : 0.0f, moves ? stick_[1] : 0.0f);
            }
            // The sound waits while the page is laid out.  Where that takes long, the instruments do
            // it for every second picture only, unless something happens.
            constexpr float kLong = 0.003f;
            skipped_ = drawing_ > kLong && tab_ >= kBeats && tab_ != kOptions && !events_ && !skipped_;
            if (!skipped_) {
                const Uint64 begin = SDL_GetPerformanceCounter();
                draw();
                const float took = static_cast<float>(SDL_GetPerformanceCounter() - begin) / static_cast<float>(SDL_GetPerformanceFrequency());
                drawing_ += 0.1f * (took - drawing_);
                events_ = false;
            }
        }
        if (plays != playing_) {
            playing_ = plays;
            if (setup_.on_playing) {
                setup_.on_playing(plays);
            }
        }
        SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
        SDL_RenderClear(renderer_);
        canvases_.draw(renderer_, canvas_);
        SDL_RenderPresent(renderer_);
        // Not every system waits for the screen, least of all for a hidden window.
        const Uint64 used = (SDL_GetPerformanceCounter() - now) * 1000u / SDL_GetPerformanceFrequency();
        const bool hidden = (SDL_GetWindowFlags(window_)
                             & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0u;
        if (hidden || used < 5u) {
            SDL_Delay(hidden ? 50u : 12u);
        }
    }
    save();
}

} // namespace

int run_player(const PlayerSetup& setup) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 2;
    }
    int result = 2;
    {
        const auto app = std::make_unique<PlayerApp>(setup); // too large for a Switch's stack
        if (app->open()) {
            app->run();
            result = 0;
        }
    }
    SDL_Quit();
    return result;
}

} // namespace chipisizer
