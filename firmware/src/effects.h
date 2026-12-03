/* SPDX-License-Identifier: GPL-3.0-only */
/* SWELL's effects, in PARALLEL and after the volume pedal: each hears the pedalled sound on its own, none feeds
 * another, so their tails go on after the pedal comes back.
 *   out = (dry x DRY + echo x ECHO + hall x HALL + shimmer x SHIMMER) x the trim (more effects: a little less of all)
 *
 * To give the FM-1's processor a break, the effects hear the strings at a lower rate, 16 bits deep: the ECHO and the
 * SHIMMER at 22.05 kHz (every other frame), the HALL at 11 kHz (every fourth: LOOPHEADS' hall network, hall.h). Their
 * output is drawn back up to 44.1 kHz in straight lines between their samples. No division a sample. */
#include "hall.h"
#include "shimmer.h"

/* ---- the echo: a 3 s ring at 22.05 kHz; its repeats grow darker (a low-pass in the loop) and softly bent if loud */
#define ECHO_SIZE 66150u                        /* 3 s */
#ifdef DINGHY_HOST
static int16_t echo_ring[ECHO_SIZE];
#else
static int16_t echo_ring[ECHO_SIZE] __attribute__((section(".pool")));
#endif
static volatile uint32_t echo_time = 11025;     /* samples at 22.05 kHz (the main loop) */
static volatile int32_t echo_fb_q15, echo_mix_target;   /* Q15 */
static struct { uint32_t head, filled; int32_t lp, mix; uint8_t running; } echo;

static inline int32_t fx_bend(int32_t w)        /* over 16000: bent softly toward 32000 (an overload, never a clip) */
{
    int32_t m = w < 0 ? -w : w;
    if (m <= 16000) return w;
    m = 16000 + 16000 * (m - 16000) / (16000 + (m - 16000));
    SATCLAMP(1, 0, 0, SAT_ECHO);
    return w < 0 ? -m : m;
}

static inline int32_t echo_step(int32_t in)
{
    uint32_t d = echo_time;
    if (d >= ECHO_SIZE) d = ECHO_SIZE - 1u;
    uint32_t at = echo.head >= d ? echo.head - d : echo.head + ECHO_SIZE - d;
    int32_t y = echo.filled > d ? echo_ring[at] : 0;
    echo.lp += (y - echo.lp) >> 1;              /* (the repeats lose a little top each time round) */
    int32_t w = fx_bend(in / FX_IN + ((echo.lp * echo_fb_q15) >> 15));
    echo_ring[echo.head] = (int16_t)w;
    if (++echo.head == ECHO_SIZE) echo.head = 0;
    if (echo.filled < ECHO_SIZE) echo.filled++;
    return y * FX_IN;
}

static volatile int32_t dry_q15 = 32767;
static volatile int32_t fx_trim_q15 = 32767;    /* the main loop: the more effects, the less of everything (same loudness) */

static void effects_process(int32_t *out, uint32_t frames)
{
    static int32_t prev_e, prev_s, cur_e, cur_s, hl0, hr0, hl1, hr1, acc2, acc4;
    static uint32_t phase;                      /* 0..3: where the frame sits between the hall's samples */
    uint8_t hall_on = hall_begin_block();
    uint8_t shim_on = shimmer_begin_block();
    uint8_t echo_on = echo_mix_target != 0 || echo.mix != 0;
    if (!echo_on && echo.running) {             /* (off: forget the old echoes) */
        echo.running = 0;
        for (uint32_t i = 0; i < ECHO_SIZE; i++) echo_ring[i] = 0;
        echo.filled = 0; echo.lp = 0;
    }
    if (echo_on) echo.running = 1;
    int32_t dry = dry_q15, trim = fx_trim_q15;
    for (uint32_t f = 0; f < frames; f++, phase = (phase + 1u) & 3u) {
        int32_t *pair = &out[2u * f];
        int32_t mono = (pair[0] + pair[1]) >> 1;
        acc2 += mono;
        if (phase & 1u) {                       /* every other frame: a new echo and shimmer sample */
            int32_t in = acc2 >> 1;
            acc4 += acc2;
            acc2 = 0;
            prev_e = cur_e; prev_s = cur_s;
            if (echo_on) { echo.mix += clampi(echo_mix_target - echo.mix, -64, 64); cur_e = (echo_step(in) * echo.mix) >> 15; }
            else cur_e = 0;
            cur_s = shim_on ? (shimmer_step(in) * (shim.mix >> 1)) >> 15 : 0;
            if (phase == 3u && hall_on) {       /* every fourth: the hall */
                hall.mix += clampi(hall.target_mix - hall.mix, -64, 64);
                hl0 = hl1; hr0 = hr1;
                hall_step(acc4 >> 2, hall.feedback, hall.damping);
                hl1 = (hall.left * FX_IN * hall.mix) >> 15;
                hr1 = (hall.right * FX_IN * hall.mix) >> 15;
            }
            if (phase == 3u && !hall_on) hl0 = hl1 = hr0 = hr1 = 0;
            if (phase == 3u) acc4 = 0;
        }
        /* the wet, in straight lines between the effects' samples */
        int32_t e = (phase & 1u) ? cur_e : (prev_e + cur_e) >> 1;
        int32_t s = (phase & 1u) ? cur_s : (prev_s + cur_s) >> 1;
        int32_t hw = (int32_t)phase + 1;        /* (the hall: a quarter more each frame) */
        int32_t hlv = hl0 + (((hl1 - hl0) * hw) >> 2), hrv = hr0 + (((hr1 - hr0) * hw) >> 2);
        int32_t l = ((pair[0] * dry) >> 15) + e + s + hlv;
        int32_t r = ((pair[1] * dry) >> 15) + e + s + hrv;
        pair[0] = (l * (trim >> 2)) >> 13;      /* (32 bits) */
        pair[1] = (r * (trim >> 2)) >> 13;
    }
}
