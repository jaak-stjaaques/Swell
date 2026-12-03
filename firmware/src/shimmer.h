/* SPDX-License-Identifier: GPL-3.0-only */
/* SWELL's SHIMMER: a delay whose every repeat comes back an octave (or a fifth) higher, so a chord rises into the air
 * and fades up there. A pitch shifter (two read heads sliding through a window, crossfaded) sits inside the delay's
 * feedback loop; a gentle low-pass in the loop keeps the high repeats soft. 16-bit, at 22.05 kHz (every other frame).
 *
 *   in -> [ring, 0.3 s] -> shift up -> out
 *            ^-- feedback x low-pass --'                                        */
#define SHIM_SIZE 16384u                        /* 0.74 s at 22.05 kHz */
#define SHIM_WIN 2048u                          /* the shifter's window: 93 ms */
#define SHIM_BASE 6600u                         /* the loop's delay: 0.3 s */
#ifdef DINGHY_HOST
static int16_t shim_ring[SHIM_SIZE];
#else
static int16_t shim_ring[SHIM_SIZE] __attribute__((section(".pool")));
#endif
static volatile uint8_t shim_amount;            /* 0..100 (the main loop) */
static volatile uint32_t shim_step = 65536u;    /* the read heads' drift, Q16 samples a sample: 1 octave, 0.5 a fifth */
static struct {
    uint32_t head, pos;                         /* pos: Q16, 0 .. SHIM_WIN */
    int32_t lp, mix;
    uint8_t running;
} shim;

static int32_t shim_read(uint32_t d_q16)        /* d: how far back, Q16 samples */
{
    uint32_t whole = d_q16 >> 16, fr = (d_q16 >> 1) & 32767u;
    uint32_t a = (shim.head - whole) & (SHIM_SIZE - 1u), b = (a - 1u) & (SHIM_SIZE - 1u);
    return (shim_ring[a] * (int32_t)(32768u - fr) + shim_ring[b] * (int32_t)fr) >> 15;
}

static uint8_t shimmer_begin_block(void)
{
    int32_t target = shim_amount * 32767 / 100;
    if (!target && !shim.mix) {
        if (shim.running) {
            shim.running = 0;
            for (uint32_t i = 0; i < SHIM_SIZE; i++) shim_ring[i] = 0;
            shim.lp = 0;
        }
        return 0;
    }
    shim.running = 1;
    return 1;
}

/* one sample at 22.05 kHz (effects.h calls it once every two frames) */
static inline int32_t shimmer_step(int32_t in)
{
    int32_t target = shim_amount * 32767 / 100;
    shim.mix += clampi(target - shim.mix, -128, 128);
    /* the shifter: two heads half a window apart, each faded in and out by a triangle */
    shim.pos += shim_step;
    if (shim.pos >= SHIM_WIN << 16) shim.pos -= SHIM_WIN << 16;
    uint32_t p2 = shim.pos + (SHIM_WIN << 15);
    if (p2 >= SHIM_WIN << 16) p2 -= SHIM_WIN << 16;
    uint32_t base = (SHIM_BASE + SHIM_WIN) << 16;
    int32_t a = shim_read(base - shim.pos), b = shim_read(base - p2);
    int32_t ta = (int32_t)(shim.pos >> 11), tb = (int32_t)(p2 >> 11);   /* 0 .. 65535 over the window */
    int32_t wa = ta < 32768 ? ta : 65535 - ta, wb = tb < 32768 ? tb : 65535 - tb;   /* 0 .. 32767 */
    int32_t y = (a * wa + b * wb) >> 15;
    /* the loop: a little darker every time round; it sings longer the more SHIMMER there is */
    shim.lp += (y - shim.lp) >> 2;
    int32_t fb = 14000 + shim.mix / 4;          /* 0.43 .. 0.68 */
    int32_t w = (in >> 1) + ((shim.lp * fb) >> 15);
    shim.head = (shim.head + 1u) & (SHIM_SIZE - 1u);
    int32_t m = w < 0 ? -w : w;                 /* (bent softly over 16000, as the echo and the hall) */
    if (m > 16000) { m = 16000 + 16000 * (m - 16000) / (16000 + (m - 16000)); SATCLAMP(1, 0, 0, SAT_SHIMMER); }
    shim_ring[shim.head] = (int16_t)(w < 0 ? -m : m);
    return y;
}
