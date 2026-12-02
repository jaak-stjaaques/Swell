/* SPDX-License-Identifier: GPL-3.0-only */
/* SWELL's effects, in PARALLEL and after the volume pedal: each hears the pedalled sound on its own, none feeds
 * another, so their tails go on after the pedal comes back.
 *   out = dry x DRY + echo x ECHO + hall x HALL + shimmer x SHIMMER
 * The echo and the hall are LOOPHEADS' (12-bit, as the old samplers: fx12.h, delay.h, hall.h); the shimmer is
 * SWELL's own (shimmer.h). */
#include "delay.h"
#include "hall.h"
#include "shimmer.h"

static volatile int32_t dry_q15 = 32767;

static void effects_process(int32_t *out, uint32_t frames)
{
    uint8_t delay_active = delay_begin_block();
    uint8_t hall_active = hall_begin_block();
    uint8_t shim_active = shimmer_begin_block();
    int32_t dry = dry_q15;
    for (uint32_t frame = 0; frame < frames; frame++) {
        int32_t *pair = &out[2u * frame];
        int32_t mono = (pair[0] + pair[1]) / 2;
        int32_t l = mul15(pair[0], dry), r = mul15(pair[1], dry);
        if (delay_active) {
            int32_t e = delay_render(mono) * delay_state.mix / FX12_GAIN_ONE;
            l += e; r += e;
        }
        if (hall_active) {
            int32_t hl = 0, hr = 0;
            hall_render(mono, &hl, &hr);
            l += hl * hall.mix / FX12_GAIN_ONE;
            r += hr * hall.mix / FX12_GAIN_ONE;
        }
        if (shim_active) {
            int32_t s = mul15(shimmer_render(mono), shim.mix);
            l += s; r += s;                     /* (a little wider: the hall carries it out to the sides) */
        }
        pair[0] = l;
        pair[1] = r;
    }
}
