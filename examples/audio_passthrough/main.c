/*
 * Audio passthrough: Pmod I2S2 LINE IN -> RP2350B -> Pmod I2S2 LINE OUT.
 *
 * Wiring: docs/PMOD_I2S2.md (GP26..GP33, 3V3, GND; jumper JP1 on SLV).
 *
 *   - Stereo audio from the green LINE IN jack is copied to the green
 *     LINE OUT jack, 24 bit, ~48.8 kHz, about 1.4 ms of latency.
 *   - Passthrough applies PASSTHROUGH_GAIN_DB of gain followed by a peak
 *     limiter (no clipping); type '+' or '-' in the USB serial terminal to
 *     change it in 3 dB steps. The serial line shows how far the limiter
 *     pulled the gain down ("limiter -4.5 dB"). With
 *     MONO_FROM_LEFT, sends the left input to both outputs.
 *   - KEY (GPIO23) cycles the mode: passthrough -> test tone -> mute.
 *     Test tone = 1 kHz sine at -12 dBFS on both LINE OUT channels, to check
 *     the output side on its own.
 *   - Blue LED (GPIO25): on while a signal above -50 dBFS is present in
 *     passthrough, on in test tone, blinking while muted.
 *   - USB serial prints the input peak level of each channel twice a second,
 *     and every 5 s how often each Pmod pin toggles (0 = pin not driven).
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
#define PIN_REPORT_MS          5000
#define TONE_HZ                1000.0f
#define TONE_AMPLITUDE         0.25f      /* -12 dBFS */
#define SINE_TABLE_BITS        10

/* Passthrough gain in dB (line out has no amplifier of its own). Samples that
 * would go past full scale are clipped instead of wrapping around. */
#define PASSTHROUGH_GAIN_DB    30.0f   /* start value; '+' / '-' on USB serial change it */
#define GAIN_STEP_DB           3.0f
#define GAIN_MAX_DB            42.0f
#define GAIN_MIN_DB            (-12.0f)
/* 1: the LEFT input goes to both outputs (for a mono source or mono cable,
 *    where the right input is silent). 0: normal stereo. */
#define MONO_FROM_LEFT         1
/* Limiter: when gain would push peaks past LIMIT_DBFS, the gain is pulled
 * down for that block (no clipping), then recovers with LIMIT_RELEASE_MS. */
#define LIMIT_DBFS             (-1.0f)
#define LIMIT_RELEASE_MS       300.0f

typedef enum { MODE_PASSTHROUGH, MODE_TONE, MODE_MUTE, MODE_COUNT } mode_t_;
static const char *const mode_names[MODE_COUNT] = {"passthrough", "test tone 1 kHz", "muted"};

static volatile mode_t_ mode = MODE_PASSTHROUGH;
static volatile uint32_t peak[2];  /* |sample| maximum since the last report, per channel */

static volatile int32_t gain_q12;  /* linear gain, 4096 = 0 dB */
static float gain_db = PASSTHROUGH_GAIN_DB;

static void set_gain_db(float db)
{
    if (db > GAIN_MAX_DB) db = GAIN_MAX_DB;
    if (db < GAIN_MIN_DB) db = GAIN_MIN_DB;
    gain_db = db;
    gain_q12 = (int32_t)(powf(10.0f, db / 20.0f) * 4096.0f + 0.5f);
}
static int32_t sine_table[1u << SINE_TABLE_BITS];
static uint32_t tone_phase, tone_step;

static float limiter_gain = 1.0f;     /* 1 = not limiting */
static float limiter_release;          /* per-block recovery factor, set in main() */
static volatile float limiter_min;     /* lowest limiter gain since the last report */

/* Gain + limiter for one block of passthrough audio. */
static void passthrough_block(const int32_t *in, int32_t *out, size_t frames)
{
    const float full_scale = 2147483648.0f;
    const float limit = full_scale * powf(10.0f, LIMIT_DBFS / 20.0f);
    float g = (float)gain_q12 / 4096.0f;

    /* Block peak after gain decides the limiter gain for this whole block,
     * so no sample in it can pass the limit (the block is the look-ahead). */
    int32_t pk = 0;
    for (size_t i = 0; i < frames * 2; i++) {
        int32_t src = (MONO_FROM_LEFT ? in[i & ~(size_t)1] : in[i]) & ~0xff;
        int32_t mag = (src < 0) ? ((src == INT32_MIN) ? INT32_MAX : -src) : src;
        if (mag > pk) pk = mag;
    }
    float needed = ((float)pk * g > limit) ? limit / ((float)pk * g) : 1.0f;
    float start = limiter_gain;
    float end = start + (1.0f - start) * limiter_release;  /* recover slowly */
    if (needed < end) {
        start = end = needed;                              /* attack at once */
    }
    limiter_gain = end;
    if (end < limiter_min) limiter_min = end;

    float step = (end - start) / (float)frames;
    float lg = start;
    for (size_t i = 0; i < frames * 2; i += 2) {
        lg += step;
        for (size_t ch = 0; ch < 2; ch++) {
            int32_t src = (MONO_FROM_LEFT ? in[i] : in[i + ch]) & ~0xff;
            float v = (float)src * g * lg;
            if (v > 2147483392.0f) v = 2147483392.0f;
            if (v < -2147483648.0f) v = -2147483648.0f;
            out[i + ch] = (int32_t)v & ~0xff;
        }
    }
}

/* Runs in the DMA interrupt once per block (32 frames, ~0.66 ms). */
static void process(const int32_t *in, int32_t *out, size_t frames, void *user)
{
    (void)user;
    uint32_t pk[2] = {peak[0], peak[1]};
    mode_t_ m = mode;

    for (size_t i = 0; i < frames * 2; i++) {
        int32_t s = in[i] & ~0xff;  /* keep the 24 audio bits */

        uint32_t mag = (s < 0) ? (uint32_t)(-(int64_t)s) : (uint32_t)s;
        if (mag > pk[i & 1]) {
            pk[i & 1] = mag;
        }

        switch (m) {
        case MODE_PASSTHROUGH:
            break;  /* whole block done below */
        case MODE_TONE:
            out[i] = sine_table[tone_phase >> (32 - SINE_TABLE_BITS)];
            if (i & 1) {
                tone_phase += tone_step;  /* same sample on L and R */
            }
            break;
        default:
            out[i] = 0;
            break;
        }
    }

    if (m == MODE_PASSTHROUGH) {
        passthrough_block(in, out, frames);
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

/*
 * Self-test: sample the eight Pmod pins with the CPU for a few ms and count
 * level changes. A pin the PIO really drives toggles thousands of times;
 * 0 means the pin is stuck (not driven, or shorted).
 */
static void report_pin_activity(const pmod_i2s2_config_t *cfg)
{
    static const char *const names[8] = {"DA_MCLK", "AD_MCLK", "DA_SCLK", "DA_LRCK",
                                          "AD_SCLK", "AD_LRCK", "DA_SDIN", "AD_SDOUT"};
    const uint pins[8] = {cfg->mclk_base_pin, cfg->mclk_base_pin + 1,
                          cfg->clk_base_pin, cfg->clk_base_pin + 1,
                          cfg->clk_base_pin + 2, cfg->clk_base_pin + 3,
                          cfg->dout_pin, cfg->din_pin};
    uint32_t toggles[8] = {0};
    uint64_t prev = gpio_get_all64();

    for (uint32_t n = 0; n < 200000; n++) {
        uint64_t now = gpio_get_all64();
        uint64_t diff = now ^ prev;
        prev = now;
        if (diff) {
            for (uint i = 0; i < 8; i++) {
                toggles[i] += (uint32_t)((diff >> pins[i]) & 1u);
            }
        }
    }

    printf("pins:");
    for (uint i = 0; i < 8; i++) {
        printf(" GP%u %s=%lu", pins[i], names[i], (unsigned long)toggles[i]);
    }
    printf("\n");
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
    for (uint i = 0; i < count_of(sine_table); i++) {
        float x = sinf(6.28318531f * (float)i / (float)count_of(sine_table));
        sine_table[i] = (int32_t)(x * TONE_AMPLITUDE * 2147483647.0f) & ~0xff;
    }
    set_gain_db(PASSTHROUGH_GAIN_DB);
    {
        float block_ms = 1000.0f * PMOD_I2S2_BLOCK_FRAMES / pmod_i2s2_get_sample_rate();
        limiter_release = 1.0f - expf(-block_ms / LIMIT_RELEASE_MS);
        limiter_min = 1.0f;
    }
    tone_step = (uint32_t)(TONE_HZ / pmod_i2s2_get_sample_rate() * 4294967296.0f);

    pmod_i2s2_start();

    bool key_was_down = false;
    absolute_time_t next_report = make_timeout_time_ms(REPORT_MS);
    absolute_time_t next_pin_report = make_timeout_time_ms(1000);
    uint32_t blink = 0;

    while (true) {
        /* KEY toggles mute on press (simple debounce by polling period). */
        bool key_down = bsp_key_pressed();
        if (key_down && !key_was_down) {
            mode = (mode_t_)((mode + 1) % MODE_COUNT);
            printf("mode: %s\n", mode_names[mode]);
            if (mode == MODE_TONE) {
                bsp_led_set(true);
            }
        }
        key_was_down = key_down;

        int c = getchar_timeout_us(0);
        if (c == '+' || c == '=' || c == '-') {
            set_gain_db(gain_db + (c == '-' ? -GAIN_STEP_DB : GAIN_STEP_DB));
            printf("gain %+.0f dB\n", (double)gain_db);
        }

        if (time_reached(next_report)) {
            next_report = make_timeout_time_ms(REPORT_MS);

            uint32_t pl = peak[0], pr = peak[1];
            peak[0] = 0;
            peak[1] = 0;
            float dbl = to_dbfs(pl), dbr = to_dbfs(pr);

            float lim_db = 20.0f * log10f(limiter_min);
            limiter_min = 1.0f;
            printf("Fs %.1f Hz  blocks %lu  in L %6.1f dBFS  R %6.1f dBFS  gain %+.0f dB  limiter %5.1f dB  [%s]\n",
                   (double)pmod_i2s2_get_sample_rate(),
                   (unsigned long)pmod_i2s2_get_block_count(),
                   (double)dbl, (double)dbr, (double)gain_db, (double)lim_db,
                   mode_names[mode]);

            if (mode == MODE_PASSTHROUGH) {
                bsp_led_set(dbl > SIGNAL_THRESHOLD_DBFS || dbr > SIGNAL_THRESHOLD_DBFS);
            }
        }

        if (time_reached(next_pin_report)) {
            next_pin_report = make_timeout_time_ms(PIN_REPORT_MS);
            report_pin_activity(&cfg);
        }

        if (mode == MODE_MUTE && (++blink % (250 / KEY_DEBOUNCE_MS)) == 0) {
            bsp_led_toggle();
        }

        sleep_ms(KEY_DEBOUNCE_MS);
    }
}
