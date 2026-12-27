# Chipisizer

A chiptune player, synthesizer, tracker and music toy box for the Nintendo Switch (homebrew) and PCs.

- **Play** chiptunes, tracker modules, recordings and bytebeat, with playlists and a chaos pad.
- **Make sounds** with 38 synths and drum machines, from a 303 to a C64.
- **Build loops** by hand in eight layers.
- **Write songs** in a step studio with a tracker, or turn a chiptune into one.
- **Let toys play**: orbits, bouncing balls, Conway's Life, a strum harp, Euclidean drums and drums as shapes on a dial.

Everything works with touch and with a controller.

![The menu](screenshots/01-menu.png)

| | |
|---|---|
| ![Player](screenshots/02-player.png)<br>Player | ![Large picture](screenshots/03-visualizer.png)<br>Large picture |
| ![Synth](screenshots/04-synth.png)<br>Synth | ![Loop](screenshots/16-loop.png)<br>Loop |
| ![Steps](screenshots/06-steps.png)<br>Steps | ![Tracker](screenshots/07-tracker.png)<br>Tracker |
| ![Orbits](screenshots/11-orbits.png)<br>Orbits | ![Sound](screenshots/17-sound.png)<br>Amp |

More in the [gallery](#gallery).

## Contents

1. [Install](#install)
2. [Quick start](#quick-start)
3. [How it is laid out](#how-it-is-laid-out)
4. [Controls](#controls)
5. [PLAYER](#player): [MUSIC](#music), [FILES](#files), [BYTEBEAT](#bytebeat)
6. [SYNTHS](#synths): [SYNTH](#synth), [KEYS](#keys), [LOOP](#loop), [FM-1](#fm-1)
7. [REBIRTH](#rebirth): [STEPS](#steps), [TRACKER](#tracker), [PADS](#pads), [SONG](#song), [CHAOS](#chaos), [GUIDE](#guide)
8. [TOYS](#toys)
9. [OPTIONS](#options): [settings](#settings), [AMP](#amp), [THEME](#theme)
10. [Import](#import)
11. [All machines](#all-machines)
12. [File formats](#file-formats)
13. [Folders and saved files](#folders-and-saved-files)
14. [Limits](#limits)
15. [If something is wrong](#if-something-is-wrong)
16. [Build it](#build-it)
17. [Gallery](#gallery)
18. [License and credits](#license-and-credits)

## Install

**Switch** (needs a console that runs homebrew):

1. Download [`release/chipisizer.nro`](release/chipisizer.nro) (version 1.7.1) and copy it to `/switch/Chipisizer/` on the SD card.
2. Put music into `/switch/Chipisizer/music/`. Folders inside it are fine.
3. Start it from the homebrew menu. Open that menu by holding R while a game starts, so that Chipisizer gets all of the memory.

**Windows** (64-bit, Windows 10 version 1903 or newer):

1. Unpack [`release/Chipisizer-1.7.1-windows.zip`](release/Chipisizer-1.7.1-windows.zip) somewhere writable, not into Program Files. Settings and songs are saved there.
2. Put music into the folder `music`, or drop a music folder on `chipisizer.exe`. PLAYER, page FILES reaches every drive.
3. Start `chipisizer.exe`. It needs no other files. `README.txt` next to it lists the keys.

[`release/SHA256SUMS.txt`](release/SHA256SUMS.txt) has the checksums: `sha256sum -c SHA256SUMS.txt` in that folder, or
`Get-FileHash` with the name of the file on Windows.

**Other PCs:** see [Build it](#build-it). The program takes

```
chipisizer [music folder] [--fullscreen] [--log FILE]
```

Without a folder it uses `music` next to the program.

## Quick start

- **Hear something:** PLAYER, choose a track, A. Without any files, open RANDOM BEATS.
- **Make a loop:** SYNTHS, page LOOP. Choose a BEAT, press RECORD and play. Choose another layer and play on top.
- **Make a song:** REBIRTH, page SONG. Choose one of the 16 demos, or SURPRISE for a new one, and change it on STEPS.
- **Do nothing:** TOYS, choose ORBITS, RUN.

## How it is laid out

The menu has four sections, and below them PATCHING, OPTIONS and EXIT. Each section has pages, which stand at the top.

| Section | Pages |
|---|---|
| **PLAYER** | MUSIC, FILES, BYTEBEAT |
| **SYNTHS** | SYNTH, KEYS, LOOP, FM-1 |
| **REBIRTH** | STEPS, TRACKER, PADS, SONG, CHAOS, GUIDE |
| **TOYS** | TOYS, CHAOS PAD |
| **OPTIONS** | OPTIONS, AMP, THEME |

Normally each section plays alone: opening another one stops what the last one played, and the player pauses.

**PATCHING** (on the menu and in OPTIONS, off at first) ties them together:

- all sections can sound at once, with one tempo and one clock;
- the chaos pad bends everything, the player too;
- SYNTH gets a button that puts its sound into the TOYS.

On most pages the line at the bottom left explains the thing that is chosen.

## Controls

| Button | What it does |
|---|---|
| directions, left stick | move |
| A | use it. On a value, knob or note: the directions change it, until A or B |
| B | back: out of a folder, or to the menu |
| X | the second use of a thing: accent on a step, a knob as it was, play from here. In the player the next letter, or edit the formula |
| Y | slide on a note, wipe in the tracker. In the player the menu of a track |
| ZL, ZR | change a value. In a list a page. In REBIRTH otherwise the pattern before or after |
| L, R | another synth, track of REBIRTH or toy; in the player the track before or after |
| - | play and stop, on every page |
| + | next page; with ZL the one before |
| right stick | the chaos pad: in REBIRTH and TOYS, in the player if its pad is shown, with PATCHING everywhere. Press it to hold the effect |
| press the left stick | the Joy-Con become an instrument, and back |
| SL, SR | left Joy-Con: page before and after. Right Joy-Con: as L and R |
| ZL + X | in the player: the letter before |

**Touch:** tap to use. Drag a knob up or to the right. Drag lists to scroll. Draw steps with a finger. Hold a track to mark it as a
favorite. Pads and keys take many fingers at once, and high on a drum pad is an accent.

**Joy-Con as an instrument** (press the left stick): the arrows and A, B, X, Y are eight notes of the scale, or drums, for the synth, track or toy that
is shown.

| | |
|---|---|
| L, R | octave |
| ZL | chords |
| ZR | accents |
| left stick | bends the pitch, turns the tone |
| tilt and shake | see TILT AND SHAKE in [OPTIONS](#options) |

## PLAYER

### MUSIC

![Player with chaos pad](screenshots/20-player-pad.png)

Plays all music in a folder and the folders inside it.

At the top is the player, below it an equalizer and a spectrogram, then the list on the left and the chaos pad on the right.

**The player**

| Part | |
|---|---|
| time | a tap switches between the time that went by and the time that is left |
| bar | how far it is. Drag it to go somewhere else: works with MP3, OGG, FLAC, modules, PTCOP, YM, `.studio` songs and bytebeat. With a controller go up to it; left and right are five seconds |
| before, play, next | |
| button with lines | no pictures and a long list, normal, or large pictures. With the chaos pad on, the third size is a large pad |
| button with a pad | the chaos pad next to the list, on at first |
| button with corners | a picture on the whole screen |
| left picture | the equalizer; a tap changes it to the wave, the title in large letters, or the diagram of a bytebeat |
| right picture | the spectrogram: the last five seconds, low notes at the bottom |

**Above the list**

| | |
|---|---|
| SHOW | EVERYTHING, CHIP TUNES, MP3, OGG, FLAC, modules, RANDOM BEATS, FAVORITES or PLAYLISTS |
| VIEW | FOLDERS, or all files from A TO Z |
| ORDER | AS LISTED, SHUFFLE or REPEAT ONE |
| FIND | a part of a name |

**Y on a track or folder** opens a menu:

| | |
|---|---|
| FAVORITE | marks it |
| ADD TO A PLAYLIST | one track, or all in a folder |
| MOVE IT, TAKE IT OUT | in a playlist |
| GIVE IT ANOTHER NAME, REMOVE THIS PLAYLIST | for a playlist. The music stays, and the list becomes `.m3u.old` |
| OPEN IN REBIRTH | its notes become steps, see [Import](#import) |
| TURN ITS NUMBERS | the formula that plays, on the page BYTEBEAT |
| PLAYER, CHAOS PAD, TIME, TRACKS PLAY | the same settings as above and in OPTIONS |
| TEMPO OF THE PAD | for STUTTER, GATE and ECHO |

**The large picture** has four views; left and right change them: a spectrum, the wave, the title as a banner of letters, and a diagram for bytebeat.
Bytebeat shows its formula below, which can be edited.

**RANDOM BEATS** in the list are bytebeats made by chance, new ones each time.

Every track plays to its full length. Where a file tells it (VGM, SPC and others), a tune that goes around ends after its second round. All others, such as NSF and SID,
end when the player has heard all of it twice: it listens for that, so the total stands at `?:??` until then. A round has to be the same for at least 50 seconds, or 75 if it
is shorter than 15. What never repeats itself ends after ten minutes. TRACKS PLAY: WITHOUT END turns this off.

### FILES

Any folder of the SD card or disk.

| | |
|---|---|
| UP, MUSIC, SD CARD | the folder above, the music folder, the whole card |
| USE THIS FOLDER | the player shows this folder from now on. X on a folder does the same |
| A on a file | plays it, or loads a sound (`.patch`, `.syx`) into SYNTHS |
| X on a file | opens a song, module or chiptune in REBIRTH |

### BYTEBEAT

![Bytebeat](screenshots/14-bytebeat.png)

A bytebeat is music from one formula: `t` counts up, and each result is a sample.

| | |
|---|---|
| KIND | the kind of math for a new one, see below |
| SEED | the same number always makes the same beat. A types one |
| NEW BEAT | A: by chance. X: the one with this seed |
| MUTATE | one or two numbers or signs change |
| UNDO, SAVE | SAVE makes a file in `My bytebeats` in the music folder |
| TYPE IT | write the formula, or paste a link |
| MODE | BYTEBEAT, SIGNED, FLOATBEAT, BITBEAT, 2048, LOGMODE, LOGHACK, LOGHACK2 |
| HZ | how many values in a second: higher and faster |
| SOUND | CLEAN has no false tones, RAW is as in a browser, SOFT as from a small speaker |
| KICK, SNARE, HAT, BASS, ECHO, CRUSH | adds this to the formula |
| - and +, /2 and x2, < and > | change the marked number or sign. A finger can pull it, too |
| LESSONS | 13 small steps from a single saw to an echo in stereo. NEXT LESSON plays each at once, X closes the sheet |

| Kind | |
|---|---|
| HOUSE | four on the floor, a bass between them and chords that pump |
| ACID | sixteenths through a filter that sings |
| BREAKBEAT | broken drums with quiet hits in between, and a dirty bass |
| JUNGLE | fast breaks over a slow, deep bass |
| HIP HOP | slow and late, with soft keys and a crackle |
| ELECTRO | machine drums, square bass and an arpeggio |
| SYNTHWAVE | octaves in the bass, wide chords and a lead with an echo |
| CHIP SONG | pulses, a triangle bass and noise, in parts |
| DRUMS | drums alone, out of 16 bit patterns |
| CLASSIC | short formulas of t, shifts and bits |
| SIERPINSKI | `t & t>>n`, a triangle that is a chord |
| MELODY | a tune in a scale over a bass |
| CHIP ARPEGGIO | quick arpeggios and pulses |
| CHORDS | four chords of saws |
| EUCLID | hits as even as possible |
| AUTOMATON | cells that live by rule 30, 150 or 110 choose the notes |
| CHAOS THEORY | `x=r*x*(1-x)` chooses the notes |
| FRACTAL | patterns in patterns out of XOR |
| WILD | any formula at all |

The first nine are whole beats with tempo, key, chords and parts of their own. Their formulas begin with lists that can be turned: S is the length of a step, K, N, G, H and O
are the patterns of kick, snare, quiet snares and hats, B the bass (99 is a rest), R the roots of the chords. Of the other kinds the best one of several is taken.

## SYNTHS

One instrument at a time, or eight in a loop. All pages of this section share the layer that is chosen on LOOP.

### SYNTH

![Synth](screenshots/04-synth.png)

| | |
|---|---|
| SYNTH, or the list | one of 38 machines |
| FACTORY, MINE, SYSEX | sounds that come along, sounds that you saved, and the last `.syx` bank |
| knobs | up to 11 of the machine, and VOLUME, PAN, DRIVE, DELAY and ROOM. X puts one back |
| OCTAVE | of the keys |
| LISTEN | plays a little of it |
| RANDOM, MUTATE | all knobs by chance, or a little different |
| UNDO, SAVE | SAVE writes a `.patch` file |
| TO REBIRTH | puts the sound on the track that REBIRTH shows |
| TO TOYS | with PATCHING: the toys play it |

### KEYS

![Keys](screenshots/15-keys.png)

Large keys for the same synth, or eleven pads if it is a drum machine.

| | |
|---|---|
| MOVE 1, MOVE 2 | a knob that turns by itself, in time. SHAPE: WAVE, FALL, RISE, SWITCH, CHANCE. SPEED: from 1 STEP to 8 BARS. DEPTH: how far |
| PIANO, SCALE PADS | all keys, or only notes that fit |
| KEY, SCALE | MINOR, MAJOR, PENTATONIC, PHRYGIAN, BLUES or ALL |
| TONE | the most important knob of the machine |
| ARPEGGIATOR | OFF, UP, DOWN, UP + DOWN, RANDOM, AS PLAYED, CHORD |
| RATE, OCTAVES | 1/4 to 1/32, with triplets |
| LATCH | it goes on when you let go |

Moves are saved with the sound and in songs.

### LOOP

![Loop](screenshots/16-loop.png)

Eight layers, each with a synth of its own, that go around while you play.

| | |
|---|---|
| PLAY | also with - on the other pages of SYNTHS, so you can turn knobs while it goes around |
| RECORD | what you play stays in the loop, on the nearest step. A key that you hold makes a long note |
| BARS | 1, 2, 4 or 8 |
| TEMPO, SWING | |
| BEAT | drums on layer 8: HOUSE, TECHNO, HIP HOP, BREAKBEAT, DRUM AND BASS, ELECTRO, TRAP, REGGAE, GABBER, SHUFFLE |
| name of a layer | another synth; its notes stay |
| strip of a layer | choose it to play and record |
| VOL, ON | loudness, and on or off |
| WIPE LAYER | empties one; CLEAR ALL empties all |
| DOUBLE IT | the loop twice, so that its second half can change |
| UNDO | |
| TO REBIRTH | all layers become a song |

A loop is not saved by itself. TO REBIRTH and SAVE there keep it.

### FM-1

![FM-1](screenshots/05-fm.png)

Six sines that change each other, as in the M-VAVE FM-1 and the DX7.

| | |
|---|---|
| SOUND | 128 factory sounds, or those of an opened SysEx bank |
| ALGORITHM | who changes whom: 32 as on the DX7, and eight four-part ones of the YM2612 for imported songs. The picture shows it: the lowest row is heard |
| FEEDBACK | how much one part changes itself |
| 1 to 6 | the parts: four rates and levels, OUTPUT, RATIO, FINE, DETUNE, fixed or by key, touch, and loudness over the keyboard |
| envelope | draw its four points with a finger |
| LFO + PITCH | speed, delay, wave, depth, the pitch envelope and TRANSPOSE |
| PLAIN | one sine, to build up from |
| RANDOM, MUTATE, UNDO, SAVE | as on SYNTH |

It reads `.syx` files of the DX7 with one or 32 sounds. Open them on the page FILES.

## REBIRTH

A song has eight tracks with a machine each, up to 128 patterns of 16 steps, and an order of up to 256 of them.

### STEPS

![Steps](screenshots/06-steps.png)

| | |
|---|---|
| PLAY, SONG | the pattern again and again, or the whole song |
| TEMPO | 40 to 250 |
| SWING | every second step comes later |
| PUMP | the kick pushes the rest down |
| ECHO, REPEATS | steps until the echo comes, and how long it goes on |
| 1 to 16 | patterns; the letter before them shows the next 16 |
| COPY, PASTE, CLEAR, RANDOM | for the steps of this track. RANDOM stays in the scale |
| tracks at the left | choose one, ON and OFF |
| name of the machine | a list of all machines. Another one plays the same steps. From drums to a synth a beat becomes notes with the same rhythm, and the other way around; back again, the old steps return |
| SOUND, KEY, SCALE, OCT | |
| DRAW | what a finger does: STEP, ACCENT or SLIDE |
| LEN | fewer than 16 steps, so that the track drifts against the others |
| grid | A: note or hit. X: accent. Y: slide into the next note |

### TRACKER

![Tracker](screenshots/07-tracker.png)

All eight tracks side by side; time runs down. Each step has a note and an effect.

| | |
|---|---|
| A | a note, then the directions change it |
| X | accent, slide. On an effect the next one |
| Y, WIPE | empties it |
| JUMP | how far the cursor goes after a note |
| STEPS | length of this track |
| COPY, PASTE, CLEAR | the whole pattern |
| name of a track | a tap turns it off and on |

Effects are a letter and two digits, x and y. Times are in sixths of a step.

| Effect | |
|---|---|
| Axy | arpeggio: the note, x and y halftones higher |
| Uxx, Dxx | the pitch slides up or down; 10 is a halftone |
| Vxy | vibrato: x speed, y depth |
| Lxx | loudness, 00 to 7F |
| Xxx | silence after so long |
| Rxx | again each so long: a roll |
| Wxx | comes so much later |
| Pxx | chance, 00 to FF |
| O | the key goes up |

### PADS

![Pads](screenshots/08-pads.png)

Eleven drum pads and keys for two tracks. DRUMS and KEYS choose the tracks. RECORD writes what you play into the pattern that runs. The scale, arpeggiator and LATCH are those of KEYS.

### SONG

![Song](screenshots/09-song.png)

| | |
|---|---|
| list | 16 demos and your own songs |
| title | a tap gives it another name |
| PLAY, SAVE, NEW, UNDO | |
| SURPRISE | a whole song by chance |
| IMPORT | a module or chiptune becomes a song, see [Import](#import) |
| WAV FILE | writes the song as a recording, in the background |
| ORDER OF THE PATTERNS | + adds one, ZL and ZR choose the pattern, X plays from there |
| ADD, REMOVE | where the mark is |
| PART | the next 64 places of a long song |

The demos: ACID PARK, CHIP CARNIVAL, SID SIDESHOW, MEGA COASTER, MOON HALL OF MIRRORS, GLASS ELEVATOR, RED SQUARE DISCO, MUSEUM AT NIGHT, DRUM AND BASS DEPOT, LIQUID HORIZON (liquid drum and bass), GABBER GARAGE, TECHNO TURBINE, TRANCE TERMINAL, HARDCORE HANGAR, JUNGLE TELEGRAPH, HARDSTYLE HARBOR.

### CHAOS

![Chaos](screenshots/12-chaos.png)

A large pad for all of REBIRTH, and buttons that turn tracks off and on while you play. HOLD keeps the effect when you let go.

| Effect | Left to right | Up |
|---|---|---|
| FILTER | low pass to high pass | resonance |
| STUTTER | shorter | mix with the music |
| ECHO | time | how often |
| CRUSHER | lower rate | fewer bits |
| FLANGER | speed | depth |
| GATE | faster | harder |
| VOWELS | A E I O U | strength |
| RING | frequency | strength |
| REVERSE | longer | mix with the music |
| TAPE STOP | faster | depth |
| SPACE | size | how much |
| PLAY NOTES | notes of the scale | brighter |

### GUIDE

A short help inside of the app: FIRST STEPS, STEPS, TRACKER, EFFECTS, PADS, SONG, IMPORT, SYNTHS AND LOOPS, CHAOS PAD, and 15 tips, which also
show at the bottom of the other pages.

## TOYS

![Orbits](screenshots/11-orbits.png)

Six things that make music, and one that makes letters. RUN starts one, and they can run together. All share TEMPO, KEY, SCALE and OCT; NOTES and DRUMS choose the
machines that they play. A small chaos pad stands beside them.

| Toy | |
|---|---|
| HARP | choose one of 21 chords (seven steps, as TRIAD, 7TH or OPEN) and stroke the strings. X strums the chord |
| GRID OF LIFE | 16 steps by 12 notes to draw in. LIFE lets the cells breed and die after Conway's rules every few bars. NEXT, SCATTER, WIPE |
| BOUNCE | balls; every wall is a note. Tap to throw one. GRAVITY pulls them, and tilting the console rolls them |
| ORBITS | six planets that sound when they pass the top. STEPS is how long each takes, NOTE what it plays |
| EUCLID | four rings of drums, with HITS as even as they can be in STEPS, and TURNED |
| SHAPES | four drums on a dial of two bars: the hits of each are the corners of a shape. The rows of steps below are the same hits: tap or paint them, X for a loud one. Tap the ring for a hit of the chosen drum, the middle to turn its shape. BEAT has six ready ones, MIX makes one up |
| BANNER | large letters out of characters in ten styles: BLOCKS, SHADOW, DOUBLE LINES, SMALL, SLANT, HASHES, DEEP, SHADES, BUBBLES, FIGLET. SAVE AS TEXT adds them to `banner.txt` |

**CHAOS PAD** is the same pad in large, with the 11 effects and PLAY NOTES.

| | |
|---|---|
| ![Harp](screenshots/21-toy-harp.png)<br>Harp | ![Grid of Life](screenshots/10-grid.png)<br>Grid of Life |
| ![Bounce](screenshots/22-toy-bounce.png)<br>Bounce | ![Euclid](screenshots/23-toy-euclid.png)<br>Euclid |
| ![Shapes](screenshots/33-toy-shapes.png)<br>Shapes | |
| ![Banner](screenshots/24-toy-banner.png)<br>Banner | ![Chaos pad](screenshots/25-toy-chaospad.png)<br>Chaos pad |

## OPTIONS

### Settings

| | |
|---|---|
| VOLUME | |
| TRACKS PLAY | THEIR FULL LENGTH, see [MUSIC](#music), or WITHOUT END |
| MUSIC FOLDER | which one of the usual folders |
| TILT AND SHAKE | OFF, BENDS THE PITCH, TURNS THE TONE, CHAOS PAD, SHAKER |
| RUMBLE | OFF, KICK DRUM, EVERY BEAT |
| PATCHING | see [above](#how-it-is-laid-out) |
| QUIT | |

The top right shows how much of its time the sound needs, the most that it needed, and how often it dropped out.

### AMP

![Amp](screenshots/17-sound.png)

**As if it came from:** what the sound passes after the chip. It works on all that you hear, not only on music of that machine.

| Output | |
|---|---|
| PRO SOUND | nothing: straight from the chip |
| FAMICOM | high-pass at 37 Hz |
| NES | high-passes at 90 and 440 Hz, low-pass at 14 kHz |
| MEGA DRIVE | model 1: low-pass at 3.39 kHz |
| MEGA DRIVE 2 | low-passes at 3.8 and 6.7 kHz |
| C64 | mono, low-pass at 15.9 kHz |
| AMIGA 500 | low-pass at 4.4 kHz |
| AMIGA, FILTER ON | another low-pass at 3.1 kHz, as with the power light on |
| GB HEADPHONES | high-pass at 28 Hz |
| SUPER NES | a soft low-pass, near that of blargg's emulator |
| PC ENGINE, GAME BOY, ZX SPECTRUM, ARCADE CABINET, OLD TV, POCKET RADIO, CASSETTE, TELEPHONE | made by ear |

Those with frequencies use published values of the circuits and follow them within 1 dB up to 20 kHz.

BASS BOOST adds more below 120 Hz, ROOM an echo.

**The rack:** effects for the player alone, or FOR EVERYTHING.

| Knob | |
|---|---|
| SPEED | half to twice as fast, and lower or higher with it. Only for the player |
| LOW, MIDDLE, HIGH | up to 12 dB more or less |
| TUBE | warm, then dirty |
| CRUSH | fewer bits and samples |
| TAPE | the pitch sways |
| CHORUS, WIDTH | |
| ECHO, HALL | |
| PUNCH | quiet parts get louder |

Its SOUND has ten presets: PLAIN, CLUB, HEADPHONES, CATHEDRAL, DUB, OLD CASSETTE, SLOWED, NIGHTCORE, DREAM, CRUNCH.

**The chips themselves**

| | |
|---|---|
| SID | as the file says, or always the 6581 or the 8580 |
| STEREO | for NSF, where the original is mono: OFF, SOFT, WIDE, CHIP PINS |
| SMOOTH TRIANGLE, SOFT NOISE, NO POPS | for NSF: no steps in the bass, less hiss, no clicks |
| DENDY PULSES | for NSF: 25% and 50% pulses swapped, as in the Dendy and many clones |
| BYTEBEAT | CLEAN, RAW, SOFT |
| 1 to 8 | channels off and on, X for one alone. For NSF, SID, GBS, SPC, AY and more. For VGM of the Mega Drive: the six FM channels, the samples and the SN76489; with other chips each button is a chip. All are on again at the next start |

### THEME

![Theme](screenshots/18-look.png)

- **29 themes:** CHIPISIZER, RECCA, OCEAN, TOXIC, NEON, EMBER, MONO, FAMICOM, DOT MATRIX, BREADBOX, WORKBENCH, 16 BIT, PURPLE PADS, RUBBER KEYS, PHOSPHOR, AMBER TUBE,
  RED VISOR, VAPOR, SUNSET, AURORA, ACID, CANDY, GLACIER, ARCADE, ROSE GOLD, COFFEE, SUBMARINE, STEELWORKS, BRICKS.
- **YOUR OWN:** MAIN and SECOND from 26 colors, TOP and BOTTOM of the background from 15.
- **21 fonts:** RAJDHANI, ORBITRON, RUSSO ONE, BEBAS NEUE, PRESS START, VT323, SILKSCREEN, AUDIOWIDE, OXANIUM, SHARE TECH, BUNGEE, PIXELIFY, JERSEY 10, SIXTYFOUR,
  HANDJET, CHAKRA, TEKTUR, EXO 2, TEKO, ZEN DOTS, BLACK OPS.

| | |
|---|---|
| ![DOT MATRIX with VT323](screenshots/26-look-dotmatrix.png)<br>DOT MATRIX with VT323 | ![DOT MATRIX on SYNTH](screenshots/27-theme-dotmatrix.png)<br>DOT MATRIX on SYNTH |
| ![PHOSPHOR](screenshots/28-theme-phosphor.png)<br>PHOSPHOR | ![WORKBENCH](screenshots/29-theme-workbench.png)<br>WORKBENCH |
| ![BREADBOX](screenshots/30-theme-breadbox.png)<br>BREADBOX | ![RECCA](screenshots/31-theme-recca.png)<br>RECCA |
| ![VAPOR](screenshots/32-theme-vapor.png)<br>VAPOR | |

## Import

IMPORT on the page SONG, X on a file in FILES, or OPEN IN REBIRTH in the player's menu turns music into steps for the tracker. It is a start for a version of your
own and does not sound just like the original.

**Modules** (MOD, XM, S3M, IT): the notes are in the file. The samples stay behind; Chipisizer listens to them for the pitch and the drums and chooses machines that are a little
like them. Loudness, arpeggios, slides, vibrato, cuts and repeats become effects.

**Chiptunes** have no notes in the file. Chipisizer runs them quickly, writes down what each channel does for up to 150 seconds, and finds the tempo from that. This takes
a while, and the line at the bottom shows how far it is. If a file has several songs, OPEN IN REBIRTH takes the one that plays, and the others the first.

| Format | Chips that it reads |
|---|---|
| NSF | 2A03, VRC6, VRC7, MMC5, N163, Sunsoft 5B, Disk System |
| SID | up to three |
| GBS, HES, AY | Game Boy, PC Engine, AY |
| KSS | AY and SCC |
| VGM, VGZ | SN76489, AY-3-8910, Game Boy, PC Engine, SCC, YM2413, YM2612, YM2151, YM2203, YM2608, YM2610, YM3812, YM3526, Y8950, YMF262 |

| Comes along | Does not |
|---|---|
| notes, tempo, arpeggios, drums | samples; they become drums |
| pulse widths, nearly the same envelopes | vibrato, and slow changes of the loudness within a note |
| waves of the N163, Disk System, SCC, PC Engine and Game Boy, as OWN WAVE | the Disk System's modulation |
| FM sounds, as patches for the FM-1 | half waves of the YM2413 and OPL chips |

With more voices than tracks, the seven with the most notes and the drums stay. SPC, SAP and VGM of chips that only play samples cannot be opened this way.

## All machines

All have VOLUME, PAN, DRIVE, DELAY and ROOM, too. Numbers go from 0 to 127. ARPEGGIO and CHORD offer MAJOR, MINOR, 7TH, MINOR 7, SUS 4, FIFTH and OCTAVE.

### Drums

| Machine | What it is | Knobs | Factory sounds |
|---|---|---|---|
| **909 DRUMS** | The kick of house and techno | KICK TUNE, KICK DECAY, KICK PUNCH, KICK DRIVE, SNARE TUNE, SNARE SNAP, TOM TUNE, HAT TUNE, HAT DECAY, CLAP SIZE, ACCENT | HOUSE, HARD, MINIMAL, RD-909, RD-909 HOT |
| **808 DRUMS** | The long, deep kick, the cowbell and the clap | KICK TUNE, KICK DECAY, KICK PUNCH, KICK DRIVE, SNARE TUNE, SNARE SNAP, TOM TUNE, HAT TUNE, HAT DECAY, CLAP SIZE, ACCENT | BOOM, ELECTRO, SHORT |
| **FM DRUMS** | Metal and skin from two sines | KICK TUNE, KICK DECAY, KICK BEND, SNARE TUNE, SNARE DECAY, TOM TUNE, HAT TUNE, HAT DECAY, METAL, CRUSH, ACCENT | METAL KIT, DEEP CLUB, ROBOTS |
| **8-BIT DRUMS** | A console's kit, with a coin | KICK TUNE, KICK DECAY, KICK BEND, SNARE TUNE, SNARE DECAY, TOM TUNE, HAT TUNE, HAT DECAY, DIRT, CRUSH, ACCENT | CONSOLE, HANDHELD, BOSS FIGHT |

### Bass and kicks

| Machine | What it is | Knobs | Factory sounds |
|---|---|---|---|
| **303 BASS** | The squelching bass line box. Accents and slides make it talk | WAVE, TUNE, CUTOFF, RESONANCE, ENV MOD, DECAY, ACCENT, SLIDE TIME, SUB, BITE | SQUELCH, RUBBER, SCREAMER, DEEP, TB-03, TB-03 DIRT |
| **GABBER KICK** | A kick driven until it is a square, to play as notes | PUNCH, PUNCH TIME, LENGTH, CLICK, DISTORT, CLIP (WARM · HARD · FOLD · ONE SIDE), MID TUNE, MID, TONE, DIRT, GLIDE | ROTTERDAM, FRANKFURT 1990, PIEP, INDUSTRIAL, FOLDED, RAW |
| **WRECKER** | Made up: gabber kicks, reeses and growls | SOURCE (KICK · REESE · HOOVER · GROWL · METAL), SHAPE, SUB, PUNCH, CUTOFF, SCREAM, MOVE, MOVE SPEED, DISTORT, CLIP (WARM · HARD · FOLD · ONE SIDE), LENGTH | ROTTERDAM KICK, TERROR KICK, HARDSTYLE TAIL, JUNGLE SUB, DARK REESE, TECHSTEP, NEURO GROWL, TALKING BASS, HOOVER STAB, MENTASM BASS, SCRAPYARD, WAREHOUSE DRONE |

### Sound chips

| Machine | What it is | Knobs | Factory sounds |
|---|---|---|---|
| **NES** | The 2A03, and the saw of the VRC6 | WAVE (PULSE 12 · PULSE 25 · PULSE 50 · PULSE 75 · TRIANGLE · NOISE · BUZZ · VRC6 SAW), FIRST WAVE, DECAY, SUSTAIN, RELEASE, ARPEGGIO, ARP SPEED, VIBRATO, SWEEP, SECOND VOICE, OCTAVE | LEAD, ARPEGGIO, BASS, DRUM NOISE, LASER |
| **GAME BOY** | Pulses, and waves of 32 steps | WAVE (PULSE 12 · PULSE 25 · PULSE 50 · PULSE 75 · WAVE SAW · WAVE TRI · WAVE ORGAN · WAVE BASS · NOISE · BUZZ), FIRST WAVE, DECAY, SUSTAIN, RELEASE, ARPEGGIO, ARP SPEED, VIBRATO, SWEEP, SECOND VOICE, OCTAVE | WAVE BASS, BLIP, CHORDS |
| **C64 SID** | The chip with a filter | WAVE (TRIANGLE · SAW · PULSE · NOISE · RING · TRI+PULSE · SAW+PULSE), WIDTH, WIDTH MOVE, CUTOFF, RESONANCE, DECAY, SUSTAIN, RELEASE, ARPEGGIO, ARP SPEED, VIBRATO | RUBBER BASS, FAST CHORDS, PULSE LEAD, RING BELL |
| **MEGA DRIVE** | YM2612 style FM: slap bass and brass | ALGORITHM (8), FEEDBACK, RATIO 1, RATIO 2, RATIO 3, BRIGHT, BRIGHT DECAY, ATTACK, DECAY, SUSTAIN, RELEASE | SLAP BASS, BRASS, GLASS LEAD, GRIT |
| **MASTER SYSTEM** | Plain squares and the buzzing bass | WAVE (SQUARE · NOISE · BUZZ), FIRST WAVE, DECAY, SUSTAIN, RELEASE, ARPEGGIO, ARP SPEED, VIBRATO, SWEEP, SECOND VOICE, OCTAVE | PLAIN, BUZZ BASS |
| **PC ENGINE** | Small wavetables | WAVE (SAW · TRIANGLE · SINE · ORGAN · BELL · BRASS · STRINGS · SQUARE · NOISE), FIRST WAVE, DECAY, SUSTAIN, RELEASE, ARPEGGIO, ARP SPEED, VIBRATO, SWEEP, SECOND VOICE, OCTAVE | ORGAN, BELL, BRASS |
| **ATARI POKEY** | Rough tones, never quite in tune | WAVE (PURE · BUZZY · RASP · GRIT · NOISE), FIRST WAVE, DECAY, SUSTAIN, RELEASE, ARPEGGIO, ARP SPEED, VIBRATO, SWEEP, SECOND VOICE, OCTAVE | RASP BASS, ENGINE |
| **ADLIB** | OPL2 style: two parts, four waves | MODE, FEEDBACK, RATIO, WAVE 1 (SINE · HALF · BUMPS · QUARTERS), WAVE 2 (SINE · HALF · BUMPS · QUARTERS), BRIGHT, BRIGHT DECAY, ATTACK, DECAY, SUSTAIN, RELEASE | BASS, ORGAN, HARPSICHORD |
| **SNES** | Squeezed sounds, a soft tone and an echo | SOUND (STRINGS · PIANO · BRASS · FLUTE · SLAP BASS · BELL · CHOIR · STAB), ATTACK, DECAY, SUSTAIN, RELEASE, VIBRATO, ECHO, ECHO TIME, ECHO BACK, CHORD | FOREST STRINGS, CASTLE CHOIR, SLAP, ICE CAVE, FANFARE, TOWN PIANO, WIND FLUTE |
| **YM2151** | The FM chip of the arcades and the X68000, emulated | ALGORITHM (8), FEEDBACK, RATIO 1, RATIO 2, DETUNE, BRIGHT, BRIGHT DECAY, ATTACK, DECAY, RELEASE, CHORD | ARCADE LEAD, DRIVER BASS, SUNSET BRASS, MALLETS, ORGAN BOX, METAL |
| **OPL3** | The last AdLib chip: four parts and eight waves, emulated | MODE, FEEDBACK, WAVE 1 (SINE · HALF · BUMPS · QUARTERS · QUICK SINE · QUICK BUMPS · SQUARE · SPIKES), WAVE 2 (SINE · HALF · BUMPS · QUARTERS · QUICK SINE · QUICK BUMPS · SQUARE · SPIKES), RATIO 1, RATIO 2, BRIGHT, BRIGHT DECAY, ATTACK, DECAY, RELEASE | WIDE BELLS, DUNGEON, HEAVY GUITAR, SQUARE HARP, PIPES |
| **KONAMI SCC** | Waves of 32 steps from an MSX cartridge | WAVE (BRASS · FLUTE · ROUND BASS · ORGAN · BELL · PULSE · SAW · VOICE · OWN WAVE), THEN (BRASS · FLUTE · ROUND BASS · ORGAN · BELL · PULSE · SAW · VOICE · OWN WAVE), AFTER, SECOND VOICE, VIBRATO, ATTACK, DECAY, SUSTAIN, RELEASE, CHORD | SPACE RANGER, TEMPLE, MSX BASS, CHORDS OF 5 |
| **NAMCO N163** | Waves that take turns, with a whine when there are many | WAVE (BRASS · FLUTE · ROUND BASS · ORGAN · BELL · PULSE · SAW · VOICE · OWN WAVE), THEN (BRASS · FLUTE · ROUND BASS · ORGAN · BELL · PULSE · SAW · VOICE · OWN WAVE), AFTER, TURNS, VIBRATO, ATTACK, DECAY, SUSTAIN, RELEASE, CHORD | EIGHT TURNS, CLEAN ORGAN, KING OF BASS, DUSTY VOICE |
| **DISK SYSTEM** | One wave bends the other | WAVE (BRASS · FLUTE · ROUND BASS · ORGAN · BELL · PULSE · SAW · VOICE · OWN WAVE), THEN (BRASS · FLUTE · ROUND BASS · ORGAN · BELL · PULSE · SAW · VOICE · OWN WAVE), AFTER, BEND RATIO, BEND, VIBRATO, ATTACK, DECAY, SUSTAIN, RELEASE, CHORD | FAIRY, METAL DOOR, FLOPPY BRASS, CASTLE LEAD |
| **AY-3-8910** | Spectrum, CPC, MSX, Atari ST: squares and buzzing basses | WAVE (SQUARE · NOISE · SQUARE+NOISE · BUZZ SAW · BUZZ TRI · SYNC BUZZ · SID TRICK), ARPEGGIO, ARP SPEED, NOISE PITCH, BUZZ TUNE, DECAY, SUSTAIN, RELEASE, VIBRATO | SPECTRUM LEAD, BUZZER, SYNC BUZZER, ST SID, CHIP CHORD, SNARE |
| **AMIGA PAULA** | 8 bits, left and right | SOUND (STRINGS · PIANO · BRASS · FLUTE · SLAP BASS · BELL · CHOIR · STAB), ARPEGGIO, ARP SPEED, RATE, WIDTH, ATTACK, DECAY, SUSTAIN, RELEASE, FILTER | RAVE STAB, DEMO STRINGS, CRACKTRO, LOW RATE BELL, SLAP MODULE |
| **SPEECH** | A chip that talks, or sings when you play it | WORD (CHIPISIZER · HELLO · COMPUTER · DANCE · ROBOT · MUSIC · ONE · TWO · THREE · FOUR · SYSTEM · ERROR · PLAY · GAME OVER · INSERT COIN · A E I O U), NEXT WORD, SPEED, THROAT, WHISPER, ROBOT, HOLD VOWEL, GRIT, RELEASE, CHORD | CHIPISIZER, ROBOT CHOIR, GAME OVER, COUNT TO FOUR, WHISPER |

### FM and phase

| Machine | What it is | Knobs | Factory sounds |
|---|---|---|---|
| **FM-1** | Six sines after the M-VAVE FM-1 and the DX7; has its own page | BRIGHT, FEEDBACK, ATTACK, DECAY, RELEASE, LFO SPEED, VIBRATO, CHORD, STRUM, OCTAVE, GLIDE | 128, and any DX7 SysEx bank |
| **FM KEYS** | Four sines: bells, pianos and glass | ALGORITHM (8), FEEDBACK, RATIO 1, RATIO 2, RATIO 3, BRIGHT, BRIGHT DECAY, ATTACK, DECAY, SUSTAIN, RELEASE | TINE PIANO, BELL, GLASS PAD, ORGAN |
| **PHASE CZ** | Bent cosines, the cousin of FM | WAVE (SAW · SQUARE · PULSE · DOUBLE · SAW PULSE · SING 1 · SING 2 · SING 3), BRIGHT, BRIGHT ENV, BRIGHT DECAY, DETUNE, CHORD, ATTACK, DECAY, SUSTAIN, RELEASE, OCTAVE | CZ BASS, SINGING, CZ BRASS, GLASS ORGAN, CHORD STAB |

### Analog and wavetable

| Machine | What it is | Knobs | Factory sounds |
|---|---|---|---|
| **ANALOG** | Two oscillators, a sub and a warm filter | WAVE 1 (SAW · SQUARE · TRIANGLE · SINE), WAVE 2 (SAW · SQUARE · TRIANGLE · SINE), DETUNE, SUB, CUTOFF, RESONANCE, ENV MOD, ATTACK, DECAY, SUSTAIN, RELEASE | FAT BASS, SOFT LEAD, FIFTHS, SWEEP PAD |
| **SUPER SAW** | Seven saws for each note, and whole chords | CHORD, DETUNE, WIDTH, CUTOFF, RESONANCE, ENV MOD, ATTACK, DECAY, SUSTAIN, RELEASE, OCTAVE | TRANCE STAB, WIDE PAD, DETUNED LOW, BIG LEAD |
| **JUNO-60** | One oscillator and the chorus | SAW, PULSE, PULSE MOVE, SUB, HIGH PASS, CUTOFF, RESONANCE, ENV MOD, ATTACK, RELEASE, CHORUS (OFF · I · II · I + II) | CHORUS PAD, HOUSE STAB, PWM STRINGS, ACID SUB, RESO SWEEP |
| **MS-20** | A high and a low filter, and both scream | WAVE 1 (TRIANGLE · SAW · PULSE · NOISE), WAVE 2 (SAW · SQUARE · RING), OSC 2, HIGH PASS, HIGH PEAK, CUTOFF, PEAK, ENV MOD, ATTACK, DECAY, SUSTAIN | SCREAM BASS, THIN LEAD, FLAT BEAT, RING CLANG, HOWL |
| **ALPHA HOOVER** | The rave stab of 1991, after the Alpha Juno | SAW, PULSE, SUB, PWM SPEED, PWM, DIVE, DIVE TIME, CUTOFF, RESONANCE, RELEASE, CHORUS | WHAT THE, MENTAL, DOMINATE, FROM ABOVE, REESE |
| **WAVETABLE** | Waves that turn into others | TABLE (BASIC · THIN PULSE · VOWELS · BELLS · SYNC · NUMBERS · PIPES · GLASS), POSITION, MOVE, MOVE SPEED, DETUNE, CUTOFF, RESONANCE, ATTACK, DECAY, SUSTAIN, RELEASE | BLOFELD PAD, VOWEL BASS, ICE, SYNC LEAD, DATA, PIPES |

### Keys, strings and voices

| Machine | What it is | Knobs | Factory sounds |
|---|---|---|---|
| **DRAWBARS** | Organ wheels, seven bars and a speaker that turns | BAR 16, BAR 5 1/3, BAR 8, BAR 4, BAR 2 2/3, BAR 2, BAR 1, PING, CLICK, ROTOR SPEED, ROTOR DEPTH | JAZZ, GOSPEL, CATHEDRAL, REGGAE, WHISTLE |
| **PLUCK** | Strings, from a harp to a koto | TONE, DECAY, PICK PLACE, BODY, CHORD, STRUM, OCTAVE | HARP, KOTO, MUTED, STRUM |
| **MODAL** | Things to strike: wood, glass, bells and gongs | MATERIAL (WOOD · GLASS · BELL · STEEL PAN · BOWL · SKIN · PLATE · GONG), DECAY, HARDNESS, PLACE, SPREAD, KNOCK, RATTLE, RING ON, CHORD, OCTAVE | MARIMBA, WINE GLASS, CHURCH BELL, STEEL PAN, SINGING BOWL, TABLA, BROKEN PLATE, TEMPLE GONG |
| **CHOIR** | Singers from A to U, and robots | VOWEL, VOWEL MOVE, MOVE SPEED, THROAT, BREATH, ENSEMBLE, VIBRATO, ATTACK, RELEASE, OCTAVE, ROBOT | CATHEDRAL, MONKS, YA YA, ROBOT, GHOSTS |
| **GRAINS** | Clouds of tiny pieces of sound | SOURCE (STRINGS · MOUTH · BELLS · RADIO · RAIN · OLD TAPE), POSITION, SIZE, DENSITY, SPRAY, JUMPS, WIDTH, BACKWARD, ATTACK, RELEASE, DRIFT | CLOUD, RAIN, RADIO MOSCOW, REVERSED, SWARM |

The drum machines have KICK, SNARE, LOW TOM, MID TOM, HI TOM, RIM, CLAP, CLOSED HAT, OPEN HAT, and two more: CRASH and RIDE on the 909, CYMBAL and COWBELL on the 808, CRASH and
COIN on the 8-BIT DRUMS.

**How close they are:** the YM2151 and the OPL3 are emulated by ymfm. The filters of the 303 and the MS-20, the kick of the 808 and its metal follow the circuits. The JUNO-60
follows measurements of a real one by [Andy Harman](https://github.com/pendragon-andyh/Juno60), and ALPHA HOOVER the factory's patch WHAT THE. The kick of the 909 and the smaller
chips follow descriptions and data sheets. All others follow the ideas of the originals and are no exact copies. None of them uses samples. These are the machines to play;
the chips that play files are emulated separately.

## File formats

| | |
|---|---|
| Consoles and arcades | NSF, NSFE, SPC, GBS, VGM, VGZ, GYM, HES, KSS |
| Home computers | SID, SAP, AY, YM |
| Trackers | IT, XM, S3M, MOD and relatives, PTCOP, PTTUNE, AHX, HVL |
| Recordings | MP3, OGG, FLAC |
| Bytebeat | `.js`, `.bytebeat` |
| Its own | `.studio` songs, `.patch` sounds, `.syx` banks |

**VGM** plays the chips of most consoles, computers and arcade boards:

| | |
|---|---|
| Yamaha | YM2151, YM2203, YM2413, YM2608, YM2610, YM2610B, YM2612, YM3526, YM3812, Y8950, YMF262, YMF278B, YMZ280B |
| Squares and waves | SN76489, AY-3-8910, NES with the disk system, Game Boy, PC Engine, POKEY, SCC, SAA1099, ES5503, X1-010 |
| Samples | QSound, Sega PCM, RF5C68, RF5C164, 32X PWM, OKIM6258, OKIM6295, C140, C219, C352, K007232, K053260, K054539, GA20, MultiPCM, uPD7759 |

**Bytebeat** runs in a small JavaScript of its own, which plays nearly all songs. Links of dollchan.net, EnBeat and html5bytebeat work as files or pasted into the editor, and so do
formulas for a stack (`t 2 * t 5 >> &`), `glitch://` links, and EnBeat's modes and functions.

**What stays silent or sounds wrong**

- the chips of the Saturn, WonderSwan and Virtual Boy, the YMF271 and the ES5506;
- the six built-in drums of the YM2608, which are in a ROM, and drum samples in YM2 files;
- SID tunes in BASIC and some RSID files with samples, because there are no C64 ROMs;
- bytebeats that use BigInt.

## Folders and saved files

On the Switch all of this is next to the NRO in `/switch/Chipisizer/`, on a PC next to the program.

| | |
|---|---|
| `music/` | your music. If there is none, the Switch takes that of Recca NX, or `/music` |
| `music/Chipisizer songs/` | your songs as `.studio` text files, WAV files next to them, and `banner.txt` |
| `music/Chipisizer songs/Sounds/` | your sounds, `.patch` |
| `music/Chipisizer songs/Playlists/` | `.m3u` |
| `music/My bytebeats/` | the formulas that you save |
| `chipisizer.cfg` | settings |
| `favorites.txt`, `bytebeats.txt` | favorites, and the MODE and HZ that you chose for bytebeats |
| `chipisizer.log` | what went wrong, and how much time the sound needed. On a PC only with `--log` |

`tools/get_bytebeats.py` downloads the library of the [dollchan bytebeat composer](https://dollchan.net/bytebeat/) into a folder, or with `--site enbeat` that of
[EnBeat](https://chasyxx.github.io/EnBeat_NEW/). Their songs belong to their authors and are not part of this project.

## Limits

| | |
|---|---|
| tracks in a song, layers in a loop | 8 |
| patterns | 128, of 16 steps |
| places in the order | 256 |
| tempo | 40 to 250 |
| UNDO | 24 steps back |
| WAV file | 20 minutes |
| import of a chiptune | the first 150 seconds |

## If something is wrong

| | |
|---|---|
| No music is shown | look at MUSIC FOLDER in OPTIONS, or go to the folder on FILES and press USE THIS FOLDER |
| SHOW hides files | set it to EVERYTHING and clear FIND |
| The sound drops out | OPTIONS shows DROPOUTS. Start through a game with R held and not through the album. Songs with eight large machines and VGM with many chips need the most |
| A channel is missing | all eight buttons on OPTIONS, SOUND have to be lit |
| Everything sounds dull or strange | SOUND: PRO SOUND, and RESET for the rack |
| A chaos effect stays | HOLD is on; press the right stick |
| The Joy-Con do not move the cursor | they are an instrument; press the left stick |
| An import says THERE ARE NO NOTES IN IT | the song only has samples or is silent. Choose another song of the file in the player and try OPEN IN REBIRTH |

## Build it

| | |
|---|---|
| PC | `cmake -B build && cmake --build build`, needs SDL2; libvorbis, FLAC and libmodplug are optional |
| Windows | the PC build with MinGW-w64 and static libraries makes one `chipisizer.exe` without DLLs |
| Tests | `ctest --test-dir build` |
| Switch | `make -C switch`, needs devkitA64 with switch-sdl2, switch-libvorbis, switch-flac and switch-libmodplug |

On the console the picture has core 0, the sound core 2, and core 1 helps the sound with the machines.

| Folder | |
|---|---|
| `src/app` | the pages, touch and keys |
| `src/synth` | machines, studio, songs, import, toys and the chaos pad |
| `src/audio` | music formats, sound chips, outputs, the rack and bytebeat |
| `src/platform`, `src/video` | drawing, fonts, files and sound output |
| `src/third_party` | code of others, listed in `third_party.txt` |
| `switch` | what only the console needs |
| `tests` | tests without a window |
| `tools` | scripts for bytebeats and fonts |

New `.cpp` files go into `sources.txt`. Files in the namespace `recca` come from [Recca NX](https://github.com/sodasoba1/ReccaNX).

## Gallery

| | |
|---|---|
| ![Menu](screenshots/01-menu.png)<br>Menu | ![Player](screenshots/02-player.png)<br>Player |
| ![Player with chaos pad](screenshots/20-player-pad.png)<br>Player with chaos pad | ![Large picture](screenshots/03-visualizer.png)<br>Large picture |
| ![Bytebeat](screenshots/14-bytebeat.png)<br>Bytebeat | ![Synth](screenshots/04-synth.png)<br>Synth |
| ![Keys](screenshots/15-keys.png)<br>Keys | ![Loop](screenshots/16-loop.png)<br>Loop |
| ![FM-1](screenshots/05-fm.png)<br>FM-1 | ![Steps](screenshots/06-steps.png)<br>Steps |
| ![Tracker](screenshots/07-tracker.png)<br>Tracker | ![Pads](screenshots/08-pads.png)<br>Pads |
| ![Song](screenshots/09-song.png)<br>Song | ![Chaos](screenshots/12-chaos.png)<br>Chaos |
| ![Guide](screenshots/19-guide.png)<br>Guide | ![Grid of Life](screenshots/10-grid.png)<br>Grid of Life |
| ![Orbits](screenshots/11-orbits.png)<br>Orbits | ![Harp](screenshots/21-toy-harp.png)<br>Harp |
| ![Bounce](screenshots/22-toy-bounce.png)<br>Bounce | ![Euclid](screenshots/23-toy-euclid.png)<br>Euclid |
| ![Banner](screenshots/24-toy-banner.png)<br>Banner | ![Options](screenshots/13-options.png)<br>Options |
| ![Sound](screenshots/17-sound.png)<br>Amp | ![Look](screenshots/18-look.png)<br>Theme |
| ![Shapes](screenshots/33-toy-shapes.png)<br>Shapes | ![Chaos pad](screenshots/25-toy-chaospad.png)<br>Chaos pad |

## License and credits

Copyright (C) 2026 sodasoba1. Free software under the GNU General Public License, version 3; see
`LICENSE`. The licenses of the libraries and fonts are in `licenses`.
[Game_Music_Emu](https://github.com/libgme/game-music-emu) 0.6.5 is in `src/third_party/gme`, with two
changes: its YM2413 uses emu2413, and four of its chips can be asked what they play. PTCOP and PTTUNE play with STUDIO PIXEL's pxtone in
`src/third_party/pxtone`, with small fixes marked "Chipisizer". The numbers for the SID's combined waves
are from [libresidfp](https://github.com/libsidplayfp/libresidfp) by Leandro Nini and others, GNU
General Public License, version 2 or later.
The instruments of the YM2413 are those that Nuke.YKT read from the chip, from [Nuked-OPLL](https://github.com/nukeykt/Nuked-OPLL).
VGM uses Aaron Giles's [ymfm](https://github.com/aaronsgiles/ymfm) and sound chips of
[MAME](https://www.mamedev.org) in the form of [libvgm](https://github.com/ValleyBell/libvgm); YM files
play with Arnaud Carré's [StSound](https://github.com/arnaud-carre/StSound), AHX and HVL with the replayer of
[HivelyTracker](https://github.com/pete-gordon/hivelytracker). Changes for damaged files are marked, too.

The names of machines and consoles belong to their owners. This project has nothing to do with them.
