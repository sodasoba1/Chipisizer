// Checks that need no window: the machines and songs of the studio, its files, the pad, the
// pages with fingers on them, and bytebeats.
#include "app/beat_page.hpp"
#include "app/chaos_page.hpp"
#include "app/files_page.hpp"
#include "app/fm_page.hpp"
#include "app/guide_page.hpp"
#include "app/home_page.hpp"
#include "app/joycon.hpp"
#include "app/menu_page.hpp"
#include "app/pads_page.hpp"
#include "app/settings.hpp"
#include "app/look_page.hpp"
#include "app/loop_page.hpp"
#include "audio/console_music.hpp"
#include "audio/nsf.hpp"
#include "platform/ui_atlas.hpp"
#include "platform/theme.hpp"
#include "audio/vgm_chips.hpp"
#include "app/sound_page.hpp"
#include "audio/sound_rack.hpp"
#include "app/song_page.hpp"
#include "app/sounds_page.hpp"
#include "app/studio_page.hpp"
#include "app/toys_page.hpp"
#include "synth/dsp.hpp"
#include "synth/helper.hpp"
#include "app/tracker_page.hpp"
#include "audio/beat_maker.hpp"
#include "audio/bytebeat.hpp"
#include "audio/formula.hpp"
#include "audio/formula_stack.hpp"
#include "audio/effect_parts.hpp"
#include "audio/loop_finder.hpp"
#include "platform/banner.hpp"
#include "platform/jukebox_player.hpp"
#include "synth/module_import.hpp"
#include "platform/music_choice.hpp"
#include "platform/ui_parts.hpp"

#include <cmath>
#include <complex>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <set>
#include <functional>
#include <tuple>
#include <string>
#include <vector>

using namespace chipisizer;
using namespace chipisizer::synth;

namespace {

int failures = 0;

void check(bool good, const std::string& what) {
    if (!good) {
        ++failures;
        std::printf("FAILED: %s\n", what.c_str());
    }
}

struct Loudness {
    float peak = 0.0f;
    float power = 0.0f;
    bool good = true;
};
Loudness measure(const std::vector<float>& samples) {
    Loudness result;
    for (const float sample : samples) {
        result.good = result.good && std::isfinite(sample);
        result.peak = std::max(result.peak, std::fabs(sample));
        result.power += sample * sample / static_cast<float>(samples.size());
    }
    return result;
}

void test_songs() {
    check(demo_count() == 16, "there are 16 demo songs");
    for (int number = 0; number < demo_count(); ++number) {
        const Song song = demo_song(number);
        Song again;
        check(from_text(to_text(song), again) && to_text(again) == to_text(song), song.name + ": as text and back");
        Studio studio;
        studio.set_song(song);
        studio.set_once(true);
        studio.play_song();
        std::vector<float> part(1600);
        std::vector<float> all;
        while (!studio.over() && all.size() < 2u * 48000u * 120u) {
            studio.render(part.data(), part.size() / 2u);
            all.insert(all.end(), part.begin(), part.end());
        }
        const Loudness loud = measure(all);
        const double seconds = static_cast<double>(all.size()) / 96000.0;
        const double wanted = static_cast<double>(song.order.size()) * 16.0 * 15.0 / song.tempo;
        check(studio.over() && std::fabs(seconds - wanted) < 0.1, song.name + ": it lasts as long as its steps");
        check(loud.good && loud.peak > 0.4f && loud.peak <= 1.0f && loud.power > 0.02f, song.name + ": loudness");
    }
    Song song;
    check(!from_text("something else", song), "other text is no song");
    check(from_text("chipisizer 1\ntempo 9999\norder 999 -4 x\ntrack 77 on 900\nsteps 1 1 x99999/9 Z9 C99!~\n", song)
              && song.tempo == kFastest && song.order.front() == kPatterns - 1, "a broken song stays in its limits");
}

void test_machines() {
    for (int number = 0; number < static_cast<int>(Machine::kCount); ++number) {
        const auto machine = static_cast<Machine>(number);
        const std::string name = machine_name(machine);
        Track track;
        track.set_machine(machine);
        check(preset_count(machine) > 0, name + ": presets");
        for (int preset = 0; preset < preset_count(machine); ++preset) {
            apply_preset(track, preset);
            check(find_preset(track) == preset, name + ": finds its preset");
            const std::unique_ptr<Voice> voice = make_voice(machine);
            Step step;
            step.note = is_drums(machine) ? 0 : 57;
            step.hits = is_drums(machine) ? 0x7FF : 0;
            std::vector<float> samples(2u * 24000u);
            voice->use(track.fm);
            voice->play(step, false, track.knobs);
            voice->render(samples.data(), samples.size() / 2u, track.knobs);
            const Loudness loud = measure(samples);
            check(loud.good && loud.peak > 0.03f && loud.peak < 6.0f, name + " " + preset_name(machine, preset));
            if (std::getenv("LIST_SOUNDS") != nullptr) {
                std::printf("%s|%s|%.2f|%.3f\n", name.c_str(), preset_name(machine, preset), static_cast<double>(loud.peak),
                            static_cast<double>(std::sqrt(loud.power)));
            }
        }
        for (const int all : {0, kKnobMax}) { // every knob at an end
            for (int knob = 0; knob < kKnobs; ++knob) {
                track.knobs[static_cast<std::size_t>(knob)] =
                    static_cast<std::uint8_t>(std::min(all, knob_most(machine, knob)));
            }
            const std::unique_ptr<Voice> voice = make_voice(machine);
            std::vector<float> samples(2u * 48000u);
            Step step;
            step.note = 100;
            step.hits = 0x7FF;
            voice->use(track.fm);
            voice->play(step, false, track.knobs);
            voice->render(samples.data(), 48000u, track.knobs);
            const Loudness loud = measure(samples);
            check(loud.good && loud.peak < 20.0f, name + ": knobs at their ends");
        }
    }
}

void test_rest() {
    Studio studio;
    std::vector<float> part(1600);
    check(!studio.playing(), "quiet at first");
    Step step;
    step.note = 60;
    studio.touch(1, step, true);
    studio.render(part.data(), 800u);
    check(measure(part).peak > 0.001f && !studio.rests(), "a key sounds without the clock");
    studio.let_go(1);
    for (int i = 0; i < 60 * 40; ++i) {
        studio.render(part.data(), 800u);
    }
    check(studio.rests(), "after a while it rests");
}

void test_chaos() {
    for (int number = 0; number < static_cast<int>(ChaosEffect::kCount); ++number) {
        Chaos chaos;
        chaos.set_effect(static_cast<ChaosEffect>(number));
        std::vector<float> part(1600);
        bool good = true;
        bool same = true;
        float turn = 0.0f;
        for (int frame = 0; frame < 900; ++frame) {
            for (std::size_t i = 0; i < part.size(); i += 2u) {
                turn += 0.01f;
                part[i] = part[i + 1u] = 0.5f * std::sin(turn);
            }
            const std::vector<float> before = part;
            if (frame > 50 && frame < 200) {
                chaos.touch(static_cast<float>(frame % 37) / 36.0f, static_cast<float>(frame % 11) / 10.0f);
            } else {
                chaos.let_go();
            }
            chaos.process(part, 130.0f);
            good = good && measure(part).good && measure(part).peak < 3.0f;
            same = same && (frame >= 50 || part == before);
        }
        check(good, std::string("chaos ") + chaos_name(static_cast<ChaosEffect>(number)));
        check(same, std::string("chaos leaves the sound alone: ") + chaos_name(static_cast<ChaosEffect>(number)));
    }
}

// Every thing on a page, touched at random.  Nothing may break.
void test_pages() {
    Session session;
    std::vector<float> part(1600);
    session.studio.set_song(demo_song(0));
    StudioPage studio(session);
    SongPage song(session);
    PadsPage pads(session);
    ChaosPage chaos(session);
    TrackerPage tracker(session);
    FmPage fm(session);
    SoundsPage sounds(session);
    ToysPage toys(session, chaos);
    Session alone;
    alone.solo = true;
    alone.track = 0;
    PadsPage keys(alone);
    FmPage alone_fm(alone);
    SoundsPage alone_sounds(alone);
    alone_sounds.linked = true;
    HomePage home(session);
    ChaosPage jam(session, true);
    GuidePage guide(session);
    recca::platform::JukeboxPlayer player; // with a formula in it
    player.set_made("BEATS", {"ONE"}, [](int) {
        return [] {
            std::string error;
            return std::unique_ptr<recca::MusicStream>(recca::Bytebeat::create(recca::make_beat(recca::BeatKind::kChipSong, 7), error));
        };
    });
    const recca::platform::JukeboxOptions options;
    player.list().play_game(0);
    for (int i = 0; i < 300 && player.bytebeat() == nullptr; ++i) {
        player.render(part, 800u, options, {});
        SDL_Delay(2);
    }
    check(player.bytebeat() != nullptr, "a random beat plays");
    BeatPage beats(session, player);
    beats.on_play = [&](const recca::BeatFile& file, const std::string&) {
        std::string error;
        check(player.change_formula(file.code, error), "a lesson works: " + error);
    };
    MenuPage menu(session);
    int used = 0;
    menu.show([&] {
        MenuPage::Sheet sheet;
        sheet.title = "THINGS";
        for (int i = 0; i < 30; ++i) {
            sheet.items.push_back({"THING", "5", "", [&] { ++used; }, i % 3 == 0 ? std::function<void(int)>([&](int by) { used += by; }) : nullptr});
        }
        return sheet;
    }, [] {});
    Session loop_session;
    loop_session.solo = loop_session.loops = true;
    LoopPage::prepare(loop_session);
    LoopPage loop(loop_session);
    PlayerSettings page_settings;
    SoundPage output(session, page_settings);
    LookPage look(session, page_settings);
    Page* const pages[] = {&look, &loop, &output, &jam, &guide, &beats, &menu, &studio, &song, &pads, &chaos, &tracker, &fm, &sounds, &toys, &keys, &alone_fm, &alone_sounds, &home};
    constexpr int kPages = 19;
    Canvas canvas;
    const Theme theme(11, 10);
    std::uint32_t chance = 7;
    const auto pick = [&](std::size_t count) {
        chance = chance * 1664525u + 1013904223u;
        return static_cast<std::size_t>(chance >> 8u) % std::max<std::size_t>(count, 1u);
    };
    for (int turn = 0; turn < 24000; ++turn) {
        Page& page = *pages[(turn / 60) % kPages];
        canvas.begin(1280, 720);
        session.follow();
        alone.follow();
        loop_session.follow();
        Ui ui(canvas, theme, page.first_focus(), true, false, static_cast<float>(turn) / 60.0f);
        page.draw(ui, {10.0f, 49.0f, 620.0f, 285.0f});
        const auto& spots = canvas.spots();
        check(!spots.empty(), "a page has things on it");
        for (const Canvas::Spot& spot : spots) {
            if (spot.area.x < 0.0f || spot.area.y < 0.0f || spot.area.x + spot.area.width > 641.0f
                || spot.area.y + spot.area.height > 342.0f) {
                check(false, "a thing is off the page: " + std::to_string(spot.what));
                return;
            }
        }
        const int id = spots[pick(spots.size())].what;
        (void)page.help(id);
        const Point at{static_cast<float>(pick(100)) / 99.0f, static_cast<float>(pick(100)) / 99.0f};
        const auto finger = static_cast<std::int64_t>(pick(3));
        switch (pick(6)) {
        case 0:
            page.act(id, static_cast<Act>(pick(3)));
            if (pick(40) == 0) {
                page.open();
                session.arp.mode = static_cast<Arpeggiator::Mode>(pick(static_cast<std::size_t>(Arpeggiator::Mode::kCount)));
            }
            break;
        case 1: page.change(id, static_cast<int>(pick(41)) - 20); break;
        case 2: (void)page.down(finger, id, at); break;
        case 3: page.drag(finger, id, at); break;
        case 4: {
            if (page.row_height(id) > 0.0f) {
                page.scroll(id, static_cast<int>(pick(9)) - 4);
            }
            const int other = page.edge(id, pick(2) == 0 ? -1 : 1);
            check(other < Ui::kPageSpots, "an edge leads to a thing");
            break;
        }
        default: page.up(finger); break;
        }
        for (int direction = -1; direction <= 1; direction += 2) {
            (void)next_spot(spots, id, direction, 0);
            (void)next_spot(spots, id, 0, direction);
        }
        if (turn % 8 == 0) {
            player.render(part, 800u, options, {});
            check(measure(part).good, "sound while somebody turns a formula");
            session.studio.render(part.data(), 800u);
            session.chaos.process(part, 130.0f);
            check(measure(part).good, "sound while somebody plays with it");
            loop_session.studio.render(part.data(), 800u);
            check(measure(part).good, "sound of the loop");
            alone.studio.render(part.data(), 800u);
            check(measure(part).good, "sound while somebody plays with it");
        }
    }
    Song again;
    check(from_text(to_text(session.song()), again), "what is left is still a song");
}

// 32 numbers of a bank as the old keyboards sent it, made from one of ours
void test_fm() {
    for (int number = 0; number < kFmFactory; ++number) {
        const FmPatch& patch = fm_factory(number);
        const std::vector<FmPatch> again = read_sysex(write_sysex(patch));
        FmPatch hex;
        check(again.size() == 1u && again.front() == patch, "SysEx and back: " + patch.name());
        check(fm_from_hex(fm_to_hex(patch), hex) && hex == patch, "text and back: " + patch.name());
    }
    std::vector<std::uint8_t> bank{0xF0, 0x43, 0x00, 0x09, 0x20, 0x00};
    for (int voice = 0; voice < 32; ++voice) {
        const FmPatch& p = fm_factory(voice);
        const auto at = [&](int place) { return static_cast<unsigned>(p.values[static_cast<std::size_t>(place)]); };
        const auto put = [&](unsigned value) { bank.push_back(static_cast<std::uint8_t>(value)); };
        for (int each = 0; each < 6; ++each) {
            const int o = each * 21;
            for (int i = 0; i < 11; ++i) {
                put(at(o + i));
            }
            put(at(o + 11) | at(o + 12) << 2u);
            put(at(o + 13) | at(o + 20) << 3u);
            put(at(o + 14) | at(o + 15) << 2u);
            put(at(o + 16));
            put(at(o + 17) | at(o + 18) << 1u);
            put(at(o + 19));
        }
        for (int i = 126; i < 134; ++i) {
            put(at(i));
        }
        put(at(134));
        put(at(135) | at(136) << 3u);
        for (int i = 137; i < 141; ++i) {
            put(at(i));
        }
        put(at(141) | at(142) << 1u | at(143) << 4u);
        put(at(144));
        for (const char c : p.letters) {
            put(static_cast<unsigned char>(c));
        }
    }
    check(bank.size() == 6u + 4096u, "a bank has 4096 bytes");
    const std::vector<FmPatch> read = read_sysex(bank);
    bool same = read.size() == 32u;
    for (std::size_t i = 0; same && i < read.size(); ++i) {
        same = read[i] == fm_factory(static_cast<int>(i));
    }
    check(same, "a bank of 32");
    for (std::uint32_t seed = 0; seed < 200u; ++seed) { // whatever comes out can be played
        Track track;
        track.set_machine(static_cast<Machine>(seed % static_cast<std::uint32_t>(Machine::kCount)));
        random_sound(track, seed);
        mutate_sound(track, seed + 1u);
        Track other;
        std::string name;
        check(patch_from_text(patch_to_text(track, "X Y"), other, name) && name == "X Y" && other.machine == track.machine
                  && std::equal(track.knobs.begin(), track.knobs.begin() + kMachineKnobs, other.knobs.begin()) && other.fm == track.fm,
              "a patch as text and back");
        const auto voice = make_voice(track.machine);
        voice->use(track.fm);
        Step step;
        step.note = 60;
        step.hits = 1;
        std::vector<float> samples(9600);
        voice->play(step, false, track.knobs);
        voice->render(samples.data(), 4800u, track.knobs);
        check(measure(samples).good && measure(samples).peak < 20.0f, std::string("a sound by chance: ") + machine_name(track.machine));
    }
}

// The pitch that is heard, from the times when the wave goes up through the middle
float heard_pitch(const std::vector<float>& samples, std::size_t from) {
    double first = -1.0;
    double last = 0.0;
    int count = -1;
    for (std::size_t i = from + 2u; i < samples.size(); i += 2u) {
        if (samples[i - 2u] < 0.0f && samples[i] >= 0.0f) {
            last = static_cast<double>(i) / 2.0 - static_cast<double>(samples[i] / (samples[i] - samples[i - 2u]));
            first = first < 0.0 ? last : first;
            ++count;
        }
    }
    return count <= 0 ? 0.0f : static_cast<float>(48000.0 * count / (last - first));
}

void test_effects() {
    const auto one = [](StepEffect effect, int value, int note = 69) {
        Song song;
        for (Track& track : song.tracks) {
            track.mute = true;
        }
        Track& track = song.tracks[1];
        track.mute = false;
        track.set_machine(Machine::kFm1);
        track.fm = FmPatch(); // a sine
        track.knobs[static_cast<std::size_t>(kMachineKnobs + kVolume)] = 100;
        track.patterns[0][0].note = static_cast<std::uint8_t>(note);
        track.patterns[0][0].effect = effect;
        track.patterns[0][0].value = static_cast<std::uint8_t>(value);
        track.patterns[0][0].slide = true;
        song.tempo = 60; // a step is a quarter of a second
        Studio studio;
        studio.set_song(song);
        studio.play_pattern(0);
        std::vector<float> samples(2u * 12000u);
        studio.render(samples.data(), 12000u);
        return samples;
    };
    const auto part = [](const std::vector<float>& all, std::size_t from, std::size_t to) {
        return std::vector<float>(all.begin() + static_cast<std::ptrdiff_t>(2u * from), all.begin() + static_cast<std::ptrdiff_t>(2u * to));
    };
    check(std::fabs(heard_pitch(one(StepEffect::kNone, 0), 4000u) - 440.0f) < 2.0f, "the FM-1 is in tune");
    const auto chord = one(StepEffect::kArpeggio, 0x47);
    check(std::fabs(heard_pitch(part(chord, 2300u, 3900u), 0u) - 554.4f) < 12.0f, "arpeggio: the second note");
    check(std::fabs(heard_pitch(part(chord, 4300u, 5900u), 0u) - 659.3f) < 12.0f, "arpeggio: the third note");
    check(heard_pitch(part(one(StepEffect::kUp, 0xC0), 10500u, 12000u), 0u) > 800.0f, "the pitch slides up");
    check(heard_pitch(part(one(StepEffect::kDown, 0xC0), 10000u, 12000u), 0u) < 260.0f, "the pitch slides down");
    check(measure(part(one(StepEffect::kCut, 2), 8000u, 12000u)).peak < 0.02f, "a cut is silent");
    check(measure(part(one(StepEffect::kWait, 3), 0u, 5500u)).peak < 0.001f
              && measure(part(one(StepEffect::kWait, 3), 7000u, 12000u)).peak > 0.05f, "a note waits");
    check(measure(one(StepEffect::kChance, 0)).peak < 0.001f && measure(one(StepEffect::kChance, 255)).peak > 0.05f, "chance");
    check(measure(one(StepEffect::kLoud, 20)).peak < 0.4f * measure(one(StepEffect::kNone, 0)).peak, "a quiet step");
    Song song;
    Song again;
    song.tracks[1].patterns[2][3].effect = StepEffect::kAgain;
    song.tracks[1].patterns[2][3].value = 0xA7;
    song.tracks[0].patterns[0][1].hits = 5;
    song.tracks[0].patterns[0][1].effect = StepEffect::kChance;
    song.tracks[0].patterns[0][1].value = 0x80;
    song.tracks[5].length = 7;
    check(from_text(to_text(song), again) && to_text(again) == to_text(song) && again.tracks[1].patterns[2][3].value == 0xA7
              && again.tracks[0].patterns[0][1].hits == 5 && again.tracks[5].length == 7, "effects in a file");
}

void test_play() {
    // Many keys on one machine, each let go by itself
    for (const Machine machine : {Machine::kFm1, Machine::kJuno, Machine::kVolca, Machine::kBassline, Machine::kModal, Machine::kAns}) {
        Studio studio;
        studio.song().tracks[0].set_machine(machine);
        apply_preset(studio.song().tracks[0], 0);
        studio.song().tracks[0].knobs[kMachineKnobs + kRoom] = 0;
        std::vector<float> part(9600);
        for (const int note : {48, 52, 55}) {
            studio.key_down(0, note, false);
        }
        float loudest = 0.0f;
        for (int i = 0; i < 6; ++i) {
            studio.render(part.data(), 4800u);
            loudest = std::max(loudest, measure(part).peak);
        }
        check(loudest > 0.02f, std::string("keys sound: ") + machine_name(machine));
        for (const int note : {48, 52, 55}) {
            studio.key_up(0, note);
        }
        for (int i = 0; i < 300; ++i) {
            studio.render(part.data(), 4800u);
        }
        check(measure(part).peak < 0.002f, std::string("no key hangs: ") + machine_name(machine));
    }
    Session session; // the toys and the arpeggiator without the studio
    session.track = 7;
    std::vector<float> part(9600);
    session.arp.mode = Arpeggiator::Mode::kUp;
    session.key(7, 60, false);
    session.key(7, 64, false);
    float peak = 0.0f;
    for (int i = 0; i < 20; ++i) {
        session.studio.render(part.data(), 4800u);
        peak = std::max(peak, measure(part).peak);
    }
    check(peak > 0.01f && !session.studio.playing(), "the arpeggiator has a clock of its own");
    session.key_up(7, 60);
    session.key_up(7, 64);
    session.follow();
    check(!session.studio.runs_free(), "and it stops");
    for (int toy = 1; toy < static_cast<int>(Toy::kCount); ++toy) {
        session.toys.runs = {};
        session.toys.runs[static_cast<std::size_t>(toy)] = true;
        session.toys.scatter(5);
        session.toys.throw_ball(0.5f, 0.5f, 3);
        session.follow();
        peak = 0.0f;
        for (int i = 0; i < 60; ++i) {
            session.studio.render(part.data(), 4800u);
            peak = std::max(peak, measure(part).peak);
        }
        check(peak > 0.02f, std::string("a toy makes sound: ") + toy_name(static_cast<Toy>(toy)));
    }
    const Toys::Ring ring{0, 3, 8, 0};
    std::string hits;
    for (int i = 0; i < 8; ++i) {
        hits += Toys::euclid(ring, i) ? 'x' : '.';
    }
    check(hits == "x..x..x.", "three in eight: " + hits);

    Toys dial; // two bars, from the first one on whenever it starts
    std::vector<int> kicks;
    int now = 0;
    dial.hit = [&](int drum, bool) {
        if (drum == 0) {
            kicks.push_back(now);
        }
    };
    for (Toys::Lane& lane : dial.lanes) {
        lane.on = false;
    }
    dial.lanes[0] = {0, 1u | 1u << 5u | 1u << 31u, 1u, true};
    dial.runs[static_cast<std::size_t>(Toy::kShapes)] = true;
    for (now = 0; now < 64; ++now) {
        for (int tick = 0; tick < kTicks; ++tick) {
            dial.tick(now % kSteps, tick);
        }
    }
    check(kicks == std::vector<int>{0, 5, 31, 32, 37, 63}, "a dial goes around in two bars");
    Toys::turn(dial.lanes[0]);
    check(dial.lanes[0].hits == (1u | 1u << 1u | 1u << 6u) && dial.lanes[0].accents == 2u, "a shape turns around the end");

    JoyPlayer joy(session);
    joy.set_on(true);
    session.arp.mode = Arpeggiator::Mode::kOff;
    session.toys.runs = {};
    for (int track = 0; track < kTracks; ++track) {
        session.track = track;
        for (int button = 0; button < SDL_CONTROLLER_BUTTON_MAX; ++button) {
            for (const auto type : {SDL_CONTROLLERBUTTONDOWN, SDL_CONTROLLERBUTTONUP}) {
                SDL_Event event{};
                event.type = type;
                event.cbutton.button = static_cast<Uint8>(button);
                (void)joy.event(event);
                session.studio.render(part.data(), 800u);
            }
        }
        const auto before = session.current().knobs;
        for (const int value : {32767, -32768, 0}) {
            SDL_Event event{};
            event.type = SDL_CONTROLLERAXISMOTION;
            event.caxis.axis = SDL_CONTROLLER_AXIS_LEFTY;
            event.caxis.value = static_cast<Sint16>(value);
            check(joy.event(event), "the stick is for the instrument");
        }
        check(session.current().knobs == before, "the knob goes back with the stick");
    }
}

// Each section has a session of its own; only patching ties them together.
void test_sections() {
    for (const Track& track : Song().tracks) {
        check(track.mix(kPan) == 64 && track.mix(kVolume) > 0, "a new song is in the middle");
    }
    Session rebirth;
    Session box;
    box.toy_track = 0;
    box.toy_drums = 1;
    box.song().tracks[0].set_machine(Machine::kPluck);
    box.song().tracks[1].set_machine(Machine::kDrums808);
    std::vector<float> part(1600);
    rebirth.studio.set_song(demo_song(0));
    rebirth.toggle_play(true);
    check(rebirth.studio.playing() && !box.sounds_alone() && box.studio.rests() == false, "play starts one section");
    float loudest = 0.0f;
    for (int i = 0; i < 100; ++i) {
        box.studio.render(part.data(), 800u);
        loudest = std::max(loudest, measure(part).peak);
    }
    check(loudest < 0.001f, "and the toys stay silent");
    // With patching: the toys' steps come with those of the song
    box.song().tempo = rebirth.song().tempo;
    box.song().swing = rebirth.song().swing;
    std::vector<int> song_steps;
    std::vector<int> toy_steps;
    int block = 0;
    rebirth.studio.on_tick = [&](int step, int tick) { song_steps.push_back(100000 * block + 10 * step + tick); };
    box.studio.on_tick = [&](int step, int tick) { toy_steps.push_back(100000 * block + 10 * step + tick); };
    for (int i = 0; i < 77; ++i) { // somewhere in the song
        rebirth.studio.render(part.data(), 800u);
    }
    box.run_toy(static_cast<int>(Toy::kGrid));
    box.follow();
    song_steps.clear();
    for (block = 0; block < 400; ++block) {
        box.studio.follow_clock(rebirth.studio);
        rebirth.studio.render(part.data(), 800u);
        box.studio.render(part.data(), 800u);
    }
    check(song_steps.size() > 200u && song_steps == toy_steps, "one clock for both");
    box.silence();
    check(!box.sounds_alone() && !box.studio.runs_free() && rebirth.studio.playing(), "one ends, the other goes on");

    Session solo;
    solo.solo = true;
    solo.track = 0;
    solo.current().set_machine(Machine::kJuno);
    std::set<Machine> seen;
    for (int i = 0; i < static_cast<int>(Machine::kCount); ++i) {
        solo.next_machine(0, 1);
        seen.insert(solo.current().machine);
    }
    check(seen == std::set<Machine>(offered_machines().begin(), offered_machines().end()), "L and R reach every synth that is offered");
    check(!is_offered(Machine::kCs80) && is_offered(Machine::kWrecker), "guesses are in no list");
    for (int number = 0; number < demo_count(); ++number) {
        for (const Track& track : demo_song(number).tracks) {
            check(is_offered(track.machine), std::string("a demo without guesses: ") + machine_name(track.machine));
        }
    }
    {
        Song old; // but a song that has one still opens
        old.tracks[2].set_machine(Machine::kCs80);
        Song again;
        check(from_text(to_text(old), again) && again.tracks[2].machine == Machine::kCs80, "an old song keeps its synth");
        solo.current().set_machine(Machine::kCs80);
        solo.next_machine(0, 1);
        check(is_offered(solo.current().machine), "from an old synth on to one of the list");
    }
    PlayerSettings settings;
    check(!settings.patching && !settings_from_text(settings_to_text(settings)).patching, "patching is off at first");
    settings.patching = true;
    check(settings_from_text(settings_to_text(settings)).patching, "and is remembered");
}

// A track that changes between drums and notes keeps its rhythm, and gets its old steps back.
void test_carry() {
    const auto line = [](const Track& track) { // as in a file
        Song song;
        song.tracks[0].patterns = track.patterns;
        return to_text(song);
    };
    const auto steps_of = [](const Pattern& steps) {
        unsigned bits = 0;
        for (std::size_t i = 0; i < steps.size(); ++i) {
            bits |= steps[i].note != 0 || steps[i].hits != 0 ? 1u << i : 0u;
        }
        return bits;
    };
    for (int number = 0; number < demo_count(); ++number) {
        for (int track = 0; track < kTracks; ++track) {
            Song song = demo_song(number);
            Track& now = song.tracks[static_cast<std::size_t>(track)];
            const Track first = now;
            const bool drums = is_drums(first.machine);
            const std::string name = song.name + " " + std::to_string(track + 1);
            for (const Machine same : {Machine::kDrums909, Machine::kDrums808, Machine::kMegaDrive, Machine::kFm1}) {
                if (is_drums(same) == drums) {
                    carry_steps(song, track, same, 9);
                    now.set_machine(same);
                }
            }
            check(line(now) == line(first), name + ": the same steps on a machine of its kind");
            const Machine other = drums ? Machine::kMegaDrive : Machine::kDrums909;
            carry_steps(song, track, other, 9);
            now.set_machine(other);
            bool rhythm = true;
            bool kind = true;
            for (std::size_t pattern = 0; pattern < now.patterns.size(); ++pattern) {
                const unsigned before = steps_of(first.patterns[pattern]);
                const unsigned after = steps_of(now.patterns[pattern]);
                rhythm = rhythm && (drums ? before == after : (after & ~before) == 0u && (after != 0u) == (before != 0u));
                for (const Step& step : now.patterns[pattern]) {
                    kind = kind && (drums ? step.hits == 0 : step.note == 0);
                }
            }
            check(rhythm && kind, name + ": the rhythm stays with a machine of another kind");
            const Machine back = drums ? Machine::kDrums808 : Machine::kBassline;
            carry_steps(song, track, back, 9);
            now.set_machine(back);
            check(line(now) == line(first), name + ": and the steps come back");
        }
    }
    Song song = demo_song(0);
    Track& drums = song.tracks[0];
    const Pattern first = drums.patterns[0];
    carry_steps(song, 0, Machine::kMegaDrive, 9);
    drums.set_machine(Machine::kMegaDrive);
    drums.patterns[0][4] = {}; // changed in between
    drums.patterns[1] = {};
    carry_steps(song, 0, Machine::kDrums909, 9);
    check(drums.patterns[0][4].empty() && drums.patterns[0][0].hits == first[0].hits && steps_of(drums.patterns[1]) == 0u,
          "what was wiped in between stays away");
    Song held;
    held.tracks[1].patterns[0][0].note = held.tracks[1].patterns[0][1].note = 40;
    held.tracks[1].patterns[0][0].slide = true;
    carry_steps(held, 1, Machine::kDrums909, 9);
    held.tracks[1].set_machine(Machine::kDrums909);
    check(steps_of(held.tracks[1].patterns[0]) == 1u, "a long note is one hit");
    held.tracks[1].patterns[0] = {};
    carry_steps(held, 1, Machine::kBassline, 9);
    check(steps_of(held.tracks[1].patterns[0]) == 0u, "its end does not come back alone");
    // The way that the pages take
    Session session;
    session.studio.set_song(demo_song(3));
    session.track = 0;
    Track sound = session.current();
    sound.set_machine(Machine::kDrums909);
    session.use_sound(sound);
    check(steps_of(session.current().patterns[0]) != 0u && session.current().patterns[0][0].hits != 0u, "from a Mega Drive to a 909 with a beat");
}

// How loud a sine comes out of a filter, in dB.  next(sample) is the filter.
template <typename Next>
float response(float hertz, Next next) {
    double re = 0.0;
    double im = 0.0;
    constexpr int kCount = 48000;
    for (int i = 0; i < 2 * kCount; ++i) {
        const double at = 2.0 * 3.14159265358979 * hertz * i / 48000.0;
        const double y = next(static_cast<float>(0.001 * std::sin(at)));
        if (i >= kCount) {
            re += y * std::sin(at);
            im += y * std::cos(at);
        }
    }
    return static_cast<float>(20.0 * std::log10(2.0 * std::hypot(re, im) / kCount / 0.001));
}
// What a filter sings by itself after a push, in Hz; 0 if it falls silent
template <typename Next>
float song_of(Next next) {
    int rounds = 0;
    float last = 0.0f;
    float peak = 0.0f;
    for (int i = 0; i < 144000; ++i) {
        const float y = next(i < 20 ? 0.5f : 0.0f);
        if (i >= 96000) {
            rounds += last <= 0.0f && y > 0.0f ? 1 : 0;
            peak = std::max(peak, std::fabs(y));
        }
        last = y;
    }
    return peak > 0.01f ? static_cast<float>(rounds) : 0.0f;
}

// The filters against the theory of their circuits
void test_circuits() {
    const auto near = [](float value, float wanted, float most, const std::string& what) {
        check(std::fabs(value - wanted) <= most, what + ": " + std::to_string(value) + ", wanted " + std::to_string(wanted));
    };
    // The 303: s^4 + 2^(11/4) s^3 + 10 sqrt(2) s^2 + 2^(13/4) s + 1, with the high pass in the way back
    for (const float back : {0.0f, 8.0f, 15.0f}) {
        for (const float hertz : {60.0f, 250.0f, 500.0f, 1000.0f, 3000.0f}) {
            using Complex = std::complex<double>;
            const Complex x(0.0, hertz / 1000.0);
            const Complex all = x * x * x * x + std::pow(2.0, 2.75) * x * x * x + 10.0 * std::sqrt(2.0) * x * x + std::pow(2.0, 3.25) * x + 1.0;
            const Complex high = Complex(0.0, hertz) / Complex(100.7, hertz);
            const double wanted = 20.0 * std::log10(std::abs(1.0 / (all + static_cast<double>(back) * high)));
            DiodeLadder filter;
            near(response(hertz, [&](float in) { return filter.next(in, 1000.0f, back); }), static_cast<float>(wanted), 0.5f,
                 "303 filter, back " + std::to_string(back) + " at " + std::to_string(hertz));
        }
    }
    {
        DiodeLadder quiet;
        DiodeLadder sings;
        check(song_of([&](float in) { return quiet.next(in, 1000.0f, 16.0f); }) == 0.0f, "the 303 never sings by itself");
        check(song_of([&](float in) { return sings.next(in, 1000.0f, 20.0f); }) > 800.0f, "but it would beyond 19");
    }
    // The MS-20: 12 dB in an octave down from above, 6 dB up from below, and both sing at their corner
    {
        Korg35 a;
        Korg35 b;
        const float low = response(2000.0f, [&](float in) { return a.next(in, 250.0f, 0.0f, false); })
            - response(4000.0f, [&](float in) { return b.next(in, 250.0f, 0.0f, false); });
        near(low, 12.0f, 0.8f, "MS-20 low pass, dB in an octave");
        Korg35 c;
        Korg35 d;
        const float high = response(500.0f, [&](float in) { return c.next(in, 4000.0f, 0.0f, true); })
            - response(250.0f, [&](float in) { return d.next(in, 4000.0f, 0.0f, true); });
        near(high, 6.0f, 0.4f, "MS-20 high pass, dB in an octave");
        for (const bool top : {false, true}) {
            Korg35 sings;
            Korg35 quiet;
            near(song_of([&](float in) { return sings.next(in, 800.0f, 1.0f, top); }), 800.0f, 40.0f, "the MS-20 sings at its corner");
            check(song_of([&](float in) { return quiet.next(in, 800.0f, 0.7f, top); }) == 0.0f, "and not before");
        }
    }
    {
        FourPole a;
        near(response(1000.0f, [&](float in) { return a.next(in, 1000.0f, 0.0f, 0.0f); }), -12.04f, 0.1f, "four poles at their corner");
        FourPole sings;
        near(song_of([&](float in) { return sings.next(in, 1000.0f, 1.05f, 0.0f); }), 1000.0f, 15.0f, "four poles sing at their corner");
    }
    // The kick of the 808: 130 Hz for a moment and then 49.4 Hz
    {
        Track track;
        track.set_machine(Machine::kDrums808);
        track.knobs[0] = 64;
        track.knobs[1] = 127;
        track.knobs[2] = track.knobs[3] = 0;
        const std::unique_ptr<Voice> voice = make_voice(Machine::kDrums808);
        Step kick;
        kick.hits = kick.accents = 1;
        voice->play(kick, false, track.knobs);
        std::vector<float> samples(2u * 96000u);
        voice->render(samples.data(), 96000u, track.knobs);
        std::vector<float> rises; // where it comes up through zero
        for (std::size_t i = 1; i < 96000u; ++i) {
            if (samples[2u * i - 2u] <= 0.0f && samples[2u * i] > 0.0f) {
                rises.push_back(static_cast<float>(i));
            }
        }
        check(rises.size() > 60u, "the kick of the 808 rings");
        near(48000.0f / (rises.back() - rises[rises.size() - 2u]), 49.4f, 0.6f, "the kick of the 808 at its end, Hz");
        near(48000.0f / (rises[5] - rises[4]), 56.0f, 3.0f, "and after a tenth of a second");
    }
}

// What 1.3 repaired
void test_repairs() {
    std::vector<float> part(800);
    // A kick that starts again while it sounds goes on from where the last one was
    for (const Machine machine : {Machine::kDrums808, Machine::kDrums909, Machine::kDrumsFm, Machine::kDrumsUds, Machine::kDrumsBase, Machine::kDrumsRave}) {
        Track track;
        track.set_machine(machine);
        track.knobs[1] = track.knobs[2] = 110;
        const std::unique_ptr<Voice> voice = make_voice(machine);
        Step kick;
        kick.hits = 1;
        float worst = 0.0f;
        float last = 0.0f;
        for (int i = 0; i < 40; ++i) {
            if (i % 5 == 0) {
                voice->play(kick, false, track.knobs);
            }
            voice->render(part.data(), 400u, track.knobs);
            worst = i > 0 && i % 5 == 0 ? std::max(worst, std::fabs(part[0] - last)) : worst;
            last = part[798];
        }
        check(worst < 0.05f, std::string("a kick over a kick does not click: ") + machine_name(machine) + " " + std::to_string(worst));
    }
    // A key that is held while a knob makes it silent sounds again with the knob
    Studio studio;
    Track& bars = studio.song().tracks[0];
    bars.set_machine(Machine::kOrgan);
    bars.knobs[7] = bars.knobs[8] = 0;
    const auto knobs = bars.knobs;
    for (std::size_t bar = 0; bar < 7u; ++bar) {
        bars.knobs[bar] = 0;
    }
    studio.key_down(0, 60, false);
    for (int i = 0; i < 400; ++i) {
        studio.render(part.data(), 400u);
    }
    bars.knobs = knobs;
    float peak = 0.0f;
    for (int i = 0; i < 40; ++i) {
        studio.render(part.data(), 400u);
        peak = std::max(peak, measure(part).peak);
    }
    check(peak > 0.02f, "a held key wakes up with its knob");
    studio.key_up(0, 60);
    // Songs from before keep their mix
    Song song;
    song.tracks[0].set_machine(Machine::kPaula);
    song.tracks[0].knobs[kMachineKnobs + kVolume] = 100;
    std::string text = to_text(song);
    Song now;
    check(from_text(text, now) && now.tracks[0].mix(kVolume) == 100, "a new song stays as it is");
    text.replace(text.find("chipisizer 2"), 12u, "chipisizer 1");
    check(from_text(text, now), "an old song");
    const float before = 100.0f * 100.0f;
    const float after = static_cast<float>(now.tracks[0].mix(kVolume)) * static_cast<float>(now.tracks[0].mix(kVolume)) * machine_level(Machine::kPaula);
    check(std::fabs(after / before - 1.0f) < 0.04f, "an old song is as loud as it was");
}

// Two threads give exactly the sound of one, and the queue never runs dry.
void test_cores() {
    Helper helper({});
    for (int number = 0; number < demo_count(); ++number) {
        Studio alone;
        Studio both;
        both.set_helper(&helper);
        std::vector<float> one(800);
        std::vector<float> two(800);
        for (Studio* const each : {&alone, &both}) {
            each->set_song(demo_song(number));
            each->play_song();
        }
        bool same = true;
        for (int i = 0; i < 600 && same; ++i) {
            alone.render(one.data(), 400u);
            both.render(two.data(), 400u);
            same = one == two;
        }
        check(same, "two cores make the same sound: " + demo_song(number).name);
    }
}

void test_folders() {
    const auto top = std::filesystem::temp_directory_path() / "chipisizer_folders";
    std::error_code code;
    std::filesystem::remove_all(top, code);
    std::filesystem::create_directories(top / "music" / "Deep");
    std::filesystem::create_directories(top / "elsewhere" / "NSF");
    for (const char* const name : {"music/a.js", "music/Deep/b.js", "elsewhere/NSF/c.js", "elsewhere/read.me", "elsewhere/x.syx"}) {
        if (std::FILE* const file = std::fopen((top / name).string().c_str(), "wb")) {
            std::fputs("t*3", file);
            std::fclose(file);
        }
    }
    Session session;
    FilesPage page(session);
    const std::string root = top.generic_string();
    page.set_places({root}, root + "/music");
    std::string used;
    std::string played;
    page.on_folder = [&](const std::string& path) { used = path; };
    page.on_music = [&](const std::string& path, const std::string& file) { played = path + "|" + file; };
    Canvas canvas;
    const Theme theme(11, 10);
    const auto draw = [&] {
        for (int i = 0; i < 200; ++i) {
            canvas.begin(1280, 720);
            Ui ui(canvas, theme, 0, true, false, 0.0f);
            page.draw(ui, {10.0f, 49.0f, 620.0f, 285.0f});
            if (find_spot(canvas.spots(), 1000) != nullptr) {
                return;
            }
            SDL_Delay(5);
        }
    };
    page.open();
    draw();
    page.act(1001, Act::kUse); // Deep, a.js
    check(played == root + "/music|a.js", "plays a file: " + played);
    check(page.back() && page.path() == root, "out of the music folder");
    draw();
    check(page.take_focus() == 1001, "the cursor is on the folder that it came from");
    check(!page.back(), "the root is the end");
    page.act(1000, Act::kThird);
    check(used == root + "/elsewhere", "another folder for the jukebox: " + used);
    page.act(1000, Act::kUse);
    draw();
    check(find_spot(canvas.spots(), 1001) != nullptr && find_spot(canvas.spots(), 1002) == nullptr, "only folders and music are shown");
    std::filesystem::remove_all(top, code);
}

void test_banner() {
    for (int style = 0; style < recca::platform::kBannerStyles; ++style) {
        const auto rows = recca::platform::make_banner("Recca 92!", style);
        std::size_t first = 0;
        for (const std::string& row : rows) {
            std::size_t letters = 0;
            for (const char c : row) {
                letters += (static_cast<unsigned char>(c) & 0xC0u) != 0x80u ? 1u : 0u;
            }
            first = first == 0u ? letters : first;
            check(letters == first && letters > 20u, "the rows of a banner are as long as each other");
        }
        if (std::getenv("LIST_BANNERS") != nullptr) {
            for (const std::string& row : rows) {
                std::printf("%s\n", row.c_str());
            }
        }
    }
}

// Small files made by hand: one tone of 440 Hz each
void test_formats() {
    const auto folder = std::filesystem::temp_directory_path() / "chipisizer_formats";
    std::error_code code;
    std::filesystem::create_directories(folder, code);
    const auto play = [&](const std::string& name, const std::vector<std::uint8_t>& data, int& songs) {
        const std::string path = (folder / name).string();
        if (std::FILE* const file = std::fopen(path.c_str(), "wb")) {
            (void)std::fwrite(data.data(), 1u, data.size(), file);
            std::fclose(file);
        }
        recca::platform::SongNumber number;
        const auto stream = recca::platform::open_music(path, 0, false, number);
        songs = number.songs;
        std::vector<float> samples(2u * 48000u);
        check(stream != nullptr, "opens " + name);
        if (stream != nullptr) {
            for (std::size_t at = 0; at < samples.size(); at += 1600u) {
                (void)stream->render(samples.data() + at, 800u);
            }
        }
        check(measure(samples).good && measure(samples).peak > 0.02f && measure(samples).peak < 1.0f, "loudness of " + name);
        return samples;
    };
    int songs = 0;
    const auto sid = [](std::uint16_t play_at, const std::vector<std::uint8_t>& program) {
        std::vector<std::uint8_t> file(0x7Cu);
        const std::uint8_t head[] = {'P', 'S', 'I', 'D', 0, 2, 0, 0x7C, 0x10, 0, 0x10, 0,
                                     static_cast<std::uint8_t>(play_at >> 8u), static_cast<std::uint8_t>(play_at & 0xFFu), 0, 3, 0, 2};
        std::copy(std::begin(head), std::end(head), file.begin());
        file[0x77] = 0x24; // PAL, 8580
        file.insert(file.end(), program.begin(), program.end());
        return file;
    };
    // 440 Hz is 7493 = $1D45.  The play routine opens the gate, so without it all is silent.
    const std::vector<std::uint8_t> tone = {0xA9, 0x45, 0x8D, 0x00, 0xD4, 0xA9, 0x1D, 0x8D, 0x01, 0xD4, 0xA9, 0xF0, 0x8D, 0x06, 0xD4,
                                            0xA9, 0x0F, 0x8D, 0x18, 0xD4, 0x60,                       // $1015: play
                                            0xA9, 0x11, 0x8D, 0x04, 0xD4, 0x60};
    check(std::fabs(heard_pitch(play("called.sid", sid(0x1015, tone), songs), 40000u) - 440.0f) < 1.5f && songs == 3, "SID: the right pitch");
    std::vector<std::uint8_t> interrupts = {0x78, 0xA9, 0x20, 0x8D, 0x14, 0x03, 0xA9, 0x10, 0x8D, 0x15, 0x03, // SEI, $0314 = $1020
                                            0xA9, 0x45, 0x8D, 0x00, 0xD4, 0xA9, 0x1D, 0x8D, 0x01, 0xD4,
                                            0xA9, 0xF0, 0x8D, 0x06, 0xD4, 0x58, 0x60};
    interrupts.resize(0x20);
    for (const std::uint8_t byte : {0xA9, 0x0F, 0x8D, 0x18, 0xD4, 0xA9, 0x11, 0x8D, 0x04, 0xD4, 0xEE, 0x19, 0xD0, 0x4C, 0x31, 0xEA}) {
        interrupts.push_back(byte);
    }
    // Two digits in a byte: 19 + 28 has to be 47, and 47 - 28 is 19, or it stays silent.
    std::vector<std::uint8_t> digits = {0xF8, 0x18, 0xA9, 0x19, 0x69, 0x28, 0xC9, 0x47, 0xD0, 0xFE, 0x38, 0xE9, 0x28, 0xC9, 0x19, 0xD0, 0xFE, 0xD8};
    const std::uint16_t after_digits = static_cast<std::uint16_t>(0x1015u + digits.size());
    digits.insert(digits.end(), tone.begin(), tone.end());
    check(std::fabs(heard_pitch(play("digits.sid", sid(after_digits, digits), songs), 40000u) - 440.0f) < 1.5f, "SID: decimal numbers");
    // A pulse and a triangle together: play() checks that they can be heard, and it is not the triangle.
    std::vector<std::uint8_t> both = tone;
    both[0x16] = 0x51;
    const std::vector<float> two_waves = play("both.sid", sid(0x1015, both), songs);
    const std::vector<float> one_wave = play("called.sid", sid(0x1015, tone), songs);
    check(measure(two_waves).peak < 0.98f * measure(one_wave).peak || measure(two_waves).peak > 1.02f * measure(one_wave).peak, "SID: two waves at once");
    check(std::fabs(heard_pitch(play("interrupts.sid", sid(0, interrupts), songs), 40000u) - 440.0f) < 1.5f, "SID: by interrupts");

    std::vector<std::uint8_t> vgm(0x40u);
    const std::uint8_t name[] = {'V', 'g', 'm', ' '};
    std::copy(std::begin(name), std::end(name), vgm.begin());
    vgm[8] = 0x10;
    vgm[9] = 0x01;
    vgm[0x0C] = 0x99; // 3579545 Hz
    vgm[0x0D] = 0x9E;
    vgm[0x0E] = 0x36;
    vgm[0x34] = 0x0C;
    std::vector<std::uint8_t> opll = vgm;
    for (const std::uint8_t byte : {0x50, 0x8E, 0x50, 0x0F, 0x50, 0x90}) { // 254 = 440.4 Hz
        vgm.push_back(byte);
    }
    opll[0x0C] = opll[0x0D] = opll[0x0E] = 0;
    opll[0x10] = 0x99;
    opll[0x11] = 0x9E;
    opll[0x12] = 0x36;
    for (const std::uint8_t byte : {0x51, 0x30, 0x40, 0x51, 0x10, 0x20, 0x51, 0x20, 0x19}) { // the flute, 288 in block 4
        opll.push_back(byte);
    }
    for (std::vector<std::uint8_t>* const each : {&vgm, &opll}) {
        for (int i = 0; i < 120; ++i) {
            each->push_back(0x62);
        }
        each->push_back(0x66);
        const std::size_t size = each->size() - 4u;
        (*each)[4] = static_cast<std::uint8_t>(size & 0xFFu);
        (*each)[5] = static_cast<std::uint8_t>(size >> 8u);
        (*each)[0x18] = 0x48; // samples: 120 * 735
        (*each)[0x19] = 0x58;
        (*each)[0x1A] = 0x01;
    }
    check(std::fabs(heard_pitch(play("psg.vgm", vgm, songs), 20000u) - 440.4f) < 2.0f, "VGM: the right pitch");
    const float flute = heard_pitch(play("opll.vgm", opll, songs), 40000u);
    check(std::fabs(flute - 436.9f) < 6.0f, "VGM: the YM2413 sounds, " + std::to_string(flute));

    // A sound chip that needs the other player: the SCC with a square of 32 steps
    std::vector<std::uint8_t> scc(0x100u);
    std::copy(std::begin(name), std::end(name), scc.begin());
    scc[8] = 0x61;
    scc[9] = 0x01;
    scc[0x34] = 0x100 - 0x34;
    scc[0x9C] = 0xFD; // 1789773 Hz
    scc[0x9D] = 0x4F;
    scc[0x9E] = 0x1B;
    const auto add = [&](std::initializer_list<int> bytes) {
        for (const int byte : bytes) {
            scc.push_back(static_cast<std::uint8_t>(byte));
        }
    };
    for (int i = 0; i < 32; ++i) {
        add({0xD2, 0, i, i < 16 ? 0x60 : 0xA0});
    }
    add({0xD2, 1, 0, 253, 0xD2, 1, 1, 0, 0xD2, 2, 0, 15, 0xD2, 3, 0, 1}); // 3579545 / 32 / 254 = 440.4
    for (int i = 0; i < 120; ++i) {
        add({0x62});
    }
    add({0x66});
    check(std::fabs(heard_pitch(play("scc.vgm", scc, songs), 20000u) - 440.4f) < 2.0f, "VGM: the SCC");
    // YM: 100 times the 14 registers of the AY at 2 MHz, first all of the first one and so on
    std::vector<std::uint8_t> ym = {'Y', 'M', '3', '!'};
    for (const int value : {0x1C, 0x01, 0, 0, 0, 0, 0, 0x3E, 13, 0, 0, 0, 0, 0xFF}) { // 284 = 440.1 Hz
        ym.insert(ym.end(), 100u, static_cast<std::uint8_t>(value));
    }
    check(std::fabs(heard_pitch(play("st.ym", ym, songs), 20000u) - 440.1f) < 2.0f, "YM: the right pitch");

    // SAP: POKEY by hand, with AUDF 71 for 440 Hz or so
    const std::string about = "SAP\r\nAUTHOR \"X\"\r\nSONGS 2\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2010\r\n";
    std::vector<std::uint8_t> sap(about.begin(), about.end());
    for (const std::uint8_t byte : {0xFF, 0xFF, 0x00, 0x20, 0x10, 0x20, 0xA9, 0x47, 0x8D, 0x00, 0xD2, 0xA9, 0xAF, 0x8D, 0x01, 0xD2,
                                    0x60, 0xEA, 0xEA, 0xEA, 0xEA, 0xEA, 0x60}) {
        sap.push_back(byte);
    }
    const float pokey = heard_pitch(play("pokey.sap", sap, songs), 20000u);
    check(std::fabs(pokey - 440.0f) < 8.0f && songs == 2, "SAP: the right pitch, " + std::to_string(pokey));
    recca::platform::SongNumber number; // what is broken is not played, and nothing breaks
    for (const char* const suffix : {".sid", ".vgm", ".vgz", ".sap", ".spc", ".gbs", ".ay", ".hes", ".kss", ".gym", ".nsfe", ".ptcop", ".pttune", ".ahx", ".hvl", ".ym"}) {
        for (const std::size_t size : {std::size_t{0}, std::size_t{30}, std::size_t{4000}}) {
            const std::string path = (folder / (std::string("broken") + suffix)).string();
            if (std::FILE* const file = std::fopen(path.c_str(), "wb")) {
                for (std::size_t i = 0; i < size; ++i) {
                    std::fputc(static_cast<int>(i * 7u % 251u), file);
                }
                std::fclose(file);
            }
            const auto stream = recca::platform::open_music(path, 0, false, number);
            std::vector<float> samples(1600);
            check(stream == nullptr || (stream->render(samples.data(), 800u), measure(samples).good), std::string("broken") + suffix);
        }
    }
    std::filesystem::remove_all(folder, code);
}

void test_files() {
    const auto folder = std::filesystem::temp_directory_path() / "chipisizer_tests";
    std::error_code code;
    std::filesystem::remove_all(folder, code);
    Session session;
    session.folder = folder.string();
    session.studio.set_song(demo_song(2));
    session.song().name = "A/B: \xe6\x97\xa5";
    const std::string text = to_text(session.song());
    session.save_file();
    check(session.files.size() == 1u, "the song is in the list");
    session.load(Song());
    check(!session.files.empty() && session.load_file(session.files.front()) && to_text(session.song()) == text,
          "a saved song comes back");
    recca::platform::SongNumber number;
    const auto stream = recca::platform::open_music((folder / (session.files.front() + ".studio")).string(), 1,
                                                    false, number);
    std::vector<float> part(9600);
    check(stream != nullptr && stream->render(part.data(), 4800u) && measure(part).peak > 0.01f,
          "the jukebox plays it, too");
    session.later = [](const std::function<void()>& task) { task(); };
    session.song().order = {0};
    session.save_sound();
    std::uintmax_t size = 0;
    for (const auto& each : std::filesystem::directory_iterator(folder)) {
        size = each.path().extension() == ".wav" ? each.file_size() : size;
    }
    check(size > 48000u * 4u * 3u, "a WAV file");
    std::filesystem::remove_all(folder, code);
}

void test_bytebeat() {
    recca::BeatFile file;
    std::string error;
    check(recca::read_bytebeat("t*(42&t>>10)", file, error), "reads a formula");
    const auto beat = recca::Bytebeat::create(file, error);
    std::vector<float> part(9600);
    check(beat != nullptr && beat->render(part.data(), 4800u) && measure(part).peak > 0.1f, "plays a formula");

    // Of other sites
    const auto value = [&](const std::string& text, double t) {
        double left = 0.0;
        double right = 0.0;
        const auto formula = recca::Formula::compile(text, 8000.0, error);
        check(formula != nullptr, text + ": " + error);
        if (formula != nullptr && t > 0.0 && !recca::formula::StackFormula::is_one(text)) {
            (void)formula->evaluate(0.0, left, right); // where songs prepare what they need
        }
        return formula != nullptr && formula->evaluate(t, left, right) ? left : -1e9;
    };
    check(value("rpn: t 2 * 7 +", 5) == 17.0 && value("rpn: 5 1 swap -", 0) == -4.0 && value("rpn: 1 2 3 2 pick", 0) == 1.0
              && value("rpn: 7 2 >", 0) == 4294967295.0, "a stack");
    check(value("glitch://x!a2d!aFf", 10) == 25.0 && value("glitch:x!a.2.3!d!f", 1) == 7.0, "the short form of the Glitch Machine");
    check(recca::read_bytebeat("t 2 * t 5 >> &", file, error) && file.code.rfind("rpn:", 0) == 0, "finds out that it is for a stack");
    check(recca::read_bytebeat("t * 2 & 5", file, error) && file.code.rfind("rpn:", 0) != 0, "and that it is not");
    check(value("br(t)", 1) == 128.0 && value("bitC(t,4,9)", 4) == 9.0 && std::fabs(value("sinf(t)", 64) - 1.0) < 1e-9, "functions of EnBeat");
    check(value("br=3,br*t", 2) == 6.0, "a song can use their names");
    for (int mode = 0; mode < static_cast<int>(recca::BeatMode::kCount); ++mode) {
        recca::BeatFile written{"t*3-900", {16000, static_cast<recca::BeatMode>(mode)}};
        recca::BeatFile again;
        const auto sounds = recca::Bytebeat::create(written, error);
        check(recca::read_bytebeat(recca::write_bytebeat(written), again, error) && again.settings.mode == written.settings.mode
                  && again.settings.rate == 16000 && sounds != nullptr && sounds->render(part.data(), 4800u) && measure(part).good,
              std::string("mode ") + recca::beat_mode_name(written.settings.mode));
    }
    // The link that html5bytebeat starts with
    const std::string html5 = "https://greggman.com/downloads/examples/html5bytebeat/html5bytebeat.html#t=0&e=0&s=8000&bb="
        "5d000001001400000000000000001461cc403ebd1b3df4f78ee66fe76abfec87b7777fd27ffff85bd000";
    check(recca::has_beat_link(html5) && recca::read_bytebeat(html5, file, error) && file.settings.rate == 8000
              && file.settings.mode == recca::BeatMode::kByte, "a link to html5bytebeat: " + error);
    if (std::getenv("BEAT_LINKS") != nullptr) { // for a comparison with the original programs
        std::FILE* const links = std::fopen(std::getenv("BEAT_LINKS"), "rb");
        std::string line;
        for (int c = std::fgetc(links); c != EOF; c = std::fgetc(links)) {
            if (c != '\n') {
                line += static_cast<char>(c);
                continue;
            }
            const bool good = recca::read_bytebeat(line, file, error);
            const auto formula = good ? recca::Formula::compile(file.code, file.settings.rate, error) : nullptr;
            std::printf("%d %d", file.settings.rate, static_cast<int>(file.settings.mode));
            for (int t = 0; t < 3000 && formula != nullptr; ++t) {
                double left = 0.0;
                double right = 0.0;
                (void)formula->evaluate(t, left, right);
                if (t % 100 == 7) {
                    std::printf(" %.6g", left);
                }
            }
            std::printf("%s\n", good ? "" : error.c_str());
            line.clear();
        }
        std::fclose(links);
    }
}

// A small MOD: a wave of 32 samples plays A with a slide of rows, and noise named SNARE.
std::vector<std::uint8_t> small_mod() {
    std::vector<std::uint8_t> file(1084u + 1024u, 0u);
    const auto put = [&](std::size_t at, const std::string& text) { std::copy(text.begin(), text.end(), file.begin() + static_cast<std::ptrdiff_t>(at)); };
    put(0u, "LITTLE ONE");
    put(20u, "lead");
    put(50u, "snare 1");
    const auto word = [&](std::size_t at, unsigned value) {
        file[at] = static_cast<std::uint8_t>(value >> 8u);
        file[at + 1u] = static_cast<std::uint8_t>(value);
    };
    word(42u, 16u); // words
    file[45u] = 64u;
    word(48u, 16u); // the loop
    word(72u, 500u);
    file[75u] = 64u;
    word(78u, 1u);
    file[950u] = 1u;
    put(1080u, "M.K.");
    const auto note = [&](int row, int channel, unsigned period, unsigned sample, unsigned effect) {
        const std::size_t at = 1084u + 16u * static_cast<std::size_t>(row) + 4u * static_cast<std::size_t>(channel);
        file[at] = static_cast<std::uint8_t>((sample & 0xF0u) | period >> 8u);
        file[at + 1u] = static_cast<std::uint8_t>(period);
        file[at + 2u] = static_cast<std::uint8_t>(sample << 4u | effect >> 8u);
        file[at + 3u] = static_cast<std::uint8_t>(effect);
    };
    for (int row = 0; row < 64; row += 8) {
        note(row, 0, 428u, 1u, row == 8 ? 0x037u : 0u); // C
        note(row + 4, 0, 285u, 1u, 0u);                 // G
        note(row + 4, 1, 428u, 2u, 0u);
    }
    note(6, 0, 0u, 0u, 0xC00u); // silence before the G
    for (int i = 0; i < 32; ++i) {
        file.push_back(static_cast<std::uint8_t>(i < 16 ? 100 : -100));
    }
    std::uint32_t chance = 5u;
    for (int i = 0; i < 1000; ++i) {
        chance = chance * 1664525u + 1013904223u;
        file.push_back(static_cast<std::uint8_t>(chance >> 16u));
    }
    return file;
}

void test_import() {
    ImportedSong made;
    std::string error;
    check(can_import("a/B.XM") && !can_import("a.mp3") && !can_import("mod"), "which files can be imported");
    check(import_module(small_mod(), made, error), "imports a MOD: " + error);
    const Song& song = made.song;
    check(song.name == "LITTLE ONE" && song.tempo == 125 && song.order.size() == 4u && !made.cut && made.left_out == 0 && made.notes == 24,
          "its name, tempo and length");
    check(is_drums(song.tracks[0].machine) && song.tracks[0].patterns[0][4].hits == 2u && song.tracks[0].patterns[0][0].hits == 0u, "the snare is a snare");
    const Pattern& lead = song.tracks[1].patterns[0];
    check(lead[0].note == 60 && lead[4].note == 67, "the pitch comes from the sample: " + std::to_string(lead[0].note) + " " + std::to_string(lead[4].note));
    check(lead[5].note == 67 && lead[4].slide && lead[6].note == 0, "a note is held until it is silent");
    check(lead[8].effect == StepEffect::kArpeggio && lead[8].value == 0x37, "the arpeggio comes along");
    check(song.order[1] == song.order[2] && song.order[0] != song.order[1], "parts that are the same are one pattern");
    Song again;
    check(from_text(to_text(song), again) && to_text(again) == to_text(song), "an imported song as text and back");
    std::uint32_t chance = 3;
    for (int turn = 0; turn < 3000; ++turn) { // damaged ones do no harm
        std::vector<std::uint8_t> broken = small_mod();
        for (int i = 0; i < 12; ++i) {
            chance = chance * 1664525u + 1013904223u;
            broken[(chance >> 8u) % (turn % 2 == 0 ? broken.size() : 1100u)] = static_cast<std::uint8_t>(chance >> 3u);
        }
        broken.resize(turn % 3 == 0 ? (chance >> 9u) % broken.size() : broken.size());
        (void)import_module(broken, made, error);
    }
    Song large; // more patterns and places than up to 1.3
    large.order.assign(static_cast<std::size_t>(kLongestSong), static_cast<std::uint8_t>(kPatterns - 1));
    large.tracks[2].patterns[static_cast<std::size_t>(kPatterns - 1)][15].note = 50;
    check(from_text(to_text(large), again) && again.order.size() == static_cast<std::size_t>(kLongestSong)
              && again.tracks[2].patterns[static_cast<std::size_t>(kPatterns - 1)][15].note == 50, "a song of the largest size");
}

void test_beat_maker() {
    using namespace recca;
    std::string error;
    std::vector<float> part(9600);
    for (int number = 0; number < static_cast<int>(BeatKind::kCount); ++number) {
        const auto kind = static_cast<BeatKind>(number);
        std::set<std::string> different;
        for (int seed = 0; seed < 25; ++seed) {
            const BeatFile file = make_beat(kind, seed);
            const std::string name = std::string(beat_kind_name(kind)) + " " + std::to_string(seed);
            check(make_beat(kind, seed).code == file.code, "the same number makes the same beat: " + name);
            different.insert(file.code);
            const auto beat = Bytebeat::create(file, error);
            check(beat != nullptr && beat->render(part.data(), 4800u) && beat->error().empty() && measure(part).good, name + ": " + error);
            for (const BeatToken& token : beat_tokens(file.code)) {
                const std::string turned = turn_token(file.code, token, 1);
                check(turned != file.code && Formula::compile(turned, 8000.0, error) != nullptr, name + " turned: " + turned + " " + error);
            }
            const std::string mutant = mutate_beat(file, static_cast<std::uint32_t>(seed));
            check(mutant.empty() || (mutant != file.code && is_lively({mutant, file.settings})), name + " changed by chance");
        }
        check(different.size() > 20u, std::string("other numbers make other beats: ") + beat_kind_name(kind));
    }
    for (const BeatLesson& lesson : beat_lessons()) {
        check(is_lively({lesson.code, {}}), std::string("a lesson sounds: ") + lesson.name);
    }
    const auto turned = [](const std::string& code, std::size_t which, int amount) { return turn_token(code, beat_tokens(code)[which], amount); };
    check(turned("t*5&t>>7", 1u, 1) == "t*6&t>>7" && turned("t*5&t>>7", 4u, -1) == "t*5&t>>6" && turned("t*5&t>>7", 0u, 1) == "t/5&t>>7", "numbers and signs turn");
    check(turned("t*.5", 1u, 1) == "t*.6" && turned("0x00FF&t", 0u, 1) == "0x0100&t" && turned("t*1.25", 1u, -1) == "t*1.24", "other ways to write numbers");
    check(beat_tokens("a1=t=>t**2&&t==3||'5+5'/*7*/ // 8").size() == 2u, "names, notes and texts are left alone");
    check(scale_token("0x8001>>t", beat_tokens("0x8001>>t")[0], true) == "0x0003>>t", "a pattern goes around");
    for (int layer = 0; layer < static_cast<int>(BeatLayer::kCount); ++layer) {
        const BeatFile plain{"t*(t>>9&t>>7)", {}};
        const std::string code = add_layer(plain, static_cast<BeatLayer>(layer));
        check(!code.empty() && Formula::compile(code, 8000.0, error) != nullptr, std::string("a layer: ") + beat_layer_name(static_cast<BeatLayer>(layer)));
    }
    // A saw of 3445 Hz at 11025 Hz: all that is no multiple of it is a false tone.
    const auto false_tones = [&](BeatSound sound) {
        const auto beat = Bytebeat::create({"t*80", {11025, BeatMode::kByte}}, error);
        ChannelOptions options;
        options.beat_sound = static_cast<int>(sound);
        beat->set_channel_options(options);
        std::vector<float> samples(2u * 48000u);
        beat->render(samples.data(), 24000u);
        beat->render(samples.data(), 48000u);
        double all = 0.0;
        double low = 0.0;
        for (int hz = 100; hz < 24000; hz += 25) { // energy that belongs to the values against the rest
            double re = 0.0;
            double im = 0.0;
            for (std::size_t i = 0; i < 9600u; ++i) {
                const double angle = 6.283185307 * hz * static_cast<double>(i) / 48000.0;
                const double window = 0.5 - 0.5 * std::cos(6.283185307 * static_cast<double>(i) / 9600.0);
                re += window * samples[2u * i] * std::cos(angle);
                im += window * samples[2u * i] * std::sin(angle);
            }
            const double power = re * re + im * im;
            // 80/256 of the rate: every tone is a multiple of an 16th of the rate, 689 Hz
            const double place = hz / (11025.0 / 16.0);
            (std::fabs(place - std::round(place)) * 689.0 < 30.0 ? all : low) += power;
        }
        return low / all;
    };
    const double raw = false_tones(BeatSound::kRaw);
    const double clean = false_tones(BeatSound::kClean);
    check(clean < 0.1 * raw, "clean has fewer false tones than raw: " + std::to_string(clean) + " " + std::to_string(raw));
    const auto beat = Bytebeat::create({"t", {}}, error);
    check(beat->can_seek() && beat->seek(10.0) == 10.0 && beat->t() == 80000.0, "a formula can go anywhere");
}

// Waves without false tones: what a saw has beside its own harmonics
void test_waves() {
    constexpr int kLength = 48000;
    for (const float hertz : {441.7f, 2638.7f}) {
        Oscillator wave;
        std::vector<double> samples(kLength);
        const float step = hertz / kRate;
        for (double& sample : samples) {
            (void)wave.move(step);
            sample = static_cast<double>(wave.saw(step));
        }
        const auto power = [&](int k) {
            std::complex<double> sum;
            std::complex<double> turned = 1.0;
            const std::complex<double> each = std::polar(1.0, -6.283185307179586 * k / kLength);
            for (int i = 0; i < kLength; ++i) {
                const double turn = 6.283185307179586 * i / kLength;
                sum += (0.42 - 0.5 * std::cos(turn) + 0.08 * std::cos(2.0 * turn)) * samples[static_cast<std::size_t>(i)] * turned;
                turned *= each;
            }
            return std::norm(sum);
        };
        const double own = power(static_cast<int>(std::lround(hertz)));
        double wrong = 0.0;
        for (int k = 200; k < 15000; k += 37) {
            const double number = k / static_cast<double>(hertz);
            wrong = std::fabs(number - std::round(number)) * static_cast<double>(hertz) < 8.0 ? wrong : std::max(wrong, power(k));
        }
        check(wrong < 1e-6 * own, "a saw of " + std::to_string(hertz) + " Hz has false tones: " + std::to_string(10.0 * std::log10(wrong / own)));
    }
    // Twice the rate and back changes nothing but the time
    recca::TwiceAsFast twice;
    float worst = 0.0f;
    std::vector<float> in(400);
    for (std::size_t i = 0; i < in.size(); ++i) {
        in[i] = std::sin(0.4f * static_cast<float>(i));
        const float out = twice.next(in[i], [](float x) { return x; });
        worst = i > 60u ? std::max(worst, std::fabs(out - in[i - 15u])) : worst;
    }
    check(worst < 0.01f, "up and down again: " + std::to_string(worst));
}

// A tone of 1 kHz is loudest where it belongs, now and in the last column that is full
void test_picture() {
    recca::platform::SoundPicture picture;
    std::vector<float> samples(1600);
    for (int i = 0, t = 0; i < 40; ++i) {
        for (std::size_t frame = 0; frame < 800u; ++frame, ++t) {
            samples[2u * frame] = samples[2u * frame + 1u] = 0.25f * std::sin(6.2831853f * static_cast<float>(t % 48) / 48.0f);
        }
        picture.add(samples);
        picture.look(0u, 1.0f / 60.0f);
    }
    std::size_t now = 0;
    std::size_t lately = 0;
    const auto& column = picture.column(recca::platform::SoundPicture::kColumns - 1u);
    for (std::size_t band = 0; band < recca::platform::SoundPicture::kBands; ++band) {
        now = picture.bands()[band].level > picture.bands()[now].level ? band : now;
        lately = column[band] > column[lately] ? band : lately;
    }
    const float hertz = recca::platform::SoundPicture::frequency(static_cast<float>(now));
    check(std::fabs(hertz - 1000.0f) < 70.0f && lately == now, "a tone in the pictures: " + std::to_string(hertz));
    check(std::fabs(picture.bands()[now].level - (-12.04f + 72.0f) / 60.0f) < 0.02f, "as loud as it is: " + std::to_string(picture.bands()[now].level));
}

// Hears that a song goes around, and how long one round is
void test_loop_finder() {
    std::vector<float> part(1600);
    for (const int number : {0, 3}) {
        const Song song = demo_song(number);
        const double length = static_cast<double>(song.order.size()) * kSteps * 15.0 / song.tempo;
        for (const bool goes_on : {false, true}) {
            Studio studio;
            Song longer = song;
            if (goes_on) { // never the same twice
                const std::vector<std::uint8_t> known = song.order;
                longer.order.clear();
                std::uint32_t chance = 99;
                for (int i = 0; i < 90; ++i) {
                    chance = chance * 1664525u + 1013904223u;
                    longer.order.push_back(known[(chance >> 16u) % known.size()]);
                }
            }
            studio.set_song(longer);
            studio.play_song();
            recca::LoopFinder finder;
            finder.begin();
            double seconds = 0.0;
            while (seconds < 4.0 * length && !finder.found()) {
                studio.render(part.data(), 800u);
                (void)finder.listen(part.data(), 800u);
                seconds += 1.0 / 60.0;
            }
            check(goes_on ? !finder.found() : finder.found() && std::fabs(finder.round() - length) < 0.15 && seconds > 2.0 * length,
                  song.name + (goes_on ? " goes on" : " goes around") + ": " + std::to_string(finder.round()) + " at " + std::to_string(seconds));
        }
    }
}

void test_playlists() {
    using namespace recca::platform;
    const auto top = std::filesystem::temp_directory_path() / "chipisizer_lists";
    std::error_code code;
    std::filesystem::remove_all(top, code);
    const std::string folder = top.generic_string();
    check(save_playlist(folder, {"B", {"x/2.js", "1.js", "/else/where.js"}}) && save_playlist(folder, {"A", {}}) && save_playlist(folder, {"A", {"3.js"}}), "playlists are written");
    std::vector<Playlist> lists = load_playlists(folder);
    check(lists.size() == 2u && lists[0].name == "A" && lists[0].files.size() == 1u && lists[1].files.size() == 3u && lists[1].files[0] == "x/2.js", "and read again");
    std::filesystem::remove_all(top, code);
    Jukebox list;
    JukeboxOptions options;
    options.show = JukeboxShow::kPlaylists;
    list.set_files(std::make_shared<const MusicLibrary>("/music", std::vector<std::string>{"1.js", "3.js", "x/2.js"}));
    list.set_playlists(lists);
    list.refresh(options);
    check(list.rows().size() == 2u && list.row_name(list.rows()[1]) == "B" && list.track_count() == 4u, "both are in the list");
    list.point(Jukebox::Focus::kTracks, 1u);
    check(list.chosen_playlist() == 1 && list.chosen_files(options).size() == 3u, "all files of one");
    list.activate(options);
    check(list.open_playlist() == 1 && list.rows().size() == 4u && list.row_name(list.rows()[3]) == "where", "it opens");
    list.point(Jukebox::Focus::kTracks, 1u);
    check(list.chosen_entry() == 0 && list.chosen_file() == "x/2.js", "in its own order");
    list.activate(options);
    std::string order;
    for (int i = 0; i < 4; ++i) {
        order += list.current()->choice.file + " ";
        list.skip(options, 1);
    }
    check(order == "x/2.js 1.js /else/where.js x/2.js ", "it plays in its order: " + order);
    std::swap(lists[1].files[0], lists[1].files[1]);
    list.set_playlists(lists);
    list.refresh(options);
    list.requeue();
    list.show_file("1.js");
    check(list.chosen_entry() == 0, "a moved entry");
    check(list.leave_folder(options) && list.open_playlist() < 0 && list.cursor() == 1u && !list.leave_folder(options), "and out of it");
    list.find(options, "where");
    check(list.rows().size() == 1u, "finds in all playlists");
    list.find(options, "");
    options.show = JukeboxShow::kAll;
    list.refresh(options);
    check(list.rows().size() == 3u, "all music as before"); // a folder and two files
    // Music that goes around: it ends when the player heard all of it, or after a long time
    check(list.play_file(options, "1.js") && list.play_length(options, 0.0f) == 0.0f && list.play_length(options, 400.0f) == 400.0f, "the length");
    list.advance(options, 500.0f, false, false);
    check(list.current()->choice.file == "1.js" && list.gain(options) == 1.0f, "nothing cuts it off");
    options.endless = true;
    list.advance(options, 4000.0f, false, false);
    check(list.play_length(options, 0.0f) == 0.0f && list.current()->choice.file == "1.js" && list.gain(options) == 1.0f, "no end");
    options.endless = false;
    list.advance(options, 1.0f, false, false);
    check(list.current()->choice.file == "1.js" && list.gain(options) == 1.0f, "and it does not stop at once after that");
    list.set_end(list.seconds());
    check(list.play_length(options, 0.0f) == list.seconds() + 5.0f, "a length that was found");
    list.advance(options, 2.5f, false, false);
    check(std::fabs(list.gain(options) - 0.5f) < 0.01f, "fades out");
    list.advance(options, 3.0f, false, false);
    check(list.current()->choice.file != "1.js" && list.end() == 0.0f, "and the next one comes");
    options.endless = true;
    PlayerSettings settings;
    settings.jukebox = options;
    settings.jukebox.show = JukeboxShow::kPlaylists;
    settings.player_size = 2;
    settings.player_pad = settings.time_left = true;
    settings.channels.beat_sound = 1;
    settings.channels.sid_model = 2;
    settings.channels.muted = 5u;
    settings.rack.knobs = recca::rack_presets().back().knobs;
    settings.rack.on = false;
    settings.colors = recca::platform::kThemeCount;
    settings.own_back = 5;
    settings.face = 12;
    settings.rack.everything = true;
    settings.stage.output = recca::OutputStage::kTelephone;
    const PlayerSettings again = settings_from_text(settings_to_text(settings));
    check(again.jukebox.endless && again.jukebox.show == JukeboxShow::kPlaylists && again.player_size == 2 && again.player_pad && again.time_left
              && again.channels.beat_sound == 1, "the new settings are remembered");
    check(again.channels.sid_model == 2 && again.rack == settings.rack && again.stage.output == settings.stage.output, "and those of the page AMP");
    check(again.colors == settings.colors && again.own_back == 5 && again.face == 12, "and those of the page THEME");
    check(again.channels.muted == 0u, "a channel that is off is on again next time");
    check(!settings_from_text("volume=5\nchip_seconds=0\n").jukebox.endless, "old settings play to the end");
    const auto stream = std::make_unique<StudioStream>(demo_song(0));
    const double long_one = stream->length();
    std::vector<float> part(9600);
    double left = 0.0;
    const double at = stream->seek(long_one - 8.0);
    while (left < 60.0 && stream->render(part.data(), 4800u)) {
        left += 0.1;
    }
    check(stream->can_seek() && std::fabs(at + left - long_one) < 0.6, "a song goes to another place: " + std::to_string(at) + " " + std::to_string(left) + " " + std::to_string(long_one));
}

} // namespace

// Two channels of a chip that says what it plays: a tune, and a kick drum
struct ToneMusic : recca::MusicStream {
    double at = 0.0;
    bool render(float* samples, std::size_t frames) override {
        std::fill(samples, samples + 2u * frames, 0.0f);
        at += static_cast<double>(frames) / 48000.0;
        return true;
    }
    bool tones(std::vector<recca::Tone>& to) const override {
        constexpr int kTune[] = {60, 64, 67, 72};
        const double step = at / 0.125;
        const int note = kTune[static_cast<int>(step / 2.0) % 4];
        const bool on = std::fmod(step, 2.0) < 1.7;
to.assign(1u, {});
        to[0].chip = recca::Tone::Chip::kNes;
        to[0].hertz = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        to[0].volume = on ? 0.6f : 0.0f;
        return true;
    }
};

void test_suite() {
    using namespace recca;
    // The rack
    std::vector<float> wave(9600u);
    const auto fill = [&wave](double hertz) {
        for (std::size_t i = 0; i < wave.size() / 2u; ++i) {
            wave[2u * i] = wave[2u * i + 1u] = 0.4f * static_cast<float>(std::sin(6.283185307 * hertz * static_cast<double>(i) / 48000.0));
        }
    };
    fill(440.0);
    const std::vector<float> before = wave;
    SoundRack plain;
    plain.process(wave, {});
    float off = 0.0f;
    for (std::size_t i = 0; i < wave.size(); ++i) {
        off = std::max(off, std::fabs(wave[i] - before[i]));
    }
    check(off < 0.0001f, "a rack that does nothing changes nothing");
    for (const RackPreset& preset : rack_presets()) {
        SoundRack rack;
        bool good = true;
        for (int turn = 0; turn < 40; ++turn) {
            fill(110.0 * (1 + turn % 9));
            rack.process(wave, {preset.knobs, true, false});
            good = good && measure(wave).good;
        }
        check(good, std::string("the rack: ") + preset.name);
    }
    RackOptions most;
    most.knobs.fill(kRackMost);
    SoundRack full;
    for (int turn = 0; turn < 100; ++turn) {
        fill(55.0 * (1 + turn % 20));
        full.process(wave, most);
        check(measure(wave).good, "all knobs up");
    }
    for (const double speed : {0.5, 0.8, 1.0, 1.31, 2.0}) { // the pitch follows the speed
        SpeedChanger changer;
        std::size_t taken = 0;
        int crossings = 0;
        float last = 0.0f;
        for (int turn = 0; turn < 60; ++turn) {
            changer.render(wave, 800u, speed, [&](std::vector<float>& into, std::size_t frames) {
                into.resize(2u * frames);
                for (std::size_t i = 0; i < frames; ++i, ++taken) {
                    into[2u * i] = into[2u * i + 1u] = static_cast<float>(std::sin(6.283185307 * 500.0 * static_cast<double>(taken) / 48000.0));
                }
            });
            check(wave.size() == 1600u, "the speed changer fills it");
            for (std::size_t i = 0; i < 800u; ++i) {
                crossings += last < 0.0f && wave[2u * i] >= 0.0f ? 1 : 0;
                last = wave[2u * i];
            }
        }
        check(std::fabs(crossings - 500.0 * speed) < 4.0, "speed " + std::to_string(speed) + ": " + std::to_string(crossings));
    }
    for (int number = 0; number < static_cast<int>(OutputStage::kCount); ++number) {
        SoundStage stage;
        StageOptions options;
        options.output = static_cast<OutputStage>(number);
        bool good = true;
        for (int turn = 0; turn < 40; ++turn) {
            fill(110.0 * (1 + turn % 30));
            stage.process(wave, options);
            good = good && measure(wave).good;
        }
        check(good && output_about(options.output)[0] != '\0', "a way out: " + std::to_string(number));
    }

    // Notes out of a chip
    check(can_import_chip("A.NSF") && can_import_chip("b.sid") && !can_import_chip("c.spc"), "what can be read");
    ToneMusic music;
    ImportedSong read;
    std::string error;
    check(import_chip_music(music, 30.0, "TUNE", read, error) && read.notes > 80, "notes from a chip: " + error);
    std::vector<int> notes;
    for (const Track& track : read.song.tracks) {
        for (const std::uint8_t place : read.song.order) {
            for (const Step& step : track.patterns[place]) {
                if (step.note != 0) {
                    notes.push_back(step.note);
                }
            }
        }
        if (!notes.empty()) {
            break;
        }
    }
    int right = 0;
    for (std::size_t i = 1; i < notes.size(); ++i) {
        const int way = notes[i] - notes[i - 1u];
        right += way == 4 || way == 3 || way == 5 || way == -12 || way == 0 ? 1 : 0;
    }
    check(notes.size() > 40u && right + 2 >= static_cast<int>(notes.size()), "they are the right ones: " + std::to_string(right) + " of " + std::to_string(notes.size()));
    check(!import_chip_music(music, 30.0, "TUNE", read, error, [](float) { return false; }), "it can be stopped");

    // Knobs that move by themselves
    Song song = demo_song(0);
    song.tracks[0].moves[0] = {static_cast<int>(kMachineKnobs), Move::Shape::kSine, 5, 50};
    song.tracks[0].moves[1] = {0, Move::Shape::kChance, 0, 100};
    Song same;
    check(from_text(to_text(song), same) && same.tracks[0].moves == song.tracks[0].moves && same.tracks[1].moves == song.tracks[1].moves, "moves are saved in a song");
    Track sound;
    std::string name;
    sound.moves[1] = {3, Move::Shape::kFall, 1, 10};
    check(patch_from_text(patch_to_text(song.tracks[0], "X"), sound, name) && sound.moves == song.tracks[0].moves, "and in a sound");
    for (int shape = 0; shape < static_cast<int>(Move::Shape::kCount); ++shape) {
        const Move move{0, static_cast<Move::Shape>(shape), 3, 100};
        for (double at = 0.0; at < 40.0; at += 0.13) {
            check(std::fabs(move.at(at)) <= 1.0001f, "a move stays inside");
        }
    }
    auto studio = std::make_unique<Studio>();
    studio->set_song(song);
    studio->play_song();
    int lowest = kKnobMax;
    int highest = 0;
    std::vector<float> part(1600u);
    for (int turn = 0; turn < 240; ++turn) {
        studio->render(part.data(), 800u);
        check(measure(part).good, "sound with moves");
        lowest = std::min(lowest, studio->knob_now(0, static_cast<int>(kMachineKnobs)));
        highest = std::max(highest, studio->knob_now(0, static_cast<int>(kMachineKnobs)));
    }
    check(highest - lowest > 20 && studio->song().tracks[0].knobs == song.tracks[0].knobs, "a knob moves, and its own place stays");

    // The loop
    Session session;
    session.solo = session.loops = true;
    LoopPage::prepare(session);
    LoopPage loop(session);
    check(!loop.has_notes(), "a loop is empty at first");
    session.record = true;
    loop.toggle();
    const auto play = [&](int turns) {
        for (int turn = 0; turn < turns; ++turn) {
            session.follow();
            session.studio.render(part.data(), 400u);
        }
    };
    play(40);
    session.key(0, 60, false);
    play(45); // about three steps
    session.key_up(0, 60);
    play(40);
    int held = 0;
    for (const std::uint8_t bar : session.song().order) {
        for (const Step& step : session.song().tracks[0].patterns[bar]) {
            held += step.note == 60 ? 1 : 0;
        }
    }
    check(loop.has_notes() && held >= 2 && held <= 5, "a note that is held is long: " + std::to_string(held));
}

// --- Tunes for each chip, made here, so that the right notes are known -----------------------

constexpr int kTune[16] = {60, 64, 67, 72, 71, 67, 64, 62, 57, 60, 64, 69, 67, 64, 60, 59};
double hertz_of(int note) { return 440.0 * std::pow(2.0, (note - 69) / 12.0); }

using Writes = std::vector<std::pair<int, int>>; // addresses and values

// An NSF whose program only copies registers from a table, eight frames for each note
std::vector<std::uint8_t> make_nsf(unsigned chips, const Writes& first, const std::function<Writes(int)>& on, const Writes& off) {
    std::vector<std::uint8_t> table;
    const auto add = [&table](const Writes& frame) {
        for (const auto& [address, value] : frame) {
            for (const int byte : {address & 255, address >> 8, value & 255}) {
                table.push_back(static_cast<std::uint8_t>(byte));
            }
        }
        table.insert(table.end(), {0, 0, 0});
    };
    add(first);
    for (int i = 0; i < 48; ++i) {
        add(on(kTune[i % 16]));
        for (int frame = 0; frame < 6; ++frame) {
            add({});
        }
        add(off);
    }
    table.insert(table.end(), {0, 0xFF, 0});
    std::vector<std::uint8_t> file{'N', 'E', 'S', 'M', 0x1A, 1, 1, 1, 0x00, 0x80, 0x00, 0x80, 0x15, 0x80};
    file.resize(0x80);
    file[0x6E] = 0xFF; // 60 Hz
    file[0x6F] = 0x40;
    for (std::uint8_t bank = 0; bank < 6u; ++bank) {
        file[0x70u + bank] = bank < 3u ? 0 : static_cast<std::uint8_t>(bank - 2u);
    }
    file[0x70] = 0;
    file[0x71] = 0;
    file[0x72] = 0;
    file[0x73] = 1;
    file[0x7B] = static_cast<std::uint8_t>(chips);
    std::vector<std::uint8_t> code{
        0xA9, 0x00, 0x85, 0x00, 0xA9, 0xB0, 0x85, 0x01, 0xA9, 0x01, 0x85, 0x02, 0x8D, 0xFB, 0x5F, 0xA9, 0x0F, 0x8D, 0x15, 0x40, 0x60, // init
        0x20, 0x80, 0x80, 0x85, 0x03, 0x20, 0x80, 0x80, 0x85, 0x04, 0x20, 0x80, 0x80, 0xA6, 0x04, 0xF0, 0x0B, 0xE0, 0xFF, 0xF0, 0x08, // play
        0xA0, 0x00, 0x91, 0x03, 0x4C, 0x15, 0x80, 0x60, 0xA5, 0x00, 0x38, 0xE9, 0x03, 0x85, 0x00, 0xB0, 0x02, 0xC6, 0x01, 0x60};
    code.resize(0x80);
    code.insert(code.end(), {0xA0, 0x00, 0xB1, 0x00, 0xE6, 0x00, 0xD0, 0x13, 0xE6, 0x01, 0xA6, 0x01, 0xE0, 0xC0, 0xD0, 0x0B, 0xA2, 0xB0, 0x86, 0x01,
                             0xE6, 0x02, 0xA6, 0x02, 0x8E, 0xFB, 0x5F, 0x60}); // the next byte
    code.resize(0x1000);
    file.insert(file.end(), code.begin(), code.end());
    file.insert(file.end(), table.begin(), table.end());
    return file;
}

std::vector<std::uint8_t> make_vgm(std::size_t clock_at, std::uint32_t clock, const std::vector<int>& first, const std::function<std::vector<int>(int)>& on,
                                   const std::vector<int>& off) {
    std::vector<std::uint8_t> file(0x100);
    const auto put = [&file](std::size_t at, std::uint32_t value) {
        for (std::size_t i = 0; i < 4u; ++i) {
            file[at + i] = static_cast<std::uint8_t>(value >> 8u * i);
        }
    };
    const auto add = [&file](const std::vector<int>& bytes) {
        for (const int byte : bytes) {
            file.push_back(static_cast<std::uint8_t>(byte));
        }
    };
    const auto wait = [&add](int samples) { add({0x61, samples & 255, samples >> 8}); };
    add(first);
    for (int i = 0; i < 48; ++i) {
        add(on(kTune[i % 16]));
        wait(5000);
        add(off);
        wait(880);
    }
    wait(20000);
    add({0x66});
    std::copy_n("Vgm ", 4, file.begin());
    put(8, 0x171);
    put(0x34, 0x100 - 0x34);
    put(clock_at, clock);
    put(4, static_cast<std::uint32_t>(file.size() - 4u));
    return file;
}

void check_chip(const std::string& name, std::unique_ptr<recca::MusicStream> music, Machine machine) {
    ImportedSong read;
    std::string error;
    if (![&](bool good, const std::string& what) { check(good, what); return good; }(music != nullptr && import_chip_music(*music, 30.0, name, read, error), "import of the " + name + ": " + error)) {
        return;
    }
    int best = 0;
    const Track* melody = &read.song.tracks[0];
    for (const Track& track : read.song.tracks) {
        std::vector<int> notes;
        int before = 0;
        for (const std::uint8_t place : read.song.order) {
            for (const Step& step : track.patterns[place]) {
                if (step.note != 0 && step.note != before) {
                    notes.push_back(step.note);
                }
                before = step.note;
            }
        }
        int right = 0;
        for (std::size_t i = 0; i < notes.size(); ++i) {
            right += notes[i] == kTune[i % 16u] ? 1 : 0;
        }
        if (right > best) {
            best = right;
            melody = &track;
        }
    }
    check(best == 48 && melody->machine == machine, name + ": " + std::to_string(best) + " of 48 notes, on the " + machine_name(melody->machine));
    Song again;
    check(from_text(to_text(read.song), again) && again.tracks[0].wave == read.song.tracks[0].wave && again.tracks[0].fm == read.song.tracks[0].fm,
          name + ": its sound is saved");
}

void test_chips() {
    constexpr double kClock = 1789773.0;
    const auto period = [](int note, double steps) { return static_cast<int>(std::lround(kClock / (steps * hertz_of(note)))) - 1; };
    const auto nsf = [](const std::string& name, unsigned chips, const Writes& first, const std::function<Writes(int)>& on, const Writes& off, Machine machine) {
        check_chip(name, recca::NsfPlayer::create(make_nsf(chips, first, on, off), 1), machine);
    };
    nsf("VRC6", 1, {}, [&](int n) { return Writes{{0x9000, 0x7F}, {0x9001, period(n, 16)}, {0x9002, 0x80 | period(n, 16) >> 8}}; }, {{0x9002, 0}}, Machine::kNes);
    nsf("VRC6 SAW", 1, {}, [&](int n) { return Writes{{0xB000, 0x28}, {0xB001, period(n, 14)}, {0xB002, 0x80 | period(n, 14) >> 8}}; }, {{0xB002, 0}}, Machine::kNes);
    nsf("MMC5", 8, {{0x5015, 3}}, [&](int n) { return Writes{{0x5000, 0xBF}, {0x5002, period(n, 16)}, {0x5003, 0xF8 | period(n, 16) >> 8}}; }, {{0x5000, 0xB0}}, Machine::kNes);
    Writes wave;
    for (int i = 0; i < 16; ++i) {
        const auto step = [](int at) { return static_cast<int>(7.5 + 7.4 * std::sin(6.2832 * at / 32.0)); };
        wave.push_back({0xF800, i});
        wave.push_back({0x4800, step(2 * i) | step(2 * i + 1) << 4});
    }
    nsf("N163", 16, wave, [&](int n) {
        const auto pitch = static_cast<int>(std::lround(hertz_of(n) * 15.0 * 4.0 * 65536.0 * 32.0 / kClock));
        return Writes{{0xF800, 0x78}, {0x4800, pitch}, {0xF800, 0x7A}, {0x4800, pitch >> 8}, {0xF800, 0x7C}, {0x4800, 0xE0 | pitch >> 16},
                      {0xF800, 0x7E}, {0x4800, 0}, {0xF800, 0x7F}, {0x4800, 0x3F}};
    }, {{0xF800, 0x7F}, {0x4800, 0x30}}, Machine::kN163);
    Writes disk{{0x4023, 2}, {0x4089, 0x80}};
    for (int i = 0; i < 64; ++i) {
        disk.push_back({0x4040 + i, i < 32 ? 2 * i : 126 - 2 * i});
    }
    disk.insert(disk.end(), {{0x4089, 0}, {0x408A, 0xE8}, {0x4087, 0x80}});
    nsf("DISK SYSTEM", 4, disk, [&](int n) {
        const auto pitch = static_cast<int>(std::lround(hertz_of(n) * 4194304.0 / kClock));
        return Writes{{0x4080, 0xA0}, {0x4082, pitch}, {0x4083, pitch >> 8}};
    }, {{0x4080, 0x80}}, Machine::kDisk);
    nsf("SUNSOFT 5B", 32, {{0xC000, 7}, {0xE000, 0x3E}}, [&](int n) {
        const int pitch = period(n, 32) + 1;
        return Writes{{0xC000, 0}, {0xE000, pitch}, {0xC000, 1}, {0xE000, pitch >> 8}, {0xC000, 8}, {0xE000, 15}};
    }, {{0xC000, 8}, {0xE000, 0}}, Machine::kAy);
    const auto opl_pitch = [](int note, double most, double rate) {
        double number = hertz_of(note) * rate;
        int octave = 0;
        for (; number >= most; number /= 2.0) {
            ++octave;
        }
        return std::pair<int, int>{static_cast<int>(std::lround(number)), octave};
    };
    nsf("VRC7", 2, {}, [&](int n) {
        const auto [pitch, octave] = opl_pitch(n, 511.0, 524288.0 / 49716.0);
        return Writes{{0x9010, 0x30}, {0x9030, 0x50}, {0x9010, 0x10}, {0x9030, pitch}, {0x9010, 0x20}, {0x9030, 0x10 | octave << 1 | pitch >> 8}};
    }, {{0x9010, 0x20}, {0x9030, 0}}, Machine::kFm1);

    using Bytes = std::vector<int>;
    const auto vgm = [](const std::string& name, std::size_t clock_at, std::uint32_t clock, const Bytes& first, const std::function<Bytes(int)>& on, const Bytes& off,
                        Machine machine) {
        int songs = 0;
        check_chip(name, recca::open_console_music(make_vgm(clock_at, clock, first, on, off), songs, [](int, int one, int) { return one; }, 0), machine);
    };
    vgm("SN76489", 0x0C, 3579545, {}, [](int n) {
        const auto pitch = static_cast<int>(std::lround(3579545.0 / (32.0 * hertz_of(n))));
        return Bytes{0x50, 0x80 | (pitch & 15), 0x50, pitch >> 4, 0x50, 0x90};
    }, {0x50, 0x9F}, Machine::kMasterSystem);
    vgm("AY-3-8910", 0x74, 1789772, {0xA0, 7, 0x3E}, [](int n) {
        const auto pitch = static_cast<int>(std::lround(1789772.0 / (16.0 * hertz_of(n))));
        return Bytes{0xA0, 0, pitch, 0xA0, 1, pitch >> 8, 0xA0, 8, 15};
    }, {0xA0, 8, 0}, Machine::kAy);
    vgm("GAME BOY", 0x80, 4194304, {0xB3, 0x16, 0x80, 0xB3, 0x14, 0x77, 0xB3, 0x15, 0xFF}, [](int n) {
        const int pitch = 2048 - static_cast<int>(std::lround(131072.0 / hertz_of(n)));
        return Bytes{0xB3, 1, 0x80, 0xB3, 2, 0xF3, 0xB3, 3, pitch, 0xB3, 4, 0x80 | pitch >> 8};
    }, {0xB3, 2, 0}, Machine::kGameBoy);
    Bytes sine{0xB9, 0, 0, 0xB9, 1, 0xFF, 0xB9, 4, 0x40, 0xB9, 4, 0, 0xB9, 5, 0xFF};
    for (int i = 0; i < 32; ++i) {
        sine.insert(sine.end(), {0xB9, 6, static_cast<int>(15.5 + 15.0 * std::sin(6.2832 * i / 32.0))});
    }
    vgm("PC ENGINE", 0xA4, 3579545, sine, [](int n) {
        const auto pitch = static_cast<int>(std::lround(3579545.0 / (32.0 * hertz_of(n))));
        return Bytes{0xB9, 0, 0, 0xB9, 2, pitch, 0xB9, 3, pitch >> 8, 0xB9, 4, 0x9F};
    }, {0xB9, 4, 0}, Machine::kScc);
    const int part[4][6] = {{0x71, 0x23, 0x5F, 5, 2, 0x11}, {0x0D, 0x2D, 0x99, 5, 2, 0x11}, {0x33, 0x26, 0x5F, 5, 2, 0x11}, {0x01, 0x00, 0x94, 7, 2, 0xA6}};
    Bytes four{0x52, 0xB0, 0x32, 0x52, 0xB4, 0xC0};
    Bytes arcade{0x54, 0x20, 0xF2};
    for (int i = 0; i < 4; ++i) {
        for (int value = 0; value < 6; ++value) {
            four.insert(four.end(), {0x52, 0x30 + 0x10 * value + 4 * i, part[i][value]});
            arcade.insert(arcade.end(), {0x54, 0x40 + 0x20 * value + 8 * i, part[i][value]});
        }
    }
    vgm("YM2612", 0x2C, 7670453, four, [&](int n) {
        const auto [pitch, octave] = opl_pitch(n, 1300.0, 2.0 * 1048576.0 * 144.0 / 7670453.0);
        return Bytes{0x52, 0xA4, octave << 3 | pitch >> 8, 0x52, 0xA0, pitch, 0x52, 0x28, 0xF0};
    }, {0x52, 0x28, 0}, Machine::kFm1);
    vgm("YM2151", 0x30, 3579545, arcade, [](int n) {
        constexpr int kCode[12] = {0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14}; // from C sharp on
        return Bytes{0x54, 0x28, ((n - 61 + 48) / 12) << 4 | kCode[(n - 61 + 48) % 12], 0x54, 0x30, 0, 0x54, 8, 0x78};
    }, {0x54, 8, 0}, Machine::kFm1);
    vgm("YM2413", 0x10, 3579545, {}, [&](int n) {
        const auto [pitch, octave] = opl_pitch(n, 511.0, 524288.0 / 49716.0);
        return Bytes{0x51, 0x30, 0x30, 0x51, 0x10, pitch, 0x51, 0x20, 0x10 | octave << 1 | pitch >> 8};
    }, {0x51, 0x20, 0}, Machine::kFm1);

    { // A channel that is off is silent, and comes back.
        int songs = 0;
        const std::vector<std::uint8_t> file = make_vgm(0x0C, 3579545, {0x50, 0x80, 0x50, 0x10}, [](int) { return std::vector<int>{0x50, 0x90}; }, {});
        const auto music = recca::open_console_music(file, songs, [](int, int one, int) { return one; }, 0);
        std::vector<float> wave(2u * 24000u);
        const auto loud = [&](unsigned muted) {
            recca::ChannelOptions options;
            options.muted = muted;
            music->set_channel_options(options);
            music->render(wave.data(), 24000u);
            music->render(wave.data(), 24000u);
            return std::sqrt(measure(wave).power);
        };
        const auto all = static_cast<float>(loud(0u));
        const auto others = static_cast<float>(loud(2u));
        const auto none = static_cast<float>(loud(1u));
        const auto again = static_cast<float>(loud(0u));
        check(all > 0.01f && others > 0.9f * all && none < 0.1f * all && again > 0.9f * all, "a channel of a VGM can be off");
    }

    // The ways out follow their circuits.
    for (const recca::OutputStage output : {recca::OutputStage::kFamicom, recca::OutputStage::kNes, recca::OutputStage::kMegaDrive, recca::OutputStage::kMegaDrive2,
                                            recca::OutputStage::kSuperNes, recca::OutputStage::kC64, recca::OutputStage::kAmiga, recca::OutputStage::kAmigaFilter}) {
        double worst = 0.0;
        for (const double hertz : {50.0, 440.0, 1000.0, 3000.0, 6000.0, 10000.0, 15000.0, 20000.0}) {
            recca::SoundStage stage;
            recca::StageOptions options;
            options.output = output;
            std::vector<float> wave(48000u);
            for (std::size_t i = 0; i < wave.size() / 2u; ++i) {
                wave[2u * i] = wave[2u * i + 1u] = 0.1f * static_cast<float>(std::sin(6.283185307179586 * hertz * static_cast<double>(i) / 48000.0));
            }
            stage.process(wave, options);
            double power = 0.0;
            for (std::size_t i = 24000u; i < wave.size(); ++i) {
                power += static_cast<double>(wave[i]) * static_cast<double>(wave[i]);
            }
            worst = std::max(worst, std::fabs(10.0 * std::log10(power / 24000.0 * 2.0 / 0.01) - recca::output_response(output, hertz)));
        }
        check(worst < 1.0, "the way out " + std::to_string(static_cast<int>(output)) + " is off by " + std::to_string(worst) + " dB");
    }
    // A tone above 24 kHz does not come back as another one.
    struct High final : recca::VgmChip {
        double at = 0.0;
        double step;
        explicit High(double hertz, double rate) : step(hertz / rate) { set_rate(rate); }
        void write(unsigned, unsigned, unsigned) override {}
        void make(float* stereo, std::size_t frames) override {
            for (std::size_t i = 0; i < frames; ++i, at += step) {
                stereo[2u * i] = stereo[2u * i + 1u] = static_cast<float>(std::sin(6.283185307179586 * at));
            }
        }
    };
    for (const auto& [hertz, rate, stays] : {std::tuple<double, double, bool>{30000.0, 223722.0, false}, {15000.0, 223722.0, true}, {15000.0, 49716.0, true}, {70000.0, 1789773.0, false}}) {
        High chip(hertz, rate);
        std::vector<float> wave(2u * 9600u);
        chip.add(wave.data(), 9600u);
        double power = 0.0;
        for (std::size_t i = 4800u; i < wave.size(); ++i) {
            power += static_cast<double>(wave[i]) * static_cast<double>(wave[i]);
        }
        const double loud = 10.0 * std::log10(2.0 * power / 14400.0 + 1e-12);
        check(stays ? std::fabs(loud) < 0.2 : loud < -70.0, std::to_string(hertz) + " Hz at " + std::to_string(rate) + ": " + std::to_string(loud) + " dB");
    }
    // The fonts
    for (int face = 0; face < recca::platform::kFaceCount; ++face) {
        recca::platform::UiAtlas atlas;
        atlas.build(2.0f, face, recca::platform::kCodeFace);
        recca::platform::UiAtlas plain;
        plain.build(2.0f, 0, recca::platform::kCodeFace);
        float width = 0.0f;
        float usual = 0.0f;
        for (const char letter : std::string("PLAYER CHAOS PAD 0123")) {
            width += atlas.glyph(recca::platform::Font::kBody, static_cast<char32_t>(letter)).advance;
            usual += plain.glyph(recca::platform::Font::kBody, static_cast<char32_t>(letter)).advance;
        }
        check(width > 0.4f * usual && width < 1.2f * usual && atlas.cap_height(recca::platform::Font::kBody) > 9.0f,
              std::string("the font ") + recca::platform::kFaceNames[face] + ": " + std::to_string(width / usual) + " as wide");
    }
}

int main() {
    test_suite();
    test_chips();
    test_playlists();
    test_loop_finder();
    test_waves();
    test_picture();
    test_beat_maker();
    test_import();
    test_songs();
    test_carry();
    test_machines();
    test_rest();
    test_fm();
    test_effects();
    test_play();
    test_sections();
    test_cores();
    test_repairs();
    test_circuits();
    test_folders();
    test_banner();
    test_chaos();
    test_pages();
    test_files();
    test_formats();
    test_bytebeat();
    std::printf(failures == 0 ? "all good\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
