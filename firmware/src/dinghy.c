/* SPDX-License-Identifier: GPL-3.0-only */
/* SWELL: an FM-1 firmware on Dinghy. A pedal steel for ambient music.
 *
 * One finger plays a chord on six strings. OCT+ held is the B-bender: one string rises a whole step, the way a pedal
 * steel's pedal (or a Telecaster's B-bender) pulls it. OCT- held is the volume pedal: the chord swells up, and fades
 * back when you let go. GLIDE slides the strings from chord to chord, as the steel bar does. The effects (ECHO, HALL,
 * SHIMMER) run in parallel, after the pedal.
 *
 *   HOME  the neck: the chord's shape and name; SHAPE, GLIDE, BEND, BEND TIME (SELECT: the bent string)
 *   EDIT  the voice (ALGORITHM: GLASS, CLOUD, CHOIR): TONE, its own, DRIFT, STRUM; hold EDIT: a new voice
 *   ENV   the swell: ATTACK, RELEASE, PEDAL (its speed), FLOOR (where it rests). ENV again: the pedal latched down
 *   LFO   VIBRATO, TREMOLO, TONE or SWELLS, across the strings (SPREAD). LFO again: on / off
 *   ARP   finger picking: TRAVIS, ROLLS, P-I-M-A ...; RATE, RING, FEEL. ARP again: on / off
 *   SEQ   a chord progression: REC, then keys (SEL: a rest). LENGTH, STEPS, AUTO SWELL, AUTO BEND. PLAY plays it
 *   FX    ECHO, TIME, HALL, SHIMMER (FX again: FEEDBACK, SIZE, DRY, RISE)
 *   GLO   KEY, SCALE, HARMONY (IN KEY or STEEL BAR), TEMPO (GLO again: OCTAVE, MIDI CH, SYNC)
 *   SEL   pick the chord again; hold: mute the strings
 *
 * The files: swell.h (the strings, the voices, the bender, the pedal, the picking hand; the audio interrupt), effects.h
 * and shimmer.h (echo, hall, shimmer in parallel), scale.h (48 scales), this file (the chords, the keys, the
 * progression, the sounds, the pages). platform.c and the kit_*.h are Dinghy's. */
#include <stdint.h>
#define APP_NAME "SWELL"
static void app_idle(void);
static void clock_rt(uint32_t st);
#define LCD_IDLE app_idle                       /* while the screen's DMA runs: MIDI in */
#define MIDI_RT_HOOK(st) clock_rt(st)           /* clock and transport as they arrive: kit_clock.h */
#define LCD_MIRROR 1                            /* FM-1 Mirror: kit_mirror.h */
#define CV_MAX (240u * 150u)
#define BACKUP_TAG0 'S'
#define BACKUP_TAG1 'W'
#include "platform.c"
#if BOARD_SMK37
#include "smk_wheel.h"
#endif

#include "kit_clock.h"
#include "swell.h"
#include "scale.h"
#include "effects.h"

static void live_note(uint32_t on, uint32_t note, uint32_t vel);
static void live_panic(void);
static void midi_program(uint32_t p);
static void midi_cc(uint32_t n, uint32_t v);
#define MIDI_NOTE(on, note, vel) live_note(on, note, vel)
#define MIDI_PANIC() live_panic()
#define MIDI_PROGRAM(p) midi_program(p)
#define MIDI_CC(n, v) midi_cc(n, v)
#include "kit_midi.h"

/* ------------------------------------------------------------------------------------------------ the sound */
#define OUT_KNEE 14000
static int32_t output_level(int32_t sample)
{
    int32_t m = sample < 0 ? -sample : sample;  /* a soft ceiling: it should almost never be reached (sound_check.py) */
    if (m > OUT_KNEE) {
        int32_t excess = m - OUT_KNEE;
        m = OUT_KNEE + 6000 * excess / (6000 + excess);   /* (never past 20000: the FM-1 is never clipped) */
#ifdef SOUND_CHECK
        sat_n[SAT_OUT]++;
#endif
    }
    return sample < 0 ? -m : m;
}

/* Q15: each voice's level, so that six strings at once, at their loudest, stay under the ceiling with room to spare
 * (PLUMB's loudness, about -19 dB under the FM-1's full scale). Measured by tests/sound_check.py */
static const int16_t engine_gain[ENGINES] = {5200, 7600, 15200};

static void app_audio(int32_t *out, uint32_t frames)
{
    clock_audio(frames);
    strings_block(out, frames);
    int32_t g = engine_gain[pat.engine % ENGINES];
    for (uint32_t i = 0; i < 2u * frames; i++) out[i] = mul15(out[i], g);
    effects_process(out, frames);
    int32_t vol = midi_vol_q15();
    for (uint32_t i = 0; i < 2u * frames; i++) out[i] = (output_level(out[i]) * vol) >> 15;
}

#include "kit_mirror.h"
#define BACKUP_STOP() (live_panic(), clock_stop())
#include "kit_backup.h"

/* ---------------------------------------------------------------------------------------------- settings
 * The key, the scale and how the keys make chords are the music, not the sound: they stay when another sound is
 * loaded, and SAVE keeps them with the MIDI settings. */
#define LONG_MS 700u
#define EDIT_HOLD_MS 300u
#define SET_VER 1u
enum { HM_IN_KEY, HM_STEEL_BAR, HARMONIES };
static const char *const harmony_names[HARMONIES] = {"IN KEY", "STEEL BAR"};
static struct { uint8_t ver, ch, sync_int, tempo, key, scale, harmony; int8_t octave; } set = {SET_VER, 0, 0, 72, 0, 1, HM_IN_KEY, -1};

static char *put_num(char *p, int32_t v, int sign)
{
    char tmp[12];
    uint32_t n = 0, u = (uint32_t)(v < 0 ? -v : v);
    if (v < 0) *p++ = '-';
    else if (sign && v > 0) *p++ = '+';
    do { tmp[n++] = (char)('0' + u % 10u); u /= 10u; } while (u);
    while (n) *p++ = tmp[--n];
    *p = 0;
    return p;
}

static char *put_str(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    *p = 0;
    return p;
}

static const char *const pc_names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static char *put_note(char *p, int32_t pitch_q8)  /* "C#4" */
{
    int32_t n = (pitch_q8 + 128) >> 8;
    if (n < 0) n = 0;
    p = put_str(p, pc_names[n % 12]);
    return put_num(p, n / 12 - 1, 0);
}

/* --------------------------------------------------------------------------------------------- the chords
 * A shape is six steps of the scale, from the lowest string to the highest: OPEN is root, fifth, root, third, fifth,
 * root (steps 0 4 7 9 11 14 of a seven-note scale). IN KEY builds it on the scale's note under your finger: every chord
 * belongs to the key. STEEL BAR builds it once, on the key's own root, and slides that same chord to any key you
 * press, as a steel bar does on a tuned guitar. */
static const struct { const char *name; int8_t step[STRINGS]; } shapes[] = {
    {"OPEN", {0, 4, 7, 9, 11, 14}},
    {"ADD NINE", {0, 4, 7, 8, 9, 11}},
    {"SUS TWO", {0, 4, 7, 8, 11, 14}},
    {"SUS FOUR", {0, 4, 7, 10, 11, 14}},
    {"SEVENTH", {0, 4, 6, 9, 11, 13}},
    {"NINTH", {0, 4, 6, 8, 9, 11}},
    {"SIX NINE", {0, 4, 5, 8, 9, 12}},
    {"E9 STEEL", {0, 2, 4, 7, 9, 15}},
    {"FIFTHS", {0, 4, 8, 12, 16, 20}},
    {"QUARTAL", {0, 3, 6, 9, 12, 15}},
    {"OCTAVES", {0, 0, 7, 7, 14, 14}},
    {"OPEN G", {-3, 0, 4, 7, 9, 11}},           /* (the open G tuning, D G D G B D: the fifth under the root) */
};
#define SHAPES (sizeof shapes / sizeof shapes[0])
enum { SH_OPEN, SH_ADD9, SH_SUS2, SH_SUS4, SH_SEVENTH, SH_NINTH, SH_SIXNINE, SH_E9, SH_FIFTHS, SH_QUARTAL, SH_OCTAVES, SH_OPEN_G };

static const int8_t bend_semis[] = {-2, -1, 1, 2, 3, 4, 0};
static const char *const bend_names[] = {"DOWN 1 STEP", "DOWN 1/2", "UP 1/2", "UP 1 STEP", "UP 1 1/2", "UP 2 STEPS", "NEXT NOTE"};
#define BENDS (sizeof bend_semis)
#define BEND_NEXT (BENDS - 1u)

static void scale_apply(void)
{
    scale_select(set.scale);
    scale_now.transpose = (int8_t)set.key;
}

static int32_t lowest_note(void) { return 53 + 12 * set.octave; }   /* F3 (the lowest key), by OCTAVE */

/* the chord on a root note: six pitches (Q8), lowest string first; and the tuning of the open strings (the neck) */
static void chord_build(int32_t note, int32_t *p)
{
    const int8_t *st = shapes[pat.shape % SHAPES].step;
    if (set.harmony == HM_STEEL_BAR) {
        int32_t base = scale_step_pitch(0);
        for (uint32_t i = 0; i < STRINGS; i++) p[i] = note * 256 + scale_step_pitch(st[i]) - base;
    } else {
        int32_t r = scale_note_step(note);
        if (scale_step_pitch(r) > note * 256 + 128) r--;   /* (a key between two notes of the scale: the lower one) */
        for (uint32_t i = 0; i < STRINGS; i++) p[i] = scale_step_pitch(r + st[i]);
    }
}

static int32_t tuning_root(void)                /* the open strings: the key's chord, at or under the lowest key */
{
    int32_t n = lowest_note();
    while ((n - set.key + 120) % 12) n--;
    return n;
}

static int32_t bend_size_for(const int32_t *p)  /* the bent string's bend, Q8 */
{
    uint32_t b = pat.bend % BENDS;
    if (b != BEND_NEXT) return bend_semis[b] * 256;
    int32_t q = p[pat.bend_string % STRINGS], s = scale_note_step((q + 128) >> 8), np = scale_step_pitch(s + 1);
    for (uint32_t i = 0; i < 4u && np <= q + 32; i++) np = scale_step_pitch(++s + 1);
    return clampi(np - q, 64, 4 * 256);
}

/* a chord's name, from what the strings sound: the root is the note of the string on the shape's step 0 */
static const struct { uint16_t mask; const char *suffix; } chord_kinds[] = {
    {0x091, ""}, {0x089, "m"}, {0x085, "sus2"}, {0x0A1, "sus4"}, {0x891, "maj7"}, {0x489, "m7"}, {0x491, "7"},
    {0x095, "add9"}, {0x08D, "m(add9)"}, {0x895, "maj9"}, {0x48D, "m9"}, {0x495, "9"}, {0x291, "6"}, {0x289, "m6"},
    {0x295, "6/9"}, {0x28D, "m6/9"}, {0x049, "dim"}, {0x111, "aug"}, {0x081, "5"}, {0x001, ""}, {0x0A5, "sus2/4"},
    {0x4A1, "7sus4"}, {0x485, "7sus2"}, {0x8A1, "maj7sus4"}, {0x885, "maj7sus2"}, {0x8D1, "maj7#11"},
    {0x0D1, "add#11"}, {0x449, "m7b5"}, {0x249, "dim7"}, {0x481, "7no3"}, {0x881, "maj7no3"}, {0xA95, "maj13"},
    {0x4A5, "9sus4"}, {0x2A1, "6sus4"}, {0x8D5, "maj9#11"}, {0x0B1, "add4"}, {0x0A9, "m(add4)"}, {0x4AD, "m11"},
    {0x4A9, "m7add4"}, {0x88D, "m(maj9)"}, {0x889, "m(maj7)"}, {0x2A5, "6/9sus4"}, {0x4B1, "7add4"},
    {0x285, "6sus2"}, {0x0C5, "sus2#11"}, {0x0C1, "sus#4"}, {0x08B, "m(b9)"}, {0x093, "(b9)"}, {0x449 | 0x004, "m9b5"},
    {0x495 | 0x200, "13"}, {0x48D | 0x200, "m13"}, {0x491 | 0x200, "7/6"}, {0x105, "aug sus2"}, {0x895 | 0x200, "maj13"},
};

static char *chord_name(char *b, const int32_t *p)
{
    uint32_t ri = 0;                            /* the root: the string on step 0 (OPEN G: the second, the fifth under it) */
    while (ri < STRINGS - 1u && shapes[pat.shape % SHAPES].step[ri]) ri++;
    int32_t root = (p[ri] + 128) >> 8;
    uint32_t mask = 0;
    for (uint32_t i = 0; i < STRINGS; i++) mask |= 1u << ((((p[i] + 128) >> 8) - root + 1200) % 12);
    char *q = put_str(b, pc_names[(root + 1200) % 12]);
    for (uint32_t i = 0; i < sizeof chord_kinds / sizeof chord_kinds[0]; i++)
        if (chord_kinds[i].mask == mask) return put_str(q, chord_kinds[i].suffix);
    /* no common name: built up. The third (or sus), the seventh, then what else is in it */
#define HAS(i) (mask >> (i) & 1u)
    uint32_t used = 1u | 1u << 7;
    if (HAS(4)) used |= 1u << 4;
    else if (HAS(3)) { q = put_str(q, "m"); used |= 1u << 3; }
    else if (HAS(2) && !HAS(5)) { q = put_str(q, "sus2"); used |= 1u << 2; }
    else if (HAS(5)) { q = put_str(q, "sus4"); used |= 1u << 5; }
    if (HAS(11)) { q = put_str(q, "maj7"); used |= 1u << 11; }
    else if (HAS(10)) { q = put_str(q, "7"); used |= 1u << 10; }
    static const char *const ext[12] = {"", "b9", "9", "#9", "", "11", "#11", "", "b13", "6", "", ""};
    uint32_t more = mask & ~used, first = 1, paren = 0;
    for (uint32_t i = 1; i < 12u; i++) {
        if (!(more >> i & 1u) || !*ext[i]) continue;
        if (first) {
            paren = q[-1] != 0 && (q[-1] < 'A' || q[-1] > 'G') && q[-1] != '#';   /* (after "m", "sus4", "7": in brackets) */
            q = put_str(q, paren ? "(" : "");
            if (!(used & (3u << 10))) q = put_str(q, i == 9u ? "" : "add");
        }
        if (!first && ext[i][0] >= '0' && ext[i][0] <= '9') q = put_str(q, "/");
        q = put_str(q, ext[i]);
        first = 0;
    }
#undef HAS
    return paren ? put_str(q, ")") : q;
}

/* ------------------------------------------------------------------------------------------------- the sounds
 * 8 to start from and 8 USER slots that SAVE fills. A sound is the voice, the swell, the bender, the picking hand, the
 * LFO and the FX. */
#define FACTORY 8u
#define USERS 8u
static const char *const factory_names[FACTORY] = {
    "SLOW DAWN", "NASHVILLE MIST", "CLOUD PRAIRIE", "CHOIR OF WIRES", "FINGERPICKER", "NORTHERN LIGHTS",
    "EMPTY MOTEL", "TIDE POOL"
};
/* engine tone chr drift | strum shape glide bend | btime bstr attack release | pedal floor lfo-to rate |
 * depth spread pattern prate | ring feel echo etime | hall shim fdbk size | dry rise lfo-on pick-on */
static const patch_t factory[FACTORY] = {
    {ENG_GLASS, 35, 0, 30,  25, SH_E9, 40, 3,       15, 4, 62, 82,  60, 30, LT_VIBRATO, 45,
     15, 60, 0, 2,          70, 50, 35, 8,          60, 30, 55, 80,  80, 0, 1, 0},
    {ENG_GLASS, 45, 30, 20, 10, SH_OPEN, 30, 3,     12, 4, 20, 75,  55, 20, LT_VIBRATO, 55,
     10, 40, 0, 2,          70, 50, 40, 6,          50, 0, 50, 65,   90, 0, 1, 0},
    {ENG_CLOUD, 40, 50, 40, 0, SH_SIXNINE, 50, 3,   20, 4, 60, 85,  65, 75, LT_TONE, 30,
     40, 80, 0, 2,          70, 50, 20, 7,          70, 40, 40, 90,  70, 0, 1, 0},
    {ENG_CHOIR, 20, 30, 35, 30, SH_SUS2, 45, 3,     18, 4, 65, 85,  60, 50, LT_VOWEL, 30,
     35, 70, 0, 2,          70, 50, 15, 7,          75, 25, 40, 90,  75, 0, 1, 0},
    {ENG_GLASS, 50, 10, 15, 0, SH_OPEN, 20, 3,      12, 4, 5, 75,   50, 100, LT_VIBRATO, 50,
     0, 0, 0, 2,            80, 50, 30, 6,          45, 0, 40, 70,   90, 0, 0, 1},
    {ENG_CLOUD, 55, 70, 50, 40, SH_FIFTHS, 60, 6,   25, 4, 75, 90,  70, 100, LT_SWELLS, 25,
     25, 100, 0, 2,         70, 50, 25, 8,          80, 60, 50, 95,  60, 0, 1, 0},
    {ENG_GLASS, 30, 55, 20, 15, SH_ADD9, 35, 3,     15, 4, 10, 80,  55, 0, LT_VIBRATO, 50,
     12, 30, 0, 2,          70, 50, 50, 8,          55, 15, 55, 80,  90, 0, 1, 0},
    {ENG_CLOUD, 60, 30, 30, 0, SH_SEVENTH, 40, 6,   20, 4, 30, 80,  60, 100, LT_TONE, 40,
     30, 90, 5, 3,          95, 60, 35, 6,          60, 50, 45, 85,  75, 1, 1, 1},
};
static struct { uint32_t magic; patch_t user[USERS]; } store;
#define PRESET_MAGIC 0x53575331u                /* "SWS1" */
#define PRESET_BLOB 0u
static uint8_t preset, last_user = FACTORY;

static void preset_name(uint8_t p, char *b)
{
    if (p < FACTORY) { put_str(b, factory_names[p]); return; }
    put_str(b, "USER ");
    b[5] = (char)('1' + p - FACTORY);
    b[6] = 0;
}

static int patch_ok(const patch_t *s)           /* a sound read from flash, checked value by value */
{
    return s->engine < ENGINES && s->tone <= 100 && s->chr <= 100 && s->drift <= 100 && s->strum <= 100 &&
           s->shape < SHAPES && s->glide <= 100 && s->bend < BENDS && s->bend_time <= 100 && s->bend_string < STRINGS &&
           s->attack <= 100 && s->release <= 100 && s->pedal_time <= 100 && s->floor <= 100 &&
           s->lfo_target < LFO_TARGETS && s->lfo_rate <= 100 && s->lfo_depth <= 100 && s->lfo_spread <= 100 &&
           s->pick_pattern < PATTERNS && s->pick_rate < PICK_RATES && s->ring <= 100 && s->feel <= 100 &&
           s->echo <= 100 && s->echo_time < 9 && s->hall <= 100 && s->shimmer <= 100 && s->feedback <= 90 &&
           s->size <= 100 && s->dry <= 100 && s->rise <= 1 && s->lfo_on <= 1 && s->pick_on <= 1;
}

static void preset_load(uint8_t p)
{
    if (p >= FACTORY + USERS) p = 0;
    preset = p;
    patch_t next = p < FACTORY ? factory[p] : store.user[p - FACTORY];
    if (!patch_ok(&next)) next = factory[p % FACTORY];
    pat = next;
    if (p >= FACTORY) last_user = p;
}

static void presets_init(void)
{
    if (blob_load(PRESET_BLOB, &store, sizeof store) < 0 || store.magic != PRESET_MAGIC) {
        store.magic = PRESET_MAGIC;
        for (uint32_t i = 0; i < USERS; i++) store.user[i] = factory[i];
    }
    for (uint32_t i = 0; i < USERS; i++) if (!patch_ok(&store.user[i])) store.user[i] = factory[i];
}

static void midi_program(uint32_t p) { preset_load((uint8_t)(p % (FACTORY + USERS))); }

/* ------------------------------------------------------------------------------------- the derived settings */
static const uint8_t echo_clocks[] = {3, 4, 6, 8, 9, 12, 18, 24, 36};
static const char *const echo_names[] = {"1/32", "1/16 T", "1/16", "1/8 T", "1/16 D", "1/8", "1/8 D", "1/4", "1/4 D"};
#define ECHOS (sizeof echo_clocks)

static uint32_t blocks_of(uint32_t ms) { uint32_t b = ms * 2756u / 1000u; return b ? b : 1u; }
static uint32_t glide_ms(void) { return pat.glide ? time_ms[20 + pat.glide * 60u / 100u] : 0u; }
static uint32_t bend_ms(void) { return 20u + pat.bend_time * 20u; }
static uint32_t strum_ms(void) { return pat.strum * 6u; }
static uint32_t lfo_mhz(void)                   /* 0.02 .. 10 Hz, in thousandths */
{
    uint32_t e = pat.lfo_rate * 9u * 768u / 100u, oct = e / 768u;
    return ((20u * (exp2_q30[e % 768u] >> 14)) >> 16) << oct;
}
static uint32_t bpm_now(void) { uint32_t b = (clock_bpm10() + 5u) / 10u; return b < 30u ? 30u : b > 300u ? 300u : b; }

static uint8_t pedal_latch;
static void sound_publish(void)
{
    uint32_t a = time_ms[pat.attack], r = pat.release;
    atk_step = ENV_ONE / (int32_t)blocks_of(a);
    rel_fall = (int32_t)fall_q24[r > 99u ? 99u : r];
    rel_forever = r >= 100u;
    ring_fall = (int32_t)fall_q24[pat.ring > 99u ? 99u : pat.ring];
    pedal_step = 32767u / blocks_of(time_ms[pat.pedal_time]);
    pedal_floor = pat.floor * 32767u / 100u;
    bend_step = 32767u / blocks_of(bend_ms());
    glide_blocks = (int32_t)(glide_ms() ? blocks_of(glide_ms()) : 0u);
    strum_frames = (int32_t)(strum_ms() * 441u / 10u);
    lfo_inc = lfo_mhz() * 97392u / 1000u;
    lfo_on_now = pat.lfo_on;
    feel_q8 = pat.feel * 256u / 100u;
    tone_q15 = pat.tone * 327;
    chr_q15 = pat.chr * 327;
    drift_q8 = pat.drift * 51 / 100;
    arp_step_frames = 110250u * pick_div[pat.pick_rate % PICK_RATES] / bpm_now();
    /* the FX */
    uint32_t bpm = bpm_now();
    shim_amount = pat.shimmer;
    shim_step = pat.rise ? 32768u : 65536u;
    dry_q15 = pat.dry * 327;
    echo_time = 22050u * 60u * echo_clocks[pat.echo_time % ECHOS] / (24u * bpm);   /* (at 22.05 kHz) */
    echo_fb_q15 = pat.feedback * 80 * 327 / 90;   /* (90 % on the knob: 80 % in the loop) */
    echo_mix_target = pat.echo * 327;
    uint32_t hs = (uint32_t)pat.hall | (uint32_t)pat.size << 8;
    static uint32_t hall_prev = ~0u;
    if (hs != hall_prev) { hall_prev = hs; hall_configure(pat.hall != 0, (uint8_t)(30u + pat.size * 55u / 100u), 55, pat.hall); }
    fx_trim_q15 = 32767 * 100 / (100 + (pat.echo + pat.hall + pat.shimmer) * 25 / 100);
}

/* ---------------------------------------------------------------------------------------------- playing */
static int32_t chord_now[STRINGS], open_now[STRINGS];   /* the chord sounding (Q8), and the open strings */
static int32_t root_now = -1;                   /* its root note (-1: none yet) */
static uint8_t chord_held;                      /* a key (or the progression) holds it */
static uint8_t midi_sent[STRINGS];

static void midi_chord_out(const int32_t *p, int on)
{
    uint32_t ch = midi_out_ch();
    for (uint32_t i = 0; i < STRINGS; i++) {
        if (midi_sent[i]) { midi_send(0x80u | ch, midi_sent[i], 0); midi_sent[i] = 0; }
        if (on) { midi_sent[i] = (uint8_t)clampi((p[i] + 128) >> 8, 1, 127); midi_send(0x90u | ch, midi_sent[i], 90); }
    }
}

static void tuning_update(void)
{
    chord_build(tuning_root(), open_now);
}

static void play_root(int32_t note)             /* a chord, on this root: struck or slid */
{
    int32_t p[STRINGS];
    chord_build(note, p);
    uint8_t slide = root_now >= 0 && glide_blocks != 0;
    for (uint32_t i = 0; i < STRINGS; i++) { chord_pub.pitch[i] = p[i]; chord_now[i] = p[i]; }
    chord_pub.slide = slide;
    chord_seq++;
    arp_run = pat.pick_on;
    if (pat.pick_on) arp_restart = 1;
    root_now = note;
    chord_held = 1;
    bend_size_q8 = bend_size_for(p);
    midi_chord_out(p, 1);
}

static void chord_let_go(void)
{
    chord_held = 0;
    arp_run = 0;
    release_seq++;
    midi_chord_out(chord_now, 0);
}

static void chord_refresh(void)                 /* SHAPE, KEY, SCALE, HARMONY turned: the chord sounding follows */
{
    tuning_update();
    if (root_now < 0) return;
    int32_t p[STRINGS];
    chord_build(root_now, p);
    for (uint32_t i = 0; i < STRINGS; i++) { chord_pub.pitch[i] = p[i]; chord_now[i] = p[i]; }
    bend_size_q8 = bend_size_for(p);
    if (!chord_held) return;
    chord_pub.slide = 1;
    chord_seq++;
}

/* ---------------------------------------------------------------------------------- the progression (SEQ) */
#define SEQ_MAX 16u
static const uint8_t seq_beats[] = {1, 2, 4, 8, 16};
static const char *const seq_len_names[] = {"1 BEAT", "2 BEATS", "1 BAR", "2 BARS", "4 BARS"};
#define SEQ_LENS (sizeof seq_beats)
enum { AB_OFF, AB_HALF, AB_LAST_BEAT, AB_EVERY_2ND, AUTO_BENDS };
static const char *const auto_bend_names[AUTO_BENDS] = {"OFF", "HALF WAY", "LAST BEAT", "EVERY 2ND"};
static struct { uint8_t note[SEQ_MAX], n, len, auto_swell, auto_bend; } seq = {{0}, 0, 2, 0, 0};   /* note 0: a rest */
static uint8_t rec_on, rec_fresh;
static int32_t seq_step = -1;                   /* the step sounding (-1: none) */
static uint8_t seq_pedal, seq_bend;             /* the progression's own swell and bend */
static uint8_t live_keys;                       /* the panel's keys hold a chord: the progression waits */

static void seq_record(int32_t note)            /* (0: a rest) */
{
    if (rec_fresh) { seq.n = 0; rec_fresh = 0; }
    if (seq.n < SEQ_MAX) seq.note[seq.n++] = (uint8_t)note;
}

static void seq_poll(void)
{
    if (!clk_run || !seq.n) {
        if (seq_step >= 0) { seq_step = -1; if (!live_keys) chord_let_go(); }
        seq_pedal = seq_bend = 0;
        return;
    }
    uint32_t per = 24u * seq_beats[seq.len % SEQ_LENS], t = clk_tick;
    uint32_t step = t / per % seq.n, in = t % per;
    if ((int32_t)step != seq_step) {
        seq_step = (int32_t)step;
        if (!live_keys) {
            if (seq.note[step]) play_root(seq.note[step]);
            else chord_let_go();
        }
    }
    seq_pedal = seq.auto_swell && seq.note[step] && in < per * 7u / 10u;
    switch (seq.auto_bend) {
    case AB_HALF: seq_bend = in >= per / 2u; break;
    case AB_LAST_BEAT: seq_bend = in >= per - 24u && per > 24u; break;
    case AB_EVERY_2ND: seq_bend = step % 2u == 1u && in < per - 6u; break;
    default: seq_bend = 0; break;
    }
    if (!seq.note[step]) seq_bend = 0;
}

/* ---------------------------------------------------------------------------------------------- MIDI in */
static uint8_t midi_held[128 / 8];
static void live_note(uint32_t on, uint32_t note, uint32_t vel)
{
    (void)vel;
    note &= 127u;
    if (on) {
        midi_held[note / 8u] |= (uint8_t)(1u << (note % 8u));
        play_root((int32_t)note);
        if (rec_on) seq_record((int32_t)note);
    } else {
        midi_held[note / 8u] &= (uint8_t)~(1u << (note % 8u));
        uint32_t any = 0;
        for (uint32_t i = 0; i < sizeof midi_held; i++) any |= midi_held[i];
        if (!any && !fm1_in.notes && root_now == (int32_t)note) chord_let_go();
    }
}
static void live_panic(void)
{
    for (uint32_t i = 0; i < sizeof midi_held; i++) midi_held[i] = 0;
    chord_held = 0; arp_run = 0; mute_seq++;
}
static void midi_cc(uint32_t n, uint32_t v)
{
    if (n == 11u) expr_q15 = (int32_t)(v * 258u);   /* an expression pedal: the volume pedal */
}

/* -------------------------------------------------------------------------------------------- the screen
 * As LOOPHEADS, BUOY, PLUMB, CLEPSYDRA: IBM Plex Mono, the title and the battery on top, the CHORD LINE under it on
 * every page (the chord, the pedal, the bend), a picture, the four knobs numbered underneath, a hint at the bottom.
 * Three colours carry the idea: steel for the strings, amber for the swell and the bend (what your left hand does),
 * mist for the air the effects make. */
#include "ui_font.h"
#include "swell_boot_logo.h"

#define C_BG RGB(10, 12, 24)
#define C_STEEL RGB(200, 212, 228)
#define C_STEEL_DIM RGB(92, 100, 116)
#define C_AMBER RGB(255, 180, 84)
#define C_AMBER_DIM RGB(120, 80, 40)
#define C_MIST RGB(168, 150, 236)
#define C_MIST_DIM RGB(70, 62, 110)
#define C_KEY RGB(236, 234, 228)
#define C_OFF RGB(136, 142, 158)
#define C_RULE RGB(40, 46, 64)
#define C_GRAPH RGB(22, 26, 42)
#define C_WOOD RGB(38, 28, 26)
#define C_FRET RGB(126, 130, 140)
#define C_NUT RGB(222, 214, 196)
#define C_INLAY RGB(132, 122, 108)              /* (mother of pearl: clear on the wood, small, under the finger dots) */
#define UI_LEFT 15u
#define UI_WIDTH 210u
#define UI_FOOTER_Y 218u
#define UI_BATTERY_WIDTH 27u
#define LINE_Y 46u
#define PIC_Y 66u
#define PIC_H 64u
#define ROW_Y 136u
#define ROW_H 19u
#define BOOT_LOGO_MS 1800u
#define BOX_X 8u
#define BOX_W 224u

enum { P_HOME, P_ARP, P_SEQ, P_EDIT, P_ENV, P_LFO, P_FX, P_GLO };
static uint8_t fx_page2, glo_page2;

static void ui_text(uint32_t x, uint32_t y, uint32_t width, const felucca_font_t *font, const char *text, uint16_t color, int align)
{
    draw_text_box_bg(x, y, width, font, text, color, align, C_BG);
}
static void ui_divider(uint32_t y, uint16_t color) { lcd_fill(UI_LEFT, y, UI_WIDTH, 1, color); }
static void ui_footer(const char *hint, uint16_t color) { ui_text(UI_LEFT, UI_FOOTER_Y, UI_WIDTH, &UI_SMALL, hint, color, 1); }

static void ui_row(uint32_t knob, const char *label, const char *value, uint16_t value_colour)
{
    char n[3] = {(char)('1' + knob), ' ', 0};
    cv_begin(UI_WIDTH, UI_BODY.h, C_BG);
    if (*label) {
        int32_t x = cv_text(0, 0, &UI_BODY, n, C_OFF, C_BG);
        cv_text(x, 0, &UI_BODY, label, C_KEY, C_BG);
        cv_text((int32_t)UI_WIDTH - text_w(&UI_BODY, value), 0, &UI_BODY, value, value_colour, C_BG);
    }
    cv_blit(UI_LEFT, ROW_Y + knob * ROW_H);
}

#if !BOARD_SMK37
static uint8_t read_battery_level(uint32_t now)
{
    static uint32_t last_read;
    static int32_t average;
    static uint8_t level = UINT8_MAX;
    if (now - last_read >= 250u) {
        last_read = now;
        int32_t raw = fm1_adc_read(FM1_ADC_BATT);
        if (raw > 0) {
            average = average ? average + (raw * 16 - average) / 4 : raw * 16;
            level = average >= 591 * 16 ? 3 : average >= 561 * 16 ? 2 : average >= 531 * 16 ? 1 : 0;
        }
    }
    return level;
}

static void draw_battery(uint8_t level)
{
    uint16_t outline = level == UINT8_MAX ? C_RULE : C_OFF;
    cv_begin(UI_BATTERY_WIDTH, 12, C_BG);
    cv_rect(0, 0, 24, 12, outline);
    cv_rect(1, 1, 22, 10, C_BG);
    cv_rect(24, 4, 3, 4, outline);
    if (level != UINT8_MAX)
        for (uint32_t i = 0; i < level; i++) cv_rect(3 + i * 6, 3, 5, 6, C_AMBER);
    cv_blit(UI_LEFT + UI_WIDTH - UI_BATTERY_WIDTH, 17);
}
#endif

static void draw_boot_logo(void)
{
    lcd_fill(0, 0, 240, 240, C_BG);
    uint32_t run = 0, remaining = 0;
    uint16_t color = 0;
    for (uint32_t y = 0; y < BOOT_LOGO_HEIGHT; y += cv_h) {
        cv_begin(BOOT_LOGO_WIDTH, BOOT_LOGO_HEIGHT - y, C_BG);
        uint16_t *pixel = cv_px;
        uint32_t pixels = cv_w * cv_h;
        while (pixels) {
            if (!remaining) {
                remaining = boot_logo_runs[run++];
                color = swap16(boot_logo_runs[run++]);
            }
            uint32_t count = remaining < pixels ? remaining : pixels;
            remaining -= count;
            pixels -= count;
            while (count--) *pixel++ = color;
        }
        cv_blit(BOOT_LOGO_X, BOOT_LOGO_Y + y);
    }
    ui_text(UI_LEFT, 214, UI_WIDTH, &UI_SMALL, "v" APP_VER, C_OFF, 1);
}

static void fmt(char *b, int32_t v, const char *unit) { put_str(put_num(b, v, 0), unit); }
static void fmt_ms(char *b, uint32_t ms)
{
    if (ms < 1000u) { fmt(b, (int32_t)ms, " MS"); return; }
    char *p = put_num(b, (int32_t)(ms / 1000u), 0);
    if (ms < 10000u && ms % 1000u) { *p++ = '.'; *p++ = (char)('0' + ms % 1000u / 100u); }
    put_str(p, " S");
}
static void fmt_hz(char *b, uint32_t mhz)
{
    char *p;
    if (mhz < 1000u) { p = put_str(b, "0."); *p++ = (char)('0' + mhz / 100u); *p++ = (char)('0' + mhz / 10u % 10u); put_str(p, " HZ"); return; }
    p = put_num(b, (int32_t)(mhz / 1000u), 0);
    *p++ = '.'; *p++ = (char)('0' + mhz % 1000u / 100u);
    put_str(p, " HZ");
}

static void cv_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    for (int32_t dy = -r; dy <= r; dy++)
        for (int32_t dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r + r / 2) cv_pset(cx + dx, cy + dy, c);
}
static void cv_ring(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    for (int32_t dy = -r; dy <= r; dy++)
        for (int32_t dx = -r; dx <= r; dx++) {
            int32_t d = dx * dx + dy * dy;
            if (d <= r * r + r / 2 && d >= (r - 1) * (r - 1)) cv_pset(cx + dx, cy + dy, c);
        }
}

static int32_t bent_chord(int32_t *p)           /* the chord as it sounds now, the bend in it: how far it is bent (Q15) */
{
    int32_t lever = bend_lever_q15;
    for (uint32_t i = 0; i < STRINGS; i++) p[i] = chord_now[i];
    p[pat.bend_string % STRINGS] += (bend_size_q8 * lever) >> 15;
    return lever;
}

static void chord_title(char *b)                /* "C6", or "C > C6" while it bends */
{
    int32_t p[STRINGS];
    if (root_now < 0) { put_str(b, "SWELL"); return; }
    int32_t lever = bent_chord(p);
    chord_name(b, lever > 30000 ? p : chord_now);   /* (bent: the chord it became, in amber) */
}

/* --- the CHORD LINE, on every page: the chord, the volume pedal, the bend */
static void draw_chord_line(uint8_t page)
{
    char b[32];
    cv_begin(UI_WIDTH, 16, C_BG);
    int32_t x;
    if (page == P_HOME) {
        char *q = put_str(b, harmony_names[set.harmony % HARMONIES]);
        q = put_str(q, "  ");
        q = put_str(q, pc_names[set.key % 12u]);
        put_str(q, " ");
        x = cv_text(0, 1, &UI_SMALL, b, C_STEEL, C_BG);
        cv_text(x, 1, &UI_SMALL, scales[scale_now.scale].name, C_OFF, C_BG);
    } else {
        int32_t p[STRINGS];
        if (root_now >= 0) { bent_chord(p); chord_name(b, p); } else put_str(b, "-");
        cv_text(0, 1, &UI_SMALL, b, bend_lever_q15 > 1000 ? C_AMBER : C_STEEL, C_BG);
    }
    /* the pedal: a bar that fills as it swells; FLOOR is a tick */
    int32_t w = 44, x0 = (int32_t)UI_WIDTH - w, lv = pedal_q15 * w / 32767, fl = (int32_t)pat.floor * w / 100;
    cv_rect(x0, 6, w, 5, C_GRAPH);
    cv_rect(x0, 6, lv, 5, pedal_held || pedal_latch ? C_AMBER : C_AMBER_DIM);
    cv_rect(x0 + clampi(fl, 0, w - 1), 3, 1, 11, C_OFF);
    cv_rect(x0 - 8, 0, 8, 16, C_BG);
    cv_blit(UI_LEFT, LINE_Y);
}

/* --- HOME: the neck. Six strings (1, the highest, on top, as in a tab), frets spaced as on a guitar, the inlays; the
 * chord's notes as dots where a finger would hold them (or the steel bar across all six). The bent string turns amber
 * and curves as it is pulled; the strings that sound shimmer. */
static const uint8_t fret_x[13] = {16, 38, 60, 80, 98, 116, 133, 149, 164, 178, 191, 204, 216};
static int32_t neck_from;                       /* the first fret in view */

static int32_t fret_pos_x(int32_t f_q8)         /* where a finger holds fret f (Q8, fractions: sliding) */
{
    int32_t f = f_q8 - neck_from * 256;
    if (f <= 0) return 9;                       /* open: at the nut */
    if (f > 12 * 256) f = 12 * 256;
    int32_t i = f >> 8, fr = f & 255;
    int32_t a = i == 0 ? 9 : (fret_x[i - 1] + fret_x[i]) / 2, b = i >= 12 ? fret_x[12] - 4 : (fret_x[i] + fret_x[i + 1]) / 2;
    if (i == 0) b = (fret_x[0] + fret_x[1]) / 2;
    return a + (b - a) * fr / 256;
}

static void draw_neck_pic(uint32_t now)
{
    int32_t fret[STRINGS], lo = 99 * 256, hi = 0;
    for (uint32_t i = 0; i < STRINGS; i++) {
        int32_t pnow = str[i].pitch ? str[i].pitch : chord_now[i];
        fret[i] = root_now >= 0 ? pnow - open_now[i] : 0;
        if (fret[i] < 0) fret[i] = 0;
        if (fret[i] < lo) lo = fret[i];
        if (fret[i] > hi) hi = fret[i];
    }
    int32_t want = lo / 256 - 2;                /* keep the shape in view (12 frets) */
    if (hi / 256 > want + 11) want = hi / 256 - 11;
    if (want < 0) want = 0;
    neck_from = want;

    cv_begin(BOX_W, PIC_H, C_BG);
    int32_t top = 5, gap = 9, bot = top + 5 * gap;
    cv_rect(10, top - 4, BOX_W - 12, bot - top + 9, C_WOOD);
    for (uint32_t i = 1; i <= 12u; i++) cv_rect(fret_x[i], top - 4, 2, bot - top + 9, C_FRET);
    if (neck_from == 0) cv_rect(10, top - 4, 4, bot - top + 9, C_NUT);
    else cv_rect(10, top - 4, 1, bot - top + 9, C_FRET);
    for (uint32_t i = 1; i <= 12u; i++) {      /* the inlays: 3 5 7 9, two at 12 (and again above it) */
        int32_t f = neck_from + (int32_t)i, m = f % 12, x = (fret_x[i - 1] + fret_x[i]) / 2;
        if (m == 3 || m == 5 || m == 7 || m == 9) cv_disc(x, (top + bot) / 2, 2, C_INLAY);
        if (m == 0 && f) { cv_disc(x, top + gap + gap / 2, 2, C_INLAY); cv_disc(x, bot - gap - gap / 2, 2, C_INLAY); }
    }
    char b[8];
    put_num(b, neck_from + 1, 0);
    if (neck_from) cv_text(fret_x[0] + 4, bot + 4, &UI_SMALL, b, C_OFF, C_BG);
    /* the strings: k = guitar string 1 (top) .. 6; the voice str[5 - row] */
    uint32_t bs = pat.bend_string % STRINGS;
    int32_t lever = bend_lever_q15;
    for (uint32_t row = 0; row < STRINGS; row++) {
        uint32_t s = STRINGS - 1u - row;
        int32_t y = top + (int32_t)row * gap, lv = str[s].level_now, bent = s == bs;
        uint16_t c = bent && lever > 800 ? C_AMBER : lv > 500 ? C_STEEL : C_STEEL_DIM;
        int32_t fx = fret_pos_x(fret[s]), pull = bent ? lever * 7 / 32767 : 0;
        int32_t amp = lv > 300 ? 1 + lv / 12000 : 0;
        for (int32_t x = 11; x < (int32_t)BOX_W - 2; x++) {
            int32_t yy = y;
            if (pull) {                         /* the bend: the string pushed across, most at the finger */
                int32_t d = x < fx ? (x - 11) * 256 / (fx - 10) : (int32_t)(BOX_W - 2 - x) * 256 / ((int32_t)BOX_W - 2 - fx);
                yy -= pull * d / 256;
            }
            if (amp && x > fx) yy += (int32_t)((sinq((uint32_t)(x * 0x0C000000) + now * 0x02800000u * (s + 3u)) * amp) >> 15);
            cv_pset(x, yy, c);
            if (row >= 3u) cv_pset(x, yy + 1, row >= 4u ? c : C_STEEL_DIM);   /* (the wound strings, thicker) */
        }
        put_num(b, (int32_t)row + 1, 0);
        cv_text(0, y - 6, &UI_SMALL, b, bent ? C_AMBER : C_OFF, C_BG);
        if (root_now < 0) continue;
        if (set.harmony == HM_STEEL_BAR) continue;
        int32_t dy = y - pull;
        if (fret[s] < 128 && neck_from == 0) cv_ring(fx, dy, 3, bent ? C_AMBER : C_STEEL);   /* open */
        else cv_disc(fx, dy, 3, bent ? C_AMBER : lv > 500 ? C_KEY : C_STEEL);
    }
    if (root_now >= 0 && set.harmony == HM_STEEL_BAR) {   /* the steel bar across all six */
        int32_t x = fret_pos_x(fret[0]);
        cv_rect(x - 2, top - 5, 5, bot - top + 11, C_STEEL_DIM);
        cv_rect(x - 1, top - 5, 2, bot - top + 11, C_KEY);
        int32_t y = top + (int32_t)(STRINGS - 1u - bs) * gap - lever * 7 / 32767;
        if (lever > 800) cv_disc(x, y, 2, C_AMBER);
    }
    /* the bent string's note, and where the bend takes it */
    if (root_now >= 0) {
        char t[24], *q = put_str(t, "");
        q = put_note(q, chord_now[bs]);
        q = put_str(q, lever > 800 ? ">" : " ");
        if (lever > 800) put_note(q, chord_now[bs] + bend_size_q8);
        cv_text((int32_t)BOX_W - text_w(&UI_SMALL, t), bot + 4, &UI_SMALL, t, lever > 800 ? C_AMBER : C_OFF, C_BG);
    }
    cv_blit(BOX_X, PIC_Y);
}

static void draw_home_rows(void)
{
    char v[24];
    ui_row(0, "SHAPE", shapes[pat.shape % SHAPES].name, C_STEEL);
    if (pat.glide) fmt_ms(v, glide_ms());
    ui_row(1, "GLIDE", pat.glide ? v : "OFF", C_STEEL);
    ui_row(2, "BEND", bend_names[pat.bend % BENDS], C_AMBER);
    fmt_ms(v, bend_ms());
    ui_row(3, "BEND TIME", v, C_AMBER);
}

/* --- EDIT: the voice, live (a scope on what the strings play) */
static void draw_edit_pic(void)
{
    cv_begin(BOX_W, PIC_H, C_BG);
    cv_rect(0, PIC_H / 2, BOX_W, 1, C_GRAPH);
    int32_t prev = PIC_H / 2, peak = 1;
    for (uint32_t i = 0; i < SCOPE_N; i++) { int32_t a = scope[i] < 0 ? -scope[i] : scope[i]; if (a > peak) peak = a; }
    if (peak < 4000) peak = 4000;
    for (uint32_t i = 0; i < BOX_W && i < SCOPE_N; i++) {
        int32_t y = PIC_H / 2 - scope[i] * (int32_t)(PIC_H / 2 - 3) / peak;
        if (i) cv_line((int32_t)i - 1, prev, (int32_t)i, y, C_STEEL);
        prev = y;
    }
    cv_text(0, 0, &UI_SMALL, engine_names[pat.engine % ENGINES], C_AMBER, C_BG);
    cv_blit(BOX_X, PIC_Y);
}

static void draw_edit_rows(void)
{
    char v[16];
    uint8_t e = pat.engine % ENGINES;
    fmt(v, pat.tone, "%");
    ui_row(0, engine_tone_names[e], v, C_STEEL);
    if (e == ENG_CHOIR) {
        static const char *const vw[5] = {"U", "O", "A", "E", "I"};
        uint32_t i = (pat.chr * 4u + 12u) / 100u;
        fmt(v, pat.chr, "% ");
        char *q = v;
        while (*q) q++;
        put_str(q, vw[i > 4u ? 4u : i]);
    } else if (e == ENG_GLASS) {
        uint32_t r100 = 100u + pat.chr * 3u;    /* the ratio x 100 */
        char *p = put_num(v, (int32_t)(r100 / 100u), 0);
        *p++ = '.'; *p++ = (char)('0' + r100 % 100u / 10u); *p++ = (char)('0' + r100 % 10u);
        put_str(p, " : 1");
    } else fmt(v, pat.chr, "%");
    ui_row(1, engine_char_names[e], v, C_STEEL);
    fmt(v, pat.drift, "%");
    ui_row(2, "DRIFT", v, C_STEEL);
    if (pat.strum) fmt(v, (int32_t)strum_ms(), " MS"); else put_str(v, "ALL AT ONCE");
    ui_row(3, "STRUM", v, C_STEEL);
}

/* --- ENV: the swell. The chord's own envelope, and the pedal over it */
static void draw_env_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    int32_t base = PIC_H - 6, top = 6, W = (int32_t)UI_WIDTH;
    cv_rect(0, base, W, 1, C_RULE);
    int32_t xa = 4 + pat.attack * 70 / 100, xr = W - 4 - (pat.release >= 100 ? 0 : 70 - pat.release * 60 / 100);
    int32_t fl = base - (base - top) * pat.floor / 100;
    for (int32_t x = 0; x < W; x++) {           /* the chord: swell in, hold, let go */
        int32_t y;
        if (x < 4) y = base;
        else if (x < xa) y = base - (base - top) * (x - 4) / (xa - 4 ? xa - 4 : 1);
        else if (x < W * 2 / 3) y = top;
        else if (pat.release >= 100) y = top;
        else { int32_t d = (x - W * 2 / 3) * 100 / (xr - W * 2 / 3 > 1 ? xr - W * 2 / 3 : 1); y = d >= 100 ? base : top + (base - top) * d / 100; }
        cv_rect(x, y, 1, base - y, C_GRAPH);
        cv_pset(x, y, C_STEEL);
    }
    for (int32_t x = 0; x < W; x += 3) cv_pset(x, fl, C_AMBER_DIM);   /* FLOOR */
    int32_t yp = base - (base - top) * pedal_q15 / 32767;   /* the pedal now */
    cv_rect(W - 8, yp, 6, base - yp, C_AMBER);
    cv_text(0, 0, &UI_SMALL, pedal_latch ? "PEDAL LATCHED" : "", C_AMBER, C_BG);
    if (pat.release >= 100) cv_text(W - 82, 0, &UI_SMALL, "RINGS ON", C_OFF, C_BG);
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_env_rows(void)
{
    char v[16];
    fmt_ms(v, time_ms[pat.attack]);
    ui_row(0, "ATTACK", v, C_STEEL);
    if (pat.release < 100) fmt_ms(v, time_ms[pat.release]);
    ui_row(1, "RELEASE", pat.release < 100 ? v : "FOREVER", C_STEEL);
    fmt_ms(v, time_ms[pat.pedal_time]);
    ui_row(2, "PEDAL", v, C_AMBER);
    fmt(v, pat.floor, "%");
    ui_row(3, "FLOOR", v, C_AMBER);
}

/* --- LFO: one sine, and the six strings on it */
static void draw_lfo_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    int32_t mid = PIC_H / 2, depth = pat.lfo_on ? pat.lfo_depth : 0, prev = mid;
    uint16_t c = depth ? C_STEEL : C_STEEL_DIM;
    for (uint32_t x = 0; x < UI_WIDTH; x++) {
        int32_t y = mid - sinq(x * (0xFFFFFFFFu / UI_WIDTH)) * (depth ? depth : 20) * 26 / (32768 * 100);
        if (x) cv_line((int32_t)x - 1, prev, (int32_t)x, y, c);
        prev = y;
    }
    uint8_t one = pat.lfo_target == LT_VOWEL && pat.engine == ENG_CHOIR;   /* (the vowel: one for all six) */
    for (uint32_t k = 0; k < (one ? 1u : STRINGS); k++) {
        uint32_t ph = lfo_ph + k * (uint32_t)pat.lfo_spread * 7158278u;
        int32_t x = (int32_t)((ph >> 16) * UI_WIDTH >> 16);
        int32_t y = mid - sinq(ph) * (depth ? depth : 20) * 26 / (32768 * 100);
        cv_disc(x, y, one ? 4 : 3, k == pat.bend_string && !one ? C_AMBER : C_KEY);
    }
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_lfo_rows(void)
{
    char v[16];
    uint8_t t = pat.lfo_target % LFO_TARGETS;
    ui_row(0, "TARGET", lfo_target_names[t == LT_VOWEL && pat.engine != ENG_CHOIR ? LT_TONE : t], C_STEEL);
    fmt_hz(v, lfo_mhz());
    ui_row(1, "RATE", v, C_STEEL);
    fmt(v, pat.lfo_depth, "%");
    ui_row(2, "DEPTH", v, C_STEEL);
    fmt(v, pat.lfo_spread, "%");
    ui_row(3, "SPREAD", t == LT_VOWEL && pat.engine == ENG_CHOIR ? "ONE VOWEL" : pat.lfo_spread ? v : "TOGETHER", C_STEEL);
}

/* --- ARP: the picking hand. The six strings, the pattern drawn on them, the pick that just sounded */
static uint32_t pick_seen_ui[STRINGS], pick_at[STRINGS];
static void draw_arp_pic(uint32_t now)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    uint32_t pi = pat.pick_pattern % PATTERNS, len = patterns[pi].len;
    int32_t gap = 8, top = 5, colw = ((int32_t)UI_WIDTH - 40) / (int32_t)len;
    for (uint32_t row = 0; row < STRINGS; row++) {
        uint32_t s = STRINGS - 1u - row;
        int32_t y = top + (int32_t)row * gap;
        uint8_t hot = now - pick_at[s] < 140u && pat.pick_on;
        cv_rect(14, y, (int32_t)UI_WIDTH - 54, 1, hot ? C_KEY : C_STEEL_DIM);
        char b[2] = {(char)('1' + row), 0};
        cv_text(0, y - 6, &UI_SMALL, b, s < 3u ? C_AMBER_DIM : C_OFF, C_BG);
        if (pi == PAT_WANDER) continue;
        for (uint32_t st = 0; st < len; st++) {
            if (!(patterns[pi].step[st] >> s & 1u)) continue;
            int32_t x = 22 + (int32_t)st * colw;
            uint8_t cur = pat.pick_on && arp_run && arp_pos_pub == st;
            cv_disc(x, y, cur ? 3 : 2, cur ? C_KEY : s < 3u ? C_AMBER : C_STEEL);
        }
    }
    const char *who = "THUMB: 6 5 4   FINGERS: 3 2 1";
    cv_text(14, top + 6 * gap - 2, &UI_SMALL, pat.pick_on ? who : "ARP: START PICKING", pat.pick_on ? C_OFF : C_AMBER, C_BG);
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_arp_rows(void)
{
    char v[16];
    ui_row(0, "PATTERN", patterns[pat.pick_pattern % PATTERNS].name, C_STEEL);
    ui_row(1, "RATE", pick_rate_names[pat.pick_rate % PICK_RATES], C_STEEL);
    fmt_ms(v, time_ms[pat.ring]);
    ui_row(2, "RING", v, C_STEEL);
    fmt(v, pat.feel, "%");
    ui_row(3, "FEEL", pat.feel ? v : "MACHINE", C_STEEL);
}

/* --- SEQ: the progression, a box a chord */
static void draw_seq_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    if (!seq.n) {
        cv_text(0, 8, &UI_SMALL, rec_on ? "PLAY THE CHORDS, ONE BY ONE" : "EMPTY. REC, THEN PLAY CHORDS", rec_on ? C_AMBER : C_OFF, C_BG);
        cv_text(0, 26, &UI_SMALL, "SEL: A REST    HOLD SEQ: CLEAR", C_OFF, C_BG);
    }
    int32_t w = ((int32_t)UI_WIDTH - 3 * 3) / 4, h = 14;
    for (uint32_t i = 0; i < seq.n; i++) {
        int32_t x = (int32_t)(i % 4u) * (w + 3), y = (int32_t)(i / 4u) * (h + 2);
        uint8_t cur = (int32_t)i == seq_step;
        cv_rect(x, y, w, h, cur ? C_AMBER_DIM : C_GRAPH);
        if (cur) cv_rect(x, y + h - 1, w, 1, C_AMBER);
        char b[16];
        if (seq.note[i]) {
            int32_t p[STRINGS];
            chord_build(seq.note[i], p);
            chord_name(b, p);
            b[7] = 0;                           /* (it has to fit the box) */
        } else put_str(b, "-");
        cv_text(x + 2, y + 1, &UI_SMALL, b, cur ? C_KEY : C_STEEL, cur ? C_AMBER_DIM : C_GRAPH);
    }
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_seq_rows(void)
{
    char v[16];
    ui_row(0, "LENGTH", seq_len_names[seq.len % SEQ_LENS], C_STEEL);
    fmt(v, seq.n, seq.n == 1 ? " CHORD" : " CHORDS");
    ui_row(1, "STEPS", seq.n ? v : "EMPTY", C_STEEL);
    ui_row(2, "AUTO SWELL", seq.auto_swell ? "ON" : "OFF", C_AMBER);
    ui_row(3, "AUTO BEND", auto_bend_names[seq.auto_bend % AUTO_BENDS], C_AMBER);
}

/* --- FX: the signal path. The pedal splits into four that run side by side, and meet at the output */
static void draw_fx_pic(void)
{
    static const char *const names[4] = {"DRY", "ECHO", "HALL", "SHIMMER"};
    uint8_t amt[4] = {pat.dry, pat.echo, pat.hall, pat.shimmer};
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    int32_t xs = 46, xe = (int32_t)UI_WIDTH - 32;
    cv_text(0, 24, &UI_SMALL, "PEDAL", C_AMBER, C_BG);
    cv_text(xe + 6, 24, &UI_SMALL, "OUT", C_KEY, C_BG);
    cv_rect(36, 30, 10, 1, C_AMBER);
    for (uint32_t i = 0; i < 4u; i++) {
        int32_t y = 6 + (int32_t)i * 16;
        uint16_t c = amt[i] ? (i ? C_MIST : C_STEEL) : C_RULE;
        cv_rect(xs, y < 30 ? y : 30, 1, y < 30 ? 30 - y : y - 30 + 1, c);
        cv_rect(xe, y < 30 ? y : 30, 1, y < 30 ? 30 - y : y - 30 + 1, c);
        cv_rect(xs, y, 12, 1, c);
        cv_rect(xe - 12, y, 12, 1, c);
        cv_text(xs + 16, y - 6, &UI_SMALL, names[i], c, C_BG);
        int32_t bw = (int32_t)amt[i] * 50 / 100;
        cv_rect(xe - 66, y - 2, 50, 4, C_GRAPH);
        cv_rect(xe - 66, y - 2, bw, 4, c);
    }
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_fx_rows(void)
{
    char v[16];
    if (fx_page2) {
        fmt(v, pat.feedback, "%");
        ui_row(0, "FEEDBACK", v, C_MIST);
        fmt(v, pat.size, "%");
        ui_row(1, "HALL SIZE", v, C_MIST);
        fmt(v, pat.dry, "%");
        ui_row(2, "DRY", v, C_STEEL);
        ui_row(3, "RISE", pat.rise ? "A FIFTH" : "AN OCTAVE", C_MIST);
        return;
    }
    fmt(v, pat.echo, "%");
    ui_row(0, "ECHO", v, C_MIST);
    ui_row(1, "TIME", echo_names[pat.echo_time % ECHOS], C_MIST);
    fmt(v, pat.hall, "%");
    ui_row(2, "HALL", v, C_MIST);
    fmt(v, pat.shimmer, "%");
    ui_row(3, "SHIMMER", v, C_MIST);
}

/* --- GLO: the key, its scale on a keyboard */
static void draw_glo_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    char b[24];
    put_str(put_str(b, pc_names[set.key % 12u]), "");
    int32_t x = cv_text(0, 0, &UI_LARGE, b, C_AMBER, C_BG);
    cv_text(x + 8, 4, &UI_SMALL, scales[scale_now.scale].name, C_STEEL, C_BG);
    static const uint8_t white[7] = {0, 2, 4, 5, 7, 9, 11}, black[5] = {1, 3, 6, 8, 10};
    static const uint8_t black_at[5] = {1, 2, 4, 5, 6};
    int32_t ww = 14, y = 26, kh = 34;
    for (uint32_t o = 0; o < 2u; o++)
        for (uint32_t i = 0; i < 7u; i++) {
            int32_t kx = (int32_t)(o * 7u + i) * (ww + 1);
            uint8_t in = scale_contains((uint8_t)white[i]), root = white[i] == set.key % 12u;
            cv_rect(kx, y, ww, kh, root ? C_AMBER : in ? C_STEEL : C_STEEL_DIM);
        }
    for (uint32_t o = 0; o < 2u; o++)
        for (uint32_t i = 0; i < 5u; i++) {
            int32_t kx = (int32_t)(o * 7u + black_at[i]) * (ww + 1) - 5;
            uint8_t in = scale_contains((uint8_t)black[i]), root = black[i] == set.key % 12u;
            cv_rect(kx, y, 9, 20, C_BG);
            cv_rect(kx + 1, y, 7, 19, root ? C_AMBER : in ? C_MIST : C_GRAPH);
        }
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_glo_rows(void)
{
    char v[16];
    if (glo_page2) {
        fmt(v, set.octave, "");
        if (set.octave > 0) put_num(v, set.octave, 1);
        ui_row(0, "OCTAVE", v, C_STEEL);
        if (set.ch) fmt(v, set.ch, "");
        ui_row(1, "MIDI CH", set.ch ? v : "OMNI", C_KEY);
        ui_row(2, "SYNC", set.sync_int ? "INTERNAL" : "AUTO", C_KEY);
        ui_row(3, "", "", C_KEY);
        return;
    }
    ui_row(0, "KEY", pc_names[set.key % 12u], C_AMBER);
    ui_row(1, "SCALE", scales[scale_now.scale].name, C_STEEL);
    ui_row(2, "HARMONY", harmony_names[set.harmony % HARMONIES], C_STEEL);
    fmt(v, (int32_t)bpm_now(), clk_ext() ? " MIDI" : " BPM");
    ui_row(3, "TEMPO", v, C_KEY);
}

/* ------------------------------------------------------------------------------------- knobs and keys */
static int32_t step_clamp(int32_t v, int32_t d, int32_t lo, int32_t hi)
{
    v += d;
    return v < lo ? lo : v > hi ? hi : v;
}
static uint8_t pct(uint8_t v, int32_t d) { return (uint8_t)step_clamp(v, d * 2, 0, 100); }
static uint8_t knob(uint8_t v, int32_t d, int32_t hi) { return (uint8_t)step_clamp(v, d, 0, hi); }

static void edit_page(uint8_t page, const int32_t s[4])
{
    switch (page) {
    case P_HOME:
        if (s[0]) { pat.shape = knob(pat.shape, s[0], SHAPES - 1); chord_refresh(); }
        pat.glide = pct(pat.glide, s[1]);
        if (s[2]) { pat.bend = knob(pat.bend, s[2], BENDS - 1); chord_refresh(); }
        pat.bend_time = pct(pat.bend_time, s[3]);
        break;
    case P_EDIT:
        pat.tone = pct(pat.tone, s[0]);
        pat.chr = pct(pat.chr, s[1]);
        pat.drift = pct(pat.drift, s[2]);
        pat.strum = pct(pat.strum, s[3]);
        break;
    case P_ENV:
        pat.attack = pct(pat.attack, s[0]);
        pat.release = pct(pat.release, s[1]);
        pat.pedal_time = pct(pat.pedal_time, s[2]);
        pat.floor = (uint8_t)step_clamp(pat.floor, s[3] * 5, 0, 100);
        break;
    case P_LFO:
        pat.lfo_target = knob(pat.lfo_target, s[0], pat.engine == ENG_CHOIR ? LFO_TARGETS - 1 : LT_SWELLS);   /* (VOWEL: the CHOIR's) */
        pat.lfo_rate = pct(pat.lfo_rate, s[1]);
        pat.lfo_depth = pct(pat.lfo_depth, s[2]);
        pat.lfo_spread = pct(pat.lfo_spread, s[3]);
        if (s[2] > 0) pat.lfo_on = 1;
        break;
    case P_ARP:
        pat.pick_pattern = knob(pat.pick_pattern, s[0], PATTERNS - 1);
        pat.pick_rate = knob(pat.pick_rate, s[1], PICK_RATES - 1);
        pat.ring = pct(pat.ring, s[2]);
        pat.feel = pct(pat.feel, s[3]);
        break;
    case P_SEQ:
        seq.len = knob(seq.len, s[0], SEQ_LENS - 1);
        if (s[1]) seq.n = (uint8_t)step_clamp(seq.n, s[1], seq.n ? 1 : 0, seq.n);   /* (it only trims) */
        if (s[2]) seq.auto_swell = s[2] > 0;
        seq.auto_bend = knob(seq.auto_bend, s[3], AUTO_BENDS - 1);
        break;
    case P_FX:
        if (fx_page2) {
            pat.feedback = (uint8_t)step_clamp(pat.feedback, s[0] * 2, 0, 90);
            pat.size = pct(pat.size, s[1]);
            pat.dry = pct(pat.dry, s[2]);
            if (s[3]) pat.rise = s[3] > 0;
        } else {
            pat.echo = pct(pat.echo, s[0]);
            pat.echo_time = knob(pat.echo_time, s[1], ECHOS - 1);
            pat.hall = pct(pat.hall, s[2]);
            pat.shimmer = pct(pat.shimmer, s[3]);
        }
        break;
    default:
        if (glo_page2) {
            if (s[0]) { set.octave = (int8_t)step_clamp(set.octave, s[0], -2, 2); tuning_update(); }
            if (s[1]) { set.ch = (uint8_t)step_clamp(set.ch, s[1], 0, 16); midi_ch = set.ch; }
            if (s[2]) { set.sync_int = s[2] > 0; clock_set_sync(set.sync_int); }
        } else {
            if (s[0]) { set.key = (uint8_t)((set.key + 120 + s[0]) % 12); scale_apply(); chord_refresh(); }
            if (s[1]) {
                int32_t sc = set.scale, d = s[1] > 0 ? 1 : -1;
                for (int32_t n = s[1] > 0 ? s[1] : -s[1]; n > 0; n--)
                    do { sc = (sc + d + (int32_t)SCALE_COUNT) % (int32_t)SCALE_COUNT; } while (scales[sc].steps == 0x001u || scales[sc].steps == 0x081u);
                set.scale = (uint8_t)sc;
                scale_apply();
                chord_refresh();
            }
            if (s[2]) { set.harmony = s[2] > 0 ? HM_STEEL_BAR : HM_IN_KEY; chord_refresh(); }
            if (s[3]) { set.tempo = (uint8_t)step_clamp(set.tempo, s[3], 40, 240); clk_tempo = set.tempo; }
        }
        break;
    }
}

static uint8_t button_page(uint32_t button)
{
    switch (button) {
    case BTN_HOME: return P_HOME;
    case BTN_ARP: return P_ARP;
    case BTN_SEQ: return P_SEQ;
    case BTN_EDIT: return P_EDIT;
    case BTN_ENV: return P_ENV;
    case BTN_LFO: return P_LFO;
    case BTN_FX: return P_FX;
    case BTN_GLO: return P_GLO;
    default: return 0xFF;
    }
}

static const char *page_title(uint8_t page, char *b)
{
    switch (page) {
    case P_HOME: chord_title(b); return b;
    case P_EDIT: put_str(put_str(b, "VOICE  "), engine_names[pat.engine % ENGINES]); return b;
    case P_ENV: return "SWELL";
    case P_LFO: return pat.lfo_on ? "LFO  ON" : "LFO  OFF";
    case P_ARP: return pat.pick_on ? "PICKING  ON" : "PICKING  OFF";
    case P_SEQ: return rec_on ? "PROGRESSION  REC" : clk_run ? "PROGRESSION  >" : "PROGRESSION";
    case P_FX: return fx_page2 ? "FX  2" : "FX";
    default: return glo_page2 ? "GLO  2" : "GLO";
    }
}

static uint16_t title_colour(uint8_t page)
{
    switch (page) {
    case P_HOME: return bend_lever_q15 > 30000 ? C_AMBER : C_KEY;
    case P_ENV: return C_AMBER;
    case P_FX: return C_MIST;
    default: return C_STEEL;
    }
}

static const char *message;
static uint32_t message_at;
static void say(const char *text) { message = text; message_at = fm1_ms; }

static void draw_footer(uint8_t page)
{
    static char b[48];
    char *p;
    switch (page) {
    case P_HOME:
        p = put_str(b, "OCT+ BENDS ");
        p = put_num(p, (int32_t)(STRINGS - pat.bend_string % STRINGS), 0);
        put_str(p, "   OCT- SWELLS");
        ui_footer(b, C_OFF);
        break;
    case P_EDIT: ui_footer("ALGORITHM: GLASS CLOUD CHOIR", C_OFF); break;
    case P_ENV: ui_footer(pedal_latch ? "ENV: LET THE PEDAL UP" : "HOLD OCT-: SWELL   ENV: LATCH", C_OFF); break;
    case P_LFO: ui_footer("LFO: ON / OFF", C_OFF); break;
    case P_ARP: ui_footer(pat.pick_on ? "ARP: STOP PICKING" : "ARP: START PICKING", C_OFF); break;
    case P_SEQ: ui_footer(rec_on ? "REC: DONE   SEL: A REST" : seq.n ? "PLAY: PLAY IT   REC: AGAIN" : "REC: RECORD CHORDS", rec_on ? C_AMBER : C_OFF); break;
    case P_FX: ui_footer(fx_page2 ? "FX: ECHO HALL SHIMMER" : "FX: FEEDBACK SIZE DRY RISE", C_OFF); break;
    default: ui_footer(glo_page2 ? "GLO: KEY SCALE HARMONY" : "GLO: OCTAVE, MIDI", C_OFF); break;
    }
}

#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
static uint32_t page_state(uint8_t page, uint32_t now)
{
    uint32_t h = 2166136261u;
    switch (page) {
    case P_HOME:
        MIX(root_now); MIX(set.harmony); MIX(pat.bend_string); MIX(bend_lever_q15 >> 10); MIX(set.octave);
        for (uint32_t k = 0; k < STRINGS; k++) { MIX(str[k].pitch >> 4); MIX(str[k].level_now > 300 ? now / 40u : 0); MIX(str[k].level_now > 500); }
        break;
    case P_EDIT: MIX(scope_seq / 2u); MIX(pat.engine); break;
    case P_ENV: MIX(pedal_q15 >> 9); MIX(pat.attack); MIX(pat.release); MIX(pat.floor); MIX(pedal_latch); break;
    case P_LFO: MIX(pat.lfo_on); MIX(pat.lfo_target); MIX(pat.engine); MIX(pat.lfo_depth); MIX(pat.lfo_spread); MIX(lfo_ph >> 25); MIX(pat.bend_string); break;
    case P_ARP:
        MIX(pat.pick_pattern); MIX(pat.pick_on); MIX(arp_pos_pub); MIX(arp_run);
        for (uint32_t k = 0; k < STRINGS; k++) MIX(now - pick_at[k] < 140u);
        break;
    case P_SEQ: MIX(seq.n); MIX(seq_step); MIX(rec_on); for (uint32_t i = 0; i < seq.n; i++) MIX(seq.note[i]); MIX(pat.shape); MIX(set.key); MIX(set.scale); MIX(set.harmony); break;
    case P_FX: MIX(pat.dry); MIX(pat.echo); MIX(pat.hall); MIX(pat.shimmer); break;
    default: MIX(set.key); MIX(set.scale); MIX(bpm_now()); MIX(clk_ext()); break;
    }
    return h;
}

static uint32_t row_state(uint8_t page)
{
    uint32_t h = 2166136261u;
    MIX(fx_page2); MIX(glo_page2);
    switch (page) {
    case P_HOME: MIX(pat.shape); MIX(pat.glide); MIX(pat.bend); MIX(pat.bend_time); break;
    case P_EDIT: MIX(pat.engine); MIX(pat.tone); MIX(pat.chr); MIX(pat.drift); MIX(pat.strum); break;
    case P_ENV: MIX(pat.attack); MIX(pat.release); MIX(pat.pedal_time); MIX(pat.floor); break;
    case P_LFO: MIX(pat.lfo_target); MIX(pat.engine); MIX(pat.lfo_rate); MIX(pat.lfo_depth); MIX(pat.lfo_spread); break;
    case P_ARP: MIX(pat.pick_pattern); MIX(pat.pick_rate); MIX(pat.ring); MIX(pat.feel); break;
    case P_SEQ: MIX(seq.len); MIX(seq.n); MIX(seq.auto_swell); MIX(seq.auto_bend); break;
    case P_FX: MIX(pat.echo); MIX(pat.echo_time); MIX(pat.hall); MIX(pat.shimmer); MIX(pat.feedback); MIX(pat.size); MIX(pat.dry); MIX(pat.rise); break;
    default: MIX(set.key); MIX(set.scale); MIX(set.harmony); MIX(set.tempo); MIX(set.octave); MIX(set.ch); MIX(set.sync_int); MIX(bpm_now()); MIX(clk_ext()); break;
    }
    return h;
}
#undef MIX

static void draw_page(uint8_t page, uint8_t whole, uint32_t now)
{
    switch (page) {
    case P_HOME: draw_neck_pic(now); if (whole) draw_home_rows(); break;
    case P_EDIT: draw_edit_pic(); if (whole) draw_edit_rows(); break;
    case P_ENV: draw_env_pic(); if (whole) draw_env_rows(); break;
    case P_LFO: draw_lfo_pic(); if (whole) draw_lfo_rows(); break;
    case P_ARP: draw_arp_pic(now); if (whole) draw_arp_rows(); break;
    case P_SEQ: draw_seq_pic(); if (whole) draw_seq_rows(); break;
    case P_FX: draw_fx_pic(); if (whole) draw_fx_rows(); break;
    default: draw_glo_pic(); if (whole) draw_glo_rows(); break;
    }
}

static void randomise_voice(void)               /* hold EDIT: a new voice (and a new swell, LFO) */
{
    static uint32_t s = 0x6d2b79f5u;
    s ^= fm1_ms;
    pat.engine = (uint8_t)(rnd_next(&s) % ENGINES);
    pat.tone = (uint8_t)(15u + rnd_next(&s) % 70u);
    pat.chr = (uint8_t)(rnd_next(&s) % 101u);
    pat.drift = (uint8_t)(10u + rnd_next(&s) % 50u);
    pat.strum = (uint8_t)(rnd_next(&s) % 40u);
    pat.attack = (uint8_t)(20u + rnd_next(&s) % 60u);
    pat.release = (uint8_t)(60u + rnd_next(&s) % 35u);
    pat.lfo_target = (uint8_t)(rnd_next(&s) % (pat.engine == ENG_CHOIR ? LFO_TARGETS : LT_VOWEL));
    pat.lfo_rate = (uint8_t)(20u + rnd_next(&s) % 50u);
    pat.lfo_depth = (uint8_t)(10u + rnd_next(&s) % 40u);
    pat.lfo_spread = (uint8_t)(rnd_next(&s) % 101u);
}

static uint32_t idle_ok;
static void app_idle(void) { if (idle_ok) midi_poll(1); }

static int32_t key_root(uint32_t k) { return lowest_note() + (int32_t)k; }

/* ----------------------------------------------------------------------------------------------- the loop */
static void app_main(void)
{
    uint32_t held_since[14] = {0};
    uint16_t long_done = 0, was_on_page = 0;
    uint8_t page = P_HOME, drawn_page = 0xFF;
    uint32_t prev_keys = 0, drawn_state = 0, drawn_rows = 0, drawn_footer = ~0u, title_state = ~0u, drawn_line = ~0u;
    static char msg[40];
#if !BOARD_SMK37
    uint8_t battery_drawn = UINT8_MAX;
#endif

    if (settings_load(&set, sizeof set) || set.ver != SET_VER) {
        set.ver = SET_VER; set.ch = 0; set.sync_int = 0; set.tempo = 72; set.key = 0; set.scale = 1; set.harmony = HM_IN_KEY; set.octave = -1;
    }
    if (set.ch > 16u) set.ch = 0;
    if (set.tempo < 40u || set.tempo > 240u) set.tempo = 72;
    if (set.key > 11u) set.key = 0;
    if (set.scale >= SCALE_COUNT) set.scale = 1;
    if (set.harmony >= HARMONIES) set.harmony = HM_IN_KEY;
    if (set.octave < -2 || set.octave > 2) set.octave = -1;
    set.sync_int &= 1u;
    midi_ch = set.ch;
    clk_tempo = set.tempo;
    clock_set_sync(set.sync_int);
    scale_apply();
    presets_init();
    preset_load(0);
    strings_init();
    sound_publish();
    tuning_update();

    draw_boot_logo();
    uint32_t boot_started = fm1_ms;
    for (;;) {
        if (mirror_poll()) drawn_page = 0xFF;
        if (backup_poll()) { platform_poll(); continue; }
        platform_poll();
        clock_poll();
        uint32_t now = fm1_ms, rel;
        uint32_t b = fm1_input_edges(&rel);
        uint32_t held_b = fm1_in.buttons;

        /* ---- buttons: pages on press; holds; taps on release */
        for (uint32_t i = 0; i < 14; i++) {
            uint32_t bit = 1u << i;
            if (b & bit) {
                held_since[i] = now;
                long_done &= (uint16_t)~bit;
                uint8_t to = button_page(i);
                if (to != 0xFF) {
                    if (page == to) was_on_page |= (uint16_t)bit; else was_on_page &= (uint16_t)~bit;
                    page = to;
                }
            }
            uint32_t hold_ms = i == BTN_EDIT ? EDIT_HOLD_MS : LONG_MS;
            if ((held_b & bit) && !(long_done & bit) && now - held_since[i] >= hold_ms && !(b & bit)) {
                if (i == BTN_EDIT && page == P_EDIT && (was_on_page & bit)) {
                    long_done |= (uint16_t)bit;
                    randomise_voice();
                    say("A NEW VOICE");
                }
                if (i == BTN_SEL) {             /* hold SEL: the strings muted */
                    long_done |= (uint16_t)bit;
                    mute_seq++;
                    arp_run = 0;
                    say("MUTED");
                }
                if (i == BTN_SEQ && page == P_SEQ) {
                    long_done |= (uint16_t)bit;
                    seq.n = 0;
                    seq_step = -1;
                    say("PROGRESSION CLEARED");
                }
            }
            if ((rel & bit) && !(long_done & bit)) {
                if (i == BTN_HOME && (was_on_page & bit)) {
                    set.harmony = set.harmony == HM_IN_KEY ? HM_STEEL_BAR : HM_IN_KEY;
                    chord_refresh();
                    say(set.harmony == HM_IN_KEY ? "IN KEY: CHORDS OF THE SCALE" : "STEEL BAR: ONE SHAPE SLIDES");
                }
                if (i == BTN_ARP && (was_on_page & bit)) {
                    pat.pick_on = !pat.pick_on;
                    arp_run = pat.pick_on && chord_held;
                    if (arp_run) arp_restart = 1;
                    say(pat.pick_on ? "PICKING" : "STRUMMING");
                }
                if (i == BTN_LFO && (was_on_page & bit)) { pat.lfo_on = !pat.lfo_on; say(pat.lfo_on ? "LFO ON" : "LFO OFF"); }
                if (i == BTN_ENV && (was_on_page & bit)) { pedal_latch = !pedal_latch; say(pedal_latch ? "PEDAL DOWN (LATCHED)" : "PEDAL UP"); }
                if (i == BTN_FX && (was_on_page & bit)) fx_page2 = !fx_page2;
                if (i == BTN_GLO && (was_on_page & bit)) glo_page2 = !glo_page2;
                if (i == BTN_PLAY) {
                    clock_toggle();
                    if (!seq.n) say("NO PROGRESSION: REC IT ON SEQ");
                }
                if (i == BTN_REC) {
                    rec_on = !rec_on;
                    rec_fresh = rec_on;
                    if (rec_on) page = P_SEQ;
                    say(rec_on ? "REC: PLAY THE CHORDS" : "RECORDED");
                }
                if (i == BTN_SEL) {
                    if (rec_on) { seq_record(0); say("A REST"); }
                    else if (root_now >= 0) {
                        if (pat.pick_on) arp_from_top = 1;   /* (picking: the pattern from the top, on the next tick) */
                        else pick_seq++;
                    }
                }
            }
        }
        if (b & (1u << BTN_SAVE)) {             /* SAVE: the sound into a USER slot (and the settings) */
            uint8_t slot = preset >= FACTORY ? preset : last_user;
            store.user[slot - FACTORY] = pat;
            store.magic = PRESET_MAGIC;
            int ok = blob_save(PRESET_BLOB, &store, sizeof store) >= 0;
            settings_save(&set, sizeof set);
            preset = last_user = slot;
            char *p = put_str(msg, ok ? "SAVED TO " : "COULD NOT SAVE ");
            preset_name(slot, p);
            say(msg);
        }

        /* ---- the left hand: OCT+ bends, OCT- swells (the progression's AUTO too) */
        bend_held = (held_b >> BTN_OCT_UP & 1u) || seq_bend;
        pedal_held = (held_b >> BTN_OCT_DOWN & 1u) || pedal_latch || seq_pedal;
        bend_wheel_q15 = midi_bend > 0 ? midi_bend * 4 : 0;

        /* ---- encoders: SELECT the bent string; ALGORITHM the voice; PRESETS a sound */
        int32_t e = fm1_enc_take(ENC_SELECT);
        if (e) {
            pat.bend_string = (uint8_t)step_clamp(pat.bend_string, e, 0, STRINGS - 1);   /* (clockwise: a higher string) */
            if (root_now >= 0) bend_size_q8 = bend_size_for(chord_now);
            char *p = put_str(msg, "OCT+ BENDS STRING ");
            put_num(p, (int32_t)(STRINGS - pat.bend_string), 0);
            say(msg);
        }
        e = fm1_enc_take(ENC_ALGORITHM);
        if (e) {
            pat.engine = (uint8_t)step_clamp(pat.engine, e, 0, ENGINES - 1);
            if (pat.engine != ENG_CHOIR && pat.lfo_target == LT_VOWEL) pat.lfo_target = LT_TONE;   /* (the vowel's LFO: the tone's) */
            put_str(put_str(msg, "VOICE: "), engine_names[pat.engine]);
            say(msg);
        }
        e = fm1_enc_take(ENC_PRESETS);
        if (e) {
            preset_load((uint8_t)step_clamp(preset, e, 0, FACTORY + USERS - 1));
            chord_refresh();
            preset_name(preset, msg);
            say(msg);
        }
        int32_t steps[4];
        for (uint32_t k = 0; k < 4; k++) steps[k] = fm1_enc_take(ENC_KNOB1 + k);
        if (steps[0] || steps[1] || steps[2] || steps[3]) edit_page(page, steps);

        /* ---- the keys: a chord a key; the last one pressed sounds; it lets go when no key is held */
        uint32_t keys = fm1_in.notes, down = keys & ~prev_keys, was_keys = prev_keys;
        prev_keys = keys;
        if (down) {
            uint32_t k = 26u;                   /* (two at once: the higher) */
            while (!(down >> k & 1u)) k--;
            play_root(key_root(k));
            if (rec_on) seq_record(key_root(k));
        }
        live_keys = keys != 0;
        uint32_t any_midi = 0;
        for (uint32_t i = 0; i < sizeof midi_held; i++) any_midi |= midi_held[i];
        if (was_keys && !keys && !any_midi && chord_held && seq_step < 0) chord_let_go();

        midi_poll(0);
        seq_poll();
        sound_publish();
        if (message && now - message_at > 1500u) message = 0;
        for (uint32_t k = 0; k < STRINGS; k++)
            if (pick_flash[k] != pick_seen_ui[k]) { pick_seen_ui[k] = pick_flash[k]; pick_at[k] = now; }

        /* ---- LEDs: the key held lit; the scale's notes glow (STEEL BAR: the key's roots, as inlays) */
        for (uint32_t k = 0; k < 27u; k++) {
            int32_t n = key_root(k), pc = (n + 1200) % 12;
            uint8_t mark = set.harmony == HM_IN_KEY ? scale_contains((uint8_t)pc) : pc == set.key % 12;
            fm1_led_key(KEY_LED(k), keys >> k & 1u || (root_now == n && chord_held && !keys));
            fm1_led_key_glow(KEY_LED(k), mark);
        }
        static uint32_t beat_seen, beat_t, pick_t;
        if (clk_ui_beat != beat_seen) { beat_seen = clk_ui_beat; beat_t = now; }
        if (b & (1u << BTN_SEL)) pick_t = now;
        fm1_led_key(BTN_OCT_UP, bend_lever_q15 > 2000);
        fm1_led_key(BTN_OCT_DOWN, pedal_held);
        fm1_led_key_glow(BTN_OCT_DOWN, pedal_q15 > (int32_t)pedal_floor + 200);
        fm1_led_key(BTN_PLAY, clk_run && now - beat_t > 90u);
        fm1_led_key(BTN_REC, rec_on && (now / 300u) % 2u == 0);
        fm1_led_key(BTN_SEL, now - pick_t < 200u);
        fm1_led_key(BTN_HOME, page == P_HOME);
        fm1_led_key(BTN_SEQ, page == P_SEQ);
        fm1_led_key_glow(BTN_SEQ, seq.n != 0);
        fm1_led_key(BTN_EDIT, page == P_EDIT);
        fm1_led_key(BTN_ENV, page == P_ENV);
        fm1_led_key_glow(BTN_ENV, pedal_latch);
        fm1_led_key(BTN_LFO, page == P_LFO);
        fm1_led_key_glow(BTN_LFO, pat.lfo_on && pat.lfo_depth);
        fm1_led_key(BTN_ARP, page == P_ARP);
        fm1_led_key_glow(BTN_ARP, pat.pick_on);
        fm1_led_key(BTN_FX, page == P_FX);
        fm1_led_key(BTN_GLO, page == P_GLO);
        fm1_led_key(BTN_SAVE, message && message == msg && now - message_at < 1500u && preset >= FACTORY);

        /* ---- the screen */
        if (drawn_page == 0xFF && now - boot_started < BOOT_LOGO_MS && !b && !keys) continue;
        idle_ok = 1;
        uint8_t whole = page != drawn_page;
        if (whole) {
            lcd_fill(0, 0, 240, 240, C_BG);
            ui_divider(40, C_RULE);
            ui_divider(211, C_RULE);
            drawn_page = page;
            drawn_footer = drawn_line = title_state = ~0u;
#if !BOARD_SMK37
            battery_drawn = UINT8_MAX - 1u;
#endif
        }
        char tb[32];
        const char *title = page_title(page, tb);
        uint32_t ts = 2166136261u;
        for (const char *c = title; *c; c++) ts = (ts ^ (uint8_t)*c) * 16777619u;
        ts ^= (uint32_t)page << 24 ^ (uint32_t)(title_colour(page) == C_AMBER) << 28;
        if (ts != title_state) {
            lcd_fill(UI_LEFT, 10, UI_WIDTH - UI_BATTERY_WIDTH - 4u, 26, C_BG);
            ui_text(UI_LEFT, 13, UI_WIDTH - UI_BATTERY_WIDTH - 8u, &UI_LARGE, title, title_colour(page), 0);
            title_state = ts;
        }
        uint32_t ls = (uint32_t)(pedal_q15 >> 9) ^ (uint32_t)(bend_lever_q15 >> 11) << 7 ^ (uint32_t)root_now << 12 ^
                      (uint32_t)page << 20 ^ (uint32_t)pedal_held << 24 ^ (uint32_t)pedal_latch << 25 ^ (uint32_t)pat.floor << 26 ^
                      (uint32_t)set.key * 7919u ^ (uint32_t)set.scale * 104729u ^ (uint32_t)set.harmony << 30 ^ (uint32_t)pat.shape * 31u;
        if (ls != drawn_line) { draw_chord_line(page); drawn_line = ls; }
        uint32_t ps = page_state(page, now), rs = row_state(page);
        if (whole || ps != drawn_state || rs != drawn_rows) {
            draw_page(page, whole || rs != drawn_rows, now);
            drawn_state = ps;
            drawn_rows = rs;
        }
        uint32_t fs = (uint32_t)(uintptr_t)message ^ message_at * 31u ^ (uint32_t)page << 3 ^ (uint32_t)pedal_latch << 8 ^
                      (uint32_t)pat.pick_on << 9 ^ (uint32_t)rec_on << 10 ^ (uint32_t)fx_page2 << 11 ^ (uint32_t)glo_page2 << 12 ^
                      (uint32_t)pat.bend_string << 13 ^ (uint32_t)(seq.n != 0) << 16;
        if (fs != drawn_footer) {
            if (message) ui_footer(message, C_KEY); else draw_footer(page);
            drawn_footer = fs;
        }
#if !BOARD_SMK37
        uint8_t battery_level = read_battery_level(now);
        if (battery_drawn != battery_level) { draw_battery(battery_level); battery_drawn = battery_level; }
#endif
        idle_ok = 0;
    }
}
