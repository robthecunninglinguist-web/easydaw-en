// EasyDAW, a groovebox for children on the SmplTrek (Enaga firmware): drum, bass, pad, piano and three voice tracks.
//
// How to play (no menus):
//   - The upper row of pads (TRK 1 to 7) chooses the track: drums, bass, pad (NAPPE), piano, voices 1-3; so do LEFT and
//     RIGHT, and the buttons under the screen. The pad and the piano play chords: several notes on a step. A pad
//     held plays its note as long as it is held.
//   - The lower row's 8 pads play the track's eight sounds or notes (low notes on the left), and choose the one
//     the steps show. UP and DOWN choose without playing.
//   - STEP 1-16 put the chosen sound or note on a step, or take it off. PLAY starts, STOP stops. REC (stopped:
//     from PLAY on) records the pads onto the steps, how long bass, pad and piano notes are held, and the knobs'
//     movements. A knob turned without REC clears its movements.
//   - Knobs, on the chosen drum or on the whole track (the others): A pitch, B echo, C length, D filter. FUNC (F1)
//     held: A velocity, B reverb, C and D the track's two effects (drums CRUNCH / ENVELOPPE, bass GRAS / WAH, pad
//     VAGUE / ARPEGE, piano TREMOLO / ARPEGE, voice GRAIN / NUAGE). VALUE the tempo, FUNC + VALUE the swing.
//   - With REC on while it plays, any knob records its movement: the value turned to goes on each step the
//     playhead passes, like a hand on the knob, until it is back where the turning began (or a bar after the last
//     turn).
//   - CLR empties the chosen sound's or note's steps; with REC on, it clears its recorded movements instead.
//     CLR twice quickly empties the whole track: notes, knobs, movements, lengths.
//   - Longer patterns: up to 4 bars, a page each, chosen with the buttons under the screen (SELECT L / R); a note
//     put on an empty page makes the track that long (what it played going on there), the last bar emptied makes
//     it shorter. The screen and the STEP keys show one bar: the one playing, or, stopped, the page chosen.
//     FUNC + STEP n makes the chosen drum (or the other tracks) n steps long, 1 to 16, for rhythms that shift
//     against the others.
//   - FUNC + UP / DOWN: how many steps the chosen row has in a bar (16 as usual; 12 triplets, 24, 5...). Its steps
//     spread over the bar on the screen; STEP 1 to n edit them (past 16: REC while it plays).
//   - Recording a sound (drums): FUNC + REC, then the pad to record onto: it records from the touch and stops once
//     the sound has come and gone, trimmed and kept on the card. FUNC + REC, CLR, a pad: that pad's own sound again.
//   - The voice tracks (each its own sound): FUNC + REC records up to 6 s; OK switches CHOP (the pads play slices of it, cut where
//     sounds start) and MELODY (the pads play all of it at the scale's notes).
//   - F3 (PROJECT): the 16 songs; STEP n goes to song n (each with its own music and recorded sounds; the one
//     left is kept; the arrows and OK too, CLR twice deletes one). F4 (HOME): every track at once; again, or from
//     elsewhere, back to the track. F7 (MIXER): the settings (MORCEAU, EFFETS on the whole mix, GAMME, the track's SON).
//     F8 (EDIT): the song's recorded sounds. FUNC + CLR undoes, FUNC + OK redoes.
//
// The sound is in groove.cpp (the sequencer, settings, effects and mix), drums.cpp, bass.cpp, keys.cpp (pad and
// piano) and voice.cpp; this file is the panel and the screen (the main context) and the audio callback.
#include <initializer_list>

#include <enaga/app.hpp>
#include <enaga/clock.hpp>
#include <enaga/dsp.hpp>
#include <enaga/files.hpp>
#include <enaga/wav.hpp>
#include <enaga/sequencer.hpp>

#include "ahead.hpp"
#include "groove.hpp"
#include "recorder.hpp"
#include "storage.hpp"

namespace easydaw {
namespace {
#include "small_icons.inc"
}  // namespace
}  // namespace easydaw

using namespace easydaw;

namespace {

// The 15 pads lie in two staggered rows (Enaga docs/hardware.md "Panel MCU"): 7 above (TRK 1-7, the odd pad
// numbers), 8 below (TRK 8 to EXT SRC, the even ones), left to right. The lower row plays the track's 8 sounds or
// notes (the low notes on the left); the upper row chooses the track.
constexpr int kPadOfRow[kRows] = {0, 2, 4, 6, 8, 10, 12, 14};
constexpr int kTrackPads = 7;
constexpr int kTrackPadFloor = 12;
constexpr uint32_t kMergeMs = 30;      // a pad pressed again this soon after its press: the same hit landing (simon's logs)    // the upper row: a press under this velocity (1-127) is a brush, not a track chosen
constexpr int kTrackPad[kTrackPads] = {1, 3, 5, 7, 9, 11, 13};

const char *const kTrackNames[kTrackCount] = {"DRUMS", "BASS", "SPLIT", "PAD", "PIANO", "KEY", "LOOPER"};
// Each track's instruments (OK goes from one to the next), as groove.hpp orders them; the voices have none.
const char *const kKitNames[kKitCount] = {"DRUMS", "TECHNO", "BLIP", "ANALOG", "PERC", "NATURE"};
static_assert(kKitCount == kDrumKits, "a recipe per kit");
const char *const kBassNames[kBassModelCount] = {"BASS", "ACID", "SOFT", "PLUCK", "UPRIGHT", "TUBA", "8B SQUARE", "8B WAVE", "8B STAIRS"};
const char *const kPadNames[kPadModelCount] = {"PAD", "STRINGS", "ORGAN", "CHOIR", "FLUTE", "CLARINET", "OBOE", "SAX", "8B PAD"};
const char *const kPianoNames[kPianoModelCount] = {"PIANO", "RHODES", "CLAVINET", "BELLS", "MARIMBA", "KALIMBA", "GUITAR", "8B PIANO", "8B BELL"};
// Each track's own effects (FUNC + C / D: kFx1, kFx2).
const char *const kFxNames[kTrackCount][2] = {
    {"SND CRUNCH", "ENVELOPE"}, {"FAT", "WAH"}, {"STUTTER", "ROBOT"}, {"WAVE", "ARPEGGIO"}, {"TREMOLO", "ARPEGGIO"},
    {"GRAINS", "CLOUD"}, {"ROBOT", "STUTTER"}};
// The sound's settings (FUNC + TRK) that only shape one of those effects: 1 kFx1's, 2 kFx2's, 0 heard always.
constexpr int kSoundNeeds[kTrackCount][4] = {{0, 0, 1, 0}, {0, 0, 0, 0}, {0, 0, 2, 0}, {0, 0, 1, 2}, {0, 0, 1, 2},
                                              {0, 0, 1, 2}, {0, 0, 0, 0}};
// A track's name on the screen: its instrument's, for those that have several.
const char *track_title(const Groove &g, int track) {
    const int i = g.instrument(track);
    switch (g.kind(track)) {
    case kDrums: return kKitNames[i];
    case kBass: return kBassNames[i];
    case kPad: return kPadNames[i];
    case kPiano: return kPianoNames[i];
    default: return kTrackNames[g.kind(track)];
    }
}
// The tracks in order: TRK 1 to 7 of the upper row, and the order the arrows go through them.
constexpr int kTrackOrder[kTrackCount] = {kDrums, kBass, kPiano, kPad, kVoice, kVoice2, kVoice3};   // short, then long attacks
static_assert(kTrackCount == kTrackPads, "a track per upper pad");
// Each track's colour, red, green, blue (0-10), on its upper pad and on the lower row while it is chosen. Single
// LED colours or plain mixes, so every pad shows them alike.
// The tracks' colours, TRK 1 to 7, as a rainbow (simon); a muted track is white (kMutedColour), whatever it is.
constexpr uint8_t kTrackColour[kTrackCount][3] = {
    {10, 0, 0},     // TRK 1: red
    {10, 3, 0},     // TRK 2: orange
    {10, 10, 0},    // TRK 3: yellow
    {0, 10, 0},     // TRK 4: green
    {0, 8, 10},     // TRK 5: sky blue
    {0, 0, 10},     // TRK 6: blue
    {8, 0, 10},     // TRK 7: violet
};
constexpr uint8_t kMutedColour[3] = {4, 4, 4};

// Names to read aloud, in the 5 x 7 font (capitals, no accents).
// Each kit's 8 sounds, by row.
const char *const kDrumNames[kKitCount][kRows] = {
    {"KICK", "SNARE", "SNAP", "HAT", "OHAT", "FLOOR", "TOM", "BLOCK"},
    {"KICK", "SNARE", "CLAP", "HAT", "OHAT", "SUB", "TOM", "RIDE"},
    {"KICK", "SNARE", "PCHH", "HAT", "OHAT", "FLOOR", "TOM", "BLIP"},
    {"KICK 808", "SNARE", "CLAP", "HAT", "OHAT", "TOM", "COWBELL", "RIM"},
    {"DJEMBE", "DJEM SLAP", "SHAKER", "CLAVES", "TAMB", "CONGA", "BONGO", "TRIANGLE"},
    {"THUNDER", "DROP", "BIRD", "CRACK", "WAVE", "BOWL", "CRICKET", "WOOD"}};
// Each kit's sound's family, so a drum pad's list offers its own kind first: 0 GROSSE CAISSE, 1 CAISSE CLAIRE, 2 CLAP,
// 3 CHARLEY, 4 CYMBALE, 5 TOM, 6 PERCUS, 7 BRUITAGE. A pad's own kind: its row's in BATTERIE.
constexpr int kDrumFamilies = 8;
const char *const kFamilyNames[kDrumFamilies] = {"BASS DRUM", "SNARE DRUM", "CLAP", "HI-HAT", "CYMBAL", "TOM", "PERC", "SOUND FX"};
constexpr int8_t kDrumFamily[kKitCount][kRows] = {
    {0, 1, 2, 3, 4, 5, 5, 6}, {0, 1, 2, 3, 4, 0, 5, 4}, {0, 1, 2, 3, 4, 5, 5, 6},
    {0, 1, 2, 3, 4, 5, 6, 6}, {0, 1, 3, 6, 3, 5, 5, 6}, {7, 7, 7, 7, 7, 7, 7, 7}};
// Notes' names, a semitone each from DO; the scales' and keys' names (F7, GAMME).
const char *const kPitchNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
const char *const kScaleNames[kScaleCount] = {"PENTA-", "PENTA+", "MAJOR", "MINOR", "BLUES", "DORIAN", "JAPAN"};
// "SOL 2": a MIDI note's name and octave (C2, MIDI 36, is DO 1, as the bass's lowest).
void note_name(int midi, char *out) {
    const char *name = kPitchNames[((midi % 12) + 12) % 12];
    int n = 0;
    while (*name) out[n++] = *name++;
    out[n++] = ' ';
    const int octave = midi / 12 - 2;
    if (octave < 0) out[n++] = '-';
    out[n++] = char('0' + (octave < 0 ? -octave : octave));
    out[n] = 0;
}
const char *const kSliceNames[kRows] = {"PART 1", "PART 2", "PART 3", "PART 4", "PART 5", "PART 6", "PART 7", "PART 8"};
// Each voice's recording on the card (the first kept its name from before).
constexpr const char *kVoiceFile[kVoiceTracks] = {"VOIX.WAV", "VOIX2.WAV", "VOIX3.WAV"};
// The LOOPER's 8 loops (VOIX3.WAV, its one sound before, becomes the first if it has none).
constexpr const char *kLoopFile[kRows] = {"BOUCLE1.WAV", "BOUCLE2.WAV", "BOUCLE3.WAV", "BOUCLE4.WAV",
                                          "BOUCLE5.WAV", "BOUCLE6.WAV", "BOUCLE7.WAV", "BOUCLE8.WAV"};
constexpr uint32_t kLoopHoldMs = 450;     // a LOOPER pad with a loop, held this long: it records a new one

constexpr int kTempoMin = 60, kTempoMax = 180, kTempoStart = 100;
constexpr uint32_t kFlashMs = 90, kShowMs = 1500;
constexpr uint32_t kWaitMs = 8000;        // waiting this long for a sound to record: give up
constexpr uint32_t kPreviewMs = 600;      // how long a pad or piano note sounds when put on a step, stopped
constexpr uint32_t kDoubleMs = 400;       // two CLR presses closer than this clear the whole track
constexpr uint32_t kSweepMs = 4;         // update's full passes: this far apart
constexpr uint32_t kKeepMs = 5000;        // how often the music is written to the card, if it changed
// Long loops in the main context, cut into short pieces with a call between them. On the unit's processor an
// interrupt can't come in a branch's delay slots, and a tight loop (a byte compare, a big copy) can sit in them the
// whole time: the audio's interrupt then waits and its block is late, a click with the processor far from full.
__attribute__((noinline)) void breathe() { __asm__ __volatile__("" ::: "memory"); }
bool same_bytes(const void *a, const void *b, uint32_t bytes) {
    const uint8_t *x = static_cast<const uint8_t *>(a), *y = static_cast<const uint8_t *>(b);
    for (uint32_t at = 0; at < bytes; at += 512) {
        const uint32_t n = bytes - at < 512 ? bytes - at : 512;
        bool same = true;
        for (uint32_t i = 0; i < n; i++) same &= x[at + i] == y[at + i];
        if (!same) return false;
        breathe();
    }
    return true;
}
void copy_bytes(void *to, const void *from, uint32_t bytes) {
    uint8_t *d = static_cast<uint8_t *>(to);
    const uint8_t *s = static_cast<const uint8_t *>(from);
    for (uint32_t at = 0; at < bytes; at += 1024) {
        __builtin_memcpy(d + at, s + at, bytes - at < 1024 ? bytes - at : 1024);
        breathe();
    }
}
constexpr const char *kSongFile = "MUSIQUE.BIN";
constexpr const char *kChansonFile = "CHANSON.TXT";   // the LOOPER pad 8: which recording (LIVE folder) is its song
constexpr const char *kStripFile = "STRIP.BIN";    // every track's strip: ECHO MIDI, PISTE, ...
constexpr const char *kSynthFile = "DRUMSYN.BIN";   // each drum's own TIMBRE BRUIT VARIATION DISTO CLIC CHUTE, the instruments' synthesis
constexpr const char *kDrumFile = "DRUMX.BIN";     // the drums' pages past 16 steps of each bar
constexpr const char *kBlocksFile = "BLOCS.BIN";   // the song's blocks 1-4 (the song file holds the one playing)
constexpr const char *kNudgeFile = "DECALE.BIN";   // each note's DECALE (a moment before or after its step), every block's
constexpr uint32_t kCountAll = 1u << 30;  // a StepClock length that never wraps: step_at gives steps since the start

int row_of_pad(int pad) {
    for (int r = 0; r < kRows; r++)
        if (kPadOfRow[r] == pad) return r;
    return -1;
}

int text_length(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

// Text at twice or more the font's size. Enaga draws text only on the screen's own canvas, so the small text is
// drawn on its bottom 8 rows (kept aside and put back), read back, and copied in blocks.
void big_text(enaga::Canvas &canvas, int x, int y, const char *s, uint8_t grey, int scale);
// The base screen's bottom line: big when it fits (10 letters), else small, on two lines if it must (21 a line).
void bottom_text(enaga::Canvas &canvas, const char *s, uint8_t grey) {
    int n = 0;
    while (s[n]) n++;
    if (n <= 10) { big_text(canvas, 2, 104, s, grey, 2); return; }
    if (n <= 21) { canvas.text(2, 110, s, grey); return; }
    int cut = 21;                                      // two lines, cut at a space
    while (cut > 0 && s[cut] != ' ') cut--;
    if (cut == 0) cut = 21;
    char first[22];
    for (int i = 0; i < cut; i++) first[i] = s[i];
    first[cut] = 0;
    canvas.text(2, 105, first, grey);
    canvas.text(2, 115, s + cut + (s[cut] == ' ' ? 1 : 0), grey);
}
void big_text(enaga::Canvas &canvas, int x, int y, const char *s, uint8_t grey, int scale) {
    constexpr int kH = 8, kTop = ENAGA_SCREEN_H - kH;
    uint8_t *px = canvas.data() + kTop * ENAGA_SCREEN_W;
    uint8_t saved[kH * ENAGA_SCREEN_W], glyphs[kH * ENAGA_SCREEN_W];
    for (int i = 0; i < kH * ENAGA_SCREEN_W; i++) { saved[i] = px[i]; px[i] = 0; }
    canvas.text(0, kTop, s, 15);
    for (int i = 0; i < kH * ENAGA_SCREEN_W; i++) { glyphs[i] = px[i]; px[i] = saved[i]; }
    for (int j = 0; j < kH; j++)
        for (int i = 0; i < ENAGA_SCREEN_W / scale; i++)
            if (glyphs[j * ENAGA_SCREEN_W + i]) canvas.rect(x + i * scale, y + j * scale, scale, scale, grey);
}

// Small pictures, a row of text each ('#' lit), for those who don't read yet: the tracks (11 by 11) and the
// settings pages (9 by 9).
constexpr int kIconSize = 11, kPageIconSize = 9;
const char *const kTrackIcons[kTrackCount][kIconSize] = {   // in the Track order
    {".#.......#.", "..#.....#..", "...#...#...", ".#########.", "#.........#", "###########",   // a drum
     "#.#.#.#.#.#", "#..#.#.#..#", "#.#.#.#.#.#", "#.........#", ".#########."},
    {"...#####...", ".##.....##.", ".#..###..#.", "#..#...#..#", "#.#..#..#.#", "#.#.###.#.#",   // a loudspeaker
     "#.#..#..#.#", "#..#...#..#", ".#..###..#.", ".##.....##.", "...#####..."},
    {"#.........#", ".#.......#.", "..#.....#..", "...#...#...", "....#.#....", ".....#.....",   // SPLIT: scissors
     "....#.#....", ".###...###.", "#..#...#..#", "#..#...#..#", ".##.....##."},
    {"...........", "....###....", "...#...#...", "..#.....##.", ".##.......#", "#.........#",   // a cloud
     "#.........#", ".#########.", "...........", "...........", "..........."},
    {"###########", "#.###.###.#", "#.###.###.#", "#.###.###.#", "#.###.###.#", "#..#...#..#",   // keys
     "#..#...#..#", "#..#...#..#", "#..#...#..#", "#..#...#..#", "###########"},
    {"....###....", "....###....", "....###....", "...#.#.#...", "....###....", ".....#.....",   // KEY: a mic on keys
     "###########", "#.#.#.#.#.#", "#.#.#.#.#.#", "#.........#", "###########"},
    {"...####.#..", ".##....##..", ".#....###..", "#..........", "#....#....#", "#...###...#",   // LOOPER: going round
     "#....#....#", ".#.......#.", ".##.....##.", "...#####...", "..........."},
};
const char *const kMicIcon[kIconSize] = {"....###....", "...#####...", "...#####...", "...#####...", "...#####...",
                                         ".#.#####.#.", ".#..###..#.", "..#.....#..", "...#####...", ".....#.....",
                                         "...#####..."};

// The app's own icon (icon.txt, as the Enaga menu shows it), for the screen it opens on.
const char *const kLogo[16] = {
    "................",
    ".FFFFFFFFFFFFFF.",
    ".F............F.",
    ".F.33FF333333.F.",
    ".F.3F33F3333F.F.",
    ".F.F3333F33F3.F.",
    ".F.333333FF33.F.",
    ".F............F.",
    ".F.AA.FF.66.CCF.",
    ".F.AA.FF.66.CCF.",
    ".F............F.",
    ".F.88.FF.AA.55F.",
    ".F.88.FF.AA.55F.",
    ".F............F.",
    ".FFFFFFFFFFFFFF.",
    "................"};
constexpr uint32_t kSplashMs = 2500;      // how long that screen stays, unless a pad or key is touched

void icon(enaga::Canvas &canvas, int x, int y, const char *const *rows, int size, uint8_t grey, int scale = 1) {
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++)
            if (rows[j][i] == '#') canvas.rect(x + i * scale, y + j * scale, scale, scale, grey);
}

// A name's small picture (7 by 7), or nullptr: kSmallIcons, by the name as shown ("@drum", "@mic"... for others).
const char *const *small_icon(const char *name) {
    for (const SmallIcon &icon : kSmallIcons) {
        int i = 0;
        while (icon.name[i] && icon.name[i] == name[i]) i++;
        if (!icon.name[i] && !name[i]) return icon.rows;
    }
    return nullptr;
}
// A name with its small picture before it, if it has one: the picture at x, the name after.
void named(enaga::Canvas &canvas, int x, int y, const char *name, uint8_t grey) {
    const char *const *rows = small_icon(name);
    if (rows) icon(canvas, x, y, rows, 7, grey);
    canvas.text(x + 9, y, name, grey);
}

// A track's picture (each voice its own: scissors, a mic on keys, a loop).
const char *const *track_icon(int track) { return kTrackIcons[track]; }

// A name, if any, then a number: "ECHO 4", "HAUTEUR +3", "100". out holds 16 characters with the NUL.
void label(char *out, const char *name, int v, bool sign) {
    int n = 0;
    while (*name && n < 8) out[n++] = *name++;
    if (n > 0) out[n++] = ' ';
    if (v < 0) { out[n++] = '-'; v = -v; }
    else if (sign && v > 0) out[n++] = '+';
    char digits[6];
    int d = 0;
    do { digits[d++] = char('0' + v % 10); v /= 10; } while (v > 0 && d < 5);
    while (d > 0) out[n++] = digits[--d];
    out[n] = 0;
}

}  // namespace

// In the browser try page (WebAssembly), the page keeps the music in the browser between visits: it reads the last
// kept copy here, and puts it back on the card before the app starts. Nothing of this is in the unit's build.
#ifdef __EMSCRIPTEN__
namespace {
Song g_web_song;
uint32_t g_web_kept = 0;
}  // namespace
extern "C" {
__attribute__((export_name("easydaw_song"))) const void *easydaw_song() { return &g_web_song; }
__attribute__((export_name("easydaw_song_bytes"))) uint32_t easydaw_song_bytes() { return sizeof(Song); }
__attribute__((export_name("easydaw_song_kept"))) uint32_t easydaw_song_kept() { return g_web_kept; }
}
#endif

class EasyDaw : public enaga::App {
public:
    bool init() override {
        if (!groove_.init() || !recorder_.init()) return false;
        file_ = new uint8_t[sound_file_bytes() + 16];   // (+ a little: a copy reads one byte more, to see a file too big)
        history_ = new Song[kUndo];
        const int last = load_last_slot();
        if (last < 0) save_last_slot(0);               // the first time: song 1, empty
        open_slot(last < 0 ? 0 : last, last < 0);
        mode_ = kPlaying;                              // the song: TRK 1, the drums (F7 only opens when touched)
        track_ = kDrums;
        steps_.set(enaga::clock::sixteenth_ticks, kCountAll, 0.5f);
        return true;
    }

    // (the second argument, the first time on this card, no longer matters: song 1 starts empty too)
    // first: the app's first time on this card, when an empty first song gets a beat to start with.
    void open_slot(int to, bool = false) {
        set_slot(to);
        for (int r = 0; r < kRows; r++) {
            groove_.set_sample_length(r, 0);   // silent while its frames change
            groove_.set_sample_length(r, load_sound(r, groove_.sample_frames(r), kRecordMaxFrames, file_));
        }
        for (int v = 0; v < kVoiceTracks; v++) {
            groove_.set_voice_length(0, v);
            const uint32_t voice = load_wav(kVoiceFile[v], groove_.voice_frames(v), kVoiceMaxFrames, file_);
            uint32_t starts[kRows];
            find_slices(groove_.voice_frames(v), voice, starts, kRows);
            groove_.set_slices(starts, v);
            groove_.set_voice_length(voice, v);
            wave_length_[v] = 0xffffffffu;
        }
        for (int r = 0; r < kRows; r++) {
            groove_.set_loop_length(r, 0);
            uint32_t n = load_wav(kLoopFile[r], groove_.loop_frames(r), kLoopMaxFrames, file_);
            if (r == 0 && n == 0) n = load_wav(kVoiceFile[2], groove_.loop_frames(r), kVoiceMaxFrames, file_);
            groove_.set_loop_length(r, n);
        }
        // Its music, if it was kept.
        if (load_bytes(kSongFile, &saved_, sizeof saved_)) {
            groove_.load_from(saved_, &tempo_);
        } else {                                       // kept by an older EasyDAW
            static SongV15 v15;
            static SongV13 v13;
            static SongV12 v12;
            static SongV11 v11;
            static SongV10 v10;
            static SongV9 v9;
            static SongV8 v8;
            static SongV7 v7;
            static SongV6 v6;
            static SongV5 v5;
            static SongV4 v4;
            static SongV3 v3;
            static SongV2 v2;
            Song &song = now_song_;
            // (version 16 read into saved_, free here: a Song is a little bigger; kept again as now, after)
            static_assert(sizeof(SongV18) <= sizeof(Song) && sizeof(SongV17) <= sizeof(Song), "older songs read into saved_");
            static_assert(sizeof(SongV19) <= sizeof(Song) && sizeof(SongV23) <= sizeof(Song), "older songs read into saved_");
            if ((load_bytes(kSongFile, &saved_, sizeof(SongV23)) && upgrade(reinterpret_cast<const SongV23 &>(saved_), song)) ||
                (load_bytes(kSongFile, &saved_, sizeof(SongV22)) && upgrade(reinterpret_cast<const SongV22 &>(saved_), song)) ||
                (load_bytes(kSongFile, &saved_, sizeof(SongV21)) && upgrade(reinterpret_cast<const SongV21 &>(saved_), song)) ||
                (load_bytes(kSongFile, &saved_, sizeof(SongV20)) && upgrade(reinterpret_cast<const SongV20 &>(saved_), song)) ||
                (load_bytes(kSongFile, &saved_, sizeof(SongV19)) && upgrade(reinterpret_cast<const SongV19 &>(saved_), song)) ||
                (load_bytes(kSongFile, &saved_, sizeof(SongV18)) && upgrade(reinterpret_cast<const SongV18 &>(saved_), song)) ||
                (load_bytes(kSongFile, &saved_, sizeof(SongV17)) && upgrade(reinterpret_cast<const SongV17 &>(saved_), song)) ||
                (load_bytes(kSongFile, &saved_, sizeof(SongV16)) && upgrade(reinterpret_cast<const SongV16 &>(saved_), song)) ||
                (load_bytes(kSongFile, &v15, sizeof v15) && upgrade(v15, song)) ||
                (load_bytes(kSongFile, &v13, sizeof v13) && upgrade(v13, song)) ||
                (load_bytes(kSongFile, &v12, sizeof v12) && upgrade(v12, song)) ||
                (load_bytes(kSongFile, &v11, sizeof v11) && upgrade(v11, song)) ||
                (load_bytes(kSongFile, &v10, sizeof v10) && upgrade(v10, song)) ||
                (load_bytes(kSongFile, &v9, sizeof v9) && upgrade(v9, song)) ||
                (load_bytes(kSongFile, &v8, sizeof v8) && upgrade(v8, song)) ||
                (load_bytes(kSongFile, &v7, sizeof v7) && upgrade(v7, song)) ||
                (load_bytes(kSongFile, &v6, sizeof v6) && upgrade(v6, song)) ||
                (load_bytes(kSongFile, &v5, sizeof v5) && upgrade(v5, song)) ||
                (load_bytes(kSongFile, &v4, sizeof v4) && upgrade(v4, song)) ||
                (load_bytes(kSongFile, &v3, sizeof v3) && upgrade(v3, song)) ||
                (load_bytes(kSongFile, &v2, sizeof v2) && upgrade(v2, song))) {
                groove_.load_from(song, &tempo_);
            } else {                                   // a new or deleted song: empty (the very first too: simon's choice)
                blank(song);
                groove_.load_from(song, &tempo_);
                for (int t = 0; t < kTrackCount; t++)          // a new song: every setting as made now (blank() is an old song's)
                    for (int r = 0; r < kRows; r++)
                        for (int p = 0; p < kParamCount; p++) groove_.set_param(t, r, p, kParamStart[t][p]);
                groove_.save_to(saved_, tempo_);       // nothing to keep until it changes
            }
        }
        groove_.reset_synth();
        if (load_bytes(kSynthFile, groove_.synth_memory(), Groove::synth_bytes())) groove_.synth_adopt();
        synth_serial_ = groove_.synth_serial();
        groove_.reset_strip();
        if (load_bytes(kStripFile, groove_.strip_memory(), Groove::strip_bytes())) groove_.strip_adopt();
        strip_serial_ = groove_.strip_serial();
        groove_.reset_ext();                             // (the drums' extra pages: the song's own, if it kept any)
        groove_.reset_blocks();                          // one block, unless the song kept more
        {   // (read into the store with the live pattern set aside; nothing usable: one block, as reset)
            bool kept = false;
            if (load_bytes(kBlocksFile, groove_.park_blocks(), groove_.block_bytes())) kept = groove_.adopt_blocks();
            else if (load_bytes(kBlocksFile, groove_.park_blocks(), groove_.old_block_bytes())) groove_.widen_blocks(), kept = groove_.adopt_blocks();
            if (!kept) groove_.reset_blocks();
        }
        groove_.reset_nudges();                          // (DECALE: each block's, after the blocks)
        if (load_bytes(kNudgeFile, groove_.nudge_memory(), Groove::nudge_bytes())) groove_.nudge_adopt();
        nudge_serial_ = groove_.nudge_serial();
        if (load_bytes(kDrumFile, groove_.ext_memory(), groove_.ext_file_bytes())) groove_.ext_adopt();
        ext_serial_ = groove_.ext_serial();
        block_view_ = groove_.block();
        for (char &c : chanson_) c = 0;                // the LOOPER's pad 8: its song, if it has one
        if (!load_bytes(kChansonFile, chanson_, sizeof chanson_)) chanson_[0] = 0;
        chanson_[sizeof chanson_ - 1] = 0;
        open_chanson();
        blocks_serial_ = groove_.blocks_serial();
        tempo_ = tempo_ < kTempoMin ? kTempoMin : tempo_ > kTempoMax ? kTempoMax : tempo_;
        for (int t = 0; t < kTrackCount; t++)
            for (int r = 0; r < kRows; r++)
                for (int p = 0; p < kParamCount; p++) last_turned_[t][r][p] = groove_.param(t, r, p);
        enaga::clock::set_tempo(float(tempo_));
        loaded_tempo_ = tempo_;                        // a reset goes back to these, not to the start (the key kept)
        loaded_scale_ = groove_.master(kMasterScale), loaded_key_ = groove_.master(kMasterKey);
        forget_history();
    }

    // The songs' screen (F3): STEP n goes to song n, after keeping the one playing.
    void open_songs() {
        for (int i = 0; i < kSlots; i++) has_song_[i] = slot_has_song(i, kSongFile);
        song_cursor_ = slot();
        songs_page_ = 0;
        mode_ = kSongs;
    }
    const char *sound_name(int track, int k) const {
        static const char *const kSound[kTrackCount][4] = {
            {"REV SIZE", "REV TONE", "WRECK", "-"},    // drums: their own reverb's (whole kit); ABIME: CRUNCH's
            {"SYNC", "GLIDE", "SLAP", "SWEEP"},      // bass (SYNC: the old TON's place)
            {"ATTACK", "RELEASE", "ROBOT VOX", "RANDOM"},     // voice 1: SPLIT
            {"ATTACK", "RELEASE", "WAVE RATE", "ARP OCTAVE"},    // pad
            {"BRIGHT", "RELEASE", "TREM RATE", "ARP OCTAVE"},   // piano
            {"ATTACK", "RELEASE", "GRAIN SIZE", "CLOUD TUNE"},  // voice 2: KEY
            {"ATTACK", "RELEASE", "STUTTER ENV", "SLOWDOWN"}};    // voice 3: LOOPER; ENVELOPPE: the dip at each repeat (tremolo); RALENTI: BEGAIE fast at first, slowing
        return kSound[groove_.kind(track)][k];
    }
    // The tempo (wide range): x2 from 3 detents in a row, x5 from 7, x10 from 11 (each under 120 ms apart).
    int tempo_fast() const { return tempo_fast_; }
    // How much a detent is worth: on the wide ranges (0-127) a fast spin goes up to x8, on the others x4 at most.
    int accel(int range) const { return range > 64 ? fast_ : fast_ > 4 ? 4 : fast_; }
    void set_tempo(int t) {
        t = t < kTempoMin ? kTempoMin : t > kTempoMax ? kTempoMax : t;
        if (t == tempo_) return;
        tempo_ = t;
        enaga::clock::set_tempo(float(tempo_));
    }
    int master_now(int p) const {
        const int head = groove_.master_playhead();
        const int m = head >= 0 ? groove_.master_movement(p, head) : kNoMovement;
        return m != kNoMovement ? m : groove_.master(p);
    }
    void master_turn(int p, int delta) {
        if (kMasterMax[p] - kMasterMin[p] > 20 && !exact_turn_) delta *= accel(kMasterMax[p] - kMasterMin[p]);   // wide ranges: faster when turned fast
        const int step = groove_.master_playhead();
        if (recording_ && enaga::clock::running() && step >= 0) {
            const Touch &was = master_touch_[p];
            const int v = (was.active ? was.value : master_now(p)) + delta;   // the hand first, not what plays
            groove_.record_master_movement(p, step, v);
            master_touch_[p] = {true, -1, 0, groove_.master_movement(p, step), step, kSteps, was.active ? was.first_step : step, false};
        } else {
            groove_.set_master(p, groove_.master(p) + delta);
            if (groove_.has_master_movements(p)) {
                groove_.clear_master_movements(p);
                show_text("AUTO CLEARED");
            }
        }
    }

    // ---- FUNC + TRK: the track's own screen, all on one: its sound's 4 settings (the knobs A to D, pushed: back
    // as made) and its instruments (a lower pad each). A voice: pad 1 records it, CLR twice empties it.
    int choices(int track) const { return is_voice(track) ? 1 : kInstrumentCount[groove_.kind(track)]; }
    int chosen(int track) const { return is_voice(track) ? -1 : groove_.instrument(track); }
    const char *choice_name(int track, int i) const {
        static const char *const kModes[1] = {"MIC"};
        switch (groove_.kind(track)) {
        case kDrums: return kKitNames[i];
        case kBass: return kBassNames[i];
        case kPad: return kPadNames[i];
        case kPiano: return kPianoNames[i];
        default: return kModes[i];
        }
    }
    // A sound setting whose effect is off just now (it shapes it, so turning it alone changes nothing).
    bool sleeping(int k) const {
        const int need = kSoundNeeds[groove_.kind(track_)][k];
        return need && groove_.param(track_, selected_[track_], need == 1 ? kFx1 : kFx2) == 0;
    }
    // A voice's pad, its own: A VOLUME, B DEBUT, C FIN, D ENVERS (right on, left off): a pad held on the base
    // screen (all three voices), the LOOPER's SON page (its chosen loop). Recordable on the steps as any setting.
    static constexpr int kLoopKnob[4] = {kDrumGain, kStart, kEnd, kDrumPan};
    static constexpr const char *kLoopKnobName[4] = {"VOLUME", "START", "END", "PITCH"};
    void loop_turn(int k, int delta) {
        turn(kLoopKnob[k], delta, kLoopKnobName[k], k == 3);
        const float *data = nullptr;
        uint32_t n = 0;
        const int row = selected_[track_];
        if (k == 3) {
            int at = 0;
            for (const char *c = kLoopKnobName[k]; *c; c++) shown_[at++] = *c;
            shown_[at++] = ' ';
            quarters(shown_ + at, value_now(row, kDrumPan));
        } else if ((k == 1 || k == 2) && shown_[0] == kLoopKnobName[k][0] && pad_sound(track_, row, &data, &n)) {
            int at = 0;                                // "DEBUT 1.25S"
            for (const char *c = kLoopKnobName[k]; *c; c++) shown_[at++] = *c;
            shown_[at++] = ' ';
            seconds(shown_ + at, track_, row, value_now(row, kLoopKnob[k]), n);
        }
    }
    // Pushed: A, ENVERS (on / off); B, C, D as made (DEBUT at the start, FIN at the end, HAUTEUR 0).
    void loop_push(int k) {
        if (k == 0) { flip_reverse(); return; }
        reset_param(kLoopKnob[k]);
        show_text("DEFAULT");
    }
    static constexpr const char *kToneNames[kToneSettings] = {"COMPRESS", "DIST", "CRUSH", "RADIO"};
    // SON's 4 below: on the song's steps, as VOLUME and PAN (a STEP held: that step; REC playing: where it plays;
    // else the setting, its movements gone).
    void tone_turn(int k, int delta) {
        const int t = track_, step = groove_.master_playhead();
        if (step_held_ >= 0) {
            step_turned_ = true;
            if (groove_.stretch(t, selected_[t], id_bar(step_held_)) != kSteps) { show_text("STEP: 16 PER BAR"); return; }
            const int m = groove_.tone_movement(t, k, step_held_);
            groove_.record_tone(t, k, step_held_, (m != kNoMovement ? m : groove_.tone(t, k)) + delta);
            show_value(kToneNames[k], groove_.tone_movement(t, k, step_held_), false);
            return;
        }
        if (recording_ && enaga::clock::running() && step >= 0) {
            Lane &l = lane_touch(kLaneTone, t, 0, k, groove_.tone_now(t, k), step);
            groove_.record_tone(t, k, step, l.value + delta);
            l.value = groove_.tone_movement(t, k, step);
            show_value(kToneNames[k], l.value, false);
            return;
        }
        const bool moved = groove_.tone_moving(t, k);
        groove_.set_tone(t, k, groove_.tone(t, k) + delta);
        if (moved) groove_.clear_tone_movements(t, k), show_text("AUTO CLEARED");
        else show_value(kToneNames[k], groove_.tone(t, k), false);
    }
    void open_track(int track) {
        if (mode_ != kTrack) track_back_mode_ = mode_ == kOverview ? kOverview : kPlaying;   // where the same TRK again goes back to
        leave_sampling();
        drum_one_ = -1;                               // the drums: the whole kit first
        bank_ = -1;                                   // (the pencil starts on its list)
        track_ = track;
        mode_ = kTrack;
        track_page_ = track_pages() == 3 ? 2 : 3;     // INSTRU (a voice: its groups' map)
        instru_cursor_ = instru_index(0);
    }
    void choose(int i) {
        if (i >= choices(track_)) return;
        if (is_voice(track_)) { record_voice(); return; }   // pad 1: record it, now
        groove_.set_instrument(track_, i);
        show_text(choice_name(track_, i));
        if (enaga::clock::running()) return;
        if (preview_.active) end_preview();   // hear it
        groove_.hit(track_, selected_[track_], 75);
        if (track_ == kDrums) return;
        preview_ = {true, track_, selected_[track_], now_ + kPreviewMs};
    }
    bool track_key(int key) {
        if (key >= ENAGA_KEY_STEP1 && key < ENAGA_KEY_STEP1 + kSteps) {   // held: that step's settings
            if (!func_) hold_step(key);
            return true;
        }
        if (track_page_ == 3) return voice_page_key(key);   // a voice: its sound
        if (key == ENAGA_KEY_SELECT_LEFT || key == ENAGA_KEY_SELECT_RIGHT) return true;   // (one page now)
        return instru_key(key);
    }
    // The base screen's knobs: the track's VOLUME (0 silent to 10, 8 as made), PAN (G 5 to D 5), GRAVE and AIGU
    // (-12 to 12): recorded on the song's steps while REC plays (held on, as the global effects), else the setting,
    // its movements gone.
    static constexpr const char *kMixNames[kMixCount] = {"VOLUME", "PAN", "LOW", "HIGH"};
    void mix_turn(int which, int delta) {
        if (kMixMax[which] - kMixMin[which] > 20 && step_held_ < 0) delta *= accel(kMixMax[which] - kMixMin[which]);   // wide ranges: faster turned fast
        if (track_ == kDrums && one_drum()) {      // a drum pad held: that drum's own mix
            static const int kDrumMix[kMixCount] = {kDrumGain, kDrumPan, kDrumLow, kDrumHigh};
            static const char *const kSeul[kMixCount] = {"OWN VOL", "OWN PAN", "OWN LOW", "OWN HIGH"};
            turn(kDrumMix[which], delta, kSeul[which], which != kMixVolume);
            return;
        }
        const int t = track_, step = groove_.master_playhead();
        if (step_held_ >= 0 && which == kMixVolume) {   // a STEP held, VOL: how loud its note is (its FORCE)
            turn(kVelocity, delta, "VELO", false);
            return;
        }
        if (step_held_ >= 0) {                     // a STEP held: on that step of the song (16 steps a bar only)
            step_turned_ = true;
            if (groove_.stretch(t, selected_[t], id_bar(step_held_)) != kSteps) { show_text("STEP: USE PENCIL"); return; }
            const int m = groove_.mix_movement(t, which, step_held_);
            int v = (m != kNoMovement ? m : groove_.mix(t, which)) + delta;
            v = v < kMixMin[which] ? kMixMin[which] : v > kMixMax[which] ? kMixMax[which] : v;
            groove_.record_mix(t, which, step_held_, v);
            show_value(which == kMixVolume ? "TRK VOL" : kMixNames[which], v, which != kMixVolume);
            return;
        }
        if (recording_ && enaga::clock::running() && step >= 0) {
            const Touch &was = mix_touch_[which];
            int v = (was.active && was.track == t ? was.value : groove_.mix_now(t, which)) + delta;   // the hand first
            v = v < kMixMin[which] ? kMixMin[which] : v > kMixMax[which] ? kMixMax[which] : v;
            groove_.record_mix(t, which, step, v);
            mix_touch_[which] = {true, t, 0, v, step, kSteps, was.active && was.track == t ? was.first_step : step, false};
            show_value(which == kMixVolume ? "TRK VOL" : kMixNames[which], v, which != kMixVolume);
            return;
        }
        bool moved = false;
        for (int st = 0; st < kMaxSteps && !moved; st++) moved = groove_.mix_movement(t, which, st) != kNoMovement;
        groove_.set_mix(t, which, groove_.mix(t, which) + delta);
        if (moved) groove_.clear_mix_movements(t, which);
        if (moved) show_text("AUTO CLEARED");
        else show_value(which == kMixVolume ? "TRK VOL" : kMixNames[which], groove_.mix(t, which), which != kMixVolume);
    }
    void reset_mix(int which) {
        if (track_ == kDrums && one_drum()) {      // a drum pad held: that drum's own, as made
            static const int kDrumMix[kMixCount] = {kDrumGain, kDrumPan, kDrumLow, kDrumHigh};
            reset_param(kDrumMix[which]);
            show_text("DEFAULT");
            return;
        }
        groove_.set_mix(track_, which, which == kMixVolume ? kTrackVolumeStart : 0);
        groove_.clear_mix_movements(track_, which);
        show_value(which == kMixVolume ? "TRK VOL" : kMixNames[which], groove_.mix(track_, which), which != kMixVolume);
    }

    // ---- The knobs' shortcuts (macros), and the settings in groups of 4 ----
    // A track's settings, numbered: 0-7 its 8 effects (as F8 EFFETS: HAUTEUR ECHO DUREE FILTRE, FORCE REVERB and its
    // own two), 8-11 SON, 12-15 SON's 4 below (COMPRESSE...), 16-19 VOLUME, PAN, GRAVE, AIGU. The song's (the house
    // screen): 0-3 the creative effects, 4-7 the mastering, 8-11 TEMPO, SWING, VOLUME, ECHO, 12-13 GAMME, NOTE, 14-15
    // free. The knobs turn VOLUME, PAN, GRAVE, AIGU (the house: kSongDirect); A-D pushed shows a group of 4 that the
    // knobs turn until another key: on a track, by theme (see bank_target).
    // The whole song (FX): 0 to kMasterAll - 1 its settings (Master: FILTRE ... AIGU, ARPEGE, DUREE, VOYELLE...),
    // then TEMPO, SWING, the echo's time. Its knobs: COMPRESS, SATURATION, GRAVE, AIGU (VALUE: the volume); its
    // groups by theme too.
    static constexpr int kSongTempo = kMasterAll, kSongSwing = kMasterAll + 1, kSongEcho = kMasterAll + 2;
    static constexpr int kSongDirect[4] = {-1, -1, -1, -1};   // GLOBAL's A-D off the groups: free as a track's (simon: nothing hidden there)
    static constexpr int8_t kSongGroups[4][4] = {{kMasterScale, kMasterKey, kMasterStutter, kMasterCombNote},   // COULEUR: what is tuned: GAMME, NOTE, PEIGNE and its note (simon)
                                                 {kMasterDub, kSongEcho, kMasterVerbSize, kMasterVerbTone},    // ESPACE: DUB (its own tape echo), TPS DELAI (the tracks' DELAI); the reverb
                                                 {kMasterTranspose, kMasterLength, kSongTempo, kSongSwing},    // NOTE: HAUTEUR DUREE as everywhere, the time
                                                 {kMasterFilter, kMasterCrush, kMasterComp, kMasterLimit}};      // SALE: the DJ FILTRE, TRITURE, COMPRESS, SATURATION (simon; GRAVE AIGU gone)
    static constexpr const char *kSongNames[kMasterAll + 3] = {
        "FILTER", "MANGLE", "COMB", "DUB", "SCALE", "NOTE", "COMPRESS", "SATURATION", "LOW", "HIGH", "-",
        "GATE", "VOWEL", "PITCH", "RADIO", "VINYL", "COMB NOTE", "REV SIZE", "REV TONE", "-", "TEMPO", "SWING", "DELAY TIME"};
    static bool song_signed(int t) { return t == kMasterFilter || t == kMasterLow || t == kMasterHigh || t == kMasterTranspose; }
    int song_value(int t) const {
        return t < kMasterAll ? master_now(t) : t == kSongTempo ? tempo_ : t == kSongSwing ? groove_.swing() : groove_.echo_time();
    }
    void song_turn(int t, int delta) {
        if (t < kMasterAll) master_turn(t, delta);
        else if (t == kSongTempo) set_tempo(tempo_ + delta * tempo_fast());
        else if (t == kSongSwing) groove_.set_swing(groove_.swing() + delta);
        else groove_.set_echo_time(groove_.echo_time() + delta);
        if (t == kMasterScale || t == kMasterKey) { show_text(t == kMasterScale ? kScaleNames[song_value(t)] : kPitchNames[song_value(t)]); return; }
        if (t == kMasterCombNote) {                    // NOTE PEIGNE: the note it rings on, by name
            char text[22] = "COMB NOTE: ";
            const char *n = comb_note_name();
            int i = text_length(text);
            for (int j = 0; n[j]; j++) text[i++] = n[j];
            text[i] = 0;
            show_text(text);
            return;
        }
        if (t == kSongEcho) {                          // TPS DELAI: in steps (sixteenths), as ECHO TEMPS (simon)
            char text[22] = "DELAY TIME: ";
            int i = text_length(text);
            const int n = song_value(t);
            if (n >= 10) text[i++] = char('0' + n / 10);
            text[i++] = char('0' + n % 10);
            for (const char *u = " STEPS"; *u; u++) text[i++] = *u;
            text[i] = 0;
            show_text(text);
            return;
        }
        show_value(kSongNames[t], song_value(t), song_signed(t));
    }
    // The note NOTE PEIGNE rings on: the song's NOTE plus its GAMME's degree.
    const char *comb_note_name() const {
        const int d = song_value(kMasterCombNote);
        return kPitchNames[(song_value(kMasterKey) + kScales[song_value(kMasterScale)][d < 0 ? 0 : d > 7 ? 7 : d]) % 12];
    }
    void song_clear(int t, bool reset) {
        if (t < kMasterAll) {
            groove_.clear_master_movements(t);
            // GAMME and NOTE: back as the song was loaded (simon: the key mustn't get lost).
            if (reset) groove_.set_master(t, t == kMasterScale ? loaded_scale_
                                             : t == kMasterKey ? loaded_key_ : master_start(t));
        } else if (reset) {
            if (t == kSongTempo) set_tempo(loaded_tempo_);   // the tempo too, as loaded
            else if (t == kSongSwing) groove_.set_swing(kSwingMin);
            else groove_.set_echo_time(kEchoTimeStart);
        }
    }
    bool song_owner() const { return mode_ == kOverview; }
    bool has_tones() const { return tone_slot(track_) >= 0; }
    // The pencil's INSTRU page on an instrument (TRK 2-4): a knob touched opens the synthesis groups there (no note held: the song
    // goes on, nothing sounds); the arrows bring the instrument list back.
    // The base screen's three menus (TRK touched again: PISTE, SYNTHESE, MIDI), kept from track to track (simon).
    static constexpr int kMenuPiste = 0, kMenuSynth = 1, kMenuMidi = 2;
    bool menu_synth() const { return menu_ == kMenuSynth && bank_ >= 0 && mode_ == kPlaying; }
    bool menu_midi() const { return menu_ == kMenuMidi && bank_ >= 0 && mode_ == kPlaying; }
    bool pencil_synth() const { return mode_ == kTrack && track_page_ == 2 && melodic_slot(track_) >= 0; }
    bool macros_here() const { return mode_ == kPlaying || mode_ == kOverview || mode_ == kChoosePad || pencil_synth(); }
    // A STEP held (on the base screen): its own four, FORCE DUREE ROULE FORME (voices: FORCE DUREE DEBUT FIN), as a group.
    static constexpr int kStepBank = 4, kBaseBank = 5;   // (VALUE pushed: the track's MIX, VOLUME PAN GRAVE AIGU; GLOBAL: its base)
    static constexpr int kSynthT = 26;            // a drum pad held: that drum's TIMBRE BRUIT VARIATION DISTO (26-29)
    static constexpr int kStripT = 42;            // PISTE of TRK 2-4: Groove's strip settings, 42 + k
    static constexpr int kFlangeT = 53;           // a drum's FLANGER, TEMPS FLANG (the drum chosen)
    static constexpr int kSynthT2 = 55;           // a drum pad held: its CLIC and CHUTE (55-56: synth 4-5)
    // A drum's own synthesis setting (0-5) from a target; -1 for others.
    static int drum_k(int t) { return t >= 26 && t < 30 ? t - 26 : t >= kSynthT2 && t < kSynthT2 + 2 ? t - kSynthT2 + 4 : -1; }
    static constexpr int kDuckT = 57, kChopT = 58;   // PISTE C: POMPE (was BAISSE), HACHE (every track)
    static constexpr int kCrunchT = 59, kVibDelayT = 60, kBassWidthT = 61, kFilterEnvT = 62;   // 59: CRUNCH (PISTE D4) 60: RETARD VIB (pad), 61: LARGEUR ONDE (bass), 62: ENVELOPPE (the filter's)
    static constexpr int kAutoPanT = 66, kFreqT = 67;  // PISTE C4 AUTOPAN; A1 FREQUENCE (the drums' and voices' filter: TRK 2-4 keep FILTRE, 3)
    static bool mod2_target(int t) { return t >= kModT2 && t < kModT2 + 3; }
    int strip_k(int t) const {
        if (t == kBassWidthT) return Groove::kBassWidth;
        if (t == kFilterEnvT) return Groove::kFilterEnv;
        if (t == kVibDelayT) return Groove::kVibDelay;
        if (t == kCrunchT) return Groove::kCrunch;
        if (t == kDuckT) return Groove::kDuck;
        if (t == kChopT) return Groove::kHache;
        if (t == kAutoPanT) return Groove::kAutoPan;
        if (t == kFreqT) return Groove::kFreq;
        return t >= kFlangeT ? Groove::kDrumFlange + selected_[kDrums] * 2 + (t - kFlangeT) : t - kStripT;
    }
    static constexpr int kModT = 30;              // a note held on TRK 2-4: the engine's new settings, 30 + k (k 4-11; 8-11 are SON's four)
    static constexpr int kModT2 = 63;             // and its last three (SYNTHESE D1-D3: piano MARTEAU CORPS AMORTI, pad SOUFFLE VOYELLE EVOLUTION): k 12-14
    static constexpr int kEchoTime = 25;          // a track's group B: the echo's time (the song's, as on GLOBAL)
    // A note held on an instrument (TRK 2-4): its four are the instrument's SON (how its sound is made).
    int shown_bank() const { return step_held_ >= 0 && mode_ == kPlaying ? kStepBank : bank_; }
    // The note editor (a STEP held): page NOTE (HAUTEUR DUREE FORCE, as MIDI A), B pushed: the drums' ROULEMENT, the
    // voices' DEBUT FIN (simon). The note of the line chosen only, never the chord's others.
    bool bank_shown() const { return macros_here() && shown_bank() >= 0; }
    // The root's A-D: as made, or what FUNC + A-D pushed assigned (a copy of the setting just turned; one for each slot).
    int macro_target(int k) const {
        const int a = assigned_[assign_owner()][k];
        if (a > 0 && !(song_owner() && a - 1 >= kSongTargets)) return a - 1;
        return song_owner() ? kSongDirect[k] : -1;   // a track's: free until assigned (its mix is in PISTE C, simon)
    }
    static constexpr int kSongTargets = 64;
    int assign_owner() const { return song_owner() ? kTrackCount : track_; }
    void assign_knob(int k) {
        if (step_held_ >= 0 || last_target_ < 0 || last_owner_ != assign_owner()) { show_text("TURN A SETTING"); return; }
        int8_t *slots = assigned_[last_owner_];
        for (int j = 0; j < 4; j++) if (slots[j] == last_target_ + 1) slots[j] = 0;   // one place for it
        slots[k] = int8_t(last_target_ + 1);
        assigned_one_[last_owner_][k] = last_one_;   // (the drums: one drum's setting stays one drum's, never the kit's)
        char text[22] = "ASSIGN TO ";
        text[10] = char('A' + k), text[11] = 0;
        show_text(text);
    }   // track: A-D free until assigned, VALUE the volume (FORCE: a STEP held)
    // The group's 4 (-1: none there).
    int bank_target(int bank, int k) const {
        if (bank == kBaseBank) return song_owner() ? kSongDirect[k] : 16 + k;   // VALUE pushed: the track's MIX, everywhere (simon)
        if (song_owner()) return bank >= 0 && bank < 4 ? kSongGroups[bank][k] : -1;   // GLOBAL: the song's, whatever track was last
        if (bank == kStepBank) {   // the step editor: NOTE (HAUTEUR, DECALE: step_knob, the voices' DEBUT FIN), REPETE (a roll)
            const bool voice = is_voice(track_);
            if (step_page_ == 0) return k == 0 ? 0 : k >= 2 && voice ? 20 + k : -1;
            if (step_page_ == 1 && !voice) { static const int8_t kRoll3[4] = {20, 21, 24, -1}; return kRoll3[k]; }
            return -1;
        }
        if (bank < 0 || bank > 3) return -1;
        // Three menus on every track, by what a setting touches (simon): MIDI (the notes, before any sound), SYNTHESE (the
        // instrument), PISTE (the track's sound). The same letter means the same thing on every track; nothing twice.
        // Targets: 0 HAUTEUR 1 DELAI 2 DUREE 3 FILTRE 4 FORCE 5 REVERB/FLOU 6 kFx1 7 kFx2, 8-11 SON, 12-15 COMPRESSE DISTO
        // ECRASE RADIO, 16-19 VOLUME PAN GRAVE AIGU, 20-24 the step's, 26-29 + 55-56 a drum's synthesis, 34-41 the engine's
        // (mod_name 0-7), 42 + k the strip (kStripT), 53-54 a drum's FLANGER, 57 POMPE 58 HACHE 59 CRUNCH, 66 AUTOPAN 67 FREQUENCE,
        // 60 RETARD VIB, 61 LARGEUR ONDE, 62 ENV FILTRE.
        const int kind = groove_.kind(track_);
        if (menu_midi()) {   // A NOTES (the track's knobs over its notes) B ARPEGE C ECHO MIDI (a note's own: a STEP held)
            static const int8_t kMidi[kTrackCount][4][4] = {
                {{0, 2, 4, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}},     // drums
                {{0, 2, 4, -1}, {-1, -1, -1, -1}, {42, 43, 44, -1}, {-1, -1, -1, -1}},     // bass
                {{0, 2, 4, -1}, {11, -1, -1, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}},     // SPLIT: HASARD (which slice a pad plays)
                {{0, 2, 4, -1}, {7, 11, 49, -1}, {42, 43, 44, -1}, {-1, -1, -1, -1}},      // pad: ARPEGE OCTAVE ARP VIT ARP
                {{0, 2, 4, -1}, {7, 11, 49, -1}, {42, 43, 44, -1}, {-1, -1, -1, -1}},      // piano
                {{0, 2, 4, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}},     // KEY
                {{0, 2, 4, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}}};    // LOOPER
            return kMidi[kind][bank][k];
        }
        if (pencil_synth() || menu_synth()) {   // A TIMBRE B MOUVEMENT C ENVELOPPE D ONDE
            static const int8_t kSynth[kTrackCount][4][4] = {
                {{26, 27, 28, 3}, {kFlangeT, kFlangeT + 1, -1, -1}, {55, 56, 7, -1}, {29, 6, 10, -1}},   // the drum chosen: TIMBRE SON DOSE BRUIT VARIATION FILTRE / FLANGER TEMPS / ATTAQUE CLIC CHUTE ENVELOPPE / DISTO SON
                {{34, 36, 35, 8}, {50, 51, 7, 11}, {37, 38, 10, 9}, {39, 40, kBassWidthT, 41}},           // bass: BRILLANT DETUNE SUB SYNC / VIBRATO OCTAVE WAH BALAYE / ATTAQUE RELACHE CLAQUE GLISSE / FORME DISTO OSC LARGEUR RESONANCE
                {{7, 10, 22, 23}, {6, -1, -1, -1}, {8, 9, -1, -1}, {-1, -1, -1, -1}},                    // SPLIT: ROBOT VOIX ROBOT DEBUT FIN / BEGAIE / ATTAQUE RELACHE
                {{34, 35, 36, 40}, {38, 41, 6, 10}, {8, 9, kVibDelayT, 39}, {kModT2, kModT2 + 1, kModT2 + 2, 37}},   // pad: BRILLANT DETUNE SUB PARTIELS / VIBRATO OCTAVE VAGUE VITESSE / ATTAQUE RELACHE RETARD VIB DURETE / RESONANCE
                {{8, 35, 40, 36}, {50, 41, 6, 10}, {37, 9, 38, 34}, {kModT2, kModT2 + 1, kModT2 + 2, 39}},   // piano: BRILLANT DETUNE SUB TON / VIBRATO OCTAVE TREMOLO VITESSE / ATTAQUE RELACHE DECLIN DURETE / INHARMONIE
                {{7, 11, 22, 23}, {6, 10, -1, -1}, {8, 9, -1, -1}, {-1, -1, -1, -1}},                    // KEY: NUAGE HAUT NUAGE DEBUT FIN / GRAIN TAILLE / ATTAQUE RELACHE
                {{6, -1, 22, 23}, {7, 11, 10, -1}, {8, 9, -1, -1}, {-1, -1, -1, -1}}};                   // LOOPER: ROBOT DEBUT FIN / BEGAIE RALENTI ENVELOPPE / ATTAQUE RELACHE
            return kSynth[kind][bank][k];
        }
        // PISTE (the mix is VALUE's, everywhere, simon)
        // The same on every track (simon): A FILTRE (TRK 2-4: their FILTRE; the others FREQUENCE, same place) B ESPACE
        // (> REVERB and > DELAI: sends to the song's, set in GLOBAL; the voices: their FLOU) C DYNAMIQUE (COMPRESSE, POMPE
        // under the kick, HACHE, AUTOPAN) D SALE (DISTO ECRASE LOFI CRUNCH).
        static const int8_t kPiste[4][4] = {{kFreqT, kFilterEnvT, 45, 46}, {5, 1, 52, 47}, {12, kDuckT, kChopT, kAutoPanT}, {13, 14, 48, kCrunchT}};
        const int t = kPiste[bank][k];
        if (t == kFreqT && melodic_slot(track_) >= 0) return 3;
        if (t >= 12 && t < 16 && !has_tones()) return -1;
        return t;
    }
    static constexpr const char *kStepNames[5] = {"ROLL", "ROLL GATE", "START", "END", "ROLL SLOPE"};
    static constexpr int kStepParams[5] = {kRoll, kShape, kStart, kEnd, kReverse};
    // The new settings by engine (0-7): bass, piano, pad (and strings, organ, winds, choir).
    static const char *mod_name(int kind, int i) {
        static const char *const kNames[3][11] = {
            {"BRIGHT", "SUB", "DETUNE", "ATTACK", "RELEASE", "SHAPE", "OSC DIST", "RESONANCE", "-", "-", "-"},
            {"HARDNESS", "DETUNE", "TONE", "ATTACK", "DECAY", "INHARMONIC", "SUB", "OCTAVE", "HAMMER", "BODY", "DAMPING"},
            {"BRIGHT", "DETUNE", "SUB", "RESONANCE", "VIBRATO", "HARDNESS", "PARTIALS", "OCTAVE", "BREATH", "VOWEL", "EVOLVE"}};
        return kNames[kind == kBass ? 0 : kind == kPiano ? 1 : 2][i < 0 ? 0 : i > 10 ? 10 : i];
    }
    bool melodic_here() const { return !song_owner() && melodic_slot(track_) >= 0; }   // (GLOBAL: the song's, never the last track's)
    // One step's synthesis movements, copied from another step (-1: cleared).
    void synth_copy(int t, int from, int to) {
        const int rows = t == kDrums ? kRows : 1, ks = t == kDrums ? Groove::kDrumSynth : melodic_slot(t) >= 0 ? Groove::kMelodicSynth : 0;
        for (int r = 0; r < rows; r++)
            for (int k = 0; k < ks; k++) {
                const int m = from < 0 ? kNoMovement : groove_.synth_movement(t, r, k, from);
                if (m == kNoMovement) groove_.clear_synth_movement(t, r, k, to);
                else groove_.record_synth(t, r, k, to, m);
            }
        for (int k = 0; k < Groove::strip_count(t); k++) {   // (PISTE of TRK 2-4, the drums' FLANGER, too)
            const int m = from < 0 ? kNoMovement : groove_.strip_movement(t, k, from);
            if (m == kNoMovement) groove_.clear_strip_movement(t, k, to);
            else groove_.record_strip(t, k, to, m);
        }
    }
    // A synthesis setting on the song's steps (as VOLUME and PAN): STEP held, that step; REC playing, where it plays; else the
    // setting itself (its movements gone). Track kDrums: the drum chosen.
    void synth_turn(int track, int k, int delta, const char *name) {
        const int row = track == kDrums ? selected_[kDrums] : 0, step = groove_.master_playhead();
        const bool two = track == kDrums && k == 1;
        if (step_held_ >= 0) {
            step_turned_ = true;
            if (groove_.stretch(track, selected_[track], id_bar(step_held_)) != kSteps) { show_text("STEP: 16 PER BAR"); return; }
            const int m = groove_.synth_movement(track, row, k, step_held_);
            groove_.record_synth(track, row, k, step_held_, (m != kNoMovement ? m : groove_.synth_get(track, row, k)) + delta);
            show_value(name, groove_.synth_movement(track, row, k, step_held_), two);
            return;
        }
        if (recording_ && enaga::clock::running() && step >= 0) {
            Lane &l = lane_touch(kLaneSynth, track, row, k, groove_.synth_now(track, row, k), step);
            groove_.record_synth(track, row, k, step, l.value + delta);
            l.value = groove_.synth_movement(track, row, k, step);
            show_value(name, l.value, two);
            return;
        }
        const bool moved = groove_.synth_moving(track, row, k);
        groove_.set_synth(track, row, k, groove_.synth_get(track, row, k) + delta);
        if (moved) groove_.clear_synth_movements(track, row, k), show_text("AUTO CLEARED");
        else show_value(name, groove_.synth_get(track, row, k), two);
    }
    // A PISTE setting of TRK 2-4, as synth_turn: STEP held, that step; REC playing, where it plays; else the setting.
    void strip_turn(int k, int delta, const char *name) {
        if (k == Groove::kHache) {                     // HACHE: OFF and 5 lengths, one notch each
            const int m = step_held_ >= 0 ? groove_.strip_movement(track_, k, step_held_) : kNoMovement;
            const int was = m != kNoMovement ? m : groove_.master_playhead() >= 0 && recording_ ? groove_.strip_now(track_, k) : groove_.strip_get(track_, k);
            const int c = Groove::chop_choice(was) + (delta > 0 ? 1 : delta < 0 ? -1 : 0);
            strip_value_turn(k, Groove::chop_middle(c < 0 ? 0 : c >= Groove::kChopChoices ? Groove::kChopChoices - 1 : c) - was, name);
            return;
        }
        if (k == Groove::kEchoRepeats || k == Groove::kEchoSteps) {   // a few choices: one notch each (simon), not the whole knob
            const int step = groove_.master_playhead();
            const int m = step_held_ >= 0 ? groove_.strip_movement(track_, k, step_held_) : kNoMovement;
            const int was = m != kNoMovement ? m : step >= 0 && recording_ ? groove_.strip_now(track_, k) : groove_.strip_get(track_, k);
            const int dir = delta > 0 ? 1 : delta < 0 ? -1 : 0;
            int want;
            if (k == Groove::kEchoRepeats) {           // OFF, 1 to 8 FOIS (16 values each: the middle)
                const int c = (was <= 0 ? 0 : 1 + was * 8 / (kSoundMax + 1)) + dir;
                want = c <= 0 ? 0 : (c > 8 ? 8 : c) * 16 - 8;
            } else {                                   // 1 to 16 PAS (8 values each)
                const int c = 1 + was * 16 / (kSoundMax + 1) + dir;
                want = ((c < 1 ? 1 : c > 16 ? 16 : c) - 1) * 8 + 4;
            }
            strip_value_turn(k, want - was, name);
            return;
        }
        if (k != Groove::kLowCut) { strip_value_turn(k, delta, name); return; }
        // TYPE FILTRE: 3 choices, one notch each, shown by name (each choice set at 0 64 127).
        const int step = groove_.master_playhead();
        auto now = [&]() {
            const int m = step_held_ >= 0 ? groove_.strip_movement(track_, k, step_held_) : kNoMovement;
            return m != kNoMovement ? m : step >= 0 && recording_ ? groove_.strip_now(track_, k) : groove_.strip_get(track_, k);
        };
        const int was = now(), pick = filter_type(was) + (delta > 0 ? 1 : delta < 0 ? -1 : 0), want = pick <= 0 ? 0 : pick == 1 ? 64 : 127;
        strip_value_turn(k, want - was, name);
        const char *const kTypes[3] = {"TYPE: LP24 LOW PASS", "TYPE: BP12 BAND", "TYPE: HP24 HIGH PASS"};
        if (!(shown_[0] == 'A' && shown_[1] == 'U'))     // (AUTO EFFACEE stays)
            show_text(kTypes[filter_type(now())]);
    }
    // ECHO REPET and ECHO TEMPS (the MIDI echo) in words, not numbers (simon): how many times, how many steps apart.
    // As Groove::start_echo counts them. False for the other settings.
    static bool echo_words(char *out, int k, int v) {
        int n = 0;
        const char *unit;
        if (k == Groove::kEchoRepeats) {
            if (v <= 0) { out[0] = 'O', out[1] = 'F', out[2] = 'F', out[3] = 0; return true; }
            n = 1 + v * 8 / (kSoundMax + 1), unit = "X";
        } else if (k == Groove::kEchoSteps) {
            n = 1 + v * 16 / (kSoundMax + 1), unit = " STP";
        } else if (k == Groove::kHache) {               // HACHE: OFF, then its lengths
            static const char *const kChops[Groove::kChopChoices] = {"OFF", "1/2", "1/4", "1/8", "1/16", "1/32"};
            const char *w = kChops[Groove::chop_choice(v)];
            int i = 0;
            for (; w[i]; i++) out[i] = w[i];
            out[i] = 0;
            return true;
        } else {
            return false;
        }
        int i = 0;
        if (n >= 10) out[i++] = char('0' + n / 10);
        out[i++] = char('0' + n % 10);
        for (; *unit; unit++) out[i++] = *unit;
        out[i] = 0;
        return true;
    }
    void strip_show(const char *name, int k, int v) {
        char words[8];
        if (!echo_words(words, k, v)) { show_value(name, v, k == Groove::kFilterEnv); return; }
        char text[22];
        int i = 0;
        for (; name[i] && i < 11; i++) text[i] = name[i];
        text[i++] = ':', text[i++] = ' ';
        for (int j = 0; words[j] && i < 21; j++) text[i++] = words[j];
        text[i] = 0;
        show_text(text);
    }
    void strip_value_turn(int k, int delta, const char *name) {
        const int step = groove_.master_playhead();
        if (step_held_ >= 0) {
            step_turned_ = true;
            const int m = groove_.strip_movement(track_, k, step_held_);
            groove_.record_strip(track_, k, step_held_, (m != kNoMovement ? m : groove_.strip_get(track_, k)) + delta);
            strip_show(name, k, groove_.strip_movement(track_, k, step_held_));
            return;
        }
        if (recording_ && enaga::clock::running() && step >= 0) {
            Lane &l = lane_touch(kLaneStrip, track_, 0, k, groove_.strip_now(track_, k), step);
            groove_.record_strip(track_, k, step, l.value + delta);
            l.value = groove_.strip_movement(track_, k, step);
            strip_show(name, k, l.value);
            return;
        }
        const bool moved = groove_.strip_moving(track_, k);
        groove_.set_strip(track_, k, groove_.strip_get(track_, k) + delta);
        if (moved) groove_.clear_strip_movements(track_, k), show_text("AUTO CLEARED");
        else strip_show(name, k, groove_.strip_get(track_, k));
    }
    // Whether a setting of the group has movements (a small mark by it).
    bool target_moving(int t) const {
        if (t < 0) return false;
        if (song_owner()) return t < kMasterAll && groove_.has_master_movements(t);
        if (t < 8) return moving(effect_param(t % 4, t >= 4));
        if (t < 12) return melodic_here() && groove_.synth_moving(track_, 0, t - 8);
        if (t < 16) return has_tones() && groove_.tone_moving(track_, t - 12);
        if (t == kEchoTime) return false;
        if (drum_k(t) >= 4) return groove_.synth_moving(kDrums, selected_[kDrums], drum_k(t));
        if (mod2_target(t)) return groove_.synth_moving(track_, 0, t - kModT2 + 12);
        if (t >= kStripT) return groove_.strip_moving(track_, strip_k(t));
        if (t >= kModT) return groove_.synth_moving(track_, 0, t - kModT);
        if (t >= kSynthT) return groove_.synth_moving(kDrums, selected_[kDrums], t - kSynthT);
        if (t >= 20) return moving(kStepParams[t - 20]);
        for (int st = 0; st < kMaxSteps; st++) if (groove_.mix_movement(track_, t - 16, st) != kNoMovement) return true;
        return false;
    }
    const char *target_name(int t) {
        if (t < 0) return "-";
        if (song_owner()) return kSongNames[t];
        if (t == 3 && melodic_here()) return "CUTOFF";   // (TRK 2-4: PISTE A is titled FILTRE, its settings need not say it)
        if (t < 8) return effect_name(track_, t % 4, t >= 4);
        if (t < 12) return sound_name(track_, t - 8);
        if (t < 16) return has_tones() ? kToneNames[t - 12] : "-";
        if (drum_k(t) >= 0) {
            static const char *const kDrumSynthNames[6] = {"SND TIMBRE", "NOISE MIX", "VARIATION", "SND DIST", "CLICK ATTACK", "PITCH DROP"};
            return kDrumSynthNames[drum_k(t)];
        }
        if (t == kVibDelayT) return "VIB DELAY";
        if (t == kBassWidthT) return "PULSE WIDTH";
        if (t == kFilterEnvT) return "ENVELOPE";
        if (t == kCrunchT) return "CRUNCH";
        if (t == kDuckT) return track_ == kDrums ? "PUNCH" : "PUMP";   // (the drums: their attacks; the others: under the kick)
        if (t == kChopT) return "CHOP";
        if (t == kAutoPanT) return "AUTOPAN";
        if (t == kFreqT) return "FILTER";
        if (mod2_target(t)) return mod_name(groove_.kind(track_), t - kModT2 + 8);
        if (t >= kFlangeT) return t == kFlangeT ? "FLANGER" : "FLANGE TIME";
        if (t >= kStripT) {
            static const char *const kStripNames[Groove::kStripSettings] = {"ECHO REPT", "ECHO TIME", "ECHO FADE", "TYPE", "RESO", "WIDTH", "LOFI",
                                                                                 "ARP RATE", "VIBRATO", "OCTAVE", "FLANGER"};
            return kStripNames[t - kStripT];
        }
        if (t >= kModT) return mod_name(groove_.kind(track_), t - kModT - 4);
        if (t >= kSynthT) { static const char *const kSynthNames[4] = {"SND TIMBRE", "NOISE MIX", "VARIATION", "SND DIST"}; return kSynthNames[t - kSynthT]; }
        if (t == kEchoTime) return "DELAY TIME";
        if (t >= 20) return kStepNames[t - 20];
        return kMixNames[t - 16];
    }
    // The drum kit's knob for a target (no drum held): the setting it goes over, else -1.
    int kit_target(int t) const {
        if (song_owner() || track_ != kDrums || one_drum() || step_held_ >= 0) return -1;
        return t >= 0 && t < 8 ? effect_param(t % 4, t >= 4) : t >= 20 && t < 25 ? kStepParams[t - 20] : -1;
    }
    bool target_signed(int t) const {
        if (song_owner()) return song_signed(t);
        if (kit_target(t) >= 0) return true;
        if (t < 8) return effect_param(t % 4, t >= 4) == kPitch;
        if (t == kEchoTime) return false;
        if (drum_k(t) >= 0) return Groove::kSynthMin[drum_k(t)] < 0;
        if (t == kFilterEnvT || (t == kDuckT && track_ == kDrums)) return true;
        if (mod2_target(t)) return false;
        if (t >= kModT) return false;
        if (t >= 20) return t == 24 || (is_voice(track_) && t >= 22);
        return t > 16;
    }
    int target_value(int t) {
        if (t < 0) return 0;
        if (song_owner()) return song_value(t);
        if (kit_target(t) >= 0) return groove_.kit(kit_target(t));
        if (t < 8) return value_now(selected_[track_], effect_param(t % 4, t >= 4));
        if (t < 12) return melodic_here() ? groove_.synth_now(track_, 0, t - 8) : groove_.sound(track_, t - 8);
        if (t < 16) return groove_.tone_now(track_, t - 12);
        if (t == kEchoTime) return song_value(kSongEcho);
        if (drum_k(t) >= 0) return groove_.synth_now(kDrums, selected_[kDrums], drum_k(t));
        if (mod2_target(t)) return groove_.synth_now(track_, 0, t - kModT2 + 12);
        if (t >= kStripT) return groove_.strip_now(track_, strip_k(t));
        if (t >= kModT) return groove_.synth_now(track_, 0, t - kModT);
        if (t >= 20) { const int v = value_now(selected_[track_], kStepParams[t - 20]); return t == 20 && v < 0 ? 0 : v; }
        return groove_.mix_now(track_, t - 16);
    }
    // A setting turned while the note held is quiet: it plays for a moment (at most every 700 ms) to hear the change.
    void hear_setting() {
        if (enaga::clock::running() || now_ - heard_at_ < 700) return;     // (playing: the song is what is heard)
        if (!pencil_synth() && !menu_synth()) return;
        for (int r = 0; r < kRows; r++) if (pad_down_[r]) return;         // a note held: that one is heard, not cut by another
        heard_at_ = now_;
        audition(track_, selected_[track_]);                              // the note chosen, as it is set
    }
    void target_turn(int t, int delta) {
        if (t < 0) return;
        if (step_held_ < 0) last_target_ = t, last_owner_ = assign_owner(), last_one_ = one_drum();
        hear_setting();
        // NOTE PEIGNE (GLOBAL, the GAMME's 8 notes): one notch each.
        if (song_owner() && t == kMasterCombNote) {
            exact_turn_ = true;
            song_turn(t, delta > 0 ? 1 : delta < 0 ? -1 : 0);
            exact_turn_ = false;
            return;
        }
        // ARPEGE (6 choices) and OCTAVE ARP (3): one notch each, a detent to the next (simon), not the whole knob.
        if (is_arp(t) || (t == 11 && arp_track() && melodic_here())) {
            const int was = target_value(t), dir = delta > 0 ? 1 : delta < 0 ? -1 : 0;
            int want;
            if (t == 11 && !song_owner()) {
                const int o = Groove::arp_octaves(was) - 1 + dir;
                want = (o < 0 ? 0 : o > 2 ? 2 : o) * 43 + 21;                  // 21 64 107: the middle of each
            } else {
                const int m = Groove::arp_mode(was) + dir, c = m < 0 ? 0 : m > Groove::kArpModes ? Groove::kArpModes : m;
                want = c == 0 ? 0 : 1 + ((2 * (c - 1) + 1) * kAmountMax) / (2 * Groove::kArpModes);   // the middle of each
            }
            delta = want - was;
            exact_turn_ = true;
            if (song_owner()) song_turn(t, delta);
            else if (t < 8) {
                const int p = effect_param(t % 4, t >= 4);
                turn(p, delta, effect_name(track_, t % 4, t >= 4), false);
                show_text(arp_long(target_value(t)));
            } else {
                synth_turn(track_, t - 8, delta, sound_name(track_, t - 8));
                static const char *const kOct[3] = {"ARP OCTAVE: 1", "ARP OCTAVE: 2", "ARP OCTAVE: 3"};
                show_text(kOct[Groove::arp_octaves(target_value(t)) - 1]);
            }
            exact_turn_ = false;
            return;
        }
        if (song_owner()) { song_turn(t, delta); return; }
        if (t < 8) {
            const int p = effect_param(t % 4, t >= 4);
            turn(p, delta, effect_name(track_, t % 4, t >= 4), p == kPitch || p == kLength);
            if (is_arp(t)) show_text(arp_long(target_value(t)));
        } else if (t < 12) {
            if (melodic_here()) {
                synth_turn(track_, t - 8, delta * accel(kSoundMax), sound_name(track_, t - 8));
                if (t == 11 && arp_track()) {                // OCTAVE ARP: in octaves
                    static const char *const kOct[3] = {"ARP OCTAVE: 1", "ARP OCTAVE: 2", "ARP OCTAVE: 3"};
                    show_text(kOct[Groove::arp_octaves(target_value(t)) - 1]);
                }
                return;
            }
            groove_.set_sound(track_, t - 8, groove_.sound(track_, t - 8) + delta * accel(kSoundMax));
            show_value(sound_name(track_, t - 8), groove_.sound(track_, t - 8), false);
        } else if (t < 16) {
            if (has_tones()) tone_turn(t - 12, delta * accel(127));
        } else if (drum_k(t) >= 0) {
            synth_turn(kDrums, drum_k(t), delta * accel(127), target_name(t));
        } else if (mod2_target(t)) {
            synth_turn(track_, t - kModT2 + 12, delta * accel(kSoundMax), target_name(t));
        } else if (t >= kStripT) {
            strip_turn(strip_k(t), delta * accel(kSoundMax), target_name(t));
        } else if (t >= kModT) {
            synth_turn(track_, t - kModT, delta * accel(kSoundMax), target_name(t));
        } else if (t >= kSynthT) {
            synth_turn(kDrums, t - kSynthT, delta * accel(127), target_name(t));
        } else if (t == kEchoTime) {
            song_turn(kSongEcho, delta);
        } else if (t >= 20) {
            turn(kStepParams[t - 20], delta, kStepNames[t - 20], t == 24 || (is_voice(track_) && t >= 22));
        } else {
            mix_turn(t - 16, delta);
        }
    }
    // CLR on a group shown: once or twice, its 4's automations; held, the 4 as made.
    void target_clear(int t, bool reset) {
        if (t < 0) return;
        if (song_owner()) { song_clear(t, reset); return; }
        if (t < 8) {
            const int p = effect_param(t % 4, t >= 4);
            if (reset) reset_param(p); else clear_moves(p);
        } else if (t < 12) {
            if (melodic_here()) groove_.clear_synth_movements(track_, 0, t - 8);
            if (reset) groove_.set_sound(track_, t - 8, kSoundStart[groove_.kind(track_)][t - 8]);
        } else if (t < 16) {
            if (!has_tones()) return;
            groove_.clear_tone_movements(track_, t - 12);
            if (reset) groove_.set_tone(track_, t - 12, 0);
        } else if (drum_k(t) >= 0) {
            groove_.clear_synth_movements(kDrums, selected_[kDrums], drum_k(t));
            if (reset) groove_.set_synth(kDrums, selected_[kDrums], drum_k(t), 0);
        } else if (mod2_target(t)) {
            groove_.clear_synth_movements(track_, 0, t - kModT2 + 12);
            if (reset) groove_.set_synth(track_, 0, t - kModT2 + 12, 0);
        } else if (t >= kStripT) {
            groove_.clear_strip_movements(track_, strip_k(t));
            if (reset) groove_.set_strip(track_, strip_k(t), Groove::strip_start_k(strip_k(t)));
        } else if (t >= kModT) {
            groove_.clear_synth_movements(track_, 0, t - kModT);
            if (reset) groove_.set_synth(track_, 0, t - kModT, 0);
        } else if (t >= kSynthT) {
            groove_.clear_synth_movements(kDrums, selected_[kDrums], t - kSynthT);
            if (reset) groove_.set_synth(kDrums, selected_[kDrums], t - kSynthT, 0);
        } else if (t == kEchoTime) {
            song_clear(kSongEcho, reset);
        } else if (t >= 20) {
            if (reset) reset_param(kStepParams[t - 20]); else clear_moves(kStepParams[t - 20]);
        } else {
            if (reset) reset_mix(t - 16); else groove_.clear_mix_movements(track_, t - 16);
        }
    }
    void clear_bank(bool reset) {
        for (int k = 0; k < 4; k++) target_clear(bank_target(clr_bank_, k), reset);
        show_text(reset ? "GROUP TO DEFAULT" : "GROUP AUTOS CLEARED");
    }
    // A-D pushed (the base screen, the house): its group shown, until another key (the same again: gone).
    void push_knob(int k) {
        if (bank_ == k && now_ - bank_since_ < 500) show_text("HOLD: DEFAULT");   // pushed twice: the reset is held
        bank_ = bank_ == k ? -1 : k;
        bank_since_ = now_;
    }
    // A setting's range, for its knob's drawing.
    void target_range(int t, int *lo, int *hi) const {
        *lo = 0, *hi = kAmountMax;
        if (song_owner()) {
            if (t < kMasterAll) *lo = kMasterMin[t], *hi = kMasterMax[t];
            else if (t == kSongTempo) *lo = kTempoMin, *hi = kTempoMax;
            else if (t == kSongSwing) *lo = kSwingMin, *hi = kSwingMax;
            else *lo = 1, *hi = 12;
            return;
        }
        if (kit_target(t) >= 0) { const int p = kit_target(t), w = kParamMax[p] - kParamMin[p]; *lo = -(w > 127 ? 127 : w), *hi = w > 127 ? 127 : w; return; }
        if (t < 8) { const int p = effect_param(t % 4, t >= 4); *lo = kParamMin[p], *hi = kParamMax[p]; }
        else if (t < 16) *hi = kSoundMax;
        else if (drum_k(t) >= 0) *lo = Groove::kSynthMin[drum_k(t)], *hi = Groove::kSynthMax[drum_k(t)];
        else if (t == kFilterEnvT || (t == kDuckT && track_ == kDrums)) *lo = -64, *hi = 64;   // ENVELOPPE (FILTRE), PUNCH: two-way, centred
        else if (mod2_target(t)) *hi = kSoundMax;
        else if (t >= kModT) *hi = kSoundMax;   // (PISTE strip ones too, 0-127)
        else if (t >= kSynthT) *lo = Groove::kSynthMin[t - kSynthT], *hi = Groove::kSynthMax[t - kSynthT];
        else if (t == kEchoTime) *lo = 1, *hi = 12;
        else if (t == 24) *lo = -kSlopeMax, *hi = kSlopeMax;
        else if (t >= 20) *lo = is_voice(track_) && t >= 22 ? -kFineMax : 0, *hi = kFineMax;
        else *lo = kMixMin[t - 16], *hi = kMixMax[t - 16];
    }
    bool arp_track() const { return groove_.kind(track_) == kPad || groove_.kind(track_) == kPiano; }
    // ARPEGE's modes: short (6 letters, the knob view) and whole (turned).
    static const char *arp_short(int v) {
        static const char *const k[Groove::kArpModes + 1] = {"OFF", "UP", "DOWN", "UP-DN", "DN-UP", "RANDOM"};
        return k[Groove::arp_mode(v)];
    }
    static const char *arp_long(int v) {
        static const char *const k[Groove::kArpModes + 1] = {"ARP: OFF", "ARP: UP", "ARP: DOWN", "ARP: UP-DOWN",
            "ARP: DOWN-UP", "ARP: RANDOM"};
        return k[Groove::arp_mode(v)];
    }
    bool is_arp(int t) const { return !song_owner() && t == 7 && arp_track(); }

    // What a setting shows: its value, or for the scale and the key their names.
    void target_text(char *out, int t) {
        const int v = target_value(t);
        if (!song_owner() && t == kStripT + Groove::kLowCut) {   // TYPE FILTRE: its name, on every track
            const char *const kTypes[3] = {"LP24", "BP12", "HP24"};   // (low-pass 24 dB, band-pass 12, high-pass 24: simon)
            const char *n = kTypes[filter_type(v)];
            int i = 0;
            for (; n[i]; i++) out[i] = n[i];
            out[i] = 0;
            return;
        }
        if (!song_owner() && t >= kStripT && !mod2_target(t) && echo_words(out, strip_k(t), v)) return;   // ECHO REPET / TEMPS: in words
        if ((song_owner() && t == kSongEcho) || (!song_owner() && t == kEchoTime)) {   // TPS DELAI: in steps
            int i = 0;
            if (v >= 10) out[i++] = char('0' + v / 10);
            out[i++] = char('0' + v % 10);
            for (const char *u = " STP"; *u; u++) out[i++] = *u;
            out[i] = 0;
            return;
        }
        if (!song_owner() && t == 11 && arp_track()) {   // OCTAVE ARP: 1 to 3 octaves
            const char *const kOct[3] = {"1 OCT", "2 OCT", "3 OCT"};
            const char *n = kOct[Groove::arp_octaves(v) - 1];
            int i = 0;
            for (; n[i]; i++) out[i] = n[i];
            out[i] = 0;
            return;
        }
        if (is_arp(t)) {
            const char *n = arp_short(v);
            int i = 0;
            for (; n[i] && i < 15; i++) out[i] = n[i];
            out[i] = 0;
            return;
        }
        if (song_owner() && (t == kMasterScale || t == kMasterKey || t == kMasterCombNote)) {
            const char *n = t == kMasterScale ? kScaleNames[v] : t == kMasterKey ? kPitchNames[v] : comb_note_name();
            int i = 0;
            for (; n[i] && i < 15; i++) out[i] = n[i];
            out[i] = 0;
            return;
        }
        const bool roll = !song_owner() && !is_voice(track_);   // ROULEMENT in hits, DUREE ROUL in steps
        label(out, "", roll && t == 20 ? hits_of(v) : roll && t == 21 ? steps_of(v) : v, target_signed(t));
    }
    // The group shown (A-D pushed): four big knobs where the four knobs are, each turned as its setting, its value
    // under it and its name below (on two lines when long). The header says whose: GLOBAL or the track.
    // Two of a group that work together (an effect and what shapes it: ROULE and MONTEE, DUB and TPS ECHO).
    bool linked(int a, int b) const {
        if (a < 0 || b < 0) return false;
        auto both = [&](int x, int y) { return (a == x && b == y) || (a == y && b == x); };
        // (DUB is its own tape echo on the whole mix, its time set by DUB itself: not framed with TPS DELAI, the
        // tracks' DELAI, which made them look like one effect, simon)
        if (song_owner()) return both(kMasterVerbSize, kMasterVerbTone);
        if (track_ == kDrums && both(8, 9)) return true;   // the drums' reverb: TAILLE and TON
        if (arp_track() && both(11, kStripT + Groove::kArpSpeed)) return false;   // (OCTAVE ARP framed with ARPEGE)
        auto pair = [&](int fx, int son) {
            return fx >= 6 && fx < 8 && son >= 8 && son < 12 && kSoundNeeds[groove_.kind(track_)][son - 8] == fx - 5;
        };
        return pair(a, b) || pair(b, a);
    }
    // A shaper whose effect is off (it does nothing yet): drawn dim.
    bool asleep(int t) const { return !song_owner() && t >= 8 && t < 12 && sleeping(t - 8); }
    // The group shown: its 4 as the knobs lie, A top left, B top right, C bottom left, D bottom right; each a small
    // turning knob, its value beside it, its name on two full lines below. Two that work together: framed together.
    void draw_bank(enaga::Canvas &canvas) {
        static const char *const kThemes[4] = {"COLOR", "SPACE", "NOTE", "DIRT"};
        // The pointer's end (r 9) for 0 to 32, and the ring (r 12) in 48 points, from -135 to 135 degrees (drawn
        // at three quarters).
        static const int8_t kDx[33] = {-6, -7, -8, -8, -9, -9, -9, -9, -8, -8, -7, -6, -5, -4, -3, -1, 0, 1, 3, 4, 5, 6, 7, 8, 8, 9, 9, 9, 9, 8, 8, 7, 6};
        static const int8_t kDy[33] = {6, 5, 4, 3, 2, 0, -1, -2, -3, -5, -6, -7, -7, -8, -9, -9, -9, -9, -9, -8, -7, -7, -6, -5, -3, -2, -1, 0, 2, 3, 4, 5, 6};
        static const int8_t kCx[48] = {-8, -9, -10, -11, -11, -12, -12, -12, -12, -12, -12, -11, -11, -10, -10, -9, -8, -7, -6, -5, -4, -3, -2, -1, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 10, 11, 11, 12, 12, 12, 12, 12, 12, 11, 11, 10, 9, 8};
        static const int8_t kCy[48] = {8, 8, 7, 6, 4, 3, 2, 1, 0, -1, -3, -4, -5, -6, -7, -8, -9, -10, -10, -11, -11, -12, -12, -12, -12, -12, -12, -11, -11, -10, -10, -9, -8, -7, -6, -5, -4, -3, -1, 0, 1, 2, 3, 4, 6, 7, 8, 8};
        canvas.rect(0, 18, 128, 110, 0);
        const int bank = shown_bank();
        char title[22] = "A ";
        if (bank == kBaseBank) {
            const char *own = song_owner() ? "BASE" : track_ == kDrums && one_drum() ? "SOUND MIX" : "TRACK MIX";
            for (int i = 0; own[i]; i++) title[i] = own[i], title[i + 1] = 0;
        } else if (bank == kStepBank) {
            const char *own = "THIS NOTE";
            for (int i = 0; own[i]; i++) title[i] = own[i], title[i + 1] = 0;
        } else {
            // Three menus, named, to know which one it is: PISTE (a drum held: CE SON, that drum's), SYNTHESE, MIDI.
            const bool synth = pencil_synth() || menu_synth(), midi = !synth && menu_midi();
            const char *who = song_owner() ? "" : synth ? "SYNTH " : midi ? "MIDI " : track_ == kDrums && one_drum() ? "SOUND " : "TRACK ";
            int n = 0;
            for (int i = 0; who[i]; i++) title[n++] = who[i];
            title[n++] = char('A' + bank);
            title[n++] = ':';                          // (the knob's letter apart from the word: "A" is a word in French)
            title[n++] = ' ';
            static const char *const kSynthThemes[4] = {"TIMBRE", "MOTION", "ENVELOPE", "WAVE"};
            static const char *const kMidiThemes[4] = {"NOTES", "ARPEGGIO", "MIDI ECHO", "-"};
            static const char *const kPisteThemes[4] = {"FILTER", "SPACE", "DYNAMICS", "DIRT"};
            const char *theme = song_owner() ? kThemes[bank] : synth ? kSynthThemes[bank] : midi ? kMidiThemes[bank]
                              : melodic_here() && bank == 0 ? "FILTER" : kPisteThemes[bank];
            for (int i = 0; theme[i]; i++) title[n++] = theme[i];
            title[n] = 0;
        }
        canvas.rect(0, 18, 128, 10, 4);
        canvas.text(64 - 3 * text_length(title), 20, title, 15);
        // A group with nothing in it: why, in a line or two (simon: no arpeggio on the bass, say so).
        if (bank_target(bank, 0) < 0 && bank_target(bank, 1) < 0 && bank_target(bank, 2) < 0 && bank_target(bank, 3) < 0) {
            const char *one = "NOTHING HERE", *two = "FOR THIS TRACK";
            const int kind = groove_.kind(track_);
            const bool voice = is_voice(track_);
            if (song_owner() && bank == kBaseBank) one = "VALUE: FREE", two = "";
            else if (bank == kBaseBank || bank == kStepBank) one = "NOTHING TO SET", two = "";
            else if (song_owner()) one = "FREE SLOTS", two = "";
            else if (menu_midi() && bank == 1) {
                one = kind == kBass ? "NO ARP" : kind == kDrums ? "NO ARP ON" : "NO ARP ON";
                two = kind == kBass ? "ON THE BASS" : kind == kDrums ? "THE DRUMS" : "THE VOICES";
            } else if (menu_midi() && bank == 2) {
                one = "NO MIDI ECHO", two = kind == kDrums ? "ON THE DRUMS" : voice ? "ON THE VOICES" : "HERE";
            } else if (menu_midi() || menu_synth() || pencil_synth()) {
                one = "FREE GROUP", two = "NOTHING TO SET";
            }
            canvas.text(64 - 3 * text_length(one), 60, one, 15);
            if (two[0]) canvas.text(64 - 3 * text_length(two), 72, two, 15);
            if (track_ == kDrums && menu_midi() && bank == 1) canvas.text(64 - 3 * text_length("ROLL: HOLD A STEP"), 92, "ROLL: HOLD A STEP", 9);
            return;
        }
        // ARPEGE, OCTAVE ARP, VIT ARP (A B C): one frame round the three, an L.
        const bool arp3 = !song_owner() && arp_track() && bank_target(bank, 0) == 7 && bank_target(bank, 1) == 11
                          && bank_target(bank, 2) == kStripT + Groove::kArpSpeed;
        if (arp3) {
            canvas.rect(0, 30, 128, 1, 8), canvas.rect(127, 30, 1, 47, 8), canvas.rect(64, 76, 64, 1, 8);
            canvas.rect(63, 76, 1, 50, 8), canvas.rect(0, 125, 64, 1, 8), canvas.rect(0, 30, 1, 96, 8);
            canvas.rect(60, 42, 8, 1, 8), canvas.rect(15, 72, 1, 8, 8);           // links: A-B, A down to C
        }
        for (int row = 0; row < 2; row++) {                                   // a pair: one frame round both
            if (arp3 || !linked(bank_target(bank, 2 * row), bank_target(bank, 2 * row + 1))) continue;
            const int y = 30 + 49 * row;
            canvas.rect(0, y, 128, 1, 8), canvas.rect(0, y + 46, 128, 1, 8);
            canvas.rect(0, y, 1, 47, 8), canvas.rect(127, y, 1, 47, 8);
            canvas.rect(60, y + 12, 8, 1, 8);                                  // and a link between the knobs
        }
        for (int k = 0; k < 4; k++) {
            const int t = bank_target(bank, k), x0 = 64 * (k & 1), y0 = 30 + 49 * (k >> 1);
            const int cx = x0 + 15, cy = y0 + 14;
            const char letter[2] = {char('A' + k), 0};
            canvas.text(x0 + 28, y0 + 2, letter, 6);
            if (target_moving(t)) icon(canvas, x0 + 44, y0 + 2, small_icon("@auto"), 7, 15);   // it moves on its own (recorded steps)
            if (t < 0) { canvas.rect(cx - 3, cy, 6, 1, 4); continue; }
            const uint8_t ink = asleep(t) ? 6 : 15;
            // A drum pad held: what can't be set for one drum (the SON's, COMPRESSE...) says it's the whole kit's.
            int lo, hi;
            target_range(t, &lo, &hi);
            int v = target_value(t);
            v = v < lo ? lo : v > hi ? hi : v;
            const int at = hi > lo ? (v - lo) * 32 / (hi - lo) : 0;          // 0 to 32
            for (int i = 0; i < 48; i++)                                      // the ring: lit up to the value
                canvas.pixel(cx + kCx[i] * 3 / 4, cy + kCy[i] * 3 / 4, i * 32 <= at * 47 ? ink : 3);
            for (int j = 0; j <= 3; j++)                                      // the pointer, from the middle
                canvas.rect(cx + kDx[at] * j / 4, cy + kDy[at] * j / 4, 2, 2, ink);
            char n[16];
            target_text(n, t);
            if (text_length(n) > 6) n[6] = 0;
            canvas.text(x0 + 28, y0 + 11, n, ink);
            // The name: on one line if it fits (10 letters), else cut at a space onto two.
            const char *name = target_name(t);
            char line[2][11] = {};
            const int len = text_length(name);
            int cut = len;
            if (len > 10) { cut = 10; while (cut > 0 && name[cut] != ' ') cut--; if (cut == 0) cut = 10; }
            for (int i = 0; i < cut && i < 10; i++) line[0][i] = name[i];
            for (int i = 0, j = cut + (name[cut] == ' ' ? 1 : 0); name[j] && i < 10; i++, j++) line[1][i] = name[j];
            canvas.text(x0 + 3, y0 + 29, line[0], ink);
            if (line[1][0]) canvas.text(x0 + 3, y0 + 38, line[1], ink);
        }
    }
    // ---- F8's third page, INSTRU (TRK 1 to 4): a free track's engine (BASSE, PIANO, NAPPE: the arrows choose, OK
    // changes it, its settings as new, its notes kept); the drums: each pad's own sound from every kit's (a pad
    // touched: LEFT/RIGHT its kit, UP/DOWN its drum; TRK 1, the whole kit: LEFT/RIGHT the kit for all 8).
    // TRK 2-4: one list of every instrument of the three engines, basses first, then pianos, then pads.
    static constexpr int kEngines[3] = {kBass, kPiano, kPad};
    static constexpr int kAllInstruments = int(kBassModelCount) + int(kPianoModelCount) + int(kPadModelCount);
    // The 8 BITS of each engine come last, together, after all the others.
    static constexpr int chips_of(int kind) { return kind == kBass ? 3 : kind == kPiano ? 2 : 1; }
    static constexpr int kChipsAll = 3 + 2 + 1;
    static void instru_entry(int i, int *kind, int *instrument) {
        const bool chip = i >= kAllInstruments - kChipsAll;
        if (chip) i -= kAllInstruments - kChipsAll;
        for (int e = 0; e < 3; e++) {
            const int all = kInstrumentCount[kEngines[e]], n = chip ? chips_of(kEngines[e]) : all - chips_of(kEngines[e]);
            if (i < n) { *kind = kEngines[e]; *instrument = chip ? all - n + i : i; return; }
            i -= n;
        }
        *kind = kBass, *instrument = 0;
    }
    static int instru_of(int kind, int instrument) {
        int e = 0;
        while (e < 3 && kEngines[e] != kind) e++;
        if (e == 3) return 0;
        const int main = kInstrumentCount[kind] - chips_of(kind);
        int i = instrument >= main ? kAllInstruments - kChipsAll : 0;
        for (int k = 0; k < e; k++) i += instrument >= main ? chips_of(kEngines[k]) : kInstrumentCount[kEngines[k]] - chips_of(kEngines[k]);
        return i + (instrument >= main ? instrument - main : instrument);
    }
    static const char *instru_name(int i) {
        int k, n;
        instru_entry(i, &k, &n);
        return k == kBass ? kBassNames[n] : k == kPiano ? kPianoNames[n] : kPadNames[n];
    }
    int instru_index(int) const {
        if (melodic_slot(track_) < 0) return 0;
        return instru_of(groove_.kind(track_), groove_.instrument(track_));
    }
    int track_pages() const { return track_ == kDrums || melodic_slot(track_) >= 0 ? 3 : 2; }
    bool instru_key(int key) {
        const bool back = key == ENAGA_KEY_UP || key == ENAGA_KEY_LEFT, on = key == ENAGA_KEY_DOWN || key == ENAGA_KEY_RIGHT;
        if (track_ == kDrums) {                          // a list, as the instruments': UP/DOWN one by one, < > the kit
            if (!back && !on) {
                if (key == ENAGA_KEY_OK) { groove_.hit(kDrums, selected_[kDrums], 75); groove_.release(kDrums, selected_[kDrums]); }
                return key == ENAGA_KEY_OK;
            }
            const int d = on ? 1 : -1;
            if (!one_drum()) {                           // the whole kit: another kit for all 8
                choose((groove_.instrument(kDrums) + d + kKitCount) % kKitCount);
                return true;
            }
            const int row = selected_[kDrums], all = int(kKitCount) * int(kSoundCount);
            int order[int(kKitCount) * int(kSoundCount)];
            drum_order(row, order);
            int at = drum_place(row, order);
            if (key == ENAGA_KEY_LEFT || key == ENAGA_KEY_RIGHT) {   // the next family's first
                const int f = family_of(order[at]);
                do at = (at + d + all) % all; while (family_of(order[at]) == f);
                if (d < 0) while (family_of(order[(at + all - 1) % all]) == family_of(order[at])) at = (at + all - 1) % all;
            } else {
                at = (at + d + all) % all;
            }
            const int i = order[at];
            groove_.set_drum(row, i / kSoundCount, i % kSoundCount);
            groove_.hit(kDrums, row, 75);               // hear it
            groove_.release(kDrums, row);
            return true;
        }
        if (key == ENAGA_KEY_UP || key == ENAGA_KEY_DOWN) {   // one by one
            instru_cursor_ = (instru_cursor_ + (on ? 1 : kAllInstruments - 1)) % kAllInstruments;
            return true;
        }
        if (key == ENAGA_KEY_LEFT || key == ENAGA_KEY_RIGHT) {   // the next family's first (basses, pianos, pads)
            int k, n;
            instru_entry(instru_cursor_, &k, &n);
            const int e = k == kBass ? 0 : k == kPiano ? 1 : 2;
            instru_cursor_ = instru_of(kEngines[(e + (on ? 1 : 2)) % 3], 0);
            return true;
        }
        if (key == ENAGA_KEY_OK) {
            int k, n;
            instru_entry(instru_cursor_, &k, &n);
            if (k != groove_.kind(track_)) {             // another engine: its settings as new, the notes kept
                groove_.set_kind(track_, k);
                for (int r = 0; r < kRows; r++)
                    for (int p = 0; p < kParamCount; p++) last_turned_[track_][r][p] = groove_.param(track_, r, p);
            } else if (n != groove_.instrument(track_)) {
                groove_.reset_instrument(track_);        // another of the same engine: its SYNTHESE as made too (simon)
            }
            if (n >= kInstrumentCount[k] - chips_of(k))  // 8 BITS: dry, no echo nor reverb to start with (simon)
                for (int r = 0; r < kRows; r++) groove_.set_param(track_, r, kEcho, 0), groove_.set_param(track_, r, kReverb, 0);
            choose(n);                                   // and hear it
            return true;
        }
        return key >= ENAGA_KEY_PUSH_A && key <= ENAGA_KEY_PUSH_D;
    }
    // A drum pad's list: every kit's sounds, its own family first (as its row in BATTERIE), then the next ones.
    static int family_of(int i) { return kDrumFamily[i / kSoundCount][i % kSoundCount]; }
    static void drum_order(int row, int *order) {
        int n = 0;
        const int own = kDrumFamily[0][row < 0 ? 0 : row % kRows];
        for (int f = 0; f < kDrumFamilies; f++)
            for (int i = 0; i < int(kKitCount) * int(kSoundCount); i++)
                if (family_of(i) == (own + f) % kDrumFamilies) order[n++] = i;
    }
    int drum_place(int row, const int *order) const {
        const int now = groove_.drum_kit(row) * kSoundCount + groove_.drum_sound(row);
        for (int k = 0; k < int(kKitCount) * int(kSoundCount); k++) if (order[k] == now) return k;
        return 0;
    }
    void draw_instru(enaga::Canvas &canvas) {
        if (track_ == kDrums) {                          // a list, as the instruments': kits, or every kit's drums
            const bool whole = !one_drum();
            const int row = selected_[kDrums], all = whole ? int(kKitCount) : int(kKitCount) * int(kSoundCount);
            int order[int(kKitCount) * int(kSoundCount)];
            drum_order(row, order);
            const int cursor = whole ? groove_.instrument(kDrums) : drum_place(row, order);
            const int first = all <= 8 ? 0 : cursor < 4 ? 0 : cursor > all - 5 ? all - 8 : cursor - 3;
            for (int line = 0; line < 8 && first + line < all; line++) {
                const int i = first + line, y = 32 + line * 10;
                const bool at = i == cursor;
                if (at) canvas.rect(0, y - 2, 128, 11, 15);
                icon(canvas, 2, y - 2, track_icon(kDrums), kIconSize, at ? 0 : 7);
                if (whole) {
                    named(canvas, 16, y, kKitNames[i], at ? 0 : 9);
                } else {
                    const int o = order[i];
                    canvas.text(16, y, kKitNames[o / kSoundCount], at ? 0 : 6);
                    canvas.text(70, y, kDrumNames[o / kSoundCount][o % kSoundCount], at ? 0 : 11);
                }
            }
            char hint[22] = {};
            if (!whole) {                                  // the family shown: < > the next one
                const char *f = kFamilyNames[family_of(order[cursor])];
                int n = 0;
                for (; f[n] && n < 17; n++) hint[n] = f[n];
                hint[n++] = ' ', hint[n++] = '<', hint[n++] = '>';
            }
            if (now_ < show_until_) canvas.text(2, 117, shown_, 15);
            else canvas.text(2, 117, whole ? "TAP A PAD: SOUND" : hint, 7);
            return;
        }
        // The list, 8 lines seen, scrolled to keep the cursor in sight.
        const int now = instru_index(0), first = instru_cursor_ < 4 ? 0 :
            instru_cursor_ > kAllInstruments - 5 ? kAllInstruments - 8 : instru_cursor_ - 3;
        for (int line = 0; line < 8; line++) {
            const int i = first + line, y = 32 + line * 10;
            int k, n;
            instru_entry(i, &k, &n);
            const bool at = i == instru_cursor_;
            if (at) canvas.rect(0, y - 2, 128, 11, 15);
            icon(canvas, 2, y - 2, track_icon(k), kIconSize, at ? 0 : (i == now ? 15 : 7));
            named(canvas, 16, y, instru_name(i), at ? 0 : (i == now ? 15 : 9));
            if (i == now) canvas.text(104, y, "NOW", at ? 0 : 11);
        }
        if (now_ < show_until_) canvas.text(2, 117, shown_, 15);
        else canvas.text(2, 117, "OK PICKS <> FAMILY", 7);
    }
    // ---- F8 on a voice: its sound. SPLIT: the chosen piece's 4 (A-D) and the whole recording with its 8 cuts (< >
    // moves the chosen one's); KEY: the chosen note's 4 and its sound; LOOPER: the 8 loops, one a line. UP/DOWN:
    // the pad (a pad touched too); OK: record (LOOPER: hear it). A-D turn the chosen pad's own (VOLUME DEBUT FIN
    // HAUTEUR), as a voice pad held on the base screen.
    bool voice_page_key(int key) {
        const int row = selected_[track_];
        if (key == ENAGA_KEY_UP || key == ENAGA_KEY_DOWN || (track_ != kVoice && (key == ENAGA_KEY_LEFT || key == ENAGA_KEY_RIGHT))) {
            const bool on = key == ENAGA_KEY_DOWN || key == ENAGA_KEY_RIGHT;
            if (drum_one_ >= 0) selected_[track_] = (row + (on ? 1 : kRows - 1)) % kRows;
            drum_one_ = selected_[track_];           // (all the pads: the chosen one first)
            if (!enaga::clock::running()) audition(track_, selected_[track_]);
            return true;
        }
        if (key == ENAGA_KEY_LEFT || key == ENAGA_KEY_RIGHT) {   // SPLIT: the chosen piece's cut, earlier or later
            const uint32_t n = groove_.voice_length(0);
            if (n <= 1) { show_text("EMPTY: OK RECORDS"); return true; }
            int cut = groove_.split_cut(row);
            if (cut == 0) cut = 1 + int(uint64_t(groove_.slice_start(row, 0)) * 254u / n);
            groove_.set_split_cut(row, cut + (key == ENAGA_KEY_RIGHT ? 1 : -1));
            wave_key_[0] = 0xffffffffu;
            show_value("SLICE", row + 1, false);
            if (!enaga::clock::running()) audition(track_, row);
            return true;
        }
        if (key == ENAGA_KEY_OK) {
            if (track_ == kVoice3) audition(track_, row);
            else record_voice();
            return true;
        }
        if (key >= ENAGA_KEY_PUSH_A && key <= ENAGA_KEY_PUSH_D) { loop_push(key - ENAGA_KEY_PUSH_A); return true; }
        return key == ENAGA_KEY_SELECT_LEFT || key == ENAGA_KEY_SELECT_RIGHT;
    }
    void draw_voice_page(enaga::Canvas &canvas) {
        const int row = selected_[track_];
        if (track_ == kVoice3 && drum_one_ < 0 && pad_held_row() < 0) {   // TOUS: the 8 loops, each its shape and length
            for (int r = 0; r < kRows; r++) {
                const int y = 30 + r * 10;
                const bool at = r == row;
                if (at) canvas.rect(0, y - 1, 128, 10, 4);
                const char number[2] = {char('1' + r), 0};
                canvas.text(2, y, number, at ? 15 : 9);
                const float *data = groove_.loop_frames(r);
                const uint32_t n = groove_.loop_length(r);
                if (n <= 1) { canvas.text(14, y, "EMPTY", 5); continue; }
                for (int c = 0; c < 80; c++) {
                    const uint32_t f = uint32_t(uint64_t(n) * c / 80), e = uint32_t(uint64_t(n) * (c + 1) / 80);
                    const uint32_t by = (e - f) / 16 > 0 ? (e - f) / 16 : 1;
                    float peak = 0.0f;
                    for (uint32_t i = f; i < e; i += by) peak = data[i] > peak ? data[i] : -data[i] > peak ? -data[i] : peak;
                    int bar = int(peak * 8.0f / 0.9f);
                    bar = bar < 1 ? 1 : bar > 8 ? 8 : bar;
                    canvas.rect(12 + c, y + (8 - bar) / 2, 1, bar, at ? 15 : 8);
                }
                char secs[8];
                const uint32_t tenths = n * 10u / uint32_t(ENAGA_SAMPLE_RATE);
                secs[0] = char('0' + (tenths / 10) % 10), secs[1] = '.', secs[2] = char('0' + tenths % 10), secs[3] = 'S', secs[4] = 0;
                canvas.text(128 - 6 * 4, y, secs, at ? 15 : 9);
            }
            if (now_ < show_until_) canvas.text(2, 117, shown_, 15);
            else canvas.text(2, 117, "A-D: SET  OK: LISTEN", 7);
            return;
        }
        draw_loop(canvas, row, 30);
        if (track_ == kVoice && groove_.voice_length(0) > 1) {   // SPLIT: its 8 cuts, small marks over the sound
            const uint32_t n = groove_.voice_length(0);
            for (int r = 0; r < kRows; r++)
                canvas.rect(2 + int(uint64_t(groove_.slice_start(r, 0)) * 124 / n), 30 + 44 + 8, 1, 2, r == row ? 15 : 7);
        }
        if (now_ < show_until_) canvas.text(2, 118, shown_, 15);
        else canvas.text(2, 118, track_ == kVoice ? "<> SLICE  OK: REC" : track_ == kVoice3 ? "TRK: ALL  OK: LISTEN" : "UP/DN NOTE  OK: REC", 7);
    }
    void draw_track(enaga::Canvas &canvas) {
        canvas.rect(0, 18, 128, 110, 0);
        // The pencil: INSTRU (the effects and SON are on A-D's groups); the voices: their sound.
        track_page_ = track_pages() == 3 ? 2 : 3;
        canvas.rect(0, 18, 128, 10, 15);
        const char *head = track_page_ == 2 ? "INSTR" : track_ == kVoice3 ? "THE 8 LOOPS" : "SOUND";
        canvas.text(64 - 3 * text_length(head), 20, head, 0);
        if (track_page_ == 2) draw_instru(canvas);
        else draw_voice_page(canvas);
    }

    // What a voice's pad plays, before its own DEBUT, FIN: SPLIT its slice, KEY the sound from SON DEBUT, LOOPER its
    // loop. False: nothing recorded.
    // A voice's whole sound (LOOPER: that pad's loop; SPLIT, KEY: the recording).
    bool pad_sound(int track, int row, const float **data, uint32_t *n) {
        if (track == kVoice3) {
            *data = groove_.loop_frames(row);
            *n = groove_.loop_length(row);
        } else {
            const int v = voice_slot(track);
            *data = groove_.voice_frames(v);
            *n = groove_.voice_length(v);
        }
        return *n > 1;
    }
    // What a pad plays of it, as the engine works it out: KEY, LOOPER DEBUT to FIN (-127 to 127: the whole);
    // SPLIT its piece, DEBUT and FIN moving its ends (by up to half the recording), DUREE how much of it.
    void pad_span(int track, int row, int step, uint32_t n, uint32_t *from, uint32_t *to) {
        const float whole = float(n - 1), unit = whole / float(2 * kFineMax);
        int a = groove_.value_at(track, row, kStart, step), b = groove_.value_at(track, row, kEnd, step);
        float f, e;
        if (track == kVoice) {
            f = float(groove_.slice_start(row, 0)) + float(a) * unit;
            e = (row + 1 < kRows ? float(groove_.slice_start(row + 1, 0)) : whole) + float(b) * unit;
            f = f < 0.0f ? 0.0f : f > whole ? whole : f;
            e = e > whole ? whole : e < f ? f : e;
            float keep = groove_.length_units(track, row, step) * 0.0625f;
            keep = keep > 1.0f ? 1.0f : keep < 0.0f ? 0.0f : keep;
            e = f + (e - f) * keep;
        } else {
            if (b < a) { const int c = a; a = b; b = c; }
            f = float(a + kFineMax) * unit;
            e = float(b + kFineMax) * unit;
        }
        *from = uint32_t(f);
        *to = uint32_t(e);
    }
    // A voice's HAUTEUR (-64 to 64: one semitone either way, a correction) in semitones, to the hundredth: "+0.50", "-1.00".
    static void quarters(char *out, int v) {
        int k = 0;
        if (v < 0) out[k++] = '-', v = -v;
        else if (v > 0) out[k++] = '+';
        const int cents = (v * 100 + 32) / 64;
        out[k++] = char('0' + cents / 100);
        out[k++] = '.';
        out[k++] = char('0' + cents / 10 % 10);
        out[k++] = char('0' + cents % 10);
        out[k] = 0;
    }
    // A DEBUT or FIN in seconds (SPLIT: how far it moves the cut, + or -), e.g. "1.25S".
    void seconds(char *out, int track, int row, int v, uint32_t n) {
        const bool moves = track == kVoice;
        const int64_t frames = moves ? int64_t(v) * int64_t(n) / (2 * kFineMax) : int64_t(v + kFineMax) * int64_t(n) / (2 * kFineMax);
        int64_t hundredths = frames * 100 / ENAGA_SAMPLE_RATE;
        int k = 0;
        if (hundredths < 0) out[k++] = '-', hundredths = -hundredths;
        else if (moves && hundredths > 0) out[k++] = '+';
        char digits[8];
        int d = 0;
        int64_t whole = hundredths / 100;
        do { digits[d++] = char('0' + whole % 10); whole /= 10; } while (whole > 0 && d < 4);
        while (d > 0) out[k++] = digits[--d];
        out[k++] = '.';
        out[k++] = char('0' + (hundredths / 10) % 10);
        out[k++] = char('0' + hundredths % 10);
        out[k++] = 'S';
        out[k] = 0;
        (void)row;
    }
    // A voice's pad, as a pad held (and the voice's F8 page) shows it: its 4 own settings (the step's while REC
    // plays), then its whole sound drawn, a bar where it starts and what it plays lit, and its name.
    void draw_loop(enaga::Canvas &canvas, int row, int top) {
        const int track = track_;
        static const char *const kKnob[4] = {"A", "B", "C", "D"};
        const int step = recording_ && enaga::clock::running() ? groove_.playhead(track, row) : -1;
        const float *data = nullptr;
        uint32_t n = 0;
        const bool sound = pad_sound(track, row, &data, &n);
        for (int k = 0; k < 4; k++) {
            const int y = top + 1 + k * 10, p = kLoopKnob[k], v = groove_.value_at(track, row, p, step);
            canvas.rect(0, y - 1, 9, 9, 15);
            canvas.text(2, y, kKnob[k], 0);
            named(canvas, 11, y, kLoopKnobName[k], 15);
            char text[16];
            if ((k == 1 || k == 2) && sound) seconds(text, track, row, v, n);
            else if (k == 3) quarters(text, v);
            else label(text, "", v, false);
            if (k == 0) {
                canvas.rect(62, y + 2, 26, 3, 3);
                canvas.rect(62, y + 2, v * 26 / kDrumGainMax, 3, 15);
            } else if (k < 3) {
                canvas.rect(62, y + 2, 26, 3, 3);
                canvas.rect(62 + (v + kFineMax) * 25 / (2 * kFineMax), y + 1, 1, 5, 15);
            }
            canvas.text(128 - 6 * text_length(text), y, text, 15);
        }
        const int y = top + 44;
        char name[16];
        if (all_pads()) label(name, "ALL", 8, false), name[3] = 0;
        else if (track == kVoice3) label(name, "LOOP", row + 1, false);
        else if (track == kVoice) label(name, "PART", row + 1, false);
        else label(name, "NOTE", row + 1, false);
        canvas.text(2, y, name, 15);
        if (!sound) {
            canvas.text(2, y + 12, "EMPTY: PAD+REC", 15);
            canvas.text(2, y + 22, "THEN SPEAK", 11);
            return;
        }
        if (wave_key_[0] != uint32_t(track * 8 + row) || wave_key_[1] != n) {
            wave_key_[0] = uint32_t(track * 8 + row);
            wave_key_[1] = n;
            for (int c = 0; c < 124; c++) {
                const uint32_t f = uint32_t(uint64_t(n) * c / 124), e = uint32_t(uint64_t(n) * (c + 1) / 124);
                const uint32_t by = (e - f) / 32 > 0 ? (e - f) / 32 : 1;
                float peak = 0.0f;
                for (uint32_t i = f; i < e; i += by) peak = data[i] > peak ? data[i] : -data[i] > peak ? -data[i] : peak;
                pad_wave_[c] = int16_t(peak * 1000.0f);
            }
        }
        uint32_t from = 0, to = 0;
        pad_span(track, row, step, n, &from, &to);
        const int a = int(uint64_t(from) * 124 / n), b = int(uint64_t(to) * 124 / n);
        constexpr int h = 22;
        for (int c = 0; c < 124; c++) {
            int bar = pad_wave_[c] * h / 900;
            bar = bar < 1 ? 1 : bar > h ? h : bar;
            const bool lit = c >= a && c <= b;
            if (lit) canvas.rect(2 + c, y + 10, 1, h, 3);              // what it plays: lit behind
            canvas.rect(2 + c, y + 10 + (h - bar) / 2, 1, bar, lit ? 15 : 5);
        }
        canvas.rect(2 + (a > 123 ? 123 : a), y + 8, 1, h + 4, 15);    // where it starts: a bar
        if (groove_.param(track, row, kReverse)) canvas.text(104, y, "<<", 15);
    }


    // ---- F8: the song's recorded sounds: the 8 drums' and the 3 voices'. The arrows choose, OK plays, CLR twice
    // deletes (a drum gets its own sound back; a voice is empty).
    static constexpr int kSoundCountAll = kRows + kVoiceTracks;
    void sounds_key(int key) {
        switch (key) {
        case ENAGA_KEY_UP: case ENAGA_KEY_LEFT: sound_cursor_ = (sound_cursor_ + kSoundCountAll - 1) % kSoundCountAll; break;
        case ENAGA_KEY_DOWN: case ENAGA_KEY_RIGHT: sound_cursor_ = (sound_cursor_ + 1) % kSoundCountAll; break;
        case ENAGA_KEY_OK:
            if (sound_cursor_ < kRows) groove_.hit(kDrums, sound_cursor_, 80);
            else if (sound_cursor_ - kRows < 2) audition(kVoiceTrack[sound_cursor_ - kRows], 5);
            else {                                     // the LOOPER: its first loop, on or off
                for (int r = 0; r < kRows; r++)
                    if (groove_.loop_length(r) > 1) { groove_.hit(kVoice3, r, 80); break; }
            }
            break;
        case ENAGA_KEY_CLR: list_clr(); break;   // held: deleted (watch_list_clr)
        default: break;
        }
    }
    void delete_sound(int which) {
        if (which < kRows) {
            groove_.set_sample_length(which, 0);
            forget_sound(which);
            show_text("FACTORY SOUND");
        } else {
            const int v = which - kRows;
            if (v == 2) {                              // the LOOPER: its 8 loops
                for (int r = 0; r < kRows; r++) erase_loop(r);
                show_text("NO LOOPS");
                return;
            }
            groove_.set_voice_length(0, v);
            forget_wav(kVoiceFile[v]);
            show_text("VOICE EMPTY");
        }
    }
    void draw_sounds(enaga::Canvas &canvas) {
        canvas.rect(0, 18, 128, 110, 0);
        static const char *const kVoices[kVoiceTracks] = {"SPLIT", "KEY", "LOOPER"};
        for (int i = 0; i < kSoundCountAll; i++) {
            const int y = 20 + i * 8;
            const bool here = i == sound_cursor_;
            if (here) canvas.rect(0, y - 1, 128, 9, 5);
            const bool mine = i < kRows ? groove_.sample_length(i) > 0
                            : i - kRows == 2 ? groove_.any_loop() : groove_.voice_length(i - kRows) > 0;
            icon(canvas, 2, y, small_icon(i < kRows ? "@drum" : "@mic"), 7, here ? 15 : 11);
            canvas.text(11, y, i < kRows ? drum_name(i) : kVoices[i - kRows], here ? 15 : 11);
            const char *state = i < kRows ? (mine ? "MY SND" : "FACTORY") : (mine ? "RECORDED" : "EMPTY");
            canvas.text(126 - 6 * text_length(state), y, state, mine ? 15 : 6);
        }
        if (now_ < show_until_) canvas.text(2, 113, shown_, 15);
        else canvas.text(2, 113, "OK: LISTEN  CLR HELD", 7);
    }

    // ---- undo and redo ----
    void forget_history() {
        if (!history_) return;
        look_part_ = -1;
        history_first_ = 0;
        groove_.save_to(history_[0], tempo_);
        history_count_ = 1;
        history_at_ = 0;
    }
    // Every quarter second: if the music changed (not while a recording goes on: that is kept as one change), the
    // new state goes on the list, the oldest dropped past kUndo; anything undone before is gone.
    // Only after something was touched (a pad, a key, a knob, the transport), once the hands rest (0.15 s, or 1.5 s
    // into a run of touches), and once more a second later (a key held does its thing late): the check reads and
    // compares three songs' worth of memory, which empties the processor's cache under the audio. Every quarter
    // second, as it was, cost the sound a peak each time with nothing to find.
    void touched() {
        if (history_due_ == 0) history_due_since_ = now_;
        history_due_ = 2;
        history_touched_ = now_;
    }
    void check_history(bool at_once = false) {
        if (!history_) return;
        if (at_once) {                         // (undo: now, whole)
            look_part_ = -1;
            begin_look();
            while (look_part_ >= 0) look_some();
            return;
        }
        if (look_part_ >= 0) {                 // a look under way: its next piece, a few ms after the last
            if (now_ - look_ms_ >= kSweepMs) look_some();
            return;
        }
        if (history_due_ == 0 || now_ - history_checked_ < 250) return;
        if (history_due_ == 2 && now_ - history_touched_ < 150 && now_ - history_due_since_ < 1500) return;
        if (history_due_ == 1 && now_ - history_touched_ < 1150) return;
        history_checked_ = now_;
        if (recording_ && enaga::clock::running()) return;   // (still due: looked at again once the recording ends)
        history_due_--;
        history_due_since_ = now_;
        begin_look();
        look_some();
    }
    // The look in pieces, a few ms apart: all but the movements, then each track's movements (7.7 KB each), each
    // compared with the last state on the list. Whole, it read and compared 180 KB at once: the processor's cache
    // emptied under the audio, a peak a little after each touch. Written straight into the list's next place (no
    // copy), unless there is something to redo there (then into now_song_, copied if it differs).
    void begin_look() {
        look_into_ = history_count_ > history_at_ + 1 ? &now_song_ : &history_[slot_of(history_at_ + 1)];
        look_part_ = 0;
        look_differs_ = false;
    }
    void look_some() {
        Song &into = *look_into_;
        const Song &last = history_[slot_of(history_at_)];
        look_ms_ = now_;
        if (look_part_ == 0) {
            groove_.save_head(into, tempo_);
            constexpr uint32_t from = __builtin_offsetof(Song, movements), to = from + sizeof(Song::movements);
            const uint8_t *a = reinterpret_cast<const uint8_t *>(&into), *b = reinterpret_cast<const uint8_t *>(&last);
            look_differs_ = !same_bytes(a, b, from) || !same_bytes(a + to, b + to, sizeof(Song) - to);
        } else {
            const int t = look_part_ - 1;
            groove_.save_movements(into, t);
            if (!look_differs_) look_differs_ = !same_bytes(into.movements[t], last.movements[t], sizeof into.movements[t]);
        }
        if (++look_part_ <= kTrackCount) return;
        look_part_ = -1;
        if (!look_differs_) return;
        // A change: on the list (full: the oldest goes, a ring with one place kept free for the next look).
        if (history_at_ + 1 >= kUndo - 1) history_first_ = (history_first_ + 1) % kUndo;
        else history_at_++;
        if (look_into_ == &now_song_) copy_bytes(&history_[slot_of(history_at_)], &now_song_, sizeof now_song_);
        history_count_ = history_at_ + 1;
        changes_++;
    }
    int slot_of(int at) const { return (history_first_ + at) % kUndo; }
    void undo(int by) {
        if (!history_) return;
        check_history(true);                   // what was just done is on the list first
        const int to = history_at_ + by;
        if (to < 0 || to >= history_count_) { show_text(by < 0 ? "NOTHING TO UNDO" : "NOTHING TO REDO"); return; }
        history_at_ = to;
        changes_++;                            // (the song kept on the card follows)
        int tempo = tempo_;
        groove_.load_from(history_[slot_of(to)], &tempo);
        set_tempo(tempo);
        for (int t = 0; t < kTrackCount; t++)
            for (int r = 0; r < kRows; r++)
                for (int p = 0; p < kParamCount; p++) last_turned_[t][r][p] = groove_.param(t, r, p);
        show_text(by < 0 ? "UNDONE" : "REDONE");
    }

    // The songs' screen keys: the arrows move, OK opens, CLR twice deletes the song the arrows are on.
    void songs_key(int key) {
        if (key == ENAGA_KEY_SELECT_LEFT || key == ENAGA_KEY_SELECT_RIGHT) {   // the 2 keys under the screen: page 1 songs, page 2 banks and recordings
            songs_page_ = 1 - songs_page_;
            renaming_ = -1;
            stop_preview();
            live_pick_ = false;
            if (songs_page_ == 1) scan_lives();
            return;
        }
        if (songs_page_ == 1) {                            // the recordings (up, down); the banks: the arrows on page 1
            if (rename_key(key)) return;
            if (key == ENAGA_KEY_PUSH_VALUE) { start_rename(); return; }
            if (key == ENAGA_KEY_UP || key == ENAGA_KEY_DOWN) {
                if (live_count_ > 0) live_cursor_ = (live_cursor_ + live_count_ + (key == ENAGA_KEY_UP ? -1 : 1)) % live_count_;
                stop_preview();
                live_start_ = 0;
            } else if (key == ENAGA_KEY_OK) {             // hear it (again: stop)
                if (preview_on_) stop_preview(); else start_preview();
            } else if (key == ENAGA_KEY_CLR) {
                list_clr();
            }
            return;
        }
        if (key >= ENAGA_KEY_STEP1 && key < ENAGA_KEY_STEP1 + kBankSlots) { choose_slot(song_cursor_ / kBankSlots * kBankSlots + key - ENAGA_KEY_STEP1); return; }
        switch (key) {
        case ENAGA_KEY_LEFT: song_cursor_ = (song_cursor_ + kSlots - 1) % kSlots; break;
        case ENAGA_KEY_RIGHT: song_cursor_ = (song_cursor_ + 1) % kSlots; break;
        case ENAGA_KEY_UP: song_cursor_ = (song_cursor_ + kSlots - 8) % kSlots; break;
        case ENAGA_KEY_DOWN: song_cursor_ = (song_cursor_ + 8) % kSlots; break;
        case ENAGA_KEY_OK:
            if (func_) ask_copy(song_cursor_);  // FUNC + OK: this song copied there
            else choose_slot(song_cursor_);
            break;
        case ENAGA_KEY_CLR: list_clr(); break;
        default: break;
        }
    }
    // FUNC + OK on another song: this one copied there, with its sounds; onto a song already there, a second time
    // to be sure. The files go one per update (each one quick), the screen showing how far.
    void ask_copy(int to) {
        if (to == slot() || copy_left_ > 0) return;
        if (has_song_[to] && !(copy_asked_ == to + 1 && now_ - copy_asked_at_ < 2000)) {
            copy_asked_ = to + 1;
            copy_asked_at_ = now_;
            show_text("AGAIN: REPLACE");
            return;
        }
        copy_asked_ = 0;
        keep_song();
        copy_to_ = to;
        copy_left_ = kCopyFiles;
    }
    static const char *copy_file(int i) {
        if (i == 0) return kSongFile;
        if (i <= 3) return kVoiceFile[i - 1];
        if (i <= 3 + kRows) return kLoopFile[i - 4];
        if (i == kCopyFiles - 1) return kSynthFile;
        if (i == kCopyFiles - 6) return kNudgeFile;
        if (i == kCopyFiles - 4) return kStripFile;
        if (i == kCopyFiles - 5) return kChansonFile;
        if (i == kCopyFiles - 2) return kDrumFile;
        if (i == kCopyFiles - 3) return kBlocksFile;
        return sound_file_name(i - 4 - kRows);
    }
    void copy_some() {
        if (copy_left_ <= 0) return;
        const int i = kCopyFiles - copy_left_;
        copy_slot_file(slot(), copy_to_, copy_file(i), file_, sound_file_bytes() + 1);
        if (--copy_left_ == 0) {
            has_song_[copy_to_] = true;
            show_value("COPY TO", copy_to_ + 1, false);
        } else {
            show_value("COPY", i + 1, false);
        }
    }
    // ---- the WAV export (REC on the songs' screen): the song played from its start, what comes out recorded onto the
    // card (stereo, 16-bit, 48 kHz) until STOP, 10 minutes at most. The audio writes into a stream; the file is
    // closed, with its header, in update.
    static constexpr uint32_t kExportRing = 1u << 18, kExportMaxBytes = 10u * 60u * 48000u * 4u;
    void export_wav() {
        if (export_state_ != 0) return;
        if (!export_ring_) export_ring_ = new uint8_t[kExportRing];
        char path[ENAGA_FILE_PATH_MAX + 1];
        if (!export_ring_ || !export_path(slot(), path, sizeof path, export_name_, sizeof export_name_)) {
            show_text("NO ROOM");
            return;
        }
        if (export_.create(path, 44, export_ring_, kExportRing) < 0) {
            show_text("NO CARD");
            return;
        }
        keep_song();
        enaga::clock::stop();
        recording_ = false;
        groove_.reset_playhead();
        export_bytes_ = 0;
        export_dropped_ = 0;
        export_max_ = kExportMaxBytes;
        live_export_ = false;
        export_state_ = 1;
        mode_ = kPlaying;
        enaga::clock::start();
    }
    void stop_export() { if (export_state_ == 1) export_state_ = 2; }
    void watch_export() {
        if (export_state_ == 1 && (export_bytes_ >= export_max_ || export_.status().state < 0)) export_state_ = 2;
        if (export_state_ != 3) return;
        uint8_t head[44];
        enaga::wav::Format format;
        format.channels = 2;
        format.bits = 16;
        enaga::wav::header(head, format, export_bytes_);
        const bool ok = export_.close(head, sizeof head) >= 0 && export_bytes_ > 0;
        export_state_ = 0;
        export_done_until_ = now_ + 8000;
        export_ok_ = ok;
        if (live_export_) scan_lives();                  // a new recording for F4's list
        if (chanson_rec_) {                               // the LOOPER's song: this recording
            chanson_rec_ = false;
            int cut = 0;
            for (int i = 0; export_name_[i]; i++) if (export_name_[i] == '/') cut = i + 1;
            if (ok) { set_chanson(export_name_ + cut); show_text("SONG KEPT"); }
        }
    }
    void draw_export(enaga::Canvas &canvas) {
        if (live_armed_ && export_state_ == 0) {          // REC armed (FUNC + REC): PLAY records what comes out
            canvas.rect(0, 100, 128, 28, 0);
            canvas.rect(0, 100, 128, 1, 15);
            if ((now_ / 400) % 2) canvas.rect(2, 104, 7, 7, 15);
            canvas.text(12, 104, "RECORDING READY", 15);
            canvas.text(2, 115, "PLAY:GO FUNC+REC:NO", 11);
            return;
        }
        if (export_state_ == 0 && now_ >= export_done_until_) return;
        canvas.rect(0, 100, 128, 28, 0);
        canvas.rect(0, 100, 128, 1, 15);
        if (export_state_ != 0) {
            if ((now_ / 400) % 2) canvas.rect(2, 104, 7, 7, 15);
            char t[16];
            const uint32_t sec = export_bytes_ / (48000u * 4u);
            label(t, live_export_ ? "RECORDED" : "EXPORT WAV", int(sec), false);
            canvas.text(12, 104, t, 15);
            canvas.text(2, 115, "STOP TO FINISH", 11);
        } else {
            if (!export_ok_) {
                canvas.text(2, 104, live_export_ ? "RECORDING FAILED" : "EXPORT FAILED", 15);
                canvas.text(2, 115, "CARD FULL ?", 11);
                return;
            }
            int cut = 0;                                 // EASYDAW/EXPORT/ then M01_01.WAV
            for (int i = 0; export_name_[i]; i++)
                if (export_name_[i] == '/') cut = i + 1;
            char where[40];
            int n = 0;
            for (; n < cut && n < 39; n++) where[n] = export_name_[n];
            where[n] = 0;
            canvas.text(2, 103, "SAVED: ENAGA/DATA/", 15);
            canvas.text(2, 111, where, 15);
            canvas.text(2, 119, export_name_ + cut, 15);
        }
    }

    // ---- Live recordings (resampling): FUNC + REC arms (REC blinks), PLAY then records what comes out (stereo, 16-bit,
    // 48 kHz) into LIVE/R001.WAV... until STOP, 3 minutes at most. F4's second page lists them: OK hears one from
    // the start (A: where from), a TRK 5-7 pad loads 6 s of it from there into that voice (TRK7: then a lower pad).
    static constexpr uint32_t kLiveMaxBytes = 3u * 60u * 48000u * 4u, kLiveWindow = kVoiceMaxFrames, kLiveNames = 24;
    void arm_live() {
        if (export_state_ != 0) return;
        live_armed_ = !live_armed_;
        show_text(live_armed_ ? "PLAY: RECORDS" : "NO RECORDING");
    }
    // ---- The LOOPER's pad 8: CHANSON, a whole song (up to 3 min) recorded from the microphone onto the card (a
    // recording of the LIVE list, as F4 shows them) and played from there, start to end, when its step comes.
    static constexpr int kChansonRow = 7;
    void begin_chanson() {
        if (export_state_ != 0) { show_text("ALREADY ON"); return; }
        if (!export_ring_) export_ring_ = new uint8_t[kExportRing];
        char path[ENAGA_FILE_PATH_MAX + 1];
        if (!export_ring_ || !live_new(path, sizeof path, export_name_, sizeof export_name_)) { show_text("NO ROOM"); return; }
        if (export_.create(path, 44, export_ring_, kExportRing) < 0) { show_text("NO CARD"); return; }
        open_mic();
        stop_preview();
        export_bytes_ = 0;
        export_dropped_ = 0;
        export_max_ = kLiveMaxBytes;
        live_export_ = true;
        chanson_rec_ = true;
        export_state_ = 1;
        show_text("SONG: REC = END");
    }
    void set_chanson(const char *name) {
        int i = 0;
        for (; name[i] && i < int(sizeof chanson_) - 1; i++) chanson_[i] = name[i];
        chanson_[i] = 0;
        save_bytes(kChansonFile, chanson_, sizeof chanson_);
        open_chanson();
    }
    void open_chanson() {
        chanson_on_ = false;
        chanson_player_.close();
        chanson_ready_ = false;
        if (!chanson_[0]) return;
        if (!chanson_ring_) chanson_ring_ = new uint8_t[1u << 18];
        if (!chanson_ring_) return;
        char path[ENAGA_FILE_PATH_MAX + 1];
        live_file(chanson_, path, sizeof path);
        chanson_ready_ = chanson_player_.open(path, chanson_ring_, 1u << 18) >= 0;
        chanson_fired_ = groove_.fired(kVoice3, kChansonRow);
    }
    void watch_chanson() {                           // (main context) ended or stopped: back to its start, ready
        if (!chanson_ready_) return;
        const int32_t st = chanson_player_.state();
        if (st < 0) { chanson_ready_ = false; chanson_on_ = false; return; }
        if ((chanson_on_ && st == enaga::wav::StreamPlayer::ended) || chanson_rewind_) {
            chanson_on_ = false;
            chanson_rewind_ = false;
            chanson_player_.seek(0);
        }
    }
    void begin_live() {
        live_armed_ = false;
        if (!export_ring_) export_ring_ = new uint8_t[kExportRing];
        char path[ENAGA_FILE_PATH_MAX + 1];
        if (!export_ring_ || !live_new(path, sizeof path, export_name_, sizeof export_name_)) { show_text("NO ROOM"); return; }
        if (export_.create(path, 44, export_ring_, kExportRing) < 0) { show_text("NO CARD"); return; }
        stop_preview();
        export_bytes_ = 0;
        export_dropped_ = 0;
        export_max_ = kLiveMaxBytes;
        live_export_ = true;
        export_state_ = 1;
    }
    void live_entry(const enaga::files::Info &e) {
        if ((e.flags & ENAGA_FILE_FOLDER) || live_count_ >= int(kLiveNames) || e.size <= 44) return;
        const char *n = e.name;
        if (n[0] != 'R' || n[4] != '.') return;
        int i = 0;
        for (; i < 8 && n[i]; i++) lives_[live_count_].name[i] = n[i];
        lives_[live_count_].name[i] = 0;
        lives_[live_count_].bytes = e.size;
        live_count_++;
    }
    void live_done(int32_t) {
        live_scanning_ = false;
        for (int i = 1; i < live_count_; i++)             // by name (the order they were made)
            for (int j = i; j > 0; j--) {
                bool before = false;
                for (int k = 0; k < 8; k++) {
                    if (lives_[j].name[k] != lives_[j - 1].name[k]) { before = lives_[j].name[k] < lives_[j - 1].name[k]; break; }
                }
                if (!before) break;
                const Live t = lives_[j];
                lives_[j] = lives_[j - 1];
                lives_[j - 1] = t;
            }
        if (live_cursor_ >= live_count_) live_cursor_ = live_count_ > 0 ? live_count_ - 1 : 0;
    }
    static constexpr const char *kLetters = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    static bool same_file(const char *a, const char *b) { for (int i = 0; i < 4; i++) if (a[i] != b[i]) return false; return true; }
    const char *live_label(const char *file) const {
        for (const LiveName &n : live_names_) if (n.file[0] && same_file(n.file, file) && n.label[0]) return n.label;
        return nullptr;
    }
    void set_live_label(const char *file, const char *label) {
        int at = -1;
        for (int i = 0; i < kLiveLabels && at < 0; i++) if (live_names_[i].file[0] && same_file(live_names_[i].file, file)) at = i;
        for (int i = 0; i < kLiveLabels && at < 0; i++) if (!live_names_[i].file[0]) at = i;
        if (at < 0) {                                   // full: the first whose recording is gone
            for (int i = 0; i < kLiveLabels && at < 0; i++) {
                bool there = false;
                for (int j = 0; j < live_count_; j++) there = there || same_file(lives_[j].name, live_names_[i].file);
                if (!there) at = i;
            }
        }
        if (at < 0) at = 0;
        LiveName &n = live_names_[at];
        for (int i = 0; i < 4; i++) n.file[i] = file[i];
        n.file[4] = 0;
        int len = 0;
        for (; label && label[len] && len < 8; len++) n.label[len] = label[len];
        while (len > 0 && n.label[len - 1] == ' ') len--;      // (no spaces at the end)
        n.label[len] = 0;
        if (len == 0) n.file[0] = 0;
        live_names_save(live_names_, sizeof live_names_);
    }
    void start_rename() {
        if (live_count_ == 0) return;
        stop_preview();
        const char *now = live_label(lives_[live_cursor_].name);
        for (int i = 0; i < 8; i++) rename_buf_[i] = now && i < text_length(now) ? now[i] : ' ';
        rename_buf_[8] = 0;
        renaming_ = 0;
    }
    void rename_turn(int delta) {                      // the letter under the cursor: up or down the letters
        const int count = text_length(kLetters);
        int at = 0;
        while (at < count && kLetters[at] != rename_buf_[renaming_]) at++;
        at = ((at + delta) % count + count) % count;
        rename_buf_[renaming_] = kLetters[at];
    }
    bool rename_key(int key) {                         // true: used
        if (renaming_ < 0) return false;
        switch (key) {
        case ENAGA_KEY_LEFT: renaming_ = renaming_ > 0 ? renaming_ - 1 : 0; break;
        case ENAGA_KEY_RIGHT: renaming_ = renaming_ < 7 ? renaming_ + 1 : 7; break;
        case ENAGA_KEY_UP: rename_turn(1); break;
        case ENAGA_KEY_DOWN: rename_turn(-1); break;
        case ENAGA_KEY_CLR: rename_buf_[renaming_] = ' '; break;
        case ENAGA_KEY_OK: case ENAGA_KEY_PUSH_VALUE:
            set_live_label(lives_[live_cursor_].name, rename_buf_);
            renaming_ = -1;
            show_text("NAME SAVED");
            break;
        default: renaming_ = -1; show_text("NAME UNCHANGED"); break;
        }
        return true;
    }
    void scan_lives() {
        if (!live_names_read_) {
            live_names_read_ = true;
            if (!live_names_load(live_names_, sizeof live_names_)) for (LiveName &n : live_names_) n.file[0] = 0;
            for (LiveName &n : live_names_) n.file[4] = 0, n.label[8] = 0;
        }
        if (live_scanning_) return;
        live_count_ = 0;
        char folder[ENAGA_FILE_PATH_MAX + 1];
        live_folder(folder, sizeof folder);
        live_scanning_ = enaga::files::list<&EasyDaw::live_entry, &EasyDaw::live_done>(folder, this) >= 0;
    }
    uint32_t live_frames() const { return live_count_ > 0 ? (lives_[live_cursor_].bytes - 44) / 4 : 0; }
    void stop_preview() {
        preview_on_ = false;
        preview_player_.close();
    }
    void start_preview() {
        if (live_count_ == 0 || export_state_ != 0) return;
        if (!preview_ring_) preview_ring_ = new uint8_t[1u << 18];
        if (!preview_ring_) return;
        char path[ENAGA_FILE_PATH_MAX + 1];
        live_file(lives_[live_cursor_].name, path, sizeof path);
        if (preview_player_.open(path, preview_ring_, 1u << 18) < 0) { show_text("NO CARD"); return; }
        preview_on_ = true;
        live_seek_ = true;
    }
    void live_update() {                                  // (main context, each update)
        if (live_seek_ && preview_on_ && preview_player_.state() >= enaga::wav::StreamPlayer::filling) {
            const uint32_t at = uint32_t(live_start_) * 48000u;
            if (at > 0) preview_player_.seek(at);
            live_seek_ = false;
        }
        if (preview_on_ && (preview_player_.state() == enaga::wav::StreamPlayer::ended || preview_player_.state() < 0)) stop_preview();
    }
    void live_turn(int encoder, int delta) {              // A: where from (seconds); renaming: any knob, the letter
        if (renaming_ >= 0) { rename_turn(delta > 0 ? 1 : -1); return; }
        if (encoder != 0 || live_count_ == 0) return;
        const int total = int(live_frames() / 48000u);
        const int last = total > int(kLiveWindow / 48000u) ? total - int(kLiveWindow / 48000u) : 0;
        live_start_ += delta * (fast_ > 4 ? 4 : fast_);
        live_start_ = live_start_ < 0 ? 0 : live_start_ > last ? last : live_start_;
        if (preview_on_) live_seek_ = true;
        show_value("FROM (S)", live_start_, false);
    }
    void live_assign(int track) {                         // a TRK 5-7 pad on F4's second page
        if (!is_voice(track)) { show_text("TRK5, 6 OR 7"); return; }
        if (live_count_ == 0) { show_text("NOTHING RECORDED"); return; }
        if (track == kVoice3) { live_pick_ = true; show_text("TAP A PAD (TRK7)"); show_until_ = now_ + 4000; return; }
        live_load(track, 0);
    }
    void live_load(int track, int row) {
        live_pick_ = false;
        if (live_busy_ || live_count_ == 0) return;
        if (track == kVoice3 && row == kChansonRow) {     // pad 8: the whole recording, as the LOOPER's song
            set_chanson(lives_[live_cursor_].name);
            show_text(chanson_ready_ ? "SONG: TRK7 PAD 8" : "NO CARD");
            return;
        }
        if (!live_buf_) live_buf_ = new uint8_t[kLoopMaxFrames * 4];   // (the LOOPER's pads take up to 16 s)
        if (!live_buf_) { show_text("NO ROOM"); return; }
        const uint32_t total = live_frames(), at = uint32_t(live_start_) * 48000u;
        if (at >= total) { show_text("NO SOUND THERE"); return; }
        const uint32_t window = track == kVoice3 ? kLoopMaxFrames : kLiveWindow;
        const uint32_t want = (total - at < window ? total - at : window) * 4;
        char path[ENAGA_FILE_PATH_MAX + 1];
        live_file(lives_[live_cursor_].name, path, sizeof path);
        if (live_file_.open(path, ENAGA_FILE_READ) < 0 || live_file_.seek(44 + at * 4) < 0 ||
            live_file_.read<&EasyDaw::live_loaded>(live_buf_, want, this) < 0) {
            live_file_.close();
            show_text("NO CARD");
            return;
        }
        live_track_ = track, live_row_ = row, live_busy_ = true;
        show_text("LOADING..");
    }
    void live_loaded(int32_t result) {
        live_busy_ = false;
        live_file_.close();
        const uint32_t n = result > 0 ? uint32_t(result) / 4u : 0;
        if (n < 480) { show_text("NOTHING READ"); return; }
        const int track = live_track_;
        const bool looper = track == kVoice3;
        const int v = voice_slot(track);
        float *dst = looper ? groove_.loop_frames(live_row_) : groove_.voice_frames(v);
        if (looper) groove_.set_loop_length(live_row_, 0); else groove_.set_voice_length(0, v);
        const int16_t *pcm = reinterpret_cast<const int16_t *>(live_buf_);
        for (uint32_t i = 0; i < n; i++) dst[i] = float(int(pcm[2 * i]) + int(pcm[2 * i + 1])) * (0.5f / 32768.0f);
        if (looper) {
            groove_.set_loop_length(live_row_, n);
            show_text(save_wav(kLoopFile[live_row_], dst, n, file_) ? "LOADED: TRK7" : "NO CARD");
        } else {
            if (v == 0) for (int r = 0; r < kRows; r++) groove_.set_split_cut(r, 0);
            uint32_t starts[kRows];
            find_slices(dst, n, starts, kRows);
            groove_.set_slices(starts, v);
            groove_.set_voice_length(n, v);
            wave_length_[v] = 0xffffffffu;
            wave_key_[0] = 0xffffffffu;
            for (int r = 0; r < kRows; r++)
                for (int p : {int(kStart), int(kEnd)}) {
                    groove_.set_param(track, r, p, kParamStart[track][p]);
                    groove_.clear_movements(track, r, p);
                }
            show_text(save_wav(kVoiceFile[v], dst, n, file_) ? (track == kVoice ? "LOADED: TRK5" : "LOADED: TRK6") : "NO CARD");
        }
    }
    void delete_live() {
        if (live_count_ == 0) return;
        stop_preview();
        char path[ENAGA_FILE_PATH_MAX + 1];
        live_file(lives_[live_cursor_].name, path, sizeof path);
        enaga::files::remove(path);
        if (live_label(lives_[live_cursor_].name)) set_live_label(lives_[live_cursor_].name, "");   // (its name goes too)
        scan_lives();
        show_text("CLEARED");
    }

    void delete_slot(int which) {
        static const char *const kFiles[] = {kSongFile, kVoiceFile[0], kVoiceFile[1], kVoiceFile[2], kLoopFile[0],
                                             kLoopFile[1], kLoopFile[2], kLoopFile[3], kLoopFile[4], kLoopFile[5],
                                             kLoopFile[6], kLoopFile[7], kBlocksFile, kDrumFile, kSynthFile, kStripFile, kChansonFile, kNudgeFile};
        forget_slot(which, kFiles, 10 + kRows);
        has_song_[which] = false;
        if (which == slot()) {                // the one here: it starts again, empty
            enaga::clock::stop();
            recording_ = false;
            open_slot(which);
            groove_.reset_playhead();
        }
        show_value("CLEARED", which + 1, false);
    }
    void choose_slot(int to) {
        mode_ = kPlaying;                      // a song opened: on TRK 1, the drums (never on the mixer: a mute by mistake)
        track_ = kDrums;
        bank_ = -1;
        menu_ = kMenuPiste;
        if (to != slot()) {
            enaga::clock::stop();
            keep_song();
            recording_ = false;
            open_slot(to);
            groove_.reset_playhead();
            save_last_slot(to);
        }
        show_value("SONG", to + 1, false);
    }

    void stop() override {
        enaga::clock::stop();
        keep_song();
    }

    // ---- main context: the panel ----

    // Diagnostic (simon's doubled hits): every pad press and release on Enaga's log (menu, STATUS page):
    // "P4 v87 h312 u40" = pad 4, velocity 87, 312 ms since its last press, 40 ms since its last release.
    uint32_t log_hit_[15] = {}, log_up_[15] = {};
    static char *log_num(char *o, uint32_t v) { char t[12]; int n = 0; do { t[n++] = char('0' + v % 10); v /= 10; } while (v && n < 11); while (n) *o++ = t[--n]; return o; }
    void log_pad(char what, int pad, int velocity) {
        if (pad < 0 || pad >= 15) return;
        const uint32_t at = enaga::event_ms();
        char line[40], *o = line;
        *o++ = what; o = log_num(o, uint32_t(pad));
        if (what != 'R') { *o++ = ' '; *o++ = 'v'; o = log_num(o, uint32_t(velocity)); *o++ = ' '; *o++ = 'h'; o = log_num(o, at - log_hit_[pad] > 99999 ? 99999 : at - log_hit_[pad]); }
        *o++ = ' '; *o++ = 'u'; o = log_num(o, at - log_up_[pad] > 99999 ? 99999 : at - log_up_[pad]);
        *o++ = ' '; *o++ = 't'; o = log_num(o, at % 100000u);   // (the time, to see one pad's press next to another's)
        *o = 0;
        if (what == 'R') log_up_[pad] = at; else if (what == 'P') log_hit_[pad] = at;
        enaga::log(line);
    }

    void on_pad_press(int pad, int velocity) override {
        touched();
        log_pad('P', pad, velocity);
        splash_ = false;
        if (func_) func_used_ = true;
        for (int i = 0; i < kTrackCount; i++)          // the upper row: the track; with FUNC, its own screen
            if (kTrackPad[i] == pad) {
                // The upper row asks a firmer touch than the notes (a track chosen by a brush or a neighbour's hit,
                // simon): no time window, so no note is ever skipped.
                if (velocity < kTrackPadFloor) return;
                {   // pressed again within kMergeMs of its last press: the same touch (a pad lands in two goes)
                    const uint32_t at = enaga::event_ms();
                    if (at - trk_hit_at_[i] < kMergeMs) return;
                    trk_hit_at_[i] = at;
                }
                if (mode_ == kSongs && songs_page_ == 1) { live_assign(kTrackOrder[i]); return; }   // F4's recordings: load it here
                trk_held_[i] = true;
                trk_long_[i] = false;
                trk_since_[i] = now_;
                const bool mixer = fx_held_ || mode_ == kOverview;   // F7 held, or GLOBAL itself: the mixer, a tap mutes, held soloes
                trk_fx_[i] = mixer;
                trk_used_[i] = mixer || func_ || mode_ == kTrack;   // else: its settings, if held
                trk_back_[i] = track_;
                if (mixer) {                           // GLOBAL / FX + TRK: let go, mute it or hear it again; held, SOLO
                    fx_muted_ = true;
                } else if (mode_ == kPlaying) {
                    // TRK touched: that track's steps (no menu opened, simon). The same again, let go: its menus, then
                    // PISTE, SYNTHESE, MIDI in turn (on release, so a hold never flashes one). Another track while a menu
                    // is open: the same menu and group on it. Held: the menus close, back to its steps (long_presses).
                    trk_again_[i] = trk_back_[i] == kTrackOrder[i];
                    track_ = kTrackOrder[i];
                    if (!trk_again_[i] && bank_ >= 0 && bank_ < 4) clr_bank_ = bank_;
                } else if (mode_ == kTrack) {
                    if (track_ == kTrackOrder[i] && (track_ == kDrums || is_voice(track_)) && drum_one_ >= 0) drum_one_ = -1;   // all the drums / pads
                    else if (track_ == kTrackOrder[i]) mode_ = track_back_mode_;   // the same again: back where it came from
                    else track_ = kTrackOrder[i], drum_one_ = -1, track_page_ = track_pages() == 3 ? 2 : 3;   // another: that track's screen
                    trk_long_[i] = true;
                }
                return;
            }
        const int row = row_of_pad(pad);
        if (row < 0) return;
        // A pad hit hard bounces: its reading dips under the release level and comes back, a softer hit (ghost notes,
        // simon; louder since light touches count more). Pressed again soon after letting go (40 ms) and after the hit
        // (120 ms), much softer than that hit: the same hit, still held. A real quick note again is as firm: it plays.
        const uint32_t at = enaga::event_ms();
        // A pad often lands in two goes (simon's logs: a press, let go 4-11 ms later, pressed again 15-19 ms after the
        // first, as firm or firmer): pressed again within kMergeMs of its last press, it is the same hit. Its release
        // was kept back (pad_up_due_), the note goes on, as firm as the firmer press. No one plays a pad twice in 30 ms.
        if (up_held_[row] && at - pad_hit_at_[row] < kMergeMs) {
            up_held_[row] = false;
            pad_down_[row] = true;
            if (velocity > pad_hit_vel_[row] && played_.track == pad_track_[row] && played_.row == row && !played_.ms) {
                groove_.lift(pad_track_[row], row, velocity);   // (the note this pad played, still going)
                if (held_[row].active) record_force(held_[row].track, row, held_[row].step, velocity);
                played_.velocity = velocity;
            }
            if (velocity > pad_hit_vel_[row]) pad_hit_vel_[row] = velocity;
            log_pad('M', pad, velocity);
            return;
        }
        // A pad can also come back alone well after a hit (simon's log: v3, half a second after a v19, a single tap):
        // within a second of its hit, a press both tiny (under 8) and under a quarter of that hit is that hit's echo.
        // Played softly on purpose, even a ghost note, a press is firmer than that: it plays.
        if (at - pad_hit_at_[row] < 1000 && velocity < 8 && velocity * 4 < pad_hit_vel_[row]) { pad_down_[row] = true; log_pad('X', pad, velocity); return; }
        if (at - pad_up_at_[row] < 40 && at - pad_hit_at_[row] < 120 && velocity * 10 < pad_hit_vel_[row] * 6) { pad_down_[row] = true; log_pad('X', pad, velocity); return; }
        pad_hit_vel_[row] = velocity;
        pad_hit_at_[row] = at;
        if (mode_ == kSongs && songs_page_ == 1) { if (live_pick_) live_load(kVoice3, row); return; }   // TRK7: which of its 8 pads
        pad_down_[row] = true;
        pad_since_[row] = now_;
        if (mode_ == kChoosePad) { sample_pad(row); return; }
        if (mode_ == kSampling) { recorder_.stop(); return; }
        if (track_ == kVoice3 && recording_ && groove_.loop_length(row) <= 1 && (mode_ == kPlaying || mode_ == kTrack)) {
            selected_[kVoice3] = row;          // the LOOPER, REC on: an empty pad records its loop (from the next bar)
            record_voice();
            return;
        }
        if (track_ == kVoice3 && clr_held_) {   // the LOOPER, CLR + a pad: empties its loop
            selected_[kVoice3] = row;
            erase_loop(row);
            clr_used_ = true;
            return;
        }
        selected_[track_] = row;
        if (mode_ == kTrack && (track_ == kDrums || is_voice(track_))) drum_one_ = row;   // the pencil: this pad's settings from now
        pad_track_[row] = track_;
        played_ = {track_, row, velocity, now_, 0};   // the last note played: a STEP tapped next keeps its touch
        groove_.hit(track_, row, velocity);
        held_[row].active = false;
        if (recording_ && enaga::clock::running()) {
            held_[row] = {true, track_, record(track_, row), enaga::clock::state().position};
            record_force(track_, row, held_[row].step, velocity);
            mark_octave(track_, row, held_[row].step);
        }
    }

    void on_pad_release(int pad) override {
        touched();
        log_pad('R', pad, 0);
        for (int i = 0; i < kTrackCount; i++)
            if (kTrackPad[i] == pad) {
                if (trk_held_[i] && !trk_long_[i] && trk_fx_[i]) mute_track(i, false);
                // The track already chosen, touched again (not held, no key or knob meanwhile): its menus; open, the next.
                if (trk_held_[i] && !trk_long_[i] && !trk_used_[i] && trk_again_[i] && mode_ == kPlaying && track_ == kTrackOrder[i]) {
                    if (bank_ >= 0 && bank_ < 4) { menu_ = (menu_ + 1) % 3; clr_bank_ = bank_; }
                    else track_menu(true);
                }
                trk_held_[i] = trk_fx_[i] = trk_turned_[i] = trk_again_[i] = false;
            }
        const int row = row_of_pad(pad);
        if (row < 0) return;
        pad_up_at_[row] = enaga::event_ms();
        if (pad_up_at_[row] - pad_hit_at_[row] < kMergeMs) { up_held_[row] = true; return; }   // (kept back: it may land again)
        pad_up(row);
    }

    // A lower pad let go (on_pad_release, or kMergeMs after its press when it was let go sooner).
    void pad_up(int row) {
        up_held_[row] = false;
        pad_down_[row] = false;
        groove_.release(pad_track_[row], row);
        record_held(row);
        if (played_.track == pad_track_[row] && played_.row == row && !played_.ms) played_.ms = now_ - played_.from + 1;
    }

    // ---- the LOOPER: a loop per lower pad, played while held or from its steps (each starts it again from its
    // DEBUT, round and round to the next). REC held records the chosen one (the pad touched last). CLR + a pad
    // empties it.
    void open_mic() {
        // The built-in microphone is heard only with headphones in; without, a microphone at INPUT R.
        mic_inside_ = enaga::system::headphones();
        enaga::system::input(mic_inside_ ? ENAGA_INPUT_MIC : ENAGA_INPUT_DYNAMIC_MIC, ENAGA_INPUT_NORMAL);
    }
    void erase_loop(int row) {
        groove_.stop_loop(row);
        groove_.set_loop_length(row, 0);
        forget_wav(kLoopFile[row]);
        if (row == 0) forget_wav(kVoiceFile[2]);
        show_value("EMPTY: LOOP", row + 1, false);
    }
    // F7 held: the 7 tracks as the upper pads lie, each lit while heard, dark and crossed out when muted.

    // The keys with a short and a long press (REC, the pencil): the short one done when let go, the long one once held
    // kLongMs (update). A TRK pad held as long opens its track's settings. The menu key (help) and the house (the
    // songs) have one use each, done when let go.
    static bool two_ways(int key) { return key == ENAGA_KEY_F2 || key == ENAGA_KEY_F3 || key == ENAGA_KEY_F4 || key == ENAGA_KEY_F8; }
    // The knobs' mode on the base screen: PISTE (the track's groups) or SYNTHESE (the note's sound), kept until another key; TRK touched
    // or held = PISTE, a note touched = SYNTHESE.
    void track_menu(bool fresh = false) {
        if (fresh || bank_ < 0 || bank_ > 3) bank_ = clr_bank_ = 0;
        menu_ = kMenuPiste;
    }
    void long_presses() {
        for (int i = 0; i < kTrackCount; i++)           // a TRK held: out of the menus, back to that track's steps
            if (trk_held_[i] && !trk_fx_[i] && !trk_used_[i] && !trk_long_[i] && mode_ == kPlaying && now_ - trk_since_[i] >= kLongMs) {
                trk_long_[i] = true;
                track_ = kTrackOrder[i];
                bank_ = clr_bank_ = -1;
            }
        for (int k : {int(ENAGA_KEY_F2), int(ENAGA_KEY_F3), int(ENAGA_KEY_F8)})
            if (key_held_[k] && !key_long_[k] && now_ - key_since_[k] >= kLongMs) {
                key_long_[k] = true;
                long_press(k);
            }
        for (int k = 0; k < 4; k++) {                  // A-D held: that group as made (its automations gone too)
            const int key = ENAGA_KEY_PUSH_A + k;
            if (!key_held_[key] || key_long_[key] || now_ - key_since_[key] < kLongMs || !macros_here()) continue;
            key_long_[key] = true;
            if (func_) {                               // FUNC + A-D held: that knob back as made (its assignment gone)
                func_used_ = true;
                assigned_[assign_owner()][k] = 0, assigned_one_[assign_owner()][k] = false;
                char text[22] = "A AS BEFORE";
                text[0] = char('A' + k);
                show_text(text);
                continue;
            }
            bank_ = clr_bank_ = k;
            clear_bank(true);
        }
        // An arrow held with a STEP (FORCE, DUREE): after a moment it goes on by itself.
        for (int k : {int(ENAGA_KEY_UP), int(ENAGA_KEY_DOWN), int(ENAGA_KEY_LEFT), int(ENAGA_KEY_RIGHT)}) {
            if (!key_held_[k] || mode_ != kPlaying || step_held_ < 0 || func_ || now_ < repeat_at_) continue;
            step_arrow(k);
            repeat_at_ = now_ + 110;
        }
        for (int i = 0; i < kTrackCount; i++)
            if (trk_held_[i] && !trk_long_[i] && now_ - trk_since_[i] >= kLongMs) {
                trk_long_[i] = true;
                if (trk_fx_[i]) { mute_track(i, true); continue; }
            }
    }
    void short_press(int key) {
        switch (key) {
        case ENAGA_KEY_F2:                     // REC: the pads and knobs onto the steps (stopped: ready for PLAY)
            if (mode_ == kSongs) { export_wav(); break; }
            recording_ = !recording_;
            break;
        case ENAGA_KEY_F3:                     // the help of the screen shown; again: back
            if (mode_ == kHelp) mode_ = help_back_, help_profile_ = false;
            else { if (mode_ == kSampling || mode_ == kChoosePad) leave_sampling(); help_profile_ = false; help_back_ = mode_; help_func_ = false; mode_ = kHelp; }
            break;
        case ENAGA_KEY_F4:                     // HOUSE: the songs; again: back
            if (mode_ == kSongs) { stop_preview(); mode_ = kPlaying; }
            else { leave_sampling(); open_songs(); }
            break;
        case ENAGA_KEY_F8:                     // the pencil: the track's instrument (INSTRU); again: back
            if (mode_ == kTrack || mode_ == kSounds) mode_ = kPlaying;
            else { leave_sampling(); open_track(track_); }
            break;
        default: break;
        }
    }
    void long_press(int key) {
        switch (key) {
        case ENAGA_KEY_F3:                     // F3 held: the processor's load, everything at once (CLR: the worst blocks cleared)
            if (mode_ != kHelp) help_back_ = mode_ == kSongs ? kPlaying : mode_;
            help_func_ = false, help_profile_ = true, mode_ = kHelp;
            groove_.clear_peaks();
            ahead_.load_max(true);
            break;
        case ENAGA_KEY_F2:                     // REC held: a sound, from the microphone
            if (track_ == kDrums) enter_sampling();
            else if (is_voice(track_)) record_voice();
            else show_text("MIC: DRUMS/VOICE");
            break;
        case ENAGA_KEY_F8:                     // the pencil held: the song's recorded sounds
            if (mode_ == kSounds) mode_ = kPlaying;
            else { leave_sampling(); mode_ = kSounds; }
            break;
        default: break;
        }
    }

    void on_key(int key, bool down) override {
        touched();
        splash_ = false;
        if (asking_ != kAskNone && down) { answer(key == ENAGA_KEY_OK); return; }   // a question on screen: OK yes, else no
        if (down && key != ENAGA_KEY_F1)               // a key pressed while a TRK pad is held (A-D pushed...): it is for that track, not the pencil
            for (int i = 0; i < kTrackCount; i++)
                if (trk_held_[i] && !trk_fx_[i] && !trk_used_[i]) trk_turned_[i] = trk_used_[i] = true;
        if (key == ENAGA_KEY_F1) {                 // FUNC: held, the second use of the others; tapped alone, what it changes
            if (down) { func_ = true; func_used_ = false; func_since_ = now_; return; }
            func_ = false;
            if (!func_used_ && now_ - func_since_ < kLongMs && mode_ != kSampling && mode_ != kChoosePad) {
                if (mode_ == kHelp && help_func_) mode_ = help_back_;
                else { help_back_ = mode_ == kHelp ? help_back_ : mode_; help_func_ = true; mode_ = kHelp; }
            }
            return;
        }
        if (func_) func_used_ = true;
        // A group shown (A-D pushed) stays until another key; REC, PLAY, STOP, CLR and a STEP held work with it.
        if (down && bank_ >= 0 && key > ENAGA_KEY_PUSH_D && key != ENAGA_KEY_CLR && key != ENAGA_KEY_F2 &&
            key != ENAGA_KEY_F5 && key != ENAGA_KEY_F6 && key != ENAGA_KEY_PUSH_VALUE &&
            !(key >= ENAGA_KEY_STEP1 && key < ENAGA_KEY_STEP1 + kSteps))
            bank_ = -1;
        if (key >= 0 && key < ENAGA_KEY_COUNT) {
            key_held_[key] = down;
            if (down) { key_since_[key] = now_; key_long_[key] = false; }
        }
        if (key == ENAGA_KEY_F2 && down && chanson_rec_ && export_state_ == 1) { key_long_[key] = true; stop_export(); return; }   // the song's end
        if (key == ENAGA_KEY_F2 && down && !func_ && is_voice(track_) && pad_held_row() >= 0 &&
            (mode_ == kPlaying || mode_ == kTrack)) {   // a voice: a pad held + REC records (again; LOOPER: its loop)
            key_long_[key] = true;                 // (not REC held as well)
            record_voice();
            return;
        }
        if (step_held_ >= 0 && mode_ == kPlaying && !func_ &&
            (key == ENAGA_KEY_UP || key == ENAGA_KEY_DOWN || key == ENAGA_KEY_LEFT || key == ENAGA_KEY_RIGHT)) {
            if (down) { key_long_[key] = true; step_arrow(key); repeat_at_ = now_ + 350; }   // a STEP held: FORCE, DUREE
            return;
        }
        if (two_ways(key) && !func_ && !(key == ENAGA_KEY_F2 && (mode_ == kSampling || mode_ == kChoosePad))) {
            if (down && (key == ENAGA_KEY_F2 || key == ENAGA_KEY_F8)) {   // what holding it does, while it is held
                show_text(key == ENAGA_KEY_F2 ? "HOLD: MIC" : "HOLD: SOUNDS");
                show_until_ = now_ + kLongMs;
            }
            if (!down && !key_long_[key]) short_press(key);
            return;
        }
        if (mode_ == kHelp && down && help_profile_ && key == ENAGA_KEY_CLR) {   // the profile: CLR clears the worst blocks and the clicks, it stays
            groove_.clear_peaks();
            ahead_.load_max(true);
            ahead_.clear_clicks();
            return;
        }
        if (mode_ == kHelp && down && key != ENAGA_KEY_F5 && key != ENAGA_KEY_F6) {   // any key: the help goes
            mode_ = help_back_;
            help_profile_ = false;
            if (key == ENAGA_KEY_OK || key == ENAGA_KEY_CLR) return;
        }
        if (key == ENAGA_KEY_F7) {   // FX tapped: the song's settings (again: back); held: ON / OFF, while held
            if (down) {
                fx_held_ = true;
                fx_muted_ = false;
                fx_since_ = now_;
                show_text("TRK: MUTE / HELD SOLO");
                show_until_ = now_ + kLongMs;
                return;
            }
            fx_held_ = false;
            if (shown_[0] == 'H' && shown_[1] == 'O') show_until_ = 0;   // the hint goes
            if (fx_muted_ || now_ - fx_since_ >= kLongMs) return;          // held: back as it was
            // Tapped: the whole song (the house), whose knobs and groups hold every song setting now; again: back.
            if (mode_ == kOverview) mode_ = kPlaying;
            else { leave_sampling(); mode_ = kOverview; }
            return;
        }
        if (key == ENAGA_KEY_CLR && !func_ && (clr_down_ || (down && (mode_ == kPlaying || mode_ == kTrack || mode_ == kOverview)))) {
            clr_key(down);                     // once, twice, held (the base screen, the pencil)
            return;
        }
        if (!down && key == ENAGA_KEY_CLR && list_clr_at_) {   // let go too soon: nothing deleted
            list_clr_at_ = 0;
            show_until_ = 0;
        }
        if (!down) {
            if (key >= ENAGA_KEY_STEP1 && key < ENAGA_KEY_STEP1 + kSteps) let_go_step(key);
            if (key >= ENAGA_KEY_PUSH_A && key <= ENAGA_KEY_PUSH_D && step_held_ >= 0 && mode_ == kPlaying) {
                // A STEP held: A-D pushed opens that page of the step editor (NOTE REPETE LIGNE MESURE, simon).
                step_page_ = key - ENAGA_KEY_PUSH_A;
                step_turned_ = true;                  // (the note stays as it is when the STEP is let go)
                return;
            }
            if (key >= ENAGA_KEY_PUSH_A && key <= ENAGA_KEY_PUSH_D && !key_long_[key] && macros_here()) {
                if (func_) { func_used_ = true; assign_knob(key - ENAGA_KEY_PUSH_A); }   // FUNC + A-D: the setting just turned goes there
                else push_knob(key - ENAGA_KEY_PUSH_A);   // its group of 4 (again: gone)
            }
            return;
        }
        if (track_ == kDrums && mode_ == kPlaying && (key == ENAGA_KEY_OCTAVE_LEFT || key == ENAGA_KEY_OCTAVE_RIGHT)) {
            turn_sub(key == ENAGA_KEY_OCTAVE_RIGHT ? 1 : -1);   // the drums have no octave: the 16 steps before or after, in this bar
            return;
        }
        if (key == ENAGA_KEY_OCTAVE_LEFT || key == ENAGA_KEY_OCTAVE_RIGHT) {   // the black buttons: the octave
            const int o = groove_.octave(track_) + (key == ENAGA_KEY_OCTAVE_RIGHT ? 1 : -1);
            groove_.set_octave(track_, o);
            show_value("OCTAVE", groove_.octave(track_), true);
            return;
        }
        if (key == ENAGA_KEY_F4 || key == ENAGA_KEY_F3) {   // with FUNC: free
            return;
        }
        if (func_ && key == ENAGA_KEY_CLR && (mode_ == kPlaying || mode_ == kOverview)) { undo(-1); return; }
        if (func_ && key == ENAGA_KEY_OK && (mode_ == kPlaying || mode_ == kOverview)) { undo(1); return; }
        if (func_ && mode_ == kPlaying && step_held_ < 0 && (key == ENAGA_KEY_UP || key == ENAGA_KEY_DOWN)) {   // FUNC + UP: copy the bar shown; FUNC + DOWN: paste it
            func_used_ = true;
            copy_or_paste(key == ENAGA_KEY_DOWN);
            return;
        }
        if (func_ && mode_ == kOverview && (key == ENAGA_KEY_UP || key == ENAGA_KEY_DOWN)) {   // the same in GLOBAL: the block shown
            func_used_ = true;
            block_copy_paste(key == ENAGA_KEY_DOWN);
            return;
        }
        if (mode_ == kTrack && track_key(key)) return;
        if (mode_ == kSounds && key != ENAGA_KEY_F5 && key != ENAGA_KEY_F6) {
            sounds_key(key);
            return;
        }
        if (key >= ENAGA_KEY_PUSH_A && key <= ENAGA_KEY_PUSH_D) {   // (let go: its group; held: the group reset)
            return;
        }
        if (mode_ == kSongs && key != ENAGA_KEY_F5 && key != ENAGA_KEY_F6) {
            songs_key(key);
            return;
        }
        if (mode_ == kOverview && overview_key(key)) return;
        const int row = selected_[track_];
        if (key >= ENAGA_KEY_STEP1 && key < ENAGA_KEY_STEP1 + kSteps) {
            hold_step(key);                    // a note on it or off when let go (held while a knob turns: that step's)
            return;
        }
        switch (key) {
        case ENAGA_KEY_PUSH_VALUE:             // VALUE pushed: the track's MIX (VOLUME PAN GRAVE AIGU); again: back
            if (mode_ == kPlaying) { bank_ = bank_ == kBaseBank ? -1 : kBaseBank; clr_bank_ = bank_; bank_since_ = now_; }
            break;
        case ENAGA_KEY_F5:                     // PLAY (a pad held: that note plays again; else every paused one)
            leave_sampling();
            if (live_armed_ && export_state_ == 0) { if (mode_ == kSongs) { stop_preview(); mode_ = kPlaying; } begin_live(); }
            {
                if (pad_held_row() >= 0 && mode_ == kPlaying) { groove_.set_row_paused(track_, pad_held_row(), false); show_text("NOTE PLAYS"); }
                else groove_.resume_all();
            }
            if (!enaga::clock::running()) {
                groove_.reset_playhead();
                enaga::clock::start();
            }
            break;
        case ENAGA_KEY_F6:                     // STOP (and the end of a WAV export); a pad held while playing: that note pauses
            if (enaga::clock::running() && mode_ == kPlaying && pad_held_row() >= 0) {   // a note held: that note pauses
                groove_.set_row_paused(track_, pad_held_row(), true);
                show_text("NOTE PAUSED");
                break;
            }
            stop_export();
            leave_sampling();
            enaga::clock::stop();
            keep_song();
            groove_.reset_playhead();
            recording_ = false;
            break;
        case ENAGA_KEY_F2:                     // REC while sampling: stop; FUNC + REC: a sound (as REC held)
            if (mode_ == kSampling) { recorder_.stop(); key_long_[ENAGA_KEY_F2] = true; }   // (its letting go: nothing)
            else if (mode_ == kChoosePad) leave_sampling();
            else if (func_) arm_live();            // FUNC + REC: ready to record what comes out (PLAY starts it)
            break;
        case ENAGA_KEY_CLR:                    // (the base screen and the pencil: clr_key)
            if (mode_ == kChoosePad) restore_ = !restore_;
            break;
        case ENAGA_KEY_OK:                     // on a bar not played yet: it plays from now; on the last: it goes
            if (mode_ == kPlaying) toggle_page();
            break;
        case ENAGA_KEY_SELECT_LEFT:            // the buttons under the screen: the bar (a page each)
            turn_page(-1);
            break;
        case ENAGA_KEY_SELECT_RIGHT:
            turn_page(1);
            break;
        case ENAGA_KEY_LEFT:                   // the arrows across: free (a line's steps and stretch: STEP held, page LIGNE)
        case ENAGA_KEY_RIGHT:
            break;
        case ENAGA_KEY_UP:                     // up the screen: a list, or higher notes
            selected_[track_] = notes_up() ? (row + 1) % kRows : (row + kRows - 1) % kRows;
            break;
        case ENAGA_KEY_DOWN:
            selected_[track_] = notes_up() ? (row + kRows - 1) % kRows : (row + 1) % kRows;
            break;
        default:
            break;
        }
    }

    void on_encoder(int encoder, int delta) override {
        touched();
        if (func_) func_used_ = true;
        for (int i = 0; i < kTrackCount; i++)          // a TRK pad held: the knob sets that track (it is chosen)
            if (trk_held_[i] && !trk_fx_[i] && !trk_used_[i]) trk_turned_[i] = trk_used_[i] = true;
        if (mode_ == kHelp) mode_ = help_back_;
        if (mode_ == kSongs && songs_page_ == 1) { live_turn(encoder, delta); return; }
        // Turned fast, a knob goes in bigger steps (on settings with a wide range): a quick spin crosses it.
        if (encoder >= 0 && encoder < 5) {
            // The event's own time (the main loop may be late), and a quick spin that reads one detent backwards
            // (the knob skips at speed) keeps its way instead of going back and losing its pace.
            const uint32_t at = enaga::event_ms();
            const bool quick = at - spun_at_[encoder] < 220;   // (B-D can report a little later than A)
            // Two backwards in a row: really turned back, slow again.
            const bool back = quick && (delta < 0) != (spun_way_[encoder] < 0);
            if (back && spin_[encoder] > 6 && !spun_back_[encoder] && (delta == 1 || delta == -1)) {
                spun_back_[encoder] = true;
                delta = -delta;
            } else {
                if (back) spin_[encoder] = 0;
                spun_back_[encoder] = false;
            }
            const int by = delta < 0 ? -delta : delta;
            spin_[encoder] = quick ? spin_[encoder] + by : by;
            spun_at_[encoder] = at;
            spun_way_[encoder] = delta;
            fast_ = spin_[encoder] > 14 ? 8 : spin_[encoder] > 6 ? 4 : spin_[encoder] > 2 ? 2 : 1;
            tempo_fast_ = spin_[encoder] > 10 ? 10 : spin_[encoder] > 6 ? 5 : spin_[encoder] > 2 ? 2 : 1;
        }
        if (pencil_synth() && encoder < 4) {           // the pencil on an instrument: its synthesis, group by group
            if (bank_ < 0) bank_ = clr_bank_ = 0;
            target_turn(bank_target(shown_bank(), encoder), delta);
            return;
        }
        if (mode_ == kTrack && encoder < 4) {          // F8 on a voice: the chosen pad's own
            if (track_page_ == 3) loop_turn(encoder, delta);
            return;
        }
        if (encoder < 4 && step_held_ >= 0 && mode_ == kPlaying) {   // a STEP held: the step editor's page
            step_turned_ = true;
            step_knob(encoder, delta);
            return;
        }
        if (encoder < 4) {                             // the base screen, the house: the shortcuts, or the group shown
            if (bank_shown()) {
                target_turn(bank_target(shown_bank(), encoder), delta);
                return;
            }
            // A track's A-D: free, each takes any setting of the 3 menus (turned there, then FUNC + that knob, simon).
            const bool mine = assigned_[assign_owner()][encoder] > 0;
            if (!mine && !song_owner() && step_held_ < 0) {   // a free one: how to fill it
                char text[22] = "A FREE: FUNC+A";   // (the house: one line; the base screen: two, below)
                text[0] = char('A' + encoder), text[13] = char('A' + encoder);
                show_text(text);
                free_knob_ = encoder, free_until_ = now_ + 4000;
                return;
            }
            force_one_ = mine && assigned_one_[assign_owner()][encoder];
            target_turn(macro_target(encoder), delta);
            force_one_ = false;
            return;
        }
        switch (encoder) {
        case 4:                                // VALUE: the track's volume (the swing: GLOBAL, group C)
            if (mode_ == kOverview) {           // the house: free (the unit's own VOLUME knob is the global volume)
            } else {
                mix_turn(kMixVolume, delta);
            }
            break;
        default: break;
        }
    }

    // A track's effects (F8, page EFFETS): A HAUTEUR, B ECHO, C DUREE, D FILTRE;
    // on F8 with FUNC, A FORCE, B REVERB (the voices' FLOU), C and D the track's own two.
    const char *effect_name(int track, int k, bool second) const {
        if (second) {
            if (k == 0) return "VELO";
            // ("> ": a send to the song's effect, set in GLOBAL, simon; the voices' FLOU is their own)
            if (k == 1) return is_voice(track) ? "BLUR" : "> REVERB";
            return kFxNames[groove_.kind(track)][k - 2];
        }
        static const char *const kFirst[4] = {"PITCH", "> DELAY", "GATE", "FILTER"};   // (DELAI: the sound sent to the song's delay; ECHO is the notes played again, ECHO MIDI)
        return kFirst[k];
    }
    static int effect_param(int k, bool second) {
        static const int kFirst[4] = {kPitch, kEcho, kLength, kFilter}, kSecond[4] = {kVelocity, kReverb, kFx1, kFx2};
        return second ? kSecond[k] : kFirst[k];
    }

    void on_transport(int what, uint32_t) override {
        touched();
        if (what == ENAGA_TRANSPORT_STOP) {
            groove_.reset_playhead();
            if (chanson_on_) { chanson_on_ = false; chanson_rewind_ = true; }   // the song stops too, back to its start
        }
    }

    void update(uint32_t ms) override {
        ahead_.main_alive();
        render_pending();                      // the sound first: what audio() filed since (app/ahead.hpp)
        for (int r = 0; r < kRows; r++)        // a short press's release, kept back in case the pad landed again
            if (up_held_[r] && enaga::ms() - pad_hit_at_[r] >= kMergeMs) pad_up(r);
        now_ = ms;
        // Enaga calls this on every turn of its main loop, about once an audio block. A full pass every 4 ms is
        // plenty for the lights and the held keys, and the turns between leave the processor's cache to the audio
        // (each pass's code and memory pushed some of the sound's out: 5 points of its load).
        if (ms - swept_at_ < kSweepMs && swept_at_ != 0) return;
        swept_at_ = ms ? ms : 1;
        if (ms - battery_at_ >= 3000 || battery_at_ == 0) {      // the batteries: warned at 1 of 4, before Enaga's own (0) and its switching off
            battery_at_ = ms ? ms : 1;
            const int level = enaga::system::battery();
            const bool low = level >= 0 && level <= 1;
            if (low && !battery_low_) { keep_song(); show_text("LOW BATTERY: SAVED"); show_until_ = ms + 5000; }
            battery_low_ = low;
        }
        groove_.set_metronome(enaga::clock::running() && groove_.empty());
        copy_some();   // a tick to play along, the song empty
        for (int t = 0; t < kTrackCount; t++)
            for (int r = 0; r < kRows; r++) {
                const uint32_t f = groove_.fired(t, r);
                if (f != seen_fired_[t][r]) {
                    seen_fired_[t][r] = f;
                    flash_until_[t][r] = ms + kFlashMs;
                }
            }
        if (steps_swing_ != groove_.swing()) {   // the recording's steps follow the swing too
            steps_swing_ = groove_.swing();
            steps_.set(enaga::clock::sixteenth_ticks, kCountAll, float(steps_swing_) * 0.01f);
        }
        keep_recording_touches();
        watch_clr();
        watch_list_clr();
        if (preview_.active && int32_t(ms - preview_.until) >= 0) end_preview();
        // The processor's guard: near full, fewer notes at once, so the audio never starves the rest (which
        // would stop the app); back to all once there is room again.
        // It watches the average and, since the last look, the highest block: a block past its time is a click
        // (computed ahead, app/ahead.hpp: a block may take up to kAheadBlocks blocks' time, 2000).
        const uint32_t load = ahead_.load_average(), top = ahead_.load_max(true);
        const int lean = groove_.lean();
        // Only when really near full (simon, twice: it cut too many notes; the sound is lighter now): a block close to its time, or a high average.
        if ((load > 900 || top > 1900) && lean < 2) { groove_.set_lean(2); calm_since_ = ms; }
        else if ((load > 820 || top > 1700) && lean < 1) { groove_.set_lean(1); calm_since_ = ms; }
        else if (load > 750 || top > 1500) calm_since_ = ms;
        else if (lean > 0 && ms - calm_since_ > 2000) { groove_.set_lean(lean - 1); calm_since_ = ms; }   // 2 s calm
        if (ms - profiled_at_ >= 1000) {       // each second: what each part of the sound cost (F3's bottom line)
            profiled_at_ = ms;
            for (int k = 0; k < Groove::kProfCount; k++) profiled_[k] = groove_.profile(k);
            profiled_blocks_ = groove_.profile_blocks();
            groove_.reset_profile();
        }
        if (ms - kept_at_ > kKeepMs) {         // now and then, the music onto the card if it changed
            kept_at_ = ms;
            keep_song(true);
        }
        watch_sampling();
        long_presses();
        watch_export();
        live_update();
        watch_chanson();
        check_history();
        lights();
    }

    void draw(enaga::Canvas &canvas) override {
        render_pending();                      // (a frame takes about a block: the sound before it, and after the screen)
        draw_screen(canvas);
        render_pending();
        if (!macros_here()) bank_ = -1;
        if (!(splash_ && now_ < kSplashMs) && bank_shown() && shown_bank() != kStepBank) draw_bank(canvas);   // (a STEP held: the grid stays, draw_step_editor)
        if (!(splash_ && now_ < kSplashMs)) draw_export(canvas);
        if (asking_ != kAskNone) draw_ask(canvas);
        if (battery_low_ && (now_ / 600) % 2 == 0) {      // blinking at the bottom: time to plug in or change the batteries
            canvas.rect(0, 112, 128, 14, 15);
            canvas.text(16, 116, "LOW BATTERY !", 0);
        }
    }
    // A STEP held (simon): the grid stays, so FORCE (brightness), DUREE (width, tail) and the octave are seen changing on
    // the note; the step held framed, and under the grid what A-D do: the note's three and D, the bar turned.
    void draw_step_editor(enaga::Canvas &canvas) {
        const int row = selected_[track_], bar = page() < track_bars() ? page() : 0, per_bar = shown_per_bar(row, bar);
        const int i = step_key_ - ENAGA_KEY_STEP1;
        if (per_bar > 0 && i >= 0 && i < per_bar) {
            const int x = i * 128 / per_bar, w = (i + 1) * 128 / per_bar - x;
            canvas.rect(x, 18, w, 1, 15), canvas.rect(x, 101, w, 1, 15);
            canvas.rect(x, 18, 1, 84, 15), canvas.rect(x + w - 1, 18, 1, 84, 15);
        }
        canvas.rect(0, 103, 128, 22, 4);                   // as the knobs lie: A B on top, C D below
        canvas.rect(63, 104, 1, 20, 8);
        for (int k = 0; k < 4; k++) {
            const int x = (k % 2) * 64 + 2, y = 105 + (k / 2) * 10;
            // A letter in white: pushed, it opens its page (the page shown: its letter plain).
            static const char *const kPages[4] = {"NOTE", "REPEAT", "ROW", "BAR"};
            const char *name = "-";
            char value[22] = "";
            const int t = bank_target(kStepBank, k);
            switch (step_page_) {
            case -1: name = kPages[k]; break;
            case 0:
                if (k == 1) { name = "NUDGE"; label(value, "", groove_.nudge(track_, row, step_held_), true); }
                else if (t >= 0) { name = k == 0 ? "PITCH" : k == 2 ? "START" : "END"; target_text(value, t); }
                break;
            case 1:
                if (t >= 0) { name = k == 0 ? "ROLL" : k == 1 ? "GATE" : "SLOPE"; target_text(value, t); }
                break;
            case 2: {   // (the tools: their effect is seen on the grid, no number)
                static const char *const kLine[4] = {"STEP", "STRETCH", "SHIFT", "MIRROR"};
                name = kLine[k];
                if (k == 0) label(value, "", groove_.count_page(track_, row, bar, sub()), false);
                else if (k == 1) label(value, "", groove_.stretch(track_, row, bar), false);
                break;
            }
            default: {
                static const char *const kBar[4] = {"SHIFT", "TRANSPOSE", "MIRROR", "UP/DOWN"};
                name = kBar[k];
                break;
            }
            }

            const char letter[2] = {char('A' + k), 0};
            const bool opens = k != step_page_;
            if (opens) canvas.rect(x - 1, y - 1, 7, 9, 15);
            canvas.text(x, y, letter, opens ? 0 : 15);
            canvas.text(x + 7, y, name, step_page_ < 0 ? 15 : 9);
            value[4] = 0;                                  // (4 letters at most after the name)
            if (value[0]) canvas.text(x + 61 - 6 * text_length(value), y, value, 15);
        }
    }
    void draw_screen(enaga::Canvas &canvas) {
        canvas.clear();
        if (splash_ && now_ < kSplashMs) {           // the opening screen: the icon, big, and the name
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    const char c = kLogo[y][x];
                    const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0;
                    if (v) canvas.rect(24 + x * 5, 4 + y * 5, 5, 5, uint8_t(v));
                }
            big_text(canvas, 22, 90, "EASYDAW", 15, 2);
            canvas.text(16, 114, "TAP A PAD !", 9);
            return;
        }
        splash_ = false;
        const bool playing = enaga::clock::running();
        const int chosen_row = selected_[track_];

        // Top: play or stop, the tempo, REC, the track.
        if (playing) {
            for (int i = 0; i < 7; i++) canvas.rect(2 + i, 2 + i, 1, 13 - 2 * i, 15);   // a triangle
        } else {
            canvas.rect(2, 3, 11, 11, 15);                                              // a square
        }
        char bpm[16];
        label(bpm, "", tempo_, false);
        big_text(canvas, 14, 1, bpm, 15, 2);
        icon(canvas, 53, 3, track_icon(groove_.kind(track_)), kIconSize, 15);
        if (recording_ && (now_ / 250) % 2) canvas.rect(66, 5, 7, 7, 15);
        const bool global = mode_ == kOverview || fx_held_;   // the song's settings: no track, GLOBAL
        const bool hushed = !global && groove_.silent(track_);
        const char *title = global ? "GLOBAL" : groove_.solo() == track_ ? "SOLO" : hushed ? "MUTE" : track_title(groove_, track_);
        if (!global && step_held_ >= 0 && mode_ == kPlaying)   // the note editor: its page, where the track's name was
            title = arrow_at_ && now_ - arrow_at_ < 1500 ? arrow_text_   // an arrow just pressed: FORCE or DUREE
                  : step_page_ < 0 ? "EDIT" : step_page_ == 0 ? "NOTE" : step_page_ == 1 ? "REPEAT" : step_page_ == 2 ? "ROW" : "BAR";
        char drum[10] = {};
        if (!global && !hushed && mode_ == kTrack && one_drum()) {   // the pencil on one drum: its name
            const char *d = drum_name(selected_[kDrums]);
            for (int i = 0; d[i] && i < 8; i++) drum[i] = d[i];
            title = drum;
        }
        if (global) canvas.rect(53, 3, kIconSize, kIconSize, 0);
        canvas.rect(74, 1, 54, 15, hushed ? 4 : 15);
        canvas.text(76 + (8 - text_length(title)) * 3, 5, title, 0);
        if (hushed) icon(canvas, 78, 5, small_icon("@muted"), 7, 0);
        if (!global) {   // VALUE: the track's volume, always beside the name, whatever the screen
            const int v = groove_.mix_now(track_, kMixVolume), top = kTrackVolumeMax;
            const int h = (v < 0 ? 0 : v > top ? top : v) * 12 / top;
            canvas.rect(125, 2, 2, 12, hushed ? 15 : 8);
            canvas.rect(125, 14 - h, 2, h, 0);
        }
        // Another track off, or a SOLO: a mark under the name, on every screen (FX held shows them all).
        bool others = groove_.solo() >= 0;
        for (int t = 0; t < kTrackCount; t++) others = others || (t != track_ && groove_.muted_now(t));
        if (others && !hushed) for (int x = 76; x < 126; x += 4) canvas.rect(x, 13, 2, 2, 0);
        if (mode_ == kOverview || fx_held_) {
            draw_overview(canvas);
            return;
        }
        // The track's bars, the one shown bright.
        const int bars = track_bars(), pages = max_pages(), shown = page(), w = 128 / pages;
        for (int b = 0; b < pages; b++)            // the bars: shown bright, with notes grey, empty a dotted line
            if (b < bars || b == shown) canvas.rect(b * w + 1, 17, w - 2, 2, b == shown ? 15 : 5);
            else for (int x = b * w + 1; x < (b + 1) * w - 1; x += 3) canvas.pixel(x, 18, 4);
        if (bar_playing() >= 0 && bar_playing() < pages && (now_ / 120) % 2)   // the bar playing: a blinking dot
            canvas.rect(bar_playing() * w + w / 2 - 2, 16, 4, 4, bar_playing() == shown ? 0 : 15);

        // The grid: a row per sound, slice or note (high notes at the top), a bar across, its steps where they fall
        // in time (16 steps: 8 pixels each; 12: 10 or 11).
        constexpr int top = 20, row_h = 10;
        for (int line = 0; line < kRows; line++) {
            const int row = notes_up() ? kRows - 1 - line : line;
            const int y = top + line * row_h;
            const bool chosen = row == chosen_row;
            // The bar's steps as they fall in time (its stretch); past its count, the loop again, grey.
            const int bar = page() < track_bars() ? page() : 0, sb = sub(), first = step_id(bar, sb, 0);
            const int per_bar = shown_per_bar(row, bar), n = groove_.count_page(track_, row, bar, sb);
            const int ph = playing ? groove_.playhead(track_, row) : -1;
            const int head = ph >= 0 && id_bar(ph) == bar && id_sub(ph) == sb ? ph - first : -1;
            const bool unplayed = page() >= track_bars();   // a bar not played yet: what would play there, grey
            if (chosen) canvas.rect(0, y - 1, 128, row_h, 3);
            if (groove_.row_paused(track_, row)) for (int x = 0; x < 128; x += 6) canvas.rect(x, y + 4, 3, 1, 15);   // paused: dashed
            // First the held notes' tails (DUREE): a thin line from the note on, as long as it sounds.
            uint64_t tail = 0;   // the empty steps a tail crosses (no dot there)
            for (int step = 0; step < per_bar && !unplayed; step++) {
                if (step >= n || !groove_.step(track_, row, first + step)) continue;
                const float span = groove_.step_span(track_, row, first + step);
                if (span <= 1.0f) continue;
                const int x = step * 128 / per_bar, end = int(float(x) + span * 128.0f / float(per_bar));
                canvas.rect(x + 1, y + 3, (end > 128 ? 128 : end) - x - 2, 2, chosen ? 7 : 4);
                for (int s = step + 1; s < per_bar && s < 64 && s * 128 / per_bar + 4 < end; s++) tail |= uint64_t(1) << s;
            }
            for (int step = 0; step < per_bar; step++) {
                const int x = step * 128 / per_bar, w = (step + 1) * 128 / per_bar - x;
                const bool again = step >= n || unplayed;
                const bool on = groove_.step(track_, row, first + step % n);
                if (step == head) canvas.rect(x, y - 1, w, row_h, chosen ? 6 : 4);
                if (again && on) {
                    canvas.rect(x + (w > 3 ? 1 : 0), y + 2, w > 3 ? w - 2 : w, row_h - 6, 5);
                } else if (on) {
                    // An octave on the note (the black keys): an octave down, its top cut; up, its bottom; two, more.
                    const int m = groove_.movement(track_, row, kPitch, first + step % n);
                    int o = is_octave_mark_v28(m) ? m - kOctaveMarkV28 : m != kNoMovement && m % 12 == 0 ? m / 12 : 0;
                    o = o < -2 ? -2 : o > 2 ? 2 : o;
                    const int cut = (o < 0 ? -o : o) * (row_h > 9 ? 2 : 1), top = o < 0 ? cut : 0;
                    // FORCE = brightness; a note shorter than its step, narrower; ROULE = the note cut in its hits.
                    const int id = first + step % n, f = groove_.step_force(track_, row, id);
                    const uint8_t lit = uint8_t(chosen ? 5 + f * 10 / 127 : 3 + f * 6 / 127);
                    const float span = groove_.step_span(track_, row, id);
                    int bw = w > 3 ? w - 2 : w;
                    if (span > 0.0f && span < 1.0f) bw = int(float(bw) * span + 0.5f) < 2 ? 2 : int(float(bw) * span + 0.5f);
                    const int bx = x + (w > 3 ? 1 : 0) + groove_.nudge(track_, row, id) * w / 128, bh = row_h - 2 - cut;   // (DECALE: moved as much)
                    canvas.rect(bx, y + top, bw, bh, lit);
                    const int hits = groove_.step_hits(track_, row, id);
                    if (hits > 1) {   // a roll: a notch per hit where it falls (in the note, or ticks after it: DUREE ROUL)
                        const float every = groove_.step_roll_steps(track_, row, id) * 128.0f / float(per_bar * hits);
                        for (int h = 1; h < hits; h++) {
                            const int px = bx + int(float(h) * every);
                            if (px > 127) break;
                            if (px < bx + bw) canvas.rect(px, y + top + 2, 1, bh - 2, 0);
                            else canvas.rect(px, y + 2, 1, 4, lit);
                        }
                    }
                } else if (!(step < 64 && (tail >> step) & 1)) {
                    canvas.rect(x + w / 2 - 1, y + 3, 2, 2, step >= n ? 2 : (step * 4) % per_bar == 0 ? 7 : 4);
                }
            }
        }

        if (mode_ == kSongs) {
            draw_songs(canvas);
            return;
        }
        if (mode_ == kHelp) {
            draw_help(canvas);
            return;
        }
        if (mode_ == kSounds) {
            draw_sounds(canvas);
            return;
        }
        if (mode_ == kTrack) {
            draw_track(canvas);
            return;
        }
        if (mode_ != kPlaying) {
            draw_sampling(canvas);
            return;
        }

        // Under the grid, a tick under each step where the chosen drum, or the bass, has a recorded movement.
        {
            const int bar = page() < track_bars() ? page() : 0, first = step_id(bar, sub(), 0);
            const int per_bar = shown_per_bar(chosen_row, bar), n = groove_.count_page(track_, chosen_row, bar, sub());
            for (int step = 0; step < n && step < per_bar; step++)
                for (int p = 0; p < kParamCount; p++)
                    if (bar * kSteps < groove_.length(track_, chosen_row) &&
                        groove_.movement(track_, chosen_row, p, first + step) != kNoMovement) {
                        const int x = step * 128 / per_bar, w = (step + 1) * 128 / per_bar - x;
                        canvas.rect(x + (w > 3 ? 1 : 0), 100, w > 3 ? w - 2 : w, 2, 12);
                        break;
                    }
        }

        // The song's 4 blocks, a thin line along the bottom (as the bars at the top, simon): the one on the steps (edited,
        // and playing) bright, the others on grey, off dotted; asked for while playing (from the next bar): blinking.
        for (int b = 0; b < Groove::kBlocks; b++) {
            const int x = b * 32 + 1;
            const bool live = groove_.block() == b, asked = playing && groove_.block_requested() && b == block_view_;
            if (live || (asked && (now_ / 120) % 2)) canvas.rect(x, 126, 30, 2, 15);
            else if (groove_.block_enabled(b)) canvas.rect(x, 126, 30, 2, 5);
            else for (int px = x; px < x + 30; px += 3) canvas.pixel(px, 127, 4);
        }

        // Bottom: the note editor (a STEP held), a knob just turned, or the chosen sound's name, flashing when it plays.
        if (step_held_ >= 0) {
            draw_step_editor(canvas);
        } else if (now_ < free_until_ && free_knob_ >= 0) {   // a free knob turned: how to fill it
            char one[22] = "A FREE. IN A MENU,", two[22] = "TURN, THEN FUNC+A";
            one[0] = char('A' + free_knob_), two[16] = char('A' + free_knob_);
            canvas.text(2, 106, one, 15);
            canvas.text(2, 116, two, 15);
        } else if (now_ < show_until_) {
            bottom_text(canvas, shown_, 15);
        } else {
            const char *name = row_name(chosen_row);
            const uint8_t grey = now_ < flash_until_[track_][chosen_row] ? 15 : 11;
            if (page() >= track_bars()) {                  // a bar not played yet: how to have it
                char hint[22] = "BAR 1 - OK: EMPTY";
                hint[4] = char('1' + page());
                canvas.text(2, 106, hint, 15);
                canvas.text(2, 116, "FUNC+DOWN: PASTE", 15);
            } else if (track_ == kVoice3 && groove_.loop_length(chosen_row) <= 1) {
                canvas.text(2, 106, "EMPTY: PAD+REC", 15);   // how to fill it
                canvas.text(2, 116, "THEN SPEAK", 15);
            } else if (track_ != kVoice3 && is_voice(track_) && groove_.voice_length(voice_slot(track_)) == 0) {
                canvas.text(2, 106, "EMPTY: HOLD REC", 15);   // how to fill it
                canvas.text(2, 116, "THEN SPEAK", 15);
            } else if (groove_.arp_on(track_)) {           // ARPEGE on: a held note repeats, said beside its name (simon)
                char shown[17];
                int n = 0;
                while (name[n] && n < 16) shown[n] = name[n], n++;
                shown[n] = 0;
                if (n <= 7) big_text(canvas, 2, 104, shown, grey, 2);
                else canvas.text(2, 110, shown, grey);
                canvas.rect(104, 107, 23, 11, 15);
                canvas.text(107, 109, "ARP", 0);
            } else {
                bottom_text(canvas, name, grey);
            }
        }
    }

    // ---- audio context ----

    // The block is filed with its ticks and input, and the one filed kAheadBlocks blocks ago plays (app/ahead.hpp).
    void audio(const float *in, float *out, uint32_t frames) override {
        const uint32_t began = cycles_now();
        ahead_.audio_began(began);
        if (AheadJob *job = ahead_.fill()) {
            job->tick_count = enaga::clock::ticks(job->ticks, kAheadTicks);
            job->clock = enaga::clock::state();
            __builtin_memcpy(job->in, in, sizeof(float) * 2 * ENAGA_BLOCK_FRAMES);
            ahead_.publish();
        }
        if (!ahead_.starving() && ahead_.must_render() && ahead_.inline_fits()) {
            render_next();                         // the main context busy elsewhere: computed here, as before; more
            while (ahead_.must_render() && cycles_now() - began + ahead_.last_cost() < kBlockCycles - kBlockCycles / 7)
                render_next();                     // only while they fit (a backlog is the main context's)
        }
        ahead_.play(out);
        ahead_.audio_took(cycles_now() - began);
        (void)frames;
    }

    // Main context (or audio(), see Ahead): the jobs filed, computed in order.
    void render_pending() {
        // Only the jobs filed so far, then back to the main loop: overloaded for long (the processor past 100 %), the
        // main context would compute forever, its loop would stop and Enaga would drop the app (simon's crash with
        // every track on). This way the loop goes on and audio() computes what's due: clicks, never a crash.
        if (!ahead_.begin()) return;
        const uint32_t until = ahead_.queued();
        while (ahead_.rendered() != until && ahead_.may_start(cycles_now())) render_next();
        ahead_.end();
    }
    void render_next() {
        const uint32_t from = cycles_now(), audio_from = ahead_.audio_spent();
        AheadJob &job = ahead_.next();
        render_job(job.in, job.ticks, job.tick_count, job.clock, job.out, ENAGA_BLOCK_FRAMES);
        // its cost: without the audio() calls that came meanwhile (in the main context; none inside audio())
        ahead_.done(cycles_now() - from - (ahead_.audio_spent() - audio_from));
    }
    static uint32_t cycles_now() {
#ifdef __TMS320C6X__
        uint32_t c;
        __asm__ __volatile__("mvc .s2 TSCL, %0" : "=b"(c));
        return c;
#else
        return 0;
#endif
    }

    // One block's sound, from what audio() filed (what audio() itself did before the sound was computed ahead).
    void render_job(const float *in, const enaga::clock::Tick *ticks, uint32_t n, const enaga::clock::State &clock,
                    float *out, uint32_t frames) {
        float left[ENAGA_BLOCK_FRAMES] = {}, right[ENAGA_BLOCK_FRAMES] = {};
        recorder_.process(in, frames);
        if (!loop_rec_taken_ && recorder_.state() == Recorder::kRecording) {
            loop_rec_at_ = double(clock.position) + double(clock.fraction);
            loop_rec_running_ = clock.running != 0;
            loop_rec_taken_ = true;
        }
        groove_.set_clock_view(&clock);
        groove_.render(ticks, n, left, right, frames);
        groove_.set_clock_view(nullptr);
        const uint32_t fired = groove_.fired(kVoice3, kChansonRow);   // the LOOPER's pad 8 played (step or pad): its song
        if (fired != chanson_fired_) {
            chanson_fired_ = fired;
            if (chanson_ready_ && chanson_player_.ready() && !chanson_rec_) chanson_on_ = true;
        }
        if (chanson_on_) chanson_player_.render_add(left, right, int(frames), chanson_player_.rate_for(0.0f), 0.8f, 0.8f);
        if (preview_on_) preview_player_.render_add(left, right, int(frames), preview_player_.rate_for(0.0f), 0.7f, 0.7f);   // F4: a recording heard
        for (uint32_t i = 0; i < frames; i++) {
            out[2 * i] = enaga::dsp::soft_clip(left[i]);
            out[2 * i + 1] = enaga::dsp::soft_clip(right[i]);
        }
        if (export_state_ == 1) {                    // the WAV export: what comes out, as 16-bit
            int16_t pcm[2 * ENAGA_BLOCK_FRAMES];
            const uint32_t n = frames < ENAGA_BLOCK_FRAMES ? frames : ENAGA_BLOCK_FRAMES;
            const float *src = chanson_rec_ ? in : out;   // the LOOPER's song: the microphone; else what comes out
            for (uint32_t i = 0; i < 2 * n; i++) {
                const float x = src[i] * 32767.0f;
                pcm[i] = int16_t(x > 32767.0f ? 32767.0f : x < -32768.0f ? -32768.0f : x);
            }
            const uint32_t taken = export_.write(pcm, n * 4);
            export_bytes_ = export_bytes_ + taken;
            if (taken < n * 4) export_dropped_ = export_dropped_ + 1;
        } else if (export_state_ == 2) {
            export_state_ = 3;                       // no more writes: the main context closes it
        }
    }

private:
    enum Mode { kPlaying, kChoosePad, kSampling, kSongs, kOverview, kSounds, kTrack, kHelp };
    Mode help_back_ = kPlaying;               // the screen the help is about
    // A pad held while recording: from when, onto which step.
    struct Held {
        bool active;
        int track, step;
        uint32_t from;                          // the clock's position
    };

    // Rows drawn with the first at the bottom: notes (the bass, the voice's melody).
    bool notes_up() const {
        return melodic_slot(track_) >= 0 || (is_voice(track_) && groove_.voice_mode(voice_slot(track_)) != kChop);
    }
    const char *row_name(int row) const {
        static char name[16];
        if (melodic_slot(track_) >= 0) {
            note_name(groove_.note(track_, row), name);
            return name;
        }
        if (is_voice(track_)) {
            const int v = voice_slot(track_);
            if (groove_.voice_length(v) == 0) return "REC: RECORD";
            if (groove_.voice_mode(v) == kChop) return kSliceNames[row];
            note_name(groove_.note(kBass, row), name);   // the bass's names: the voice's notes, as low as the bass's
            return name;
        }
        return groove_.sample_length(row) ? "MY SND" : drum_name(row);
    }

    // Writes the music to the card, if it changed since it was last kept.
    // idle (the 5 s keep): the song is read again only if the undo list took a change since the last look (save_to
    // and the compare read 180 KB, a peak in the sound: pads played are touches, not changes), or while recording;
    // once a minute all the same. Else only the other files' serials.
    void keep_song(bool idle = false) {
        Song &now = now_song_;
        const bool look = !idle || !history_ || changes_ != kept_changes_ || (recording_ && enaga::clock::running()) || now_ - kept_look_ms_ > 60000;
        if (look) {
            kept_changes_ = changes_, kept_look_ms_ = now_;
            groove_.save_to(now, tempo_);
            if (look_part_ >= 0 && look_into_ == &now_song_) begin_look();   // (the undo list's look was using it: from its start)
        }
        const bool same = !look || same_bytes(&now, &saved_, sizeof now);
        const bool blocks = groove_.blocks_used() && !enaga::clock::running() && (!same || groove_.blocks_serial() != blocks_serial_);
        if (blocks) {                                    // the blocks too (stopped: the live one is the song file's)
            groove_.flush_block();
            if (save_bytes(kBlocksFile, groove_.block_memory(), groove_.block_bytes())) blocks_serial_ = groove_.blocks_serial();
        }
        if (groove_.strip_serial() != strip_serial_) {      // PISTE of TRK 2-4
            groove_.strip_flush();
            if (save_bytes(kStripFile, groove_.strip_memory(), Groove::strip_bytes())) strip_serial_ = groove_.strip_serial();
        }
        if (groove_.nudge_serial() != nudge_serial_) {      // DECALE
            if (save_bytes(kNudgeFile, groove_.nudge_memory(), Groove::nudge_bytes())) nudge_serial_ = groove_.nudge_serial();
        }
        if (groove_.synth_serial() != synth_serial_) {      // each drum's own synthesis
            groove_.synth_flush();
            if (save_bytes(kSynthFile, groove_.synth_memory(), Groove::synth_bytes())) synth_serial_ = groove_.synth_serial();
        }
        if (groove_.ext_serial() != ext_serial_) {         // the drums' pages past 16 steps
            groove_.ext_flush();
            if (save_bytes(kDrumFile, groove_.ext_memory(), groove_.ext_file_bytes())) ext_serial_ = groove_.ext_serial();
        }
        if (same) return;
        if (save_bytes(kSongFile, &now, sizeof now)) copy_bytes(&saved_, &now, sizeof now);
#ifdef __EMSCRIPTEN__
        if (slot() == 0) {
            g_web_song = now;
            g_web_kept++;
        }
#endif
    }

    // A knob turned while recording: its value goes on each new step the playhead reaches, until the playhead is
    // back where this go at the knob began (so the values turned in it, one after the other, all stay), or a whole
    // bar has passed since the last turn.
    struct Touch {
        bool active;
        int track, row, value, last_step, steps_left, first_step;
        bool all;                               // the drums: the whole kit
    };
    // A knob being recorded on a lane of the song's steps (synthesis, strip, colours): the hand goes on from its own
    // value (not from what plays), and keeps it on the next steps for a bar, as touch_ does for the settings.
    enum LaneKind { kLaneSynth, kLaneStrip, kLaneTone };
    struct Lane {
        bool active;
        int kind, track, row, k, value, last_step, steps_left, first_step;
    };
    Lane &lane_touch(int kind, int track, int row, int k, int playing, int step) {
        Lane *free = nullptr;
        for (Lane &l : lanes_) {
            if (l.active && l.kind == kind && l.track == track && l.row == row && l.k == k) {
                l.last_step = step, l.steps_left = kSteps;
                return l;
            }
            if (!l.active && !free) free = &l;
        }
        if (!free) free = &lanes_[0];
        *free = {true, kind, track, row, k, playing, step, kSteps, step};
        return *free;
    }
    void keep_recording_touches() {
        for (int p = 0; p < kParamCount; p++) {
            Touch &t = touch_[p];
            if (!t.active) continue;
            const int step = groove_.playhead(t.track, t.row);
            if (!recording_ || !enaga::clock::running()) { t.active = false; continue; }
            if (step < 0 || step == t.last_step) continue;
            t.last_step = step;
            if (--t.steps_left <= 0 || step == t.first_step) { t.active = false; continue; }
            if (!t.all) { groove_.record_movement(t.track, t.row, p, step, t.value); continue; }
            for (int r = 0; r < kRows; r++)            // the whole kit: each drum on its own step
                groove_.record_movement(t.track, r, p, groove_.playhead(t.track, r), t.value);
        }
        for (int w = 0; w < kMixCount; w++) {            // a track's mix, on the song's steps
            Touch &t = mix_touch_[w];
            if (!t.active) continue;
            const int step = groove_.master_playhead();
            if (!recording_ || !enaga::clock::running()) { t.active = false; continue; }
            if (step < 0 || step == t.last_step) continue;
            t.last_step = step;
            if (--t.steps_left <= 0 || step == t.first_step) { t.active = false; continue; }
            groove_.record_mix(t.track, w, step, t.value);
        }
        for (Lane &l : lanes_) {                         // the synthesis, the strip, the colours, on the song's steps
            if (!l.active) continue;
            const int step = groove_.master_playhead();
            if (!recording_ || !enaga::clock::running()) { l.active = false; continue; }
            if (step < 0 || step == l.last_step) continue;
            l.last_step = step;
            if (--l.steps_left <= 0 || step == l.first_step) { l.active = false; continue; }
            if (l.kind == kLaneSynth) groove_.record_synth(l.track, l.row, l.k, step, l.value);
            else if (l.kind == kLaneStrip) groove_.record_strip(l.track, l.k, step, l.value);
            else groove_.record_tone(l.track, l.k, step, l.value);
        }
        for (int p = 0; p < kMasterAll; p++) {           // the global effects, on the song's steps
            Touch &t = master_touch_[p];
            if (!t.active) continue;
            const int step = groove_.master_playhead();
            if (!recording_ || !enaga::clock::running()) { t.active = false; continue; }
            if (step < 0 || step == t.last_step) continue;
            t.last_step = step;
            if (--t.steps_left <= 0 || step == t.first_step) { t.active = false; continue; }
            groove_.record_master_movement(p, step, t.value);
        }
    }

    // ---- recording a sound ----
    void enter_sampling() {
        mode_ = kChoosePad;
        restore_ = false;
        open_mic();
    }
    // The chosen voice track's own sound, recorded at once (each voice has its own; the others stay as they are).
    void record_voice() {
        if (!is_voice(track_)) { show_text("VOICE: TRK 5 6 7"); return; }
        if (track_ == kVoice3 && selected_[kVoice3] == kChansonRow) { begin_chanson(); return; }
        if (track_ == kVoice3) note_loop_start();
        enter_sampling();
        sample_pad(-1);
    }
    // The LOOPER: where its recording starts is taken by audio() (the transport's position then).
    void note_loop_start() { loop_rec_taken_ = false; }
    void leave_sampling() {
        if (mode_ == kSampling) recorder_.cancel();
        mode_ = kPlaying;
    }
    // Records onto a drum pad (row), or for the voice (-1).
    void sample_pad(int row) {
        if (row >= 0) selected_[kDrums] = row;
        if (row >= 0 && restore_) {                        // the pad's own drum again
            groove_.set_sample_length(row, 0);
            forget_sound(row);
            mode_ = kPlaying;
            show_text("FACTORY SOUND");
            groove_.hit(kDrums, row, 75);
            return;
        }
        sample_row_ = row;
        sample_voice_ = is_voice(track_) ? track_ : kVoice;
        sampling_since_ = now_;
        // Recording from now (the pad, or FUNC + REC for a voice), until the sound has come and gone.
        if (row < 0) recorder_.arm(sample_voice_ == kVoice3 ? kLoopMaxFrames : kVoiceMaxFrames, 72000, true);   // a voice: up to 6 s (LOOPER 16), pauses up to 1.5 s
        else recorder_.arm(kRecordMaxFrames, 24000, true);
        mode_ = kSampling;
    }
    void watch_sampling() {
        if (mode_ != kSampling) return;
        const Recorder::State st = recorder_.state();
        if (st == Recorder::kWaiting && now_ - sampling_since_ > kWaitMs) recorder_.stop();   // gives up: kIdle
        if (st == Recorder::kIdle && now_ - sampling_since_ > 50) {
            mode_ = kPlaying;
            show_text(mic_inside_ ? "NO SOUND" : "HEADSET!");
        }
        if (st != Recorder::kDone) return;
        if (!recorder_.heard()) {              // only the room's noise: nothing to keep
            mode_ = kPlaying;
            show_text(mic_inside_ ? "NO SOUND" : "HEADSET!");
            return;
        }
        if (sample_row_ < 0 && sample_voice_ == kVoice3) { keep_loop(selected_[kVoice3]); return; }
        if (sample_row_ < 0) { recording_ = false; keep_voice(); return; }
        const int row = sample_row_;
        groove_.set_sample_length(row, 0);
        const uint32_t n = trim(recorder_.data(), recorder_.length(), groove_.sample_frames(row), kRecordMaxFrames);
        groove_.set_sample_length(row, n);
        mode_ = kPlaying;
        if (n == 0) { show_text("NO SOUND"); return; }
        show_text(save_sound(row, groove_.sample_frames(row), n, file_) ? "SAVED !" : "NO CARD");
        groove_.hit(kDrums, row, 80);         // hear it
    }
    // The LOOPER's new loop: trimmed (the steps set it in time), played whole (DEBUT, FIN as made), kept on the card.
    // The LOOPER's new loop, in time as it was played: playing, it starts on the first beat of the bar after REC
    // (what came before is cut, the silence after kept) and goes on that bar's first step, as whole bars; stopped,
    // from REC, on step 1. Its other notes go; it plays from there, round and round to the next. DEBUT moves it
    // against that step. The track grows (up to 4 bars, repeating) if the loop is longer. Kept on the card.
    static double up(double x) {               // (no libc: ceil)
        const double whole = double(int64_t(x));
        return whole < x ? whole + 1.0 : whole;
    }
    void keep_loop(int row) {
        mode_ = kPlaying;
        recording_ = false;                    // what is turned next is a setting, not a movement
        groove_.stop_loop(row);
        groove_.set_loop_length(row, 0);
        const int per_bar = groove_.steps_per_bar(kVoice3, 0), was = groove_.length(kVoice3, 0);
        const double bar_ticks = double(enaga::clock::sixteenth_ticks) * kSteps;
        const double bar_frames = 240.0 / double(tempo_ < 1 ? 1 : tempo_) * double(ENAGA_SAMPLE_RATE);
        int32_t shift = 0;
        int step = 0;
        if (loop_rec_running_ && loop_rec_taken_) {
            const double at = loop_rec_at_, bar = up(at / bar_ticks - 1e-6);
            shift = -int32_t((bar * bar_ticks - at) / bar_ticks * bar_frames);
            const int bars = was / per_bar < 1 ? 1 : was / per_bar;
            step = int(uint64_t(bar) % uint64_t(bars)) * per_bar;
        }
        uint32_t n = keep_in_time(recorder_.data(), recorder_.length(), groove_.loop_frames(row), kLoopMaxFrames, shift);
        if (n > 0) {                           // whole bars (silence to the end of the last), as far as there is room
            const uint32_t whole = uint32_t(up(double(n) / bar_frames) * bar_frames);
            for (uint32_t i = n; i < whole && i < kLoopMaxFrames; i++) groove_.loop_frames(row)[i] = 0.0f;
            n = whole < kLoopMaxFrames ? whole : kLoopMaxFrames;
        }
        groove_.set_loop_length(row, n);
        wave_key_[0] = 0xffffffffu;
        if (n == 0) { show_text("NO SOUND"); return; }
        for (int p : {int(kStart), int(kEnd), int(kDrumPan)}) {
            groove_.set_param(kVoice3, row, p, kParamStart[kVoice3][p]);
            groove_.clear_movements(kVoice3, row, p);
        }
        // No bars added: the track keeps its own; the note on its step lasts as long as the sound (DUREE), and
        // goes round again if it is made longer.
        const int lasts = int(double(n) / bar_frames * double(per_bar) + 0.5);
        groove_.clear_movements(kVoice3, row, kLength);
        for (int st = 0; st < kMaxSteps; st++) groove_.set_step(kVoice3, row, st, false);
        groove_.set_step(kVoice3, row, step, true);
        groove_.record_movement(kVoice3, row, kLength, step, note_length_of(lasts < 1 ? 1 : lasts));
        show_text(save_wav(kLoopFile[row], groove_.loop_frames(row), n, file_) ? "SAVED !" : "NO CARD");
        if (!enaga::clock::running()) audition(kVoice3, row);   // hear it (playing: on its step)
    }
    // The voice's new recording: trimmed, cut into slices, kept on the card.
    void keep_voice() {
        mode_ = kPlaying;
        const int v = voice_slot(sample_voice_);
        groove_.set_voice_length(0, v);
        const uint32_t n = trim(recorder_.data(), recorder_.length(), groove_.voice_frames(v), kVoiceMaxFrames);
        if (v == 0) for (int r = 0; r < kRows; r++) groove_.set_split_cut(r, 0);   // a new sound: cut anew
        uint32_t starts[kRows];
        find_slices(groove_.voice_frames(v), n, starts, kRows);
        groove_.set_slices(starts, v);
        groove_.set_voice_length(n, v);
        wave_length_[v] = 0xffffffffu;
        wave_key_[0] = 0xffffffffu;
        if (n == 0) { show_text("NO SOUND"); return; }
        for (int r = 0; r < kRows; r++)                // a new sound: each pad plays all of its piece again
            for (int p : {int(kStart), int(kEnd)}) {
                groove_.set_param(sample_voice_, r, p, kParamStart[sample_voice_][p]);
                groove_.clear_movements(sample_voice_, r, p);
            }
        show_text(save_wav(kVoiceFile[v], groove_.voice_frames(v), n, file_) ? "SAVED !" : "NO CARD");
        audition(sample_voice_, groove_.voice_mode(v) == kChop ? 0 : 5);   // hear it
    }

    // HOME: every track on a line, in the upper pads' order: its name (lit as it plays) and its notes in the bar
    // playing, all its rows together, with the playheads.
    void draw_overview(enaga::Canvas &canvas) {
        const bool playing = enaga::clock::running();
        constexpr int left = 28, width = 100;
        for (int i = 0; i < kTrackCount; i++) {
            const int t = kTrackOrder[i], y = 19 + i * 15;
            bool lit = false;
            for (int r = 0; r < kRows; r++) lit = lit || now_ < flash_until_[t][r];
            if (lit) canvas.rect(0, y, 26, 11, 15);
            const bool muted = groove_.silent(t);
            const uint8_t grey = lit ? 0 : muted ? 3 : 12;   // (no track chosen here: the whole song)
            icon(canvas, 2, y, track_icon(groove_.kind(t)), kIconSize, grey);
            if (groove_.muted_now(t)) canvas.rect(0, y + 5, 26, 1, 15);   // crossed out
            if (groove_.paused(t)) for (int x = 0; x < 26; x += 4) canvas.rect(x, y + 5, 2, 1, 15);   // paused: dashed
            if (groove_.solo() == t) { canvas.rect(0, y - 1, 2, 13, 15); canvas.rect(24, y - 1, 2, 13, 15); }   // SOLO: framed
            const char number[2] = {char('1' + i), 0};       // as on the upper pads: TRK 1 to 7
            canvas.text(17, y + 2, number, grey);
            for (int r = 0; r < kRows; r++) {
                const int per_bar = groove_.steps_per_bar(t, r), length = groove_.length(t, r);
                const int head = playing ? groove_.playhead(t, r) : -1;
                const int first = head >= 0 ? head / per_bar * per_bar : 0;
                for (int s = 0; s < per_bar; s++) {
                    const int x = left + s * width / per_bar, w = left + (s + 1) * width / per_bar - x;
                    if (first + s >= length) continue;
                    if (first + s == head && (r == 0 || t == kDrums)) canvas.rect(x, y, w, 11, 4);
                    if (groove_.step(t, r, first + s)) canvas.rect(x + (w > 3 ? 1 : 0), y + 2, w > 3 ? w - 2 : w, 7, muted ? 4 : 13);
                }
            }
        }
        draw_blocks(canvas);
        if (now_ < show_until_) {                     // a knob turned: its value, over the last track a moment
            canvas.rect(0, 114, 128, 14, 0);
            canvas.text(2, 117, shown_, 15);
        }
    }
    // The 4 blocks of 4 bars along the bottom: on (filled) or off (outline), the one playing bright, the one the
    // keys are on framed, the one copied dotted.
    void draw_blocks(enaga::Canvas &canvas) {
        const bool playing = enaga::clock::running();
        if (playing && !groove_.block_requested() && now_ - block_chosen_ > 1500) block_view_ = groove_.block();   // follows the song
        for (int b = 0; b < Groove::kBlocks; b++) {
            const int x = 2 + b * 31, y = 122;
            const bool on = groove_.block_enabled(b), now = playing && groove_.block() == b;
            canvas.rect(x, y, 29, 6, now ? 15 : on ? 7 : 3);
            if (!on) canvas.rect(x + 1, y + 1, 27, 4, 0);
            if (b == block_view_) {
                canvas.rect(x - 1, y - 1, 31, 1, 15);
                canvas.rect(x - 1, y + 6, 31, 1, 15);
            }
            if (b == block_clip_) canvas.rect(x + 13, y + 2, 3, 2, now ? 0 : 15);
        }
    }
    // GLOBAL: the keys under the screen choose a block (stopped: it is the one on the steps now), OK turns it on or
    // off, VALUE pushed copies it, then pastes it on another (the same again: forget the copy).
    void block_select(int by) {
        block_view_ = (block_view_ + by + Groove::kBlocks) % Groove::kBlocks;
        block_chosen_ = now_;
        if (!enaga::clock::running()) {
            if (groove_.block() != block_view_) { groove_.select_block(block_view_); forget_history(); }
            show_value("BLOCK", block_view_ + 1, false);
        } else {                                   // playing: the block shown is the one that plays, from the next bar
            if (groove_.block() != block_view_) groove_.request_block(block_view_);
            show_value("BLOCK", block_view_ + 1, false);
        }
    }
    void block_toggle() {
        if (!groove_.toggle_block(block_view_)) { show_text("NEED ONE"); return; }
        show_text(groove_.block_enabled(block_view_) ? "BLOCK ON" : "BLOCK OFF");
    }
    // GLOBAL, FUNC + UP: the block shown copied; FUNC + DOWN: pasted on the block shown (as the bars on the base screen).
    void block_copy_paste(bool paste) {
        if (!paste) { block_clip_ = block_view_; show_text("BLOCK COPIED"); return; }
        if (block_clip_ < 0) { show_text("NOTHING TO PASTE"); return; }
        if (block_clip_ == block_view_) { show_text("OTHER BLOCK"); return; }
        if (!groove_.copy_block(block_clip_, block_view_)) { show_text("BLOCK PLAYING"); return; }
        if (!enaga::clock::running() && groove_.block() == block_view_) forget_history();
        show_text("BLOCK PASTED");
    }

    // FX held + a TRK pad: held, SOLO, always (only this track heard, whatever is muted; held again on it: the solo
    // ends); tapped, its track off or on again (a tap during a solo first ends the solo). Live only: never recorded
    // (simon). Nowhere else.
    void mute_track(int i, bool held) {
        const int t = kTrackOrder[i];
        if (held) {
            const bool again = groove_.solo() == t;
            groove_.set_solo(again ? -1 : t);
            show_text(again ? "SOLO OFF" : "SOLO");
            return;
        }
        if (groove_.solo() >= 0) { groove_.set_solo(-1); show_text("SOLO OFF"); return; }
        const bool off = !groove_.muted(t);
        groove_.set_muted(t, off);
        show_text(off ? "MUTE" : "UNMUTED");
    }
    // The whole song (FX): no track chosen; a TRK pad goes into one, OK back into the last one.
    bool overview_key(int key) {
        if (key >= ENAGA_KEY_STEP1 && key < ENAGA_KEY_STEP1 + kSteps) return true;   // (the steps: nothing here)
        switch (key) {
        case ENAGA_KEY_UP: case ENAGA_KEY_DOWN: case ENAGA_KEY_LEFT: case ENAGA_KEY_RIGHT: return true;
        case ENAGA_KEY_SELECT_LEFT: block_select(-1); return true;
        case ENAGA_KEY_SELECT_RIGHT: block_select(1); return true;
        case ENAGA_KEY_OK: block_toggle(); return true;
        default: return false;
        }
    }

    // The help (F3): what the keys do on the screen it was opened from; FUNC tapped alone: what FUNC changes there.
    // F3 held: the load on one screen that stays still. Each part: its cost now and its worst block since CLR (in %
    // of what one block may take; computed 2 blocks ahead, over 200 a click is heard), and where in the song the whole sound cost most.
    void draw_profile(enaga::Canvas &canvas) {
        canvas.text(2, 19, "CPU  PEAK (CLR: TO 0)", 15);
        canvas.rect(0, 28, 128, 1, 6);
        const uint32_t all = profiled_[Groove::kProfAll], blocks = profiled_blocks_;
        const float avg = float(ahead_.load_average()) * 0.1f;
        const float scale = all > 0 && blocks > 0 ? avg * float(blocks) / float(all) : 0.0f;   // % per cycle of one block
        char v[3][8], line[24];
        auto put = [&](int y, const char *name, int k) {
            label(v[0], "", int(float(profiled_[k]) / float(blocks > 0 ? blocks : 1) * scale + 0.5f), false);
            label(v[1], "", int(float(groove_.profile_peak(k)) * scale + 0.5f), false);
            int n = 0;
            for (const char *part : {name, " ", (const char *)v[0], "% PK ", (const char *)v[1], "%"})
                for (int j = 0; part[j] && n < 23; j++) line[n++] = part[j];
            line[n] = 0;
            canvas.text(2, y, line, groove_.profile_peak(k) * scale > 200.0f ? 15 : 12);   // (computed ahead: 2 blocks)
        };
        int y = 31;
        for (int i = 0; i < kTrackCount; i++, y += 8) {
            const char name[3] = {'T', char('1' + i), 0};
            put(y, name, kTrackOrder[i]);
        }
        put(y, "FX", Groove::kProfSends), y += 8;
        put(y, "MA", Groove::kProfMaster), y += 8;
        put(y, "SQ", Groove::kProfSeq), y += 8;        // the steps, the notes started, the rest
        put(y, "TT", Groove::kProfAll), y += 8;
        char total[16], top[16], clicks[16], text[40];
        label(total, "", int((ahead_.load_max(false) > 9985 ? 9985 : ahead_.load_max(false)) + 5) / 10, false);
        label(top, "", int(groove_.profile_peak_step() + 1), false);
        label(clicks, "", int(ahead_.clicks() > 999 ? 999 : ahead_.clicks()), false);
        int n = 0;   // (21 letters at most, the worst being "MAX400 PAS16 CLIC999": every digit seen, simon)
        for (const char *part : {"MAX", (const char *)total, " STP", groove_.profile_peak_step() >= 0 ? (const char *)top : "-", " CLK", (const char *)clicks})
            for (int j = 0; part[j] && n < 39; j++) text[n++] = part[j];
        text[n] = 0;
        canvas.text(2, y + 2, text, 15);
    }
    void draw_help(enaga::Canvas &canvas) {
        canvas.rect(0, 18, 128, 110, 0);
        if (help_profile_) { draw_profile(canvas); return; }
        static const char *const kDrumsH[] = {"DRUMS (TRK1)", "PAD: PLAYS A SOUND", "UP/DOWN: ROW (SOUND)",
            "STEP: PUT A NOTE", "STEP HELD: EDIT", "PAD HELD: THIS SOUND", "OCTAVE <>: STEP 17-64", "CLR HELD: THE BAR",
            "VALUE: TRACK MIX", "TRK AGAIN: MENU", nullptr};
        static const char *const kMelodicH[] = {"INSTRUMENT (TRK2-4)", "PAD: PLAYS A NOTE", "STEP: PUTS THE NOTE", "STEP HELD: EDIT",
            "OCTAVE <>: PADS", "TRK AGAIN: MENU", "F8: BASS/PIANO/PAD",
            "CLR 1X ROW 2X AUTOS", "CLR HELD: THE BAR", "VALUE: TRACK MIX", nullptr};
        static const char *const kVoiceH[] = {"VOICES (TRK5-7)", "PAD: PLAYS THE SOUND", "PAD+REC: RECORD", "STEP: PUT THE PAD",
            "STEP HELD: EDIT", "F8: SOUND IN DETAIL", "TRK AGAIN: MENU", "CLR 1X ROW 2X AUTOS", "CLR HELD: THE BAR",
            "VALUE: TRACK MIX", "LOOPER PAD 8: SONG", nullptr};
        static const char *const kGroupH[] = {"A GROUP A-D", "TRK AGAIN: TRACK >", "  SYNTH > MIDI", "TURN: SET", "REC+PLAY: RECORDS",
            "  THE MOTION", "CLR 1X: AUTOMATIONS", "A-D HELD: DEFAULT", "SAME A-D: CLOSE", "TRK HELD: SEQUENCE", nullptr};
        static const char *const kStepH[] = {"EDIT (STEP HELD)", "UP/DOWN: VELOCITY", "< >: GATE", "PRESS A LETTER:", "A NOTE: PITCH", "  SHIFT (VOICE: START", "  END IN THE SOUND)",
            "B REPEAT: ROLL", "C ROW: STEP STRETCH", "  SHIFT MIRROR", "D BAR: SHIFT", "  TRANSPOSE MIRRORS", "SHIFT: THE END", "  WRAPS TO START", "LET GO OF STEP: DONE",
            "CLR: CLEARS SETTING", nullptr};
        static const char *const kBaseF[] = {"FUNC (SHORTCUTS)", "UP: COPY BAR", "DOWN: PASTE BAR",
            "CLR: UNDO", "OK: REDO", "A-D: GETS THE LAST", "  SETTING TURNED", "A-D HELD: FREES IT", "REC: RECORD THE", "  OUTPUT (THEN PLAY)", nullptr};
        static const char *const kTrackH[] = {"PENCIL (F8): INSTR", "TRK2-4: ALL SOUNDS", "UP/DOWN: ONE BY ONE", "< >: FAMILY", "OK: PICK + LISTEN",
            "DRUM PAD: PAD SOUND", "PENCIL HELD: SOUNDS", "PENCIL: BACK", nullptr};
        static const char *const kTrackVoiceH[] = {"PENCIL (F8): SOUND", "ALL: THE LIST OF 8", "PAD: SOUND+SETTINGS", "A VOLUME  B START",
            "C END  D PITCH", "SPLIT: < > A CUT", "REC: RECORD", "PENCIL HELD: SOUNDS", "PENCIL: BACK", nullptr};
        static const char *const kOverH[] = {"GLOBAL (F7)", "TRK: MUTE, HELD: SOLO", "(THE PADS PLAY)", "A-D PUSHED: GROUPS", "  OF THE SONG", "A-D ALONE: FREE", "UNDER SCREEN: BLOCK", "  (4 BLOCKS)", "OK: BLOCK ON/OFF", "FUNC+UP: COPY BLOCK",
            "FUNC+DOWN: PASTE BLK", nullptr};
        static const char *const kSongsH[] = {"SONGS (F4)", "STEP OR OK: OPEN", "FUNC+OK: COPY HERE", "CLR HELD: CLEAR",
            "REC: EXPORT WAV", "UNDER SCREEN: RECS", "  OK: LISTEN", "  TRK5-7: LOAD", "  A: START (SECONDS)", "  VALUE: RENAME", nullptr};
        static const char *const kSoundsH[] = {"SOUNDS (F8 HELD)", "THE RECORDED SOUNDS", "UP/DOWN: PICK", "OK: LISTEN",
            "CLR HELD: CLEAR", "PENCIL: BACK", nullptr};
        static const char *const kOverF[] = {"FUNC (GLOBAL)", "UP: COPY BLOCK", "DOWN: PASTE BLOCK", "CLR: UNDO", "OK: REDO", "A-D: GETS THE LAST",
            "  SETTING TURNED", "A-D HELD: AS BEFORE", "REC: RECORD THE", "  OUTPUT (THEN PLAY)", nullptr};
        static const char *const kSongsF[] = {"FUNC (SONGS)", "OK: COPIES THE SONG", "  OPEN, HERE", nullptr};
        static const char *const kTrackF[] = {"FUNC (PENCIL)", "TRK2-4, A-D: GETS", "  THE LAST SETTING", "  TURNED",
            "REC: RECORD THE", "  OUTPUT (THEN PLAY)", nullptr};
        static const char *const kNoF[] = {"FUNC", "NO SHORTCUT", "  ON THIS SCREEN", nullptr};
        const char *const *lines = kMelodicH;
        if (help_func_) lines = help_back_ == kOverview ? kOverF : help_back_ == kSongs ? kSongsF : help_back_ == kTrack ? kTrackF
            : help_back_ == kSounds ? kNoF : kBaseF;
        else if (help_back_ == kTrack) lines = is_voice(track_) ? kTrackVoiceH : kTrackH;
        else if (help_back_ == kOverview) lines = kOverH;
        else if (help_back_ == kSongs) lines = kSongsH;
        else if (help_back_ == kSounds) lines = kSoundsH;
        else if (step_held_ >= 0) lines = kStepH;
        else if (bank_ >= 0) lines = kGroupH;
        else if (track_ == kDrums) lines = kDrumsH;
        else if (is_voice(track_)) lines = kVoiceH;
        icon(canvas, 2, 19, small_icon(help_func_ ? "@func" : "@help"), 7, 15);
        canvas.text(11, 19, lines[0], 15);
        canvas.rect(0, 28, 128, 1, 6);
        for (int i = 1; lines[i] && i < 11; i++) canvas.text(2, 22 + i * 9, lines[i], 12);
        // The processor, measured: the audio's load now (about the last third of a second) and its highest since the
        // app started, in % of what it may take, and the clicks heard because it ran out of time (0: none).
        // (20 letters at most: the screen holds 21)
        char now[16], top[16], clicks[16], line[40];
        label(now, "", int((ahead_.load_average() > 9985 ? 9985 : ahead_.load_average()) + 5) / 10, false);
        label(top, "", int((ahead_.load_peak() > 9985 ? 9985 : ahead_.load_peak()) + 5) / 10, false);
        label(clicks, "", int(ahead_.clicks() > 999 ? 999 : ahead_.clicks()), false);
        int n = 0;   // ("CPU100 MAX400 CLIC999" at worst: 21)
        for (const char *part : {"CPU", (const char *)now, " MAX", (const char *)top, " CLK", (const char *)clicks})
            for (int k = 0; part[k] && n < 39; k++) line[n++] = part[k];
        line[n] = 0;
        // Every 2 s in turn: that, then what the tracks cost (TRK 1-4, then 5-7, the sends FX and the master M), in %
        // of what the processor may take (measured on the unit only).
        const int page = int(now_ / 2000) % 3;
        if (page > 0 && profiled_[Groove::kProfAll] > 0) {
            const float load = float(ahead_.load_average()) * 0.1f / float(profiled_[Groove::kProfAll]);
            n = 0;
            auto add = [&](const char *name, int k) {
                char v[8];
                label(v, "", int(float(profiled_[k]) * load + 0.5f), false);
                for (const char *part : {name, (const char *)v, " "})
                    for (int j = 0; part[j] && n < 39; j++) line[n++] = part[j];
            };
            if (page == 1)
                for (int i = 0; i < 4; i++) {
                    const char name[3] = {'T', char('1' + i), 0};
                    add(name, kTrackOrder[i]);
                }
            else {
                for (int i = 4; i < kTrackCount; i++) {
                    const char name[3] = {'T', char('1' + i), 0};
                    add(name, kTrackOrder[i]);
                }
                add("FX", Groove::kProfSends);
                add("M", Groove::kProfMaster);
            }
            line[n > 0 ? n - 1 : 0] = 0;
        }
        canvas.rect(0, 119, 128, 9, 0);
        canvas.text(2, 120, line, 15);
    }

    // The songs (F4), page 1: the 16 of the bank, as the STEP keys lie (two rows of 8). A song kept on the card
    // filled, the one here framed; the arrows go through all 64 (the bank follows). Page 2 (the keys under the screen):
    // the live recordings.
    void draw_songs(enaga::Canvas &canvas) {
        canvas.rect(0, 18, 128, 110, 0);
        const int bank = song_cursor_ / kBankSlots;
        big_text(canvas, 4, 22, "SONGS", 15, 2);
        icon(canvas, 106, 22, small_icon("@folder"), 7, 15, 2);
        if (songs_page_ == 1) {
            canvas.text(4, 46, "RECORDINGS", 15);
            if (live_count_ == 0) {
                canvas.text(4, 60, live_scanning_ ? "..." : "FUNC+REC THEN PLAY", 9);
            } else {
                const int first = live_cursor_ < 3 ? 0 : live_cursor_ - 2;
                for (int k = 0; k < 4 && first + k < live_count_; k++) {
                    const int i = first + k, y = 58 + k * 9;
                    if (i == live_cursor_) canvas.rect(2, y - 1, 124, 9, 15);
                    char t[24];
                    int n = 0;
                    const char *given = i == live_cursor_ && renaming_ >= 0 ? rename_buf_ : live_label(lives_[i].name);
                    if (given) for (int c = 0; given[c] && n < 8; c++) t[n++] = given[c];
                    else for (int c = 0; lives_[i].name[c] && lives_[i].name[c] != '.' && n < 8; c++) t[n++] = lives_[i].name[c];
                    while (given && n < 8) t[n++] = ' ';
                    t[n++] = ' ';
                    if (i == live_cursor_ && renaming_ >= 0) canvas.rect(4 + 6 * renaming_, y + 7, 5, 1, 0);   // the letter changed
                    const int sec = int((lives_[i].bytes - 44) / (48000u * 4u));
                    char num[16];
                    label(num, "", sec, false);
                    for (int c = 0; num[c] && n < 20; c++) t[n++] = num[c];
                    t[n++] = 'S', t[n] = 0;
                    canvas.text(4, y, t, i == live_cursor_ ? 0 : 12);
                }
                if (preview_on_) {                       // where it is (and where it starts)
                    const uint32_t total = live_frames() ? live_frames() : 1;
                    canvas.rect(2, 109, 124, 2, 5);
                    canvas.rect(2, 109, int(124u * preview_player_.position() / total), 2, 15);
                }
                char f[24];
                label(f, "FROM (A) ", live_start_, false);
                canvas.text(4, 112, f, 9);
            }
            if (now_ < show_until_) canvas.text(4, 121, shown_, 15);
            else canvas.text(4, 121, renaming_ >= 0 ? "UP/DN LETTER  OK" : live_pick_ ? "TAP A PAD" : "OK LISTEN VALUE:NAME", 9);
            return;
        }
        for (int k = 0; k < kBankSlots; k++) {
            const int i = bank * kBankSlots + k;
            const int x = (k % 8) * 16, y = 46 + (k / 8) * 30;
            const bool here = i == slot(), kept = has_song_[i] || here;
            if (here) canvas.rect(x + 1, y, 14, 24, 15);
            if (i == song_cursor_ && (now_ / 300) % 2) canvas.rect(x + 1, y + 25, 14, 3, 15);   // the arrows' song
            canvas.rect(x + 2, y + 1, 12, 22, kept ? (here ? 15 : 8) : 0);
            if (!kept) {
                canvas.rect(x + 2, y + 1, 12, 1, 5);
                canvas.rect(x + 2, y + 22, 12, 1, 5);
                canvas.rect(x + 2, y + 1, 1, 22, 5);
                canvas.rect(x + 13, y + 1, 1, 22, 5);
            }
            char n[16];
            label(n, "", i + 1, false);
            canvas.text(x + (i + 1 < 10 ? 6 : 3), y + 4, n, kept ? 0 : 12);
            if (kept) icon(canvas, x + 4, y + 13, small_icon("NOTE"), 7, 0);   // a song is there
        }
        if (now_ < show_until_) {             // what was just done, or asked
            canvas.text(4, 110, shown_, 15);
        } else {
            canvas.text(4, 100, "OK: OPEN", 9);
            canvas.text(4, 109, "FUNC+OK: COPY HERE", 9);
            canvas.text(4, 118, "CLR HELD: CLEAR", 9);
            const char bt[21] = {'B', 'A', 'N', 'Q', 'U', 'E', ' ', char('1' + bank), ' ', '(', 'F', 'L', 'E', 'C', 'H', 'E', 'S', ')', 0, 0, 0};
            canvas.text(4, 36, bt, 9);
        }
    }

    void draw_sampling(enaga::Canvas &canvas) {
        canvas.rect(0, 18, 128, 110, 0);
        if (mode_ == kChoosePad) {
            big_text(canvas, 4, 24, restore_ ? "RESTORE" : "MIC", 15, 2);
            icon(canvas, 104, 20, restore_ ? kTrackIcons[kDrums] : kMicIcon, kIconSize, 15, 2);
            canvas.text(4, 50, "TAP A PAD", 15);
            canvas.text(4, 60, restore_ ? "TO PUT BACK" : "THEN MAKE A SOUND", 15);
            canvas.text(4, 70, restore_ ? "ITS FACTORY SOUND" : "RIGHT AWAY", 15);
            canvas.text(4, 90, restore_ ? "CLR: RECORD" : "CLR: FACTORY SND", 9);
            canvas.text(4, 100, mic_inside_ ? "HEADSET MIC" : "MIC ON INPUT R", 9);
            canvas.text(4, 110, "REC: CANCEL", 9);
            return;
        }
        const bool waiting = !recorder_.heard(), voice = sample_row_ < 0;
        icon(canvas, 104, 20, kMicIcon, kIconSize, (now_ / 400) % 2 || !waiting ? 15 : 6, 2);   // the mic
        if (!mic_inside_) {                    // the built-in microphone: cut by the system without headphones
            big_text(canvas, 4, 22, "HEADSET?", 15, 2);
            canvas.text(4, 40, "THE MIC WORKS", 15);
            canvas.text(4, 50, "WITH A HEADSET", 15);
            canvas.text(4, 58, "(OR MIC INPUT R)", 9);
        } else {
            big_text(canvas, 4, 24, waiting ? (voice ? "SPEAK !" : "GO !") : "HEARING", 15, 2);
            canvas.text(4, 50, waiting ? (voice ? "SING, SPEAK..." : "MAKE A SOUND") : "STOPS BY ITSELF", 15);
        }
        // The input's level, and how much of the 2.5 s is used.
        const int level = int(recorder_.level() * 4.0f * 120.0f);
        canvas.rect(4, 66, 120, 10, 3);
        canvas.rect(4, 66, level > 120 ? 120 : level, 10, 15);
        canvas.rect(4, 84, 120, 6, 3);
        canvas.rect(4, 84, int(recorder_.progress() * 120.0f), 6, 11);
        canvas.text(4, 100, voice ? kTrackNames[sample_voice_] : drum_name(sample_row_), 11);
        canvas.text(4, 112, "REC: DONE", 7);
    }

    const char *drum_name(int row) const { return kDrumNames[groove_.drum_kit(row)][groove_.drum_sound(row)]; }

    // A STEP key: let go at once, a note on or off there; held while a knob turns, that step's setting (as a movement
    // recorded on it, playing or not, a note there or not). CLR while held: that step's movements gone.
    bool step_at(int key, int *out) {
        const int row = selected_[track_], i = key - ENAGA_KEY_STEP1, step = row_first(row) + i;
        const int n = groove_.count_page(track_, row, page(), sub());
        if (i >= n || i >= shown_per_bar(row, page()) || step >= kStepIds) {     // past the line's steps in this bar (< >): not a step
            show_value("STEP", n, false);
            return false;
        }
        *out = step;
        return true;
    }
    void hold_step(int key) {
        int step;
        if (!step_at(key, &step)) return;
        step_key_ = key;
        step_held_ = step;
        step_turned_ = false;
        step_page_ = -1;                              // (the step editor opens on its 4 choices)
        arrow_at_ = 0;
        step_since_ = now_;
    }
    void let_go_step(int key) {
        if (key != step_key_) return;
        const bool turned = step_turned_;
        const int step = step_held_;
        step_key_ = step_held_ = -1;
        if (turned || now_ - step_since_ >= kLongMs) return;   // (held long: its settings only, the note stays as it was)
        if ((mode_ != kPlaying && mode_ != kTrack)) return;   // (the pencil too: steps placed while setting a sound)
        const int row = selected_[track_];
        if (id_bar(step) * kSteps >= groove_.length(track_, row)) extend_to(row, id_bar(step) * kSteps, track_ == kDrums ? kEmpty : kRepeat);   // (a new drum bar: empty)
        groove_.toggle_step(track_, row, step);
        if (groove_.step(track_, row, step) && groove_.nudge(track_, row, step)) groove_.set_nudge(track_, row, step, 0);   // (a note put: on time)
        if (groove_.step(track_, row, step)) {
            mark_octave(track_, row, step);
            put_touch(row, step);
        }
        fit_bars(row, step);
        if (groove_.step(track_, row, step) && !enaga::clock::running()) {
            groove_.hit(track_, row, 75);
            if (groove_.kind(track_) != kBass && track_ != kDrums) {   // held a moment, to hear it
                if (preview_.active) end_preview();
                preview_ = {true, track_, row, now_ + kPreviewMs};
            } else {
                groove_.release(track_, row);   // a bass note: just a short one, to hear it
            }
        }
    }
    // ---- CLR, the same everywhere it clears: once, what is chosen; twice, the automations; held, everything.
    //   - The base screen (and SON): once, the chosen line's notes (bar shown if several); twice, the track's
    //     automations; held, its settings as made (asked first; notes and automations stay).
    // First: a STEP held, its settings; a lower pad held, its notes. The same with REC on.
    void clr_key(bool down) {
        if (down) {
            if (step_held_ >= 0) { clear_step_moves(); return; }
            clr_bank_ = bank_shown() ? shown_bank() : -1;    // a group shown: CLR is about its 4
            if (pad_held_row() >= 0) {   // (the LOOPER too: its notes; CLR first then a pad: its loop)
                groove_.clear_row(track_, pad_held_row());
                show_text("SOUND DELETED");
                return;
            }
            clr_down_ = true;
            clr_long_ = false;
            clr_since_ = now_;
            clr_second_ = clr_taps_ == 1;
            clr_held_ = track_ == kVoice3;   // the LOOPER: a pad now empties its loop
            clr_used_ = false;
            show_text(clr_bank_ >= 0 ? "1X AUTOS HELD:START" : clr_second_ ? "2X: THE AUTOS" : mode_ == kOverview ? "1:4 AUTOS 2:ALL" : "1:ROW 2:AUTO H:SETS");
            show_until_ = now_ + kClrLongMs;
            return;
        }
        if (!clr_down_) return;
        clr_down_ = clr_held_ = false;
        if (clr_long_ || clr_used_) { clr_taps_ = 0; return; }
        if (clr_second_) { clr_taps_ = 0; clr_twice(); return; }
        clr_taps_ = 1;
        clr_tap_at_ = now_;
    }
    // The lists (songs, sounds, recordings): CLR held deletes the one chosen, as held clears all elsewhere.
    void list_clr() {
        list_clr_at_ = now_ + 1;
        show_text("HOLD CLR: CLEAR");
        show_until_ = now_ + kClrLongMs;
    }
    void watch_list_clr() {
        if (!list_clr_at_ || now_ + 1 - list_clr_at_ < kClrLongMs) return;
        list_clr_at_ = 0;
        ask(mode_ == kSounds ? kAskSound : songs_page_ == 1 ? kAskLive : kAskSlot);
    }
    // Asked first: what would clear a lot at once. The question stays on screen; OK does it, any other key not.
    enum Ask : int { kAskNone, kAskTrack, kAskSong, kAskSlot, kAskSound, kAskLive };
    void ask(int what) { asking_ = what; }
    void answer(bool yes) {
        const int what = asking_;
        asking_ = kAskNone;
        if (!yes) { show_text("NOTHING CLEARED"); return; }
        if (what == kAskTrack) clr_bar_now();
        else if (what == kAskSong) clr_all_now();
        else if (what == kAskSound && mode_ == kSounds) delete_sound(sound_cursor_);
        else if (what == kAskLive && mode_ == kSongs) delete_live();
        else if (what == kAskSlot && mode_ == kSongs) delete_slot(song_cursor_);
    }
    void draw_ask(enaga::Canvas &canvas) {
        static const char *const kQ[] = {"", "CLEAR THE BAR ?", "RESET SETTINGS ?", "CLEAR THE SONG ?", "DELETE SOUND ?",
                                         "DELETE RECORDING ?"};
        canvas.rect(0, 44, 128, 42, 15);
        canvas.rect(1, 45, 126, 40, 0);
        canvas.text(4, 52, kQ[asking_], 15);
        if (asking_ == kAskSong) canvas.text(4, 61, "(NOTES STAY)", 9);
        if (asking_ == kAskTrack) canvas.text(4, 61, "(ALL ITS NOTES)", 9);
        canvas.text(4, 70, "OK: YES  OTHER: NO", 12);
    }
    void watch_clr() {
        if (clr_down_ && !clr_long_ && !clr_used_ && now_ - clr_since_ >= kClrLongMs) {
            clr_long_ = true;
            clr_taps_ = 0;
            clr_held_ = false;
            clr_all();
        }
        if (clr_taps_ == 1 && !clr_down_ && now_ - clr_tap_at_ >= kDoubleMs) {
            clr_taps_ = 0;
            clr_once();
        }
    }
    // GLOBAL, no group shown: once, the 4 knobs' automations; twice or held, all the song's (nothing else).
    void clr_song(bool all, bool reset) {
        for (int k = 0; k < 4; k++) target_clear(kSongDirect[k], reset);
        if (all) for (int b = 0; b < 4; b++) for (int k = 0; k < 4; k++) target_clear(kSongGroups[b][k], reset);
        show_text(reset ? "SONG SETTINGS RESET" : all ? "SONG: AUTOS CLEARED" : "4 KNOBS: AUTOS GONE");
    }
    void clr_once() {
        if (clr_bank_ >= 0) { clear_bank(false); return; }
        if (mode_ == kOverview) { clr_song(false, false); return; }
        // The line chosen on the screen (a drum, or a note): its notes, on the bar shown when the track has several.
        const int row = selected_[track_];
        const int bar = track_bars() > 1 ? (page() < track_bars() ? page() : 0) : -1;
        const int per_bar = groove_.steps_per_bar(track_, row), length = groove_.length(track_, row);
        const int from = bar < 0 ? 0 : bar * per_bar, to = bar < 0 ? length : (bar + 1) * per_bar;
        bool had = false;
        for (int st = from; st < to && st < length; st++) {
            had = had || groove_.step(track_, row, st);
            groove_.set_step(track_, row, st, false);
        }
        if (!had) { show_text("EMPTY ROW: UP/DOWN"); return; }   // nothing there: choose another line
        char what[22] = {};
        const char *name = row_name(row), *tail = " CLEARED";
        int n = 0;
        for (int k = 0; name[k] && n < 13; k++) what[n++] = name[k];
        for (int k = 0; tail[k]; k++) what[n++] = tail[k];
        show_text(what);
    }
    void clr_twice() {
        if (clr_bank_ >= 0) { clear_bank(false); return; }
        if (mode_ == kOverview) { clr_song(true, false); return; }
        for (int r = 0; r < kRows; r++)          // the automations; the notes keep their pitch, length and force
            for (int p = 0; p < kParamCount; p++)
                if (!note_param(p)) groove_.clear_movements(track_, r, p);
        for (int w = 0; w < kMixCount; w++) groove_.clear_mix_movements(track_, w);
        for (int k = 0; k < kToneSettings; k++) groove_.clear_tone_movements(track_, k);
        for (int r = 0; r < kRows; r++) for (int k = 0; k < Groove::kMelodicSynth; k++) groove_.clear_synth_movements(track_, r, k);
        for (int k = 0; k < Groove::strip_count(track_); k++) groove_.clear_strip_movements(track_, k);
        groove_.clear_mute_movements(track_);
        show_text("TRACK: AUTOS CLEARED");
    }
    // CLR held: a group's 4 at once; anything bigger asks first (OK yes, any other key no).
    void clr_all() {
        if (clr_bank_ >= 0) { clear_bank(true); return; }
        if (mode_ == kOverview) { ask(kAskSong); return; }
        ask(kAskTrack);                          // the bar shown, every line (the settings: A-D held, group by group)
    }
    // Every line's notes on the bar shown (the whole track when it has one bar), as CLR once does for one line.
    void clr_bar_now() {
        const int bars = track_bars(), bar = bars > 1 ? (page() < bars ? page() : 0) : -1;
        for (int row = 0; row < kRows; row++) {
            const int per_bar = groove_.steps_per_bar(track_, row), length = groove_.length(track_, row);
            const int from = bar < 0 ? 0 : bar * per_bar, to = bar < 0 ? length : (bar + 1) * per_bar;
            for (int st = from; st < to && st < length; st++) groove_.set_step(track_, row, st, false);
        }
        show_text("BAR CLEARED");
    }
    void clr_all_now() {
        if (mode_ == kOverview) clr_song(true, true);   // the song's settings (its notes stay)
    }

    void clear_step_moves() {
        for (int r = 0; r < kRows; r++)
            if (turns_row(r))
                for (int p = 0; p < kParamCount; p++) groove_.clear_movement(track_, r, p, step_held_);
        if (groove_.steps_per_bar(track_, selected_[track_]) == kSteps)
            for (int w = 0; w < kMixCount; w++) groove_.clear_mix_movement(track_, w, step_held_);
        for (int k = 0; k < kToneSettings; k++) groove_.clear_tone_movement(track_, k, step_held_);
        synth_copy(track_, -1, step_held_);
        for (int r = 0; r < kRows; r++) if (turns_row(r)) groove_.set_nudge(track_, r, step_held_, 0);   // (DECALE: on time)
        step_turned_ = true;
        show_text("STEP SETTINGS CLEARED");
    }

    // The drums' settings: the whole kit together, or only the drum whose pad is held (as its value shown). The
    // other tracks have one set of settings each.
    bool one_drum() const {
        if (track_ != kDrums) return false;
        if (menu_synth() || force_one_) return true;                        // SYNTHESE: the drum chosen (last touched), never the whole kit
        if (mode_ == kTrack && drum_one_ >= 0) return true;   // the pencil: the drum chosen last (TRK 1: all again)
        for (int r = 0; r < kRows; r++) if (pad_down_[r]) return true;
        return false;
    }
    // A roll's three (ROULEMENT, DUREE ROUL, PENTE ROUL): a line's own, never the whole kit at once (the drum chosen).
    bool roll_param(int p) const { return (p == kRoll || p == kShape || p == kReverse) && !is_voice(track_); }
    bool turns_row(int row, int p) const { return roll_param(p) ? row == selected_[track_] : turns_row(row); }
    bool turns_row(int row) const {
        if (all_pads()) return true;
        if (step_held_ >= 0 && mode_ == kPlaying) return row == selected_[track_];   // a STEP held: that line's note only
        return track_ != kDrums || one_drum() ? row == selected_[track_] : true;
    }
    // A voice's F8 page with no pad chosen (opened, or its TRK again): A-D set all 8 pads; a pad chosen: that one.
    bool all_pads() const { return mode_ == kTrack && track_page_ == 3 && is_voice(track_) && drum_one_ < 0 && pad_held_row() < 0; }
    // A setting's value now: its movement on the step playing (while it plays), else the setting.
    int value_now(int row, int p) const {
        if (step_held_ >= 0) {                   // a STEP held: that step's (a note's own pitch: over HAUTEUR)
            const int m = groove_.movement(track_, row, p, step_held_);
            if (p == kPitch) return m != kNoMovement ? m : 0;
            if (p == kLength) return groove_.step_value(track_, row, p, step_held_);
            return m != kNoMovement ? m : groove_.param(track_, row, p);
        }
        if (note_param(p)) return groove_.param(track_, row, p);   // (the track's knob over the notes': no automation)
        const int step = groove_.playhead(track_, row);
        if (enaga::clock::running() && step >= 0 && step < kMaxSteps) {
            const int m = groove_.movement(track_, row, p, step);
            if (m != kNoMovement) return m;
        }
        return groove_.param(track_, row, p);
    }
    // Whether a setting has movements (on the drums turned: any of them).
    bool moving(int p) const {
        for (int r = 0; r < kRows; r++) {
            if (!turns_row(r, p)) continue;
            for (int st = 0; st < kMaxSteps; st++) {
                const int m = groove_.movement(track_, r, p, st);
                if (m != kNoMovement && !note_param(p)) return true;   // (a note's pitch, length, force: not an automation)
            }
        }
        return false;
    }
    void clear_moves(int p) {
        for (int r = 0; r < kRows; r++) {
            if (!turns_row(r, p)) continue;
            if (!note_param(p)) groove_.clear_movements(track_, r, p);   // (HAUTEUR, DUREE, FORCE: the notes' own stay)
        }
    }
    void reset_param(int p) {
        if (track_ == kDrums && !one_drum() && !roll_param(p)) { groove_.set_kit(p, 0); return; }   // the kit's knob back to nothing over the drums (theirs stay)
        for (int r = 0; r < kRows; r++)
            if (turns_row(r, p)) {
                groove_.set_param(track_, r, p, kParamStart[groove_.kind(track_)][p]);
                last_turned_[track_][param_row(track_, r, p)][p] = kParamStart[groove_.kind(track_)][p];
            }
        clear_moves(p);
    }

    // A setting turned: of the track (the drums: the whole kit, or the drum held). Recording while it plays: the
    // movement goes on the step playing, starting from what that step plays now. Otherwise the setting itself
    // changes, and its movements are gone.
    // The lowest a setting goes on this track: ROULE (DEBUT's place off the voices) from 0.
    int param_floor(int p) const { return (p == kRoll || p == kShape) && !is_voice(track_) ? 0 : kParamMin[p]; }
    // ROULE shows as a number of hits, 1 (none) to 8: 16 steps of the setting each.
    bool roll_count(int p) const { return p == kRoll && !is_voice(track_); }
    static int hits_of(int v) { return v < 0 ? 1 : 1 + v * 8 / (kFineMax + 1); }
    // DUREE ROUL shows as a number of steps, 1 (within the step) to 16 (a bar), as the engine rounds it (roll_steps).
    bool steps_count(int p) const { return p == kShape && !is_voice(track_); }
    static int steps_of(int v) { return roll_steps(v); }
    static int steps_value(int s) { return ((s - 1) * kFineMax + 7) / 15; }
    int shown(int p, int v) const { return roll_count(p) ? hits_of(v) : steps_count(p) ? steps_of(v) : v; }
    void turn(int p, int delta, const char *name, bool sign) {
        if (roll_count(p)) {          // by one hit
            const int m = groove_.movement(track_, selected_[track_], p, step_held_ >= 0 ? step_held_ : 0);
            const int cur = step_held_ >= 0 && m != kNoMovement ? m : groove_.param(track_, selected_[track_], p);
            int h = hits_of(cur) + (delta > 0 ? 1 : -1);
            h = h < 1 ? 1 : h > 8 ? 8 : h;
            delta = (h - 1) * 16 - (cur < 0 ? 0 : cur);
            if (delta == 0) delta = 0;
        } else if (steps_count(p)) {  // by one step
            const int m = groove_.movement(track_, selected_[track_], p, step_held_ >= 0 ? step_held_ : 0);
            const int cur = step_held_ >= 0 && m != kNoMovement ? m : groove_.param(track_, selected_[track_], p);
            int s = steps_of(cur) + (delta > 0 ? 1 : -1);
            s = s < 1 ? 1 : s > 16 ? 16 : s;
            delta = steps_value(s) - (cur < 0 ? 0 : cur);
        } else if (kParamMax[p] - kParamMin[p] > 20 && !exact_turn_) delta *= accel(kParamMax[p] - kParamMin[p]);   // wide ranges: faster when turned fast
        const int row = selected_[track_], step = groove_.playhead(track_, row);
        if (step_held_ >= 0) {                   // a STEP held: that step's setting, as a movement on it
            const int m = groove_.movement(track_, row, p, step_held_) == kNoMovement ? kNoMovement : groove_.step_value(track_, row, p, step_held_);
            int v = (p == kPitch ? value_now(row, p) : p == kLength ? groove_.step_value(track_, row, p, step_held_)
                     : m != kNoMovement ? m : groove_.param(track_, row, p)) + delta;   // (HAUTEUR: the note's own, over the track's)
            const int lowest = p == kLength ? 1 : param_floor(p);
            v = v < lowest ? lowest : v > kParamMax[p] ? kParamMax[p] : v;
            if (p == kLength) sign = false;      // (a note's length; the track's DUREE is the signed multiplier)
            for (int r = 0; r < kRows; r++)
                if (turns_row(r, p)) groove_.record_movement(track_, r, p, step_held_, v);
            step_turned_ = true;
            show_value(name, shown(p, v), sign);
            return;
        }
        const bool all = track_ == kDrums && !one_drum() && !roll_param(p);
        if (all) {                               // the kit (no drum held): over each drum's own, never erasing it (simon)
            groove_.set_kit(p, groove_.kit(p) + delta);
            show_value(name, groove_.kit(p), true);
            return;
        }
        // FORCE and DUREE turned (no STEP held): the track's multiplier over every note's own (each note keeps the force
        // and length it was played with, simon), never written on the steps nor erasing them, REC or not.
        const bool over_notes = note_param(p);   // (HAUTEUR too: it transposes the notes, each keeps its own pitch)
        if (recording_ && enaga::clock::running() && step >= 0 && !over_notes) {
            const Touch &was = touch_[p];
            const bool going_on = was.active && was.track == track_ && was.row == row && was.all == all;
            const int m = groove_.movement(track_, row, p, step) == kNoMovement ? kNoMovement : groove_.step_value(track_, row, p, step);
            // The hand first: a knob being turned goes on from its own value, not from what the song plays.
            int v = (going_on ? was.value : m != kNoMovement ? m : last_turned_[track_][param_row(track_, row, p)][p]) + delta;
            v = v < param_floor(p) ? param_floor(p) : v > kParamMax[p] ? kParamMax[p] : v;
            for (int r = 0; r < kRows; r++) {
                if (!turns_row(r, p)) continue;
                groove_.record_movement(track_, r, p, groove_.playhead(track_, r), v);
                last_turned_[track_][param_row(track_, r, p)][p] = v;
            }
            touch_[p] = {true, track_, row, v, step, kSteps, going_on ? was.first_step : step, all};   // and on the next steps
            show_value(name, shown(p, v), sign);
        } else {                                 // not recording: the setting, and its movements are gone
            int v = groove_.param(track_, row, p) + delta;
            v = v < param_floor(p) ? param_floor(p) : v;
            for (int r = 0; r < kRows; r++) {
                if (!turns_row(r, p)) continue;
                groove_.set_param(track_, r, p, v);
                last_turned_[track_][param_row(track_, r, p)][p] = groove_.param(track_, r, p);
            }
            if (!over_notes && moving(p)) {
                clear_moves(p);                  // (HAUTEUR: the notes' octaves stay, clear_moves keeps them)
                show_text("AUTO CLEARED");
            } else {
                show_value(name, shown(p, groove_.param(track_, row, p)), sign);
            }
        }
    }

    // ENVERS, a switch: the value now (the step's movement while recording) the other way round.
    void flip_reverse() {
        const int row = selected_[track_], step = groove_.playhead(track_, row);
        int now = groove_.param(track_, row, kReverse);
        if (recording_ && enaga::clock::running() && step >= 0) {
            const int m = groove_.movement(track_, row, kReverse, step);
            now = m != kNoMovement ? m : last_turned_[track_][param_row(track_, row, kReverse)][kReverse];
        }
        turn(kReverse, now > 0 ? -1 : 1, "REVERSE", false);
        const int v = recording_ && enaga::clock::running() && step >= 0
                    ? groove_.movement(track_, row, kReverse, step) : groove_.param(track_, row, kReverse);
        if (now_ < show_until_ && shown_[0] == 'R' && shown_[2] == 'V' && shown_[3] == 'E') show_text(v > 0 ? "REVERSE: ON" : "REVERSE: OFF");
    }

    // Bars: a row's (its length over its steps per bar), the track's (its longest row's).
    int row_bars(int row) const {
        const int per_bar = groove_.steps_per_bar(track_, row);
        return (groove_.length(track_, row) + per_bar - 1) / per_bar;
    }
    int track_bars() const {
        int most = 1;
        for (int r = 0; r < kRows; r++)
            if (row_bars(r) > most) most = row_bars(r);
        return most;
    }
    // The bar the screen and the STEP keys show: the one playing (the row with the most bars leads), or the one
    // chosen (FUNC + the buttons under the screen) when stopped.
    // The bar shown: the one chosen with the buttons under the screen, playing or not (the bar playing is marked in
    // the strip above the grid).
    int page() const {
        return page_[track_] < max_pages() ? page_[track_] : max_pages() - 1;
    }
    // The drums' bars of more than 16 steps have pages of 16 (OCTAVE goes from one to the next): the one shown, and the
    // most the bar shown has on any line. The others: one page.
    int bar_subs() const {
        if (track_ != kDrums) return 1;
        const int bar = page() < track_bars() ? page() : 0;
        int most = 1;
        for (int r = 0; r < kRows; r++) {
            const int n = (groove_.stretch(track_, r, bar) + kSteps - 1) / kSteps;
            if (n > most) most = n;
        }
        return most;
    }
    int sub() const { const int n = bar_subs(); return sub_[track_] < n ? sub_[track_] : n - 1; }
    // The columns the grid draws for a row on a bar: its steps on the page shown (at most 16).
    int shown_per_bar(int row, int bar) const {
        const int left = groove_.stretch(track_, row, bar) - (track_ == kDrums ? sub() * kSteps : 0);
        return left < 0 ? 0 : left < kSteps ? left : kSteps;
    }
    int bar_playing() const {
        if (!enaga::clock::running()) return -1;
        int lead = 0;
        for (int r = 1; r < kRows; r++)
            if (row_bars(r) > row_bars(lead)) lead = r;
        const int head = groove_.playhead(track_, lead);
        return head >= 0 ? id_bar(head) : -1;
    }
    // How many bars a track can have (4, fewer with more than 16 steps a bar): the pages the buttons under the
    // screen go through, empty ones too (a note put there makes the track that long).
    int max_pages() const {
        const int per_bar = groove_.steps_per_bar(track_, selected_[track_]);
        const int n = kMaxSteps / (per_bar < 1 ? 1 : per_bar);
        return n < 1 ? 1 : n > kBars ? kBars : n;
    }
    // A row's first step on the screen: the bar its playhead is in while it plays; stopped, the page (a shorter row
    // shows its bars over again).
    int row_first(int row) const {
        const int per_bar = groove_.steps_per_bar(track_, row);
        const int first = page() * per_bar;
        return first + per_bar <= kMaxSteps ? step_id(page(), sub(), 0) - page() * kSteps + first : 0;
    }
    // OCTAVE on the drums: the bar's next 16 steps (when it has more), and round again.
    void turn_sub(int by) {
        const int n = bar_subs();
        if (n < 2) { show_text("16-STEP BAR"); return; }
        sub_[track_] = uint8_t((sub() + by + n) % n);
        show_value("STEP", sub() * kSteps + 1, false);
    }
    void turn_page(int by) {
        const int pages = max_pages();
        page_[track_] = (page() + by + pages) % pages;
        sub_[track_] = 0;
        show_value("BAR", page_[track_] + 1, false);
    }
    // OK on the base screen: the bar shown, on or off. A bar past the track's end: the track goes as far (each
    // drum, each row), the new bars as the track was heard (a copy), playing at once; the last bar: taken away.
    enum Extend { kRepeat, kEmpty, kCopy };
    // OK on the base screen: a bar not played yet, now played (empty; FUNC + OK: a copy of the bar before); the last
    // one, taken off.
    void toggle_page(bool copy = false) {
        const int shown = page(), bars = track_bars();
        char what[22] = "BAR 1: ";
        what[4] = char('1' + shown);
        if (shown >= bars) {
            for (int r = 0; r < kRows; r++) {
                if (track_ != kDrums && r != selected_[track_]) continue;   // one length for the others
                const int per_bar = groove_.steps_per_bar(track_, r);
                if (groove_.length(track_, r) < per_bar) continue;          // a short loop (FUNC + STEP): as it is
                if (row_bars(r) <= shown) extend_to(r, shown * per_bar, copy ? kCopy : kEmpty);
            }
            const char *on = copy ? "COPY" : "EMPTY";
            for (int i = 0; on[i]; i++) what[7 + i] = on[i], what[8 + i] = 0;
        } else if (shown > 0 && shown == bars - 1) {
            for (int r = 0; r < kRows; r++) {
                if (track_ != kDrums && r != selected_[track_]) continue;
                const int per_bar = groove_.steps_per_bar(track_, r);
                if (row_bars(r) <= shown) continue;
                if (track_ == kDrums) groove_.set_length(track_, r, shown * per_bar);
                else groove_.set_length(track_, shown * per_bar);
            }
            const char *off = "REMOVED";
            for (int i = 0; off[i]; i++) what[7 + i] = off[i], what[8 + i] = 0;
        } else {
            show_text(shown == 0 ? "BAR 1: ALWAYS" : "OK: THE LAST ONE");
            return;
        }
        show_text(what);
    }
    // A step put past the track's end (on an empty page): the track as many bars long as that, its notes going on
    // in the new bars as they were heard (the grey ones on the screen).
    // FUNC + UP on the base screen: the bar shown is copied; FUNC + DOWN on another bar of the track
    // (one past the end too): pasted there, all of it (notes, FORCE, every setting on its steps, the
    // steps of each line); FUNC + CLR takes it back.
    void copy_or_paste(bool paste) {
        const int shown = page();
        if (!paste) {
            clip_bar_ = shown, clip_track_ = track_;
            char what[22] = "BAR 1 COPIED";
            what[4] = char('1' + shown);
            show_text(what);
            return;
        }
        if (clip_bar_ < 0 || clip_track_ != track_ || clip_bar_ == shown || clip_bar_ >= track_bars()) {
            show_text(clip_bar_ < 0 ? "NOTHING TO PASTE" : "OTHER BAR");
            return;
        }
        if (shown >= track_bars()) toggle_page();     // past the end: a new bar first
        if (page() >= track_bars()) return;
        copy_bar(track_, clip_bar_, shown);
        char what[22] = "BAR 1 PASTED";
        what[4] = char('1' + shown);
        show_text(what);
    }
    // The drums' pages after a bar's first: copied (from < 0: emptied).
    void copy_drum_pages(int r, int from, int to) {
        for (int sb = 1; sb < 4; sb++) {
            groove_.set_count_page(kDrums, r, to, sb, from < 0 ? kSteps : groove_.count_page(kDrums, r, from, sb));
            for (int i = 0; i < kSteps; i++) {
                const int a = from < 0 ? -1 : step_id(from, sb, i), b = step_id(to, sb, i);
                groove_.set_step(kDrums, r, b, a >= 0 && groove_.step(kDrums, r, a));
                for (int p = 0; p < kParamCount; p++) {
                    const int m = a < 0 ? kNoMovement : groove_.movement(kDrums, r, p, a);
                    if (m == kNoMovement) groove_.clear_movement(kDrums, r, p, b);
                    else groove_.record_movement(kDrums, r, p, b, m);
                }
            }
        }
    }
    void copy_bar(int t, int from, int to) {
        for (int r = 0; r < kRows; r++) {
            groove_.set_stretch(t, r, to, groove_.stretch(t, r, from));
            groove_.set_count(t, r, to, groove_.count(t, r, from));
            if (t == kDrums) copy_drum_pages(r, from, to);
            for (int i = 0; i < kSteps; i++) {
                const int a = from * kSteps + i, b = to * kSteps + i;
                if (b >= kMaxSteps || a >= kMaxSteps) continue;
                groove_.set_step(t, r, b, groove_.step(t, r, a));
                groove_.set_nudge(t, r, b, groove_.nudge(t, r, a));
                for (int p = 0; p < kParamCount; p++) {
                    const int m = groove_.movement(t, r, p, a);
                    if (m == kNoMovement) groove_.clear_movement(t, r, p, b);
                    else groove_.record_movement(t, r, p, b, m);
                }
                if (r != 0) continue;
                for (int w = 0; w < kMixCount; w++) {
                    const int m = groove_.mix_movement(t, w, a);
                    if (m == kNoMovement) groove_.clear_mix_movement(t, w, b);
                    else groove_.record_mix(t, w, b, m);
                }
                synth_copy(t, a, b);
                if (tone_slot(t) < 0) continue;
                for (int k = 0; k < kToneSettings; k++) {
                    const int m = groove_.tone_movement(t, k, a);
                    if (m == kNoMovement) groove_.clear_tone_movement(t, k, b);
                    else groove_.record_tone(t, k, b, m);
                }
            }
        }
    }
    // ---- The step editor (a STEP held, simon): A-D pushed choose a page, then the four knobs work on it.
    //   A NOTE (this step): HAUTEUR, DECALE (its moment), the voices' DEBUT and FIN in their sound.
    //   B REPETE (this step played again): ROULEMENT, DUREE ROUL, PENTE.
    //   C LIGNE (the line chosen, in the bar shown): its steps, its stretch, turned, mirrored.
    //   D MESURE (every line of the bar shown): turned, transposed, mirrored in time, mirrored high and low.
    // The arrows: FORCE (up, down) and DUREE (left, right), on any page.
    void step_knob(int k, int delta) {
        if (step_page_ < 0) { show_text("PICK: PRESS A-D"); return; }   // nothing turns before a page is chosen
        const int row = selected_[track_], way = delta > 0 ? 1 : -1;
        if (step_page_ == 0 && k == 1) { nudge_turn(delta); return; }
        if (step_page_ <= 1) { target_turn(bank_target(kStepBank, k), delta); return; }
        if (step_page_ == 2) {
            if (k == 0) change_steps(row, way, false);
            else if (k == 1) change_steps(row, way, true);
            else if (k == 2) bar_time(1u << row, way, false);
            else bar_time(1u << row, 0, true);
            return;
        }
        if (k == 0) bar_time(0xFFu, way, false);
        else if (k == 1) bar_rows(way, false);
        else if (k == 2) bar_time(0xFFu, 0, true);
        else bar_rows(0, true);
    }
    // DECALE: the note of the line chosen (each note of a chord its own), half a step before to half a step after.
    void nudge_turn(int delta) {
        const int row = selected_[track_];
        if (step_held_ >= kMaxSteps) { show_text("NO SHIFT HERE"); return; }
        groove_.set_nudge(track_, row, step_held_, groove_.nudge(track_, row, step_held_) + delta * accel(Groove::kNudgeMax));
    }
    // An arrow, a STEP held: FORCE by 10 (up, down), DUREE by a step (left, right).
    void step_arrow(int key) {
        step_turned_ = true;
        exact_turn_ = true;
        const bool force = key == ENAGA_KEY_UP || key == ENAGA_KEY_DOWN;
        if (force) {
            turn(kVelocity, key == ENAGA_KEY_UP ? 10 : -10, "VELO", false);
        } else {
            const int k = groove_.kind(track_), unit = k == kBass ? 4 : k == kPiano ? 2 : 1;   // (a step in the track's units)
            turn(kLength, key == ENAGA_KEY_RIGHT ? unit : -unit, "GATE", false);
        }
        exact_turn_ = false;
        const int row = selected_[track_], v = groove_.step_value(track_, row, force ? kVelocity : kLength, step_held_);
        const int k = groove_.kind(track_);
        label(arrow_text_, force ? "VELO" : "GATE", force ? v : k == kBass ? (v + 3) / 4 : k == kPiano ? (v + 1) / 2 : v, false);
        if (text_length(arrow_text_) > 8) for (int i = 5; arrow_text_[i]; i++) arrow_text_[i] = arrow_text_[i + 1];   // (8 letters: FORCE127)
        arrow_at_ = now_ ? now_ : 1;
    }
    // The bar shown, the lines in `rows` (a bit each): their steps turned by `by` (later: right), or mirrored (the last
    // first), each line within its own steps; what leaves at one end comes back at the other. Every setting on the steps
    // goes with them; the whole bar (every line): the track's own too (its mix, synthesis, PISTE), with the chosen line's
    // count. The STEP keys stay where they are.
    void bar_time(uint32_t rows, int by, bool mirror) {
        const int bar = page();
        if (bar >= track_bars()) { show_text("BAR NOT PLAYED"); return; }
        const int t = track_, sb = sub(), first = step_id(bar, sb, 0);
        const bool whole = rows == 0xFFu;
        int buf[kSteps];
        auto move = [&](int n) {
            int was[kSteps];
            for (int i = 0; i < n; i++) was[i] = buf[i];
            const int s = ((by % n) + n) % n;
            for (int i = 0; i < n; i++) buf[mirror ? n - 1 - i : (i + s) % n] = was[i];
        };
        auto redo = [&](int n, auto get, auto put) {   // a table of the bar's n steps: read, moved, written back
            if (n < 2) return;
            for (int i = 0; i < n; i++) buf[i] = get(first + i);
            move(n);
            for (int i = 0; i < n; i++) put(first + i, buf[i]);
        };
        int count[kRows];
        bool on[kRows][kSteps];
        for (int r = 0; r < kRows; r++) {
            const int c = groove_.count_page(t, r, bar, sb), w = shown_per_bar(r, bar);
            int n = c < w ? c : w;
            if (first + n > kStepIds) n = kStepIds - first;
            count[r] = (rows >> r) & 1 && n >= 2 ? n : 0;
            for (int i = 0; i < count[r]; i++) buf[i] = groove_.step(t, r, first + i);
            if (count[r]) move(count[r]);
            for (int i = 0; i < count[r]; i++) on[r][i] = buf[i] != 0;
        }
        // The notes: all off, then the moved ones on (a bass step holds one note: one put on takes the others off).
        for (int r = 0; r < kRows; r++) for (int i = 0; i < count[r]; i++) groove_.set_step(t, r, first + i, false);
        for (int r = 0; r < kRows; r++) for (int i = 0; i < count[r]; i++) if (on[r][i]) groove_.set_step(t, r, first + i, true);
        const int chosen = selected_[t];
        for (int r = 0; r < kRows; r++) {
            for (int p = 0; p < kParamCount; p++) {
                // A line's own setting goes with it; one the lines share (kept on line 0): only with the whole bar.
                const bool own = move_row(t, 1, p) == 1;
                const int n = own ? count[r] : whole && r == 0 ? count[chosen] : 0, at = own ? r : 0;
                redo(n, [&](int st) { return groove_.movement(t, at, p, st); },
                     [&](int st, int m) { if (m == kNoMovement) groove_.clear_movement(t, at, p, st); else groove_.record_movement(t, at, p, st, m); });
            }
            redo(first + count[r] <= kMaxSteps ? count[r] : 0, [&](int st) { return groove_.nudge(t, r, st); },
                 [&](int st, int v) { groove_.set_nudge(t, r, st, v); });
            if (t != kDrums || first + count[r] > kMaxSteps) continue;
            for (int k = 0; k < Groove::kDrumSynth; k++)   // a drum's own synthesis
                redo(count[r], [&](int st) { return groove_.synth_movement(t, r, k, st); },
                     [&](int st, int m) { if (m == kNoMovement) groove_.clear_synth_movement(t, r, k, st); else groove_.record_synth(t, r, k, st, m); });
        }
        const int n = count[chosen];
        if (!whole || first + n > kMaxSteps) return;   // (the track's own: none past the bar's first 16)
        for (int w = 0; w < kMixCount; w++)
            redo(n, [&](int st) { return groove_.mix_movement(t, w, st); },
                 [&](int st, int m) { if (m == kNoMovement) groove_.clear_mix_movement(t, w, st); else groove_.record_mix(t, w, st, m); });
        if (melodic_slot(t) >= 0)
            for (int k = 0; k < Groove::kMelodicSynth; k++)
                redo(n, [&](int st) { return groove_.synth_movement(t, 0, k, st); },
                     [&](int st, int m) { if (m == kNoMovement) groove_.clear_synth_movement(t, 0, k, st); else groove_.record_synth(t, 0, k, st, m); });
        for (int k = 0; k < Groove::strip_count(t); k++)
            redo(n, [&](int st) { return groove_.strip_movement(t, k, st); },
                 [&](int st, int m) { if (m == kNoMovement) groove_.clear_strip_movement(t, k, st); else groove_.record_strip(t, k, st, m); });
        if (tone_slot(t) >= 0)
            for (int k = 0; k < kToneSettings; k++)
                redo(n, [&](int st) { return groove_.tone_movement(t, k, st); },
                     [&](int st, int m) { if (m == kNoMovement) groove_.clear_tone_movement(t, k, st); else groove_.record_tone(t, k, st, m); });
    }
    // The bar shown, its lines moved (the notes and their own settings with them; what the lines share stays):
    // TRANSPOSER (way: up or down a line) or MIROIR high and low (flip). On the bass, the pad and the piano the lines
    // are the GAMME's notes: up from the top one, the scale's next note above, an octave up (its HAUTEUR + 12); the
    // mirror turns the notes' own HAUTEUR round too. The drums and the voices: the lines go round.
    void bar_rows(int way, bool flip) {
        const int bar = page();
        if (bar >= track_bars()) { show_text("BAR NOT PLAYED"); return; }
        const int t = track_, first = step_id(bar, sub(), 0);
        const bool melodic = melodic_slot(t) >= 0;
        const int n = first + kSteps <= kStepIds ? kSteps : kStepIds - first;
        const bool table = first + n <= kMaxSteps;   // (DECALE and the drums' synthesis: the bar's first 16 only)
        static bool on[2][kRows][kSteps];
        static int16_t mv[2][kRows][kParamCount + 1 + Groove::kDrumSynth][kSteps];   // movements, DECALE, a drum's synthesis
        constexpr int kNudgeAt = kParamCount, kSynthAt = kParamCount + 1, kLanes = kParamCount + 1 + Groove::kDrumSynth;
        auto lane_used = [&](int l) {
            if (l < kParamCount) return move_row(t, 1, l) == 1;   // (what the lines share stays)
            return table && (l == kNudgeAt || t == kDrums);
        };
        for (int r = 0; r < kRows; r++)
            for (int i = 0; i < n; i++) {
                on[0][r][i] = groove_.step(t, r, first + i), on[1][r][i] = false;
                for (int l = 0; l < kLanes; l++) {
                    int v = kNoMovement;
                    if (lane_used(l))
                        v = l < kParamCount ? groove_.movement(t, r, l, first + i) : l == kNudgeAt ? groove_.nudge(t, r, first + i)
                          : groove_.synth_movement(t, r, l - kSynthAt, first + i);
                    mv[0][r][l][i] = int16_t(v);
                    mv[1][r][l][i] = int16_t(l == kNudgeAt ? 0 : kNoMovement);
                }
            }
        const int *scale = kScales[song_value(kMasterScale)];
        for (int pass = 0; pass < 2; pass++)            // the empty steps' settings first, then the notes (they win)
            for (int r = 0; r < kRows; r++) {
                int d = r, octave = 0;                   // where this line goes, and its HAUTEUR change
                if (flip) d = kRows - 1 - r;
                else if (!melodic) d = (r + way + kRows) % kRows;
                else if (way > 0) {
                    if (r < kRows - 1) d = r + 1;
                    else { d = 0; while (d < kRows - 1 && scale[d] + 12 <= scale[kRows - 1]) d++; octave = 12; }
                } else {
                    if (r > 0) d = r - 1;
                    else { d = kRows - 1; while (d > 0 && scale[d] >= 12) d--; octave = -12; }
                }
                for (int i = 0; i < n; i++) {
                    if (on[0][r][i] != (pass == 1)) continue;
                    if (pass == 1) on[1][d][i] = true;
                    for (int l = 0; l < kLanes; l++) {
                        int v = mv[0][r][l][i];
                        if (l == kPitch && melodic && (flip || octave)) {
                            if (flip) v = v == kNoMovement ? v : -v;
                            else { v = (v == kNoMovement ? 0 : v) + octave; v = v < kParamMin[kPitch] ? kParamMin[kPitch] : v > kParamMax[kPitch] ? kParamMax[kPitch] : v; }
                        }
                        mv[1][d][l][i] = int16_t(v);
                    }
                }
            }
        for (int r = 0; r < kRows; r++) for (int i = 0; i < n; i++) groove_.set_step(t, r, first + i, false);
        for (int r = 0; r < kRows; r++) for (int i = 0; i < n; i++) if (on[1][r][i]) groove_.set_step(t, r, first + i, true);
        for (int r = 0; r < kRows; r++)
            for (int l = 0; l < kLanes; l++) {
                if (!lane_used(l)) continue;
                for (int i = 0; i < n; i++) {
                    const int v = mv[1][r][l][i], st = first + i;
                    if (l == kNudgeAt) groove_.set_nudge(t, r, st, v);
                    else if (l >= kSynthAt) {
                        if (v == kNoMovement) groove_.clear_synth_movement(t, r, l - kSynthAt, st);
                        else groove_.record_synth(t, r, l - kSynthAt, st, v);
                    } else if (v == kNoMovement) groove_.clear_movement(t, r, l, st);
                    else groove_.record_movement(t, r, l, st, v);
                }
            }
    }
    void extend_to(int row, int touched, int how = kRepeat) {
        const int per_bar = groove_.steps_per_bar(track_, row), was = groove_.length(track_, row);
        const int length = (touched / per_bar + 1) * per_bar;
        if (length > kMaxSteps || was < 1) return;
        for (int r = 0; r < kRows; r++)            // (version 22: every line, the bars are the track's)
            for (int st = was; st < length; st++) groove_.set_step(track_, r, st, false);
        const int had = (was + kSteps - 1) / kSteps;
        for (int b = had; b < length / kSteps; b++)   // each new bar's steps and stretch: as the bar copied
            for (int r = 0; r < kRows; r++) {
                const int from = how == kEmpty ? -1 : how == kCopy ? b - 1 : b % had;
                groove_.set_stretch(track_, r, b, from < 0 ? kSteps : groove_.stretch(track_, r, from));
                groove_.set_count(track_, r, b, from < 0 ? kSteps : groove_.count(track_, r, from));
                if (track_ == kDrums) copy_drum_pages(r, from, b);
            }
        // The notes, and every setting's movements on them (and the track's VOLUME, PAN, EQ and SON below on
        // those steps): as the bar copied, the automations too; an empty bar, none.
        for (int r = 0; r < kRows; r++) {
            for (int st = was; st < length; st++) {
                const int from = how == kEmpty ? -1 : how == kCopy && st >= per_bar ? st - per_bar : st % was;
                if (from >= 0 && groove_.step(track_, r, from)) groove_.set_step(track_, r, st, true);
                for (int p = 0; p < kParamCount; p++) {
                    const int m = from < 0 ? kNoMovement : groove_.movement(track_, r, p, from);
                    if (m == kNoMovement) groove_.clear_movement(track_, r, p, st);
                    else groove_.record_movement(track_, r, p, st, m);
                }
                if (r != 0) continue;
                for (int w = 0; w < kMixCount; w++) {
                    const int m = from < 0 ? kNoMovement : groove_.mix_movement(track_, w, from);
                    if (m == kNoMovement) groove_.clear_mix_movement(track_, w, st);
                    else groove_.record_mix(track_, w, st, m);
                }
                synth_copy(track_, from, st);
                if (tone_slot(track_) < 0) continue;
                for (int k = 0; k < kToneSettings; k++) {
                    const int m = from < 0 ? kNoMovement : groove_.tone_movement(track_, k, from);
                    if (m == kNoMovement) groove_.clear_tone_movement(track_, k, st);
                    else groove_.record_tone(track_, k, st, m);
                }
            }
        }
        if (track_ == kDrums) groove_.set_length(track_, row, length);
        else groove_.set_length(track_, length);
    }
    // A step put on or taken off: the track (on the drums, that drum) is as many bars long as its last bar with a
    // note; one bar (or the steps chosen with FUNC + STEP, if fewer) with none past the first.
    void fit_bars(int row, int touched) {
        const int per_bar = groove_.steps_per_bar(track_, row);
        const int was = groove_.length(track_, row);
        const int upto = touched + 1 > was ? touched + 1 : was;
        int last = -1;
        for (int r = 0; r < kRows; r++) {
            for (int st = 0; st < upto && st < kMaxSteps; st++)
                if (groove_.step(track_, r, st) && st > last) last = st;
        }
        const int bars = last < 0 ? 1 : last / per_bar + 1;
        const int length = bars > 1 ? bars * per_bar : was < per_bar ? was : per_bar;
        if (length == was) return;
        if (length < was && touched < was - per_bar) return;   // shorter only when its last bar empties (OK: an empty bar stays)
        if (track_ == kDrums) groove_.set_length(track_, row, length);
        else groove_.set_length(track_, length);
        show_value("BARS", (length + per_bar - 1) / per_bar, false);
    }
    // LEFT / RIGHT: the chosen line's steps in the bar shown (1-16: a shorter loop, again from the bar's start);
    // with FUNC, how many a bar holds (16 down to 1: 12, triplets). Each line and bar its own. CLR held: 16 again.
    void change_steps(int row, int by, bool stretch) {
        if (page() >= track_bars()) { show_text("BAR NOT PLAYED"); return; }
        const int b = page();
        if (stretch) {                             // (the drums: up to 64, pages of 16; the others 32)
            groove_.set_stretch(track_, row, b, groove_.stretch(track_, row, b) + by);
            const int s = groove_.stretch(track_, row, b);
            if (track_ == kDrums && sub() >= bar_subs()) sub_[track_] = 0;
            show_value("STRETCH", s, false);
        } else {
            const int sb = sub();
            groove_.set_count_page(track_, row, b, sb, groove_.count_page(track_, row, b, sb) + by);
            show_value("STEP", groove_.count_page(track_, row, b, sb), false);
        }
    }

    // FUNC + C / D: the track's own effects. Voices 1-2: GRAIN and NUAGE; voice 3: ENVERS and ROBOT.
    void fx(int p, int delta) {
        turn(p, delta, kFxNames[groove_.kind(track_)][p == kFx1 ? 0 : 1], false);
    }

    // A note sounding a moment to hear it (put on a step stopped, an instrument chosen, a sound recorded), ended.
    void end_preview() {
        if (preview_.track == kVoice3) groove_.stop_loop(preview_.row);
        else groove_.release(preview_.track, preview_.row);
        preview_.active = false;
    }
    void audition(int track, int row) {
        if (preview_.active) end_preview();
        groove_.hit(track, row, 64);   // (softer: a fresh recording is as loud as it can be)
        preview_ = {true, track, row, now_ + kPreviewMs * 3};
    }
    __attribute__((noinline)) void show_text(const char *text) {   // (not inlined: GCC -O3 sees past short literals)
        int i = 0;
        for (; text[i] && i < 21; i++) shown_[i] = text[i];
        shown_[i] = 0;
        show_until_ = now_ + kShowMs, free_until_ = 0;
    }
    void show_value(const char *name, int v, bool sign) {
        label(shown_, name, v, sign);
        show_until_ = now_ + kShowMs, free_until_ = 0;
    }

    // A pad hit while recording: onto the nearest step. If that step is still to come, the sequencer leaves it
    // out this time round, since the pad has just played it.
    int record(int track, int row) {
        const enaga::clock::State st = enaga::clock::state();
        const uint64_t bar = uint64_t(enaga::clock::sixteenth_ticks) * kSteps;
        const int bars = groove_.bars(track), b = int((st.position / bar) % uint64_t(bars));
        const int stretch = groove_.stretch(track, row, b);
        int now_step, step;
        if (stretch == kSteps) {               // in 16ths: the swung steps, each bar's own count
            const uint32_t half = enaga::clock::sixteenth_ticks / 2;
            auto on_row = [&](uint32_t sixteenths) {
                const int in = int((sixteenths / kSteps) % uint32_t(bars)), n = groove_.count(track, row, in);
                return in * kSteps + int(sixteenths % kSteps) % n;
            };
            now_step = on_row(steps_.step_at(st.position));
            step = on_row(steps_.step_at(st.position + half));
        } else {                               // nearest of its own steps
            const double half = double(bar) / (2.0 * double(stretch));
            now_step = groove_.step_at(track, row, double(st.position) - half);
            step = groove_.step_at(track, row, double(st.position));
        }
        groove_.set_step(track, row, step, true);
        if (step != now_step) groove_.skip_next(track, row, step);
        return step;
    }

    // The lower pad held now (the last one pressed), or -1.
    int pad_held_row() const {
        const int r = selected_[track_];
        return r >= 0 && r < kRows && pad_down_[r] ? r : -1;
    }
    // A note put on a step in another octave (the black buttons): that octave stays with the step, as a HAUTEUR
    // movement there; so changing the octave later moves only the notes played next. Back in the usual octave, a
    // step's octave mark goes.
    void mark_octave(int track, int row, int step) {
        if (step < 0) return;
        const int o = groove_.octave(track);
        const int m = groove_.movement(track, row, kPitch, step);
        if (o != 0) groove_.mark_octave(track, row, step, o);   // (over HAUTEUR: turning it moves the note too)
        else if (m != kNoMovement && m % 12 == 0) groove_.clear_movement(track, row, kPitch, step);
    }
    // How hard a pad was hit while recording: FORCE 1 (softly) to 10 (hard) on its step, as a knob movement.
    void record_force(int track, int row, int step, int velocity) {
        int v = int(pad_level(velocity) * float(kAmountMax) + 0.5f);
        v = v < 1 ? 1 : v > kAmountMax ? kAmountMax : v;
        groove_.record_movement(track, row, kVelocity, step, v);
        last_turned_[track][param_row(track, row, kVelocity)][kVelocity] = v;
    }

    // A note played while recording, let go: how long it was held goes on its step as its DUREE (the bass in
    // quarter steps, the pad in steps, the piano in half steps).
    void record_held(int row) {
        Held &h = held_[row];
        if (!h.active) return;
        h.active = false;
        if (!recording_ || !enaga::clock::running()) return;
        if (!held_length(h.track)) return;
        const int kind = groove_.kind(h.track);
        const uint32_t now = enaga::clock::state().position;
        const float steps = float(now - h.from) * float(groove_.stretch(h.track, row, id_bar(h.step))) /
                            float(uint32_t(enaga::clock::sixteenth_ticks) * kSteps);
        const int v = length_of(kind, steps);
        groove_.record_movement(h.track, row, kLength, h.step, v);
        show_value("GATE", v, false);
    }
    // Held this many of its steps: the DUREE (the bass in quarter steps, the pad in steps, the piano in half steps).
    // (KEY and the LOOPER too: their notes last as long as held, in steps, 4 bars at most)
    static bool held_length(int track) { return melodic_slot(track) >= 0 || track == kVoice2 || track == kVoice3; }
    static int length_of(int kind, float steps) {
        if (kind == kVoice2 || kind == kVoice3) return note_length_of(int(steps + 0.5f));
        const float per_unit = kind == kBass ? 4.0f : kind == kPiano ? 2.0f : 1.0f;
        int v = int(steps * per_unit + 0.5f);
        if (kind == kBass) v = bass_length_of(v);   // (quarter steps to 16, then by 3: a whole bar at most)
        return v < 1 ? 1 : v > kParamMax[kLength] ? kParamMax[kLength] : v;
    }
    // A note put on a STEP just after playing one on that line: how hard it was hit (FORCE) and, on the bass, piano
    // and pad, how long it was held (DUREE; still held: until now) go on the step. No note played before: as made.
    void put_touch(int row, int step) {
        if (played_.track != track_ || played_.row != row) return;
        record_force(track_, row, step, played_.velocity);
        if (!held_length(track_)) return;
        const uint32_t ms = played_.ms ? played_.ms : now_ - played_.from;
        const float sixteenth_ms = 15000.0f / float(tempo_);
        const float steps = float(ms) / sixteenth_ms * float(groove_.stretch(track_, row, id_bar(step))) / float(kSteps);
        groove_.record_movement(track_, row, kLength, step, length_of(groove_.kind(track_), steps));
    }

    // PLAY: dim stopped; playing, on, brighter on each beat and red too (bright yellow) on the bar's first.
    void play_led(bool playing) {
        if (!playing) { enaga::button_led(ENAGA_KEY_F5, 0, 2); return; }
        const uint64_t beat = uint64_t(enaga::clock::sixteenth_ticks) * 4, at = enaga::clock::state().position;
        const bool on_beat = at % beat < uint64_t(enaga::clock::sixteenth_ticks);
        const bool first = at % (beat * 4) < uint64_t(enaga::clock::sixteenth_ticks);
        enaga::button_led(ENAGA_KEY_F5, first ? 10 : 0, on_beat ? 10 : 4);
    }
    void lights() {
        const bool playing = enaga::clock::running();
        // The upper row: each track's pad in its colour, bright when chosen or playing.
        for (int i = 0; i < kTrackPads; i++) {
            if (i >= kTrackCount) { enaga::pad_led(kTrackPad[i], 0, 0, 0); continue; }
            const int t = kTrackOrder[i];
            bool lit = false;
            for (int r = 0; r < kRows; r++) lit = lit || now_ < flash_until_[t][r];
            const bool global = mode_ == kOverview || fx_held_;   // GLOBAL: no track chosen
            if (groove_.silent(t)) { enaga::pad_led(kTrackPad[i], kMutedColour[0], kMutedColour[1], kMutedColour[2]); continue; }   // muted: white, for all
            const unsigned div = t == track_ && !global ? 1 : lit ? 2 : 6;
            enaga::pad_led(kTrackPad[i], kTrackColour[i][0] / div, kTrackColour[i][1] / div, kTrackColour[i][2] / div);
        }
        // The lower row: the chosen track's colour; the chosen sound brighter, a sound playing full.
        int place = 0;
        for (int i = 0; i < kTrackCount; i++) if (kTrackOrder[i] == track_) place = i;
        const uint8_t *colour = kTrackColour[place];
        for (int r = 0; r < kRows; r++) {
            if (track_ == kVoice3) {               // LOOPER: red recording, yellow going round, white kept, off empty
                const bool rec = mode_ == kSampling && sample_voice_ == kVoice3 && r == selected_[kVoice3];
                if (rec) enaga::pad_led(kPadOfRow[r], 10, 0, 0);
                else if (groove_.loop_playing(r)) enaga::pad_led(kPadOfRow[r], 10, 10, 0);
                else if (groove_.loop_length(r) > 1) enaga::pad_led(kPadOfRow[r], 3, 3, 3);
                else enaga::pad_led(kPadOfRow[r], 0, 0, 0);
                continue;
            }
            // Full at the note's start (a flash), then bright for as long as it is heard (held, or ringing for a drum),
            // dim when it's over, the chosen sound too (simon: a pad still lit says a note is playing; the screen shows the line).
            const bool lit = now_ < flash_until_[track_][r];
            const unsigned on = lit ? 10 : groove_.row_sounding(track_, r) ? 6 : 1;
            enaga::pad_led(kPadOfRow[r], colour[0] * on / 10, colour[1] * on / 10, colour[2] * on / 10);
        }
        // The menu keys: the one whose screen this is, lit.
        // Each menu key lit while its screen shows: the menu key the help, the house the songs, FX the whole song
        // (and ON / OFF while held), the pencil the instrument and the sounds.
        enaga::button_led(ENAGA_KEY_F3, 0, mode_ == kHelp ? 10 : 1);
        enaga::button_led(ENAGA_KEY_F4, 0, mode_ == kSongs ? 10 : 1);
        enaga::button_led(ENAGA_KEY_F7, 0, mode_ == kOverview || fx_held_ ? 10 : 1);
        enaga::button_led(ENAGA_KEY_F8, 0, mode_ == kTrack || mode_ == kSounds ? 10 : 1);
        enaga::button_led(ENAGA_KEY_F1, 0, func_ ? 10 : 1);
        if (mode_ == kOverview) {                 // all the tracks: the steps unused
            for (int i = 0; i < kSteps; i++) enaga::step_led(i + 1, 0, 0);
            play_led(playing);
            enaga::button_led(ENAGA_KEY_F6, playing ? 2 : 6, 0);
            enaga::button_led(ENAGA_KEY_F2, live_armed_ ? ((now_ / 300) % 2 ? 10 : 1) : recording_ ? 10 : 1, 0);
            return;
        }
        if (mode_ == kSongs) {                    // the songs: kept ones lit, this one bright
            for (int k = 0; k < kBankSlots; k++) {
                const int i = song_cursor_ / kBankSlots * kBankSlots + k;
                enaga::step_led(k + 1, i == slot() ? 10 : 0, i == slot() ? 10 : has_song_[i] ? 5 : 0);
            }
            play_led(playing);
            enaga::button_led(ENAGA_KEY_F6, playing ? 2 : 6, 0);
            enaga::button_led(ENAGA_KEY_F2, live_armed_ ? ((now_ / 300) % 2 ? 10 : 1) : recording_ ? 10 : 1, 0);
            return;
        }
        const int chosen = selected_[track_], first = row_first(chosen), length = groove_.length(track_, chosen);
        const int per_bar = shown_per_bar(chosen, page());
        const int head = playing ? groove_.playhead(track_, chosen) - first : -1;
        for (int step = 0; step < kSteps; step++) {
            const bool past = id_bar(first) * kSteps >= length || (first < kMaxSteps && first + step >= length);
            if (step >= per_bar || (past && length < groove_.steps_per_bar(track_, chosen))) { enaga::step_led(step + 1, 0, 0); continue; }
            const bool on = !past && groove_.step(track_, selected_[track_], first + step);
            // A note's LED shows its force: dim for a soft note, bright for a strong one.
            int green = 1;
            if (on) {
                const int mv = groove_.movement(track_, chosen, kVelocity, first + step);
                const int f = mv != kNoMovement ? mv : groove_.param(track_, chosen, kVelocity);
                // 2 (soft) to 10 (strong), on a cube: pads mostly give strong forces (the pad curve), and the LED's
                // top levels look alike; a linear 2-8 showed every note the same (simon).
                const float x = float(f < 0 ? 0 : f > kAmountMax ? kAmountMax : f) / float(kAmountMax);
                green = 2 + int(8.0f * x * x * x + 0.5f);
            }
            enaga::step_led(step + 1, step == head ? 10 : 0, green);
        }
        play_led(playing);
        enaga::button_led(ENAGA_KEY_F6, playing ? 2 : 6, 0);
        enaga::button_led(ENAGA_KEY_F2, live_armed_ ? ((now_ / 300) % 2 ? 10 : 1) : recording_ ? 10 : 1, 0);
    }

    Groove groove_;
    Song saved_{};                             // the music as last kept on the card
    bool has_song_[kSlots] = {};               // the songs' screen: which songs are on the card
    uint32_t profiled_[Groove::kProfCount] = {}, profiled_blocks_ = 0, profiled_at_ = 0;
    bool help_profile_ = false;
    bool exact_turn_ = false;                   // a turn by an exact amount (a notch's), no faster for a fast spin                 // F3 held: the processor's costs on one screen, with the worst block of each   // the sound's costs, the last second
    uint32_t battery_at_ = 0;                   // when the batteries were last looked at
    bool battery_low_ = false;
    uint32_t repeat_at_ = 0;                    // the next time a held < > goes on by itself
    uint8_t sub_[kTrackCount] = {};             // the drums: the 16 steps of the bar shown (0-3)
    uint32_t block_chosen_ = 0;                 // when SELECT chose a block last (the view follows the playing one after a while)
    int block_view_ = 0, block_clip_ = -1;      // GLOBAL: the block the keys are on, the one copied
    uint32_t synth_serial_ = 0, strip_serial_ = 0;
    uint32_t ext_serial_ = 0;                   // the drums' pages' serial when DRUMX.BIN was kept
    uint32_t nudge_serial_ = 0;                 // DECALE's serial when DECALE.BIN was kept
    uint32_t blocks_serial_ = 0;                // the blocks' serial when BLOCS.BIN was kept
    int song_cursor_ = 0;                      // the songs' screen: the song the arrows are on (its bank is shown)
    int songs_page_ = 0;                       // 0 the bank's 16 songs, 1 the banks and the recordings
    Held held_[kRows] = {};
    struct Played {
        int track, row, velocity;
        uint32_t from, ms;                      // when pressed, how long held (0: not let go yet)
    };
    Played played_ = {-1, -1, 0, 0, 0};           // the last note played on a lower pad
    Song now_song_{};                          // room for the music now, to compare with it (too big for the stack)
    int page_[kTrackCount] = {};               // the bar shown when stopped
    uint32_t kept_at_ = 0;
    Recorder recorder_;
    uint8_t *file_ = nullptr;                  // room for a sound's file, to save and load
    static constexpr int kCopyFiles = 1 + 3 + kRows + kRows + 6;   // the music, the voices, the loops, the drums' sounds, the blocks, the drums' pages
    int copy_to_ = 0, copy_left_ = 0, copy_asked_ = 0;
    uint32_t copy_asked_at_ = 0;
    Mode mode_ = kPlaying;
    Mode track_back_mode_ = kPlaying;           // the screen a track's pencil was opened from
    bool restore_ = false, mic_inside_ = false;
    int sample_row_ = 0;
    int sample_voice_ = kVoice;                        // the voice track a recording goes to
    uint32_t sampling_since_ = 0;
    enaga::seq::StepClock steps_;              // the same steps as the groove's, for recording
    int steps_swing_ = kSwingMin;
    int track_ = kDrums;
    int selected_[kTrackCount] = {kKick, 0, 0, 0, 0};
    struct Preview {
        bool active;
        int track, row;
        uint32_t until;
    };
    bool splash_ = true;                       // the opening screen, until kSplashMs or a touch
    uint32_t wave_key_[3] = {0xffffffffu, 0, 0};   // a voice's pad drawn: which (track * 8 + row), from, to
    int16_t pad_wave_[124] = {};
    volatile double loop_rec_at_ = 0.0;        // the LOOPER's recording: the transport's position (ticks) as it began
    volatile bool loop_rec_running_ = false, loop_rec_taken_ = true;   // (written by audio once armed)
    uint32_t pad_since_[kRows] = {};           // when each lower pad was pressed
    uint32_t pad_hit_at_[kRows] = {}, pad_up_at_[kRows] = {};
    bool up_held_[kRows] = {};                 // let go within kMergeMs of its press: the release waits (pad_up)
    uint32_t trk_hit_at_[kTrackCount] = {};    // an upper pad's last press   // (event times) its last hit, its last release: a bounce
    int pad_hit_vel_[kRows] = {};              // its last hit's velocity (a bounce is much softer)
    bool clr_held_ = false, clr_used_ = false;   // CLR held: a LOOPER pad empties its loop (used: no CLR then)
    bool clr_down_ = false, clr_long_ = false, clr_second_ = false;
    int clr_taps_ = 0;
    uint32_t clr_since_ = 0, clr_tap_at_ = 0;
    static constexpr uint32_t kClrLongMs = 800;   // CLR held this long: everything (so never by mistake)
    int16_t wave_[kVoiceTracks][124] = {};     // the voices' recordings drawn small, and the length they were drawn at
    uint32_t wave_length_[kVoiceTracks] = {};
    bool fx_held_ = false, fx_muted_ = false;
    uint32_t fx_since_ = 0;                    // when FX was pressed
    bool trk_fx_[kTrackCount] = {};            // a TRK pad pressed while FX was held: ON/OFF (held: SOLO)   // F7 held; a track muted while it was (then no settings)
    Preview preview_ = {};                     // a pad or piano note put on a step while stopped, sounding a moment
    int pad_track_[kRows] = {};                // the track each pad's last press played, for its release
    uint32_t bank_since_ = 0;
    int clip_bar_ = -1, clip_track_ = -1;     // the bar copied (VALUE pushed), to paste on another
    int tempo_ = kTempoStart, loaded_tempo_ = kTempoStart, loaded_scale_ = 0, loaded_key_ = 0;
    bool recording_ = false;
    uint32_t now_ = 0;
    int spin_[5] = {}, spun_way_[5] = {}, spun_back_[5] = {}, fast_ = 1, tempo_fast_ = 1;            // the knobs: how fast they turn just now
    uint32_t spun_at_[5] = {};
    char chanson_[12] = {};                     // the LOOPER's pad 8: its recording's name (R001.WAV), none: empty
    Ahead ahead_;                             // the sound computed ahead (audio() files, the main context computes)
    enaga::wav::StreamPlayer chanson_player_;
    uint8_t *chanson_ring_ = nullptr;
    volatile bool chanson_on_ = false, chanson_ready_ = false, chanson_rewind_ = false, chanson_rec_ = false;
    uint32_t chanson_fired_ = 0;
    int asking_ = 0;                            // a question on screen (Ask), 0: none
    uint32_t list_clr_at_ = 0;                  // in a list, CLR held since (0: not)
    uint32_t seen_fired_[kTrackCount][kRows] = {};
    uint32_t flash_until_[kTrackCount][kRows] = {};
    char shown_[22] = {};
    int last_turned_[kTrackCount][kRows][kParamCount] = {};   // each setting's last value, for the next movement
    Touch touch_[kParamCount] = {};                           // per setting: a knob being recorded
    Touch master_touch_[kMasterAll] = {};                   // per global effect
    Touch mix_touch_[kMixCount] = {};
    Lane lanes_[6] = {};                                      // synthesis / strip / colour knobs being recorded
    int track_page_ = 2;                          // F8: 2 INSTRU, 3 a voice's sound
    int instru_cursor_ = 0;
    int bank_ = -1, clr_bank_ = -1;                  // the group of 4 shown (A-D pushed, until another key)
    bool pad_down_[kRows] = {};
    int menu_ = 0;                                 // the base screen's menu: kMenuPiste, kMenuSynth, kMenuMidi
    uint32_t heard_at_ = 0;                        // when a setting last played it for a moment
    int drum_one_ = -1;                       // the pencil on the drums: the drum chosen (a lower pad), or -1: all
    uint32_t calm_since_ = 0;                   // the processor guard: since when it has had room
    int8_t assigned_[kTrackCount + 1][4] = {};   // the root's A-D assigned by FUNC + A-D (target + 1; 0 as made), not saved
    bool assigned_one_[kTrackCount + 1][4] = {}; // (the drums: assigned from one drum, it stays that drum's)
    int last_target_ = -1, last_owner_ = -1;     // the setting turned last, and whose it is
    bool last_one_ = false, force_one_ = false;
    int free_knob_ = -1;                         // a free A-D just turned: its hint until free_until_
    uint32_t free_until_ = 0;  // (turned on one drum; an assigned knob turning one drum's)
    uint32_t step_since_ = 0;
    int step_page_ = -1;                        // the step editor's page (a STEP held): -1 the 4 to choose, 0 NOTE 1 REPETE 2 LIGNE 3 MESURE
    uint32_t arrow_at_ = 0;                     // an arrow pressed (a STEP held): FORCE or DUREE shown a moment in the title
    char arrow_text_[10] = {};
    int step_key_ = -1, step_held_ = -1;        // a STEP key held, and its step
    bool step_turned_ = false;                  // a knob turned while it was (then no note on or off)
    bool live_armed_ = false, live_export_ = false, live_pick_ = false, live_busy_ = false, live_scanning_ = false, live_seek_ = false;
    volatile bool preview_on_ = false;         // F4's recording heard (the audio context mixes it)
    enaga::wav::StreamPlayer preview_player_;
    uint8_t *preview_ring_ = nullptr, *live_buf_ = nullptr;
    struct Live { char name[12]; uint32_t bytes; };
    // The names given to recordings (VALUE on F4's second page): R001 -> up to 8 letters, kept in LIVE/NOMS.BIN.
    struct LiveName { char file[5]; char label[9]; };
    static constexpr int kLiveLabels = 32;
    LiveName live_names_[kLiveLabels] = {};
    bool live_names_read_ = false;
    int renaming_ = -1;                          // the letter being changed (-1: not renaming)
    char rename_buf_[9] = {};
    Live lives_[24] = {};
    int live_count_ = 0, live_cursor_ = 0, live_start_ = 0, live_track_ = 0, live_row_ = 0;
    enaga::files::File live_file_;
    volatile uint32_t export_max_ = 10u * 60u * 48000u * 4u;
    enaga::files::Stream export_;
    uint8_t *export_ring_ = nullptr;
    volatile int export_state_ = 0;            // 0 none, 1 recording, 2 to stop, 3 stopped (to close)
    volatile uint32_t export_bytes_ = 0, export_dropped_ = 0;
    char export_name_[40] = {};
    uint32_t export_done_until_ = 0;
    bool export_ok_ = false;
    static constexpr uint32_t kLongMs = 450;   // a long press
    bool key_held_[ENAGA_KEY_COUNT] = {}, key_long_[ENAGA_KEY_COUNT] = {};
    uint32_t key_since_[ENAGA_KEY_COUNT] = {};
    bool trk_held_[kTrackCount] = {}, trk_long_[kTrackCount] = {};
    bool trk_again_[kTrackCount] = {};         // a TRK pad pressed on the track already chosen (let go: its menus)
    bool trk_used_[kTrackCount] = {}, trk_turned_[kTrackCount] = {};   // a TRK pad's press done something / a knob
    int trk_back_[kTrackCount] = {};                                      // the track chosen before it
    uint32_t trk_since_[kTrackCount] = {};
    bool func_used_ = false, help_func_ = false;
    uint32_t func_since_ = 0;
    int sound_cursor_ = 0;                                    // F8: the sound the arrows are on
    // Undo (FUNC + CLR) and redo (FUNC + OK): the music as it was, the last kUndo times it changed.
    static constexpr int kUndo = 12;
    Song *history_ = nullptr;
    int history_count_ = 0, history_at_ = 0, history_first_ = 0;
    uint32_t history_checked_ = 0;
    int look_part_ = -1;                               // the undo list's look in pieces: the next piece (-1: none going)
    bool look_differs_ = false;
    Song *look_into_ = nullptr;
    uint32_t look_ms_ = 0;
    uint32_t changes_ = 0, kept_changes_ = 0, kept_look_ms_ = 0;   // changes the undo list took: the 5 s keep looks only after one
    uint32_t history_touched_ = 0, history_due_since_ = 0;   // the last touch, and the first one not looked at yet
    int history_due_ = 2;                              // looks still owed (2: after the touch; 1: the late one)
    uint32_t swept_at_ = 0;                            // update's last full pass
    bool func_ = false;                                       // F1 (FUNC) held
    uint32_t show_until_ = 0;
};

ENAGA_APP(EasyDaw)
