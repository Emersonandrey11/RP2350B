/*
 * Audio passthrough: Pmod I2S2 LINE IN -> RP2350B -> Pmod I2S2 LINE OUT.
 *
 * Wiring: docs/PMOD_I2S2.md (GP26..GP33, 3V3, GND; jumper JP1 on SLV).
 *
 *   - Stereo audio from the green LINE IN jack is copied to the green
 *     LINE OUT jack, 24 bit, ~48.8 kHz, about 1.4 ms of latency.
 *   - KEY (GPIO23) toggles mute.
 *   - Blue LED (GPIO25): on while a signal above -50 dBFS is present,
 *     blinking while muted.
 *   - USB serial prints the input peak level of each channel twice a second.
 *
 * Put your own DSP in process(): it gets one block of interleaved samples
 * (L, R, L, R, ...; 24-bit audio in bits 31..8) from the DMA interrupt.
 */
#include <math.h>
#include <stdio.h>

#include "pico/stdlib.h"
#include "bsp/board.h"
#include "pmod_i2s2.h"

#define SIGNAL_THRESHOLD_DBFS  (-50.0f)
#define REPORT_MS              500
#define KEY_DEBOUNCE_MS        30

static volatile bool muted;
static volatile uint32_t peak[2];  /* |sample| maximum since the last report, per channel */

/* Runs in the DMA interrupt once per block (32 frames, ~0.66 ms). */
static void process(const int32_t *in, int32_t *out, size_t frames, void *user)
{
    (void)user;
    uint32_t pk[2] = {peak[0], peak[1]};
    bool mute = muted;

    for (size_t i = 0; i < frames * 2; i++) {
        int32_t s = in[i] & ~0xff;  /* keep the 24 audio bits */

        uint32_t mag = (s < 0) ? (uint32_t)(-(int64_t)s) : (uint32_t)s;
        if (mag > pk[i & 1]) {
            pk[i & 1] = mag;
        }

        out[i] = mute ? 0 : s;
    }

    peak[0] = pk[0];
    peak[1] = pk[1];
}

static float to_dbfs(uint32_t mag)
{
    if (mag == 0) {
        return -144.0f;
    }
    return 20.0f * log10f((float)mag / 2147483648.0f);
}

int main(void)
{
    stdio_init_all();
    bsp_init();

    pmod_i2s2_config_t cfg;
    pmod_i2s2_default_config(&cfg);

    if (!pmod_i2s2_init(&cfg, process, NULL)) {
        /* Fast blink forever: pins, PIO or DMA could not be set up. */
        while (true) {
            bsp_led_toggle();
            printf("pmod_i2s2_init failed\n");
            sleep_ms(100);
        }
    }
    pmod_i2s2_start();

    bool key_was_down = false;
    absolute_time_t next_report = make_timeout_time_ms(REPORT_MS);
    uint32_t blink = 0;

    while (true) {
        /* KEY toggles mute on press (simple debounce by polling period). */
        bool key_down = bsp_key_pressed();
        if (key_down && !key_was_down) {
            muted = !muted;
            printf("%s\n", muted ? "muted" : "unmuted");
        }
        key_was_down = key_down;

        if (time_reached(next_report)) {
            next_report = make_timeout_time_ms(REPORT_MS);

            uint32_t pl = peak[0], pr = peak[1];
            peak[0] = 0;
            peak[1] = 0;
            float dbl = to_dbfs(pl), dbr = to_dbfs(pr);

            printf("Fs %.1f Hz  blocks %lu  in L %6.1f dBFS  R %6.1f dBFS%s\n",
                   (double)pmod_i2s2_get_sample_rate(),
                   (unsigned long)pmod_i2s2_get_block_count(),
                   (double)dbl, (double)dbr, muted ? "  [muted]" : "");

            if (!muted) {
                bsp_led_set(dbl > SIGNAL_THRESHOLD_DBFS || dbr > SIGNAL_THRESHOLD_DBFS);
            }
        }

        if (muted && (++blink % (250 / KEY_DEBOUNCE_MS)) == 0) {
            bsp_led_toggle();
        }

        sleep_ms(KEY_DEBOUNCE_MS);
    }
}
