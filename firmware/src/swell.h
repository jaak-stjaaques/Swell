/* SPDX-License-Identifier: GPL-3.0-only */
/* SWELL's six strings: everything here runs in the audio interrupt (or is set up for it by the main loop).
 *
 *   THE STRINGS   six voices, one chord at a time, as a steel guitar: a key plays all six. A new chord either
 *                 strikes them again or, with GLIDE, SLIDES each string from its old note to its new one, as the
 *                 steel bar does. STRUM spreads their start from the low string to the high one.
 *   THE BENDER    OCT+ held: one string (SELECT picks it) rises a whole step (or what BEND says) as a B-bender or a
 *                 pedal steel's pedal pulls it; let go and it falls back. The travel is eased like a real lever.
 *   THE PEDAL     OCT- held: the volume pedal. The strings swell up to full, and fade back to FLOOR when let go.
 *                 The effects come after it, so their tails go on as the pedal comes back.
 *   THE PICKING   (ARP) a right hand finger picking the chord: the thumb on the three bass strings, the fingers on
 *                 the three treble ones, in TRAVIS, ROLL, P-I-M-A ... patterns, with a human FEEL.
 *   THE VOICES    three engines, none of them a string model: GLASS (two-operator FM), CLOUD (three detuned saws
 *                 through a low-pass) and CHOIR (a voice through three formant filters).
 *
 * Every number is an integer (no FPU): pitches in 1/256 semitone (Q8, MIDI note x 256), levels in Q15, envelopes in
 * Q24. The control rate is a block of 16 frames. */
#include "swell_tables.h"

#define STRINGS 6u
#define SUB 16u
#define Q15 32767
#define ENV_ONE (1 << 24)

enum { ENG_GLASS, ENG_CLOUD, ENG_CHOIR, ENGINES };
static const char *const engine_names[ENGINES] = {"GLASS", "CLOUD", "CHOIR"};
static const char *const engine_char_names[ENGINES] = {"SHINE", "WIDTH", "VOWEL"};
static const char *const engine_tone_names[ENGINES] = {"TONE", "TONE", "AIR"};

enum { LT_VIBRATO, LT_TREMOLO, LT_TONE, LT_SWELLS, LFO_TARGETS };
static const char *const lfo_target_names[LFO_TARGETS] = {"VIBRATO", "TREMOLO", "TONE", "SWELLS"};

/* ------------------------------------------------------------------------------------------- the sound patch */
typedef struct {
    uint8_t engine, tone, chr, drift;           /* EDIT (ALGORITHM: the engine) */
    uint8_t strum, shape, glide, bend;          /* EDIT's STRUM; HOME: the chord shape, the slide, the bend's size */
    uint8_t bend_time, bend_string, attack, release;   /* HOME; ENV */
    uint8_t pedal_time, floor, lfo_target, lfo_rate;   /* ENV; LFO */
    uint8_t lfo_depth, lfo_spread, pick_pattern, pick_rate;   /* LFO; ARP */
    uint8_t ring, feel, echo, echo_time;        /* ARP; FX */
    uint8_t hall, shimmer, feedback, size;      /* FX */
    uint8_t dry, rise, lfo_on, pick_on;         /* FX 2 (rise: the shimmer's interval); LFO and ARP on */
} patch_t;
static patch_t pat;

/* ------------------------------------------------------------------------------------------------ helpers */
static inline int32_t sinq(uint32_t ph)         /* 2^32 a cycle -> -32767..32767 */
{
    uint32_t i = ph >> 22, f = (ph >> 6) & 0xFFFFu;
    int32_t a = sine1k[i], b = sine1k[i + 1u];
    return a + (((b - a) * (int32_t)f) >> 16);
}
static inline int32_t mul15(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 15); }
static inline int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static uint32_t rnd_next(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return *s >> 16; }

static uint32_t pitch_inc(int32_t p)            /* a pitch (Q8 semitones) -> the phase step a frame */
{
    p = clampi(p, 0, 135 * 256);
    uint32_t oct = (uint32_t)p / 3072u, r = (uint32_t)p - oct * 3072u, i = r >> 2, f = r & 3u;
    uint32_t a = exp2_q30[i], ratio = a + (((exp2_q30[i + 1u] - a) * f) >> 2);
    return (uint32_t)(((uint64_t)INC_NOTE0 * ratio) >> 30) << oct;
}

static uint32_t svf_f(uint32_t inc)             /* a cut-off's phase step -> the SVF's f = 2 sin(pi fc / fs), Q15 */
{
    if (inc > 0x22000000u) inc = 0x22000000u;  /* (at most ~5.9 kHz: the filter stays stable) */
    return (uint32_t)sinq(inc >> 1) * 2u;
}

/* ------------------------------------------------------------------------------------------------ a string */
enum { ST_OFF, ST_ATTACK, ST_HOLD, ST_RELEASE };
typedef struct {
    int32_t pitch, target, gstep;               /* Q8: where it is, where it goes, how far a block (the slide) */
    uint32_t ph[3], mph, rinv[3], inc[3], minc;
    int32_t env, env_prev, atk;                 /* Q24 */
    uint32_t fall;                              /* Q24: the release's factor a block */
    uint8_t stage, wait_on, damp;
    int32_t wait;                               /* frames before a strummed or picked strike lands */
    int32_t vel, vel_next;                      /* Q15: the pick's weight */
    int32_t mod_env;                            /* Q15: GLASS's pick brightness, dying away */
    int32_t lp, bp, f[3][2];                    /* the filters */
    uint32_t drift_ph, drift_inc, nz;
    int32_t gl, gr;                             /* Q15: where it sits left to right */
    int32_t level_now;                          /* (for the screen) Q15 */
} string_t;
static string_t str[STRINGS];

/* ---- what the main loop publishes (one writer: the main loop) */
typedef struct {
    int32_t pitch[STRINGS];                     /* the chord, Q8, string 0 = the lowest (guitar string 6) */
    uint8_t slide;                              /* 1: glide there, 0: strike */
} chord_t;
static chord_t chord_pub;
static volatile uint32_t chord_seq, release_seq, pick_seq, mute_seq;
static volatile int32_t bend_size_q8;           /* the bend of the chord now (BEND, or to the next note of the scale) */
static volatile uint32_t bend_held, pedal_held; /* OCT+, OCT- (or the SEQ's AUTO), held */
static volatile int32_t bend_wheel_q15;         /* MIDI pitch wheel up: the bender too */
static volatile int32_t expr_q15 = -1;          /* MIDI CC 11 (expression): the pedal, once it came */
static volatile uint32_t arp_run;               /* the picking hand plays (a key is held, ARP on) */
static volatile uint32_t arp_step_frames = 11025; /* frames a pick */
static volatile uint32_t arp_restart;           /* a new chord: the pattern from the top */
/* the ISR's for the screen */
static volatile int32_t bend_lever_q15, pedal_q15;
static volatile int32_t str_pitch_now[STRINGS];
static volatile uint32_t pick_flash[STRINGS];   /* counts the picks of each string */
static volatile uint32_t arp_pos_pub;
#define SCOPE_N 224u
static int16_t scope[SCOPE_N];
static volatile uint32_t scope_seq;

/* ---- the derived settings (the main loop works them out from the patch: dinghy.c, sound_publish) */
static volatile int32_t atk_step = ENV_ONE / 8, rel_fall = 16000000, ring_fall = 16000000;
static volatile uint32_t rel_forever, pedal_step = 300, pedal_floor = 32767, bend_step = 600;
static volatile int32_t glide_blocks, strum_frames;
static volatile uint32_t lfo_inc, lfo_on_now, feel_q8;
static volatile int32_t tone_q15, chr_q15, drift_q8;

/* ------------------------------------------------------------------------------------ the finger picking */
#define S(n) (1u << (6u - (n)))                 /* guitar string n (1 = the highest) -> its bit (bit 0: the lowest) */
static const struct { const char *name; uint8_t len; uint8_t step[8]; } patterns[] = {
    {"TRAVIS", 8, {S(6) | S(1), S(3), S(4), S(2), S(5) | S(1), S(3), S(4), S(2)}},
    {"FORWARD ROLL", 8, {S(4), S(2), S(1), S(4), S(2), S(1), S(4), S(2)}},
    {"BACKWARD ROLL", 8, {S(1), S(2), S(4), S(1), S(2), S(4), S(1), S(2)}},
    {"P-I-M-A", 6, {S(6), S(3), S(2), S(1), S(2), S(3)}},
    {"PINCH", 4, {S(6) | S(1), S(3), S(4) | S(2), S(3)}},
    {"CASCADE", 6, {S(6), S(5), S(4), S(3), S(2), S(1)}},
    {"WANDER", 8, {0}},                         /* (the thumb on a bass string, the fingers wherever they like) */
};
#define PATTERNS (sizeof patterns / sizeof patterns[0])
#define PAT_WANDER (PATTERNS - 1u)
static const uint8_t pick_div[] = {24, 16, 12, 8, 6, 4};   /* ticks of 24 a quarter */
static const char *const pick_rate_names[] = {"1/4", "1/4 T", "1/8", "1/8 T", "1/16", "1/16 T"};
#define PICK_RATES (sizeof pick_div)

/* ----------------------------------------------------------------------------------------- the strings */
static void string_strike(string_t *s, int32_t pitch, int32_t vel)
{
    s->pitch = s->target = pitch;
    s->gstep = 0;
    s->stage = ST_ATTACK;                       /* from where it is: a string still sounding is never cut */
    s->damp = 0;
    s->vel = vel;
    s->mod_env = vel;
}

static void chord_take(void)                    /* a new chord: strike (strummed) or slide */
{
    chord_t c = chord_pub;
    for (uint32_t i = 0; i < STRINGS; i++) {
        string_t *s = &str[i];
        if (c.slide && glide_blocks && s->pitch) {
            s->target = c.pitch[i];
            int32_t d = s->target - s->pitch, g = d / glide_blocks;
            if (!g) g = d > 0 ? 1 : -1;
            s->gstep = d ? g : 0;
            if (!arp_run && (s->stage == ST_RELEASE || s->stage == ST_OFF)) { s->stage = ST_ATTACK; s->vel = Q15; s->damp = 0; }
            s->wait_on = 0;
        } else if (arp_run) {                   /* the picking hand strikes them, one by one */
            s->target = c.pitch[i];
            if (!s->pitch || s->stage == ST_OFF) s->pitch = s->target;
            s->gstep = s->target != s->pitch ? (s->target - s->pitch) / 8 : 0;
            if (!s->gstep && s->target != s->pitch) s->pitch = s->target;
        } else {
            s->target = c.pitch[i];
            s->wait = strum_frames * (int32_t)i / 5;
            s->vel_next = Q15 - (int32_t)i * 1200;   /* (a strum lands a little lighter as it goes up) */
            s->wait_on = 1;
            if (!s->wait) { string_strike(s, s->target, s->vel_next); s->wait_on = 0; }
        }
    }
}

/* ------------------------------------------------------------------------------------------ the engines */
static inline int32_t saw_blep(uint32_t ph, uint32_t inc, uint32_t rinv)   /* a saw, -32768..32767, PolyBLEP */
{
    int32_t v = (int32_t)(ph >> 16) - 32768;
    if (ph < inc) {                             /* just after the wrap */
        int32_t x = (int32_t)(((uint64_t)ph * rinv) >> 32);   /* Q15 0..1 */
        v -= 2 * x - ((x * x) >> 15) - 32768;
    } else if (ph > 0u - inc) {                 /* just before it */
        int32_t x = -(int32_t)(((uint64_t)(0u - ph) * rinv) >> 32);
        v -= ((x * x) >> 15) + 2 * x + 32768;
    }
    return v;
}

/* the vowels: U O A E I, F1 F2 F3 in Hz */
static const uint16_t vowels[5][3] = {{320, 800, 2300}, {450, 830, 2600}, {730, 1090, 2440}, {530, 1840, 2480}, {290, 2250, 2950}};
static uint32_t formant_f[3];                   /* Q15, this block */
static int32_t formant_g[3] = {32767, 16000, 9000};

static uint32_t hz_inc(uint32_t hz) { return hz * 97392u; }   /* Hz -> the phase step (2^32 / 44100 = 97391.5) */

/* one string, a block: its sound (times its envelope) added into L and R */
static uint32_t lfo_ph;
static void string_render(string_t *s, uint32_t k, int32_t *outl, int32_t *outr, uint32_t n, int32_t lfo_v, int32_t lfo_amp)
{
    /* ---- the pitch: the slide, the bender, the drift, the vibrato */
    if (s->gstep) {
        s->pitch += s->gstep;
        if ((s->gstep > 0 && s->pitch >= s->target) || (s->gstep < 0 && s->pitch <= s->target)) { s->pitch = s->target; s->gstep = 0; }
    }
    int32_t p = s->pitch;
    if (k == pat.bend_string) p += (bend_size_q8 * bend_lever_q15) >> 15;
    s->drift_ph += s->drift_inc;
    p += (sinq(s->drift_ph) * drift_q8) >> 15;
    if (pat.lfo_target == LT_VIBRATO) p += (lfo_v * 60) >> 15;   /* (up to ~a quarter tone, by DEPTH) */
    str_pitch_now[k] = p;

    /* ---- the envelope (a block; the level is drawn as a line across it) */
    s->env_prev = s->env;
    switch (s->stage) {
    case ST_ATTACK:
        s->env += atk_step;
        if (s->env >= ENV_ONE) { s->env = ENV_ONE; s->stage = arp_run ? ST_RELEASE : ST_HOLD; }
        break;
    case ST_RELEASE: {
        uint32_t f = s->damp ? 15600000u : arp_run ? (uint32_t)ring_fall : rel_forever ? (uint32_t)ENV_ONE : (uint32_t)rel_fall;
        s->env = (int32_t)(((uint64_t)(uint32_t)s->env * f) >> 24);
        if (s->env < 400) { s->env = 0; s->stage = ST_OFF; }
        break;
    }
    case ST_OFF: s->env = 0; break;
    default: break;
    }
    if (!s->env && !s->env_prev) { s->level_now = 0; return; }
    s->level_now = s->env >> 9;

    int32_t tone = clampi(tone_q15 + (pat.lfo_target == LT_TONE ? lfo_v / 2 : 0), 0, 32767);
    int32_t amp = mul15(s->vel, lfo_amp);       /* the pick's weight, the tremolo */
    int32_t e0 = s->env_prev >> 9, de0 = ((s->env >> 9) - e0) / (int32_t)n;   /* Q15 */
    int32_t e = (amp * e0) >> 15, de = (amp * de0) >> 15;   /* the level a frame: the envelope x the pick x the tremolo */
    int32_t gl = s->gl, gr = s->gr;

    switch (pat.engine) {
    case ENG_GLASS: {
        /* two-operator FM. The modulator at SHINE's ratio (1 .. 4: past 1 the steps between are bells and glass),
         * its depth TONE, and at the pick a bright burst that dies in a third of a second */
        uint32_t inc = pitch_inc(p), ratio = 65536u + (uint32_t)chr_q15 * 3u * 2u;   /* Q16 1..4 */
        uint32_t minc = (uint32_t)(((uint64_t)inc * ratio) >> 16);
        s->mod_env -= s->mod_env >> 9;          /* (~0.2 s) */
        int32_t index = (tone * 3 >> 1) + (s->mod_env >> 1);   /* Q15: 0 .. ~2 radians */
        int32_t iq = (int32_t)(((int64_t)index * 20860) >> 17);   /* x 2^32 / 2 pi, / 4 (see below) */
        for (uint32_t i = 0; i < n; i++) {
            s->mph += minc;
            uint32_t dev = (uint32_t)(sinq(s->mph) * iq) << 2;
            s->ph[0] += inc;
            int32_t v = (sinq(s->ph[0] + dev) * e) >> 15;
            outl[i] += (v * gl) >> 15;
            outr[i] += (v * gr) >> 15;
            e += de;
        }
        break;
    }
    case ENG_CLOUD: {
        /* three saws, WIDTH apart (up to ~a quarter tone), into a two-pole low-pass that follows the note (TONE) */
        int32_t w = (chr_q15 * 26) >> 15;       /* Q8 semitones: 0 .. 0.1 */
        for (uint32_t o = 0; o < 3u; o++) {
            uint32_t inc = pitch_inc(p + (int32_t)(o - 1u) * (w * 3));
            s->inc[o] = inc;
            s->rinv[o] = 0xFFFFFFFFu / ((inc >> 15) ? (inc >> 15) : 1u);
        }
        uint32_t f = svf_f(pitch_inc(p + 3072 + ((tone * 3) >> 3)));   /* the cut-off: 1 .. 5 octaves over the note */
        int32_t lp = s->lp, bp = s->bp, q = 22000;
        for (uint32_t i = 0; i < n; i++) {
            int32_t x = 0;
            for (uint32_t o = 0; o < 3u; o++) { s->ph[o] += s->inc[o]; x += saw_blep(s->ph[o], s->inc[o], s->rinv[o]); }
            x >>= 2;
            lp += (bp * (int32_t)f) >> 15;
            int32_t hp = clampi(x - lp - ((bp * q) >> 15), -80000, 80000);
            bp = clampi(bp + ((hp * (int32_t)f) >> 15), -60000, 60000);
            int32_t v = (clampi(lp, -60000, 60000) * e) >> 15;
            outl[i] += (v * gl) >> 15;
            outr[i] += (v * gr) >> 15;
            e += de;
        }
        s->lp = lp; s->bp = bp;
        break;
    }
    default: {
        /* a saw (the voice) and some breath (AIR), into three formant band-passes: the vowel (VOWEL, U O A E I) */
        uint32_t inc = pitch_inc(p), rinv = 0xFFFFFFFFu / ((inc >> 15) ? (inc >> 15) : 1u);
        int32_t air = tone >> 2, q = 5000;
        for (uint32_t i = 0; i < n; i++) {
            s->ph[0] += inc;
            s->nz = s->nz * 1664525u + 1013904223u;
            int32_t x = saw_blep(s->ph[0], inc, rinv) / 2 + (((int32_t)(s->nz >> 16) - 32768) * air >> 15);
            int32_t y = 0;
            for (uint32_t j = 0; j < 3u; j++) {
                int32_t *z = s->f[j];
                z[0] += (int32_t)(((int64_t)z[1] * formant_f[j]) >> 15);
                int32_t hp = x - z[0] - ((z[1] * q) >> 15);
                z[1] += (int32_t)(((int64_t)hp * formant_f[j]) >> 15);
                y += (z[1] * formant_g[j]) >> 15;
            }
            y = clampi(y, -60000, 60000) / 2;
            int32_t v = (y * e) >> 15;
            outl[i] += (v * gl) >> 15;
            outr[i] += (v * gr) >> 15;
            e += de;
        }
        break;
    }
    }
}

/* ---------------------------------------------------------------------------------- the picking hand (ISR) */
static uint32_t arp_cnt, arp_next, arp_pos, arp_rnd = 0x2545F491u;
static void arp_block(uint32_t n)
{
    if (arp_restart) { arp_restart = 0; arp_cnt = 0; arp_next = 0; arp_pos = 0; }
    if (!arp_run) return;
    arp_cnt += n;
    if (arp_cnt < arp_next) return;
    uint32_t pi = pat.pick_pattern % PATTERNS, mask;
    uint32_t len = patterns[pi].len, step = arp_pos % len;
    if (pi == PAT_WANDER) {
        mask = step % 2u == 0u ? 1u << (rnd_next(&arp_rnd) % 3u) : 8u << (rnd_next(&arp_rnd) % 3u);
        if (step == 0u && rnd_next(&arp_rnd) % 3u == 0u) mask |= 32u;
    } else mask = patterns[pi].step[step];
    arp_pos_pub = step;
    arp_pos++;
    /* FEEL: the next pick a little early or late, the touch a little lighter or heavier */
    uint32_t base = arp_step_frames, feel = feel_q8;
    int32_t jitter = (int32_t)((rnd_next(&arp_rnd) & 255u) - 128u) * (int32_t)(base / 7u) / 128 * (int32_t)feel / 256;
    arp_cnt -= arp_next;
    arp_next = (uint32_t)clampi((int32_t)base + jitter, (int32_t)base / 2, (int32_t)base * 3 / 2);
    for (uint32_t i = 0; i < STRINGS; i++) {
        if (!(mask >> i & 1u)) continue;
        int32_t thumb = i < 3u;                 /* the thumb on the bass strings: heavier */
        int32_t vel = thumb ? 30000 : 23000;
        vel += (int32_t)((rnd_next(&arp_rnd) & 255u) - 128u) * 40 * (int32_t)feel / 256;
        string_t *s = &str[i];
        string_strike(s, s->target, clampi(vel, 6000, 32767));
        pick_flash[i]++;
    }
}

/* -------------------------------------------------------------------------------------------- the block */
static uint32_t chord_seen, release_seen, pick_seen, mute_seen;
static int32_t pedal_lv, bend_lv;               /* Q15 */
static uint32_t scope_hold;

static void strings_block(int32_t *out, uint32_t frames)
{
    static int32_t bl[SUB], br[SUB];
    if (chord_seq != chord_seen) { chord_seen = chord_seq; chord_take(); }
    if (release_seq != release_seen) {
        release_seen = release_seq;
        for (uint32_t i = 0; i < STRINGS; i++) {
            if (str[i].stage == ST_ATTACK || str[i].stage == ST_HOLD) str[i].stage = ST_RELEASE;
            str[i].wait_on = 0;
        }
    }
    if (pick_seq != pick_seen) {                /* SEL: the chord picked again */
        pick_seen = pick_seq;
        for (uint32_t i = 0; i < STRINGS; i++) if (str[i].target) { str[i].wait = strum_frames * (int32_t)i / 5; str[i].vel_next = Q15 - (int32_t)i * 1200; str[i].wait_on = 1; }
    }
    uint8_t muting = mute_seq != mute_seen;
    if (muting) mute_seen = mute_seq;
    if (pat.engine == ENG_CHOIR) {              /* the vowel, once a block for all six */
        uint32_t v = (uint32_t)chr_q15 * 4u, a = v >> 15, fr = v & 32767u;
        if (a > 3u) { a = 3u; fr = 32767u; }
        for (uint32_t j = 0; j < 3u; j++) {
            uint32_t hz = vowels[a][j] + (uint32_t)(((int32_t)vowels[a + 1u][j] - (int32_t)vowels[a][j]) * (int32_t)fr >> 15);
            formant_f[j] = svf_f(hz_inc(hz));
        }
    }

    for (uint32_t b = 0; b < frames; b += SUB) {
        uint32_t n = frames - b < SUB ? frames - b : SUB;
        arp_block(n);
        /* the bender: an eased lever (it starts and stops gently, as a pedal does) */
        int32_t want = bend_held ? 32767 : bend_wheel_q15;
        if (bend_lv < want) bend_lv = bend_lv + (int32_t)bend_step > want ? want : bend_lv + (int32_t)bend_step;
        if (bend_lv > want) bend_lv = bend_lv - (int32_t)bend_step < want ? want : bend_lv - (int32_t)bend_step;
        int32_t x = bend_lv;
        bend_lever_q15 = clampi((int32_t)((((int64_t)x * x >> 15) * (3 * 32768 - 2 * x)) >> 15), 0, 32767);   /* smoothstep */
        /* the pedal */
        int32_t pw = expr_q15 >= 0 ? expr_q15 : pedal_held ? 32767 : (int32_t)pedal_floor;
        if (pedal_lv < pw) pedal_lv = pedal_lv + (int32_t)pedal_step > pw ? pw : pedal_lv + (int32_t)pedal_step;
        if (pedal_lv > pw) pedal_lv = pedal_lv - (int32_t)pedal_step < pw ? pw : pedal_lv - (int32_t)pedal_step;
        pedal_q15 = pedal_lv;
        /* the LFO: one sine, each string SPREAD further along it */
        lfo_ph += lfo_inc * n;
        int32_t depth = lfo_on_now ? pat.lfo_depth * 327 : 0;
        for (uint32_t i = 0; i < n; i++) bl[i] = br[i] = 0;
        int32_t trem_all = 32767;
        for (uint32_t k = 0; k < STRINGS; k++) {
            string_t *s = &str[k];
            if (s->wait_on) {
                s->wait -= (int32_t)n;
                if (s->wait <= 0) { s->wait_on = 0; string_strike(s, s->target, s->vel_next); }
            }
            if (muting) { s->stage = ST_RELEASE; s->wait_on = 0; s->damp = 1; }
            uint32_t ph = lfo_ph + k * (uint32_t)pat.lfo_spread * 7158278u;   /* (100: 1/6 of a cycle a string) */
            int32_t lv = mul15(sinq(ph), depth);
            int32_t amp = pat.lfo_target == LT_TREMOLO ? 32767 - ((lv + depth) >> 1) * 3 / 4 : 32767;
            string_render(s, k, bl, br, n, lv, amp);
        }
        if (pat.lfo_target == LT_SWELLS) {      /* the LFO on the pedal: slow waves of loudness */
            trem_all = 32767 - mul15((mul15(sinq(lfo_ph), depth) + depth) >> 1, 32767);
        }
        /* the pedal, an audio taper (squared), and its swells */
        int32_t g = (int32_t)(((int64_t)pedal_lv * pedal_lv) >> 15);
        g = mul15(g, trem_all);
        for (uint32_t i = 0; i < n; i++) {
            int32_t l = mul15(bl[i], g), r = mul15(br[i], g);
            out[2u * (b + i)] += l;
            out[2u * (b + i) + 1u] += r;
        }
    }
    /* the scope (EDIT): what the strings play (after the pedal), from an upward zero crossing */
    if (++scope_hold >= 8u) {
        for (uint32_t i = 1; i + SCOPE_N <= frames; i++)
            if (out[2u * (i - 1u)] < 0 && out[2u * i] >= 0) {
                for (uint32_t j = 0; j < SCOPE_N; j++) scope[j] = (int16_t)clampi((out[2u * (i + j)] + out[2u * (i + j) + 1u]) / 2, -32767, 32767);
                scope_seq++;
                scope_hold = 0;
                break;
            }
    }
}

static void strings_init(void)
{
    static const int16_t pan[STRINGS] = {-9000, 7000, -4000, 10000, -12000, 5000};   /* (L .. R, Q15) */
    for (uint32_t k = 0; k < STRINGS; k++) {
        str[k].gl = 23170 - pan[k] * 2 / 3;
        str[k].gr = 23170 + pan[k] * 2 / 3;
        str[k].drift_inc = 9000u + k * 2311u;   /* ~0.1 .. 0.2 Hz, each its own */
        str[k].drift_ph = k * 0x2A000000u;
        str[k].nz = 0x1234567u + k * 7919u;
    }
}
