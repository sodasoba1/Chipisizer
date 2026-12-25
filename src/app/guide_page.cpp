#include "app/guide_page.hpp"

#include <iterator>

namespace chipisizer {

using recca::platform::with_opacity;

namespace {

enum Spot { kNextTip = 10, kTopicSpot = 100 };
constexpr Color kWhite{255, 255, 255};
constexpr Color kBlack{0, 0, 0};

struct Topic {
    const char* name;
    const char* text;
};
constexpr Topic kTopics[] = {
    {"FIRST STEPS",
     "1. ON SONG CHOOSE A DEMO, OR PRESS SURPRISE FOR A NEW ONE.\n"
     "2. - PLAYS AND STOPS, ON EVERY PAGE.\n"
     "3. ON STEPS CHOOSE A TRACK AT THE LEFT AND DRAW ITS STEPS WITH A FINGER, OR WITH THE DIRECTIONS AND A.\n"
     "4. TURN ITS KNOBS WHILE IT PLAYS: CUTOFF, RESONANCE AND DECAY ARE THE SOUND OF THE 303.\n"
     "5. SAVE IT ON SONG. YOUR SONGS ARE IN CHIPISIZER SONGS IN THE MUSIC FOLDER, AND THE PLAYER PLAYS THEM, TOO."},
    {"STEPS",
     "A SONG HAS EIGHT TRACKS WITH A MACHINE EACH, AND 128 PATTERNS OF 16 STEPS.\n"
     "A: STEP ON OR OFF.   X: ACCENT.   Y: SLIDE INTO THE NEXT NOTE.\n"
     "ZL ZR: PATTERN BEFORE AND AFTER.   L R: TRACK.\n"
     "DRAW CHOOSES WHAT A FINGER DOES: STEPS, ACCENTS OR SLIDES.\n"
     "THE BUTTON WITH A LETTER BEFORE THE PATTERNS SHOWS THE NEXT 16.\n"
     "LEN MAKES A TRACK SHORTER, SO IT DRIFTS AGAINST THE OTHERS.\n"
     "A TAP ON THE NAME OF THE MACHINE SHOWS ALL OF THEM."},
    {"TRACKER",
     "ALL TRACKS SIDE BY SIDE, TIME RUNS DOWN. EACH STEP HAS A NOTE AND AN EFFECT.\n"
     "A: A NOTE, THEN THE DIRECTIONS CHANGE IT.   X: ACCENT, SLIDE.   Y: WIPE.\n"
     "ON THE EFFECT X GOES TO THE NEXT ONE, AND A CHANGES ITS VALUE.\n"
     "JUMP IS HOW FAR THE CURSOR GOES AFTER A NOTE.\n"
     "A TAP ON THE NAME OF A TRACK TURNS IT OFF AND ON."},
    {"EFFECTS",
     "A 37: ARPEGGIO, THE NOTE, 3 AND 7 HALFTONES HIGHER.\n"
     "U 10, D 10: THE PITCH SLIDES UP OR DOWN BY A HALFTONE.\n"
     "V 46: SHAKES, HOW FAST AND HOW FAR.\n"
     "L 40: LOUDNESS, 00 TO 7F.   X 3: SILENCE AFTER HALF A STEP.\n"
     "R 2: THREE TIMES IN A STEP.   W 3: HALF A STEP LATER.\n"
     "P 80: COMES ONLY HALF OF THE TIMES.   O: THE KEY GOES UP."},
    {"PADS",
     "PLAY THE DRUMS AND KEYS BY HAND. RECORD WRITES WHAT YOU PLAY INTO THE PATTERN THAT RUNS.\n"
     "TAP HIGH ON A DRUM PAD FOR AN ACCENT.\n"
     "PRESS THE LEFT STICK AND THE JOY-CON ARE THE INSTRUMENT: EIGHT BUTTONS ARE EIGHT NOTES OF THE SCALE. PRESS IT AGAIN TO GO BACK."},
    {"SONG",
     "THE ORDER SAYS WHICH PATTERN COMES WHEN, UP TO 256 OF THEM.\n"
     "+ AT THE END ADDS ONE. ZL ZR OR A FINGER CHOOSES ITS PATTERN. X PLAYS FROM THERE.\n"
     "ADD AND REMOVE WORK WHERE THE MARK IS.\n"
     "WAV FILE WRITES THE WHOLE SONG AS A RECORDING."},
    {"IMPORT",
     "IMPORT ON SONG, OR X ON A FILE, OPENS A MODULE (MOD, XM, S3M, IT) OR A CHIPTUNE (NSF, SID, GBS, VGM, AY, KSS, HES) IN THE TRACKER.\n"
     "ITS NOTES BECOME STEPS, AND ITS DRUMS THE STEPS OF A DRUM MACHINE. THE SAMPLES STAY BEHIND: CHIPISIZER ONLY LISTENS TO THEM FOR THE PITCH AND CHOOSES MACHINES THAT ARE A LITTLE LIKE THEM.\n"
     "SO IT IS A START FOR A VERSION OF YOUR OWN: TRY OTHER MACHINES AND SOUNDS.\n"
     "CHIPTUNES HAVE NO NOTES IN THE FILE. CHIPISIZER PLAYS THEM QUICKLY AND WRITES DOWN WHAT EACH CHIP DOES, WITH ITS WAVES AND FM SOUNDS. THAT TAKES A WHILE.\n"
     "WITH MORE THAN EIGHT VOICES THE ONES WITH THE FEWEST NOTES ARE LEFT OUT."},
    {"SYNTHS AND LOOPS",
     "SYNTHS HAS A PAGE LOOP: CHOOSE A BEAT, PRESS RECORD AND PLAY. IT GOES AROUND, AND EACH OF THE EIGHT LAYERS HAS ITS OWN SYNTH.\n"
     "MOVE 1 AND MOVE 2 ON KEYS TURN A KNOB BY THEMSELVES, SUCH AS CUTOFF IN 1 BAR.\n"
     "TO REBIRTH ON LOOP BRINGS ALL LAYERS HERE, TO MAKE A SONG OF THEM."},
    {"CHAOS PAD",
     "THE RIGHT STICK BENDS ALL OF REBIRTH, ON EVERY PAGE. PRESS IT AND THE EFFECT STAYS.\n"
     "THE PAGE CHAOS HAS A LARGE PAD, 11 EFFECTS, AND BUTTONS THAT TURN TRACKS OFF AND ON WHILE YOU PLAY.\n"
     "PLAY NOTES MAKES THE PAD AN INSTRUMENT FOR THE TRACK THAT YOU CHOSE ON STEPS."},
};
constexpr const char* kTips[] = {
    "SLIDE AND ACCENT ON THE SAME NOTE IS THE SQUEAL OF THE 303",
    "PUMP LETS THE KICK PUSH ALL THE REST DOWN",
    "LEN 15 ON ONE TRACK: IT NEVER MEETS THE OTHERS IN THE SAME PLACE TWICE",
    "HOLD THE CHAOS PAD ON STUTTER AT THE LAST STEPS OF A PATTERN",
    "P 80 ON SOME HATS, AND THE PATTERN NEVER SOUNDS THE SAME",
    "COPY A PATTERN, CHANGE TWO STEPS, AND YOU HAVE A SECOND PART",
    "RANDOM WRITES NEW STEPS IN YOUR SCALE. UNDO TAKES THEM BACK",
    "R 2 ON A SNARE IS A ROLL",
    "TURN TRACKS OFF ON THE PAGE CHAOS FOR A BREAK",
    "ECHO 3 WITH MANY REPEATS MAKES A SHORT TUNE LONG",
    "SWING 30 MAKES STRAIGHT HATS DANCE",
    "X ON A KNOB PUTS IT BACK WHERE IT WAS",
    "A BASS WITH NOTHING ON THE FIRST STEP LEAVES ROOM FOR THE KICK",
    "THE SAME NOTES ON TWO MACHINES, ONE LEFT AND ONE RIGHT, SOUND WIDE",
    "IMPORT AN OLD MOD AND GIVE IT A 303",
};

} // namespace

int GuidePage::topic_count() { return static_cast<int>(std::size(kTopics)); }
int GuidePage::tip_count() { return static_cast<int>(std::size(kTips)); }
const char* GuidePage::tip(int number) { return kTips[static_cast<std::size_t>((number % tip_count() + tip_count()) % tip_count())]; }

int GuidePage::first_focus() const { return kTopicSpot; }

std::string GuidePage::help(int id) const { return id == kNextTip ? "ANOTHER TIP" : ""; }

void GuidePage::act(int id, Act) {
    if (id == kNextTip) {
        tip_ = (tip_ + 1) % tip_count();
    } else if (id >= kTopicSpot && id < kTopicSpot + topic_count()) {
        topic_ = id - kTopicSpot;
    }
}

void GuidePage::drag(std::int64_t finger, int id, Point) { // a controller that goes there shows it
    if (finger < 0) {
        act(id == kNextTip ? 0 : id, Act::kUse);
    }
}

void GuidePage::draw(Ui& ui, const Area& area) {
    constexpr float kNames = 130.0f;
    constexpr float kFoot = 34.0f;
    const float row = (area.height - kFoot - 4.0f) / static_cast<float>(topic_count());
    for (int number = 0; number < topic_count(); ++number) {
        ui.button({area.x, area.y + static_cast<float>(number) * row, kNames, row - 4.0f}, kTopicSpot + number,
                  kTopics[static_cast<std::size_t>(number)].name, number == topic_, track_color(number));
    }
    const Topic& now = kTopics[static_cast<std::size_t>(topic_)];
    const Area sheet{area.x + kNames + 8.0f, area.y, area.width - kNames - 8.0f, area.height - kFoot - 8.0f};
    ui.canvas.box(sheet, 8.0f, with_opacity(kBlack, 0.35f));
    (void)ui.canvas.text(sheet.x + 14.0f, sheet.y + 19.0f, Font::kLarge, now.name, track_color(topic_));
    (void)ui.paragraph({sheet.x + 14.0f, sheet.y + 36.0f, sheet.width - 28.0f, sheet.height - 40.0f}, Font::kBody, 16.5f, now.text, ui.theme.text);
    const Area foot{area.x, area.y + area.height - kFoot, area.width, kFoot};
    ui.canvas.box(foot, 8.0f, {with_opacity(ui.theme.main, 0.35f), with_opacity(ui.theme.second, 0.15f)});
    (void)ui.canvas.text(foot.x + 14.0f, foot.y + kFoot / 2.0f, Font::kBody, "TIP", ui.theme.second);
    (void)ui.canvas.text(foot.x + 50.0f, foot.y + kFoot / 2.0f, Font::kBody, ui.canvas.fit(Font::kBody, tip(tip_), foot.width - 130.0f, false), kWhite);
    ui.button({foot.x + foot.width - 70.0f, foot.y + 5.0f, 64.0f, kFoot - 10.0f}, kNextTip, "NEXT", false);
}

} // namespace chipisizer
