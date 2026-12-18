/*
 * Driver for the Digilent Pmod I2S2 (stereo line in + line out).
 *
 *   Line out : Cirrus CS4344 24-bit DAC (Pmod top row, pins 1-4)
 *   Line in  : Cirrus CS5343 24-bit ADC (Pmod bottom row, pins 7-10)
 *
 * The RP2350B is the I2S master for both converters: one PIO block makes
 * MCLK, SCLK and LRCK, sends samples to the DAC and receives samples from the
 * ADC. Two self-triggering DMA channels move the data through ring buffers,
 * and your callback is called from the DMA interrupt once per block with
 * PMOD_I2S2_BLOCK_FRAMES input frames to turn into output frames.
 *
 * Set jumper JP1 on the Pmod I2S2 to SLV (slave): the ADC must take its
 * clocks from the RP2350B.
 *
 * Sample format: one int32_t per channel, interleaved L, R, L, R, ...
 * The 24-bit sample sits in bits 31..8 (full scale = INT32_MIN..INT32_MAX).
 *
 * Clocking: MCLK = 256 x Fs, SCLK = 64 x Fs, all made from clk_sys with integer
 * dividers so they never drift apart. Fs is therefore clk_sys / (512 x N); at
 * the default 150 MHz the closest rate to 48 kHz is 48.828 kHz (N = 6).
 * pmod_i2s2_get_sample_rate() returns the rate actually used.
 */
#ifndef PMOD_I2S2_H
#define PMOD_I2S2_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hardware/pio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Default wiring (see docs/PMOD_I2S2.md). All on the left header, GP26..GP33. */
#ifndef PMOD_I2S2_MCLK_BASE_PIN
#define PMOD_I2S2_MCLK_BASE_PIN 26  /* GP26 = D/A MCLK (J1-1), GP27 = A/D MCLK (J1-7) */
#endif
#ifndef PMOD_I2S2_CLK_BASE_PIN
#define PMOD_I2S2_CLK_BASE_PIN  28  /* GP28 = D/A SCLK (J1-3), GP29 = D/A LRCK (J1-2),
                                       GP30 = A/D SCLK (J1-9), GP31 = A/D LRCK (J1-8) */
#endif
#ifndef PMOD_I2S2_DOUT_PIN
#define PMOD_I2S2_DOUT_PIN      32  /* GP32 -> D/A SDIN  (J1-4)  */
#endif
#ifndef PMOD_I2S2_DIN_PIN
#define PMOD_I2S2_DIN_PIN       33  /* GP33 <- A/D SDOUT (J1-10) */
#endif

/* Frames (L+R pairs) per DMA block. Latency is about 2 blocks. Power of two. */
#ifndef PMOD_I2S2_BLOCK_FRAMES
#define PMOD_I2S2_BLOCK_FRAMES  32
#endif

typedef struct {
    PIO pio;                  /* PIO block to use, e.g. pio0 (needs 2 free SMs) */
    uint mclk_base_pin;       /* D/A MCLK; A/D MCLK is mclk_base_pin + 1 */
    uint clk_base_pin;        /* D/A SCLK, D/A LRCK, A/D SCLK, A/D LRCK (4 consecutive pins) */
    uint dout_pin;            /* to D/A SDIN */
    uint din_pin;             /* from A/D SDOUT */
    uint32_t sample_rate_hz;  /* requested rate; the closest exact rate is used */
} pmod_i2s2_config_t;

/*
 * Called from the DMA interrupt for every block.
 * in  : PMOD_I2S2_BLOCK_FRAMES x 2 samples from the ADC (L, R, L, R, ...)
 * out : PMOD_I2S2_BLOCK_FRAMES x 2 samples for the DAC; fill all of them.
 * Keep it short: the next block arrives after frames / Fs seconds (~0.65 ms).
 */
typedef void (*pmod_i2s2_process_fn)(const int32_t *in, int32_t *out, size_t frames, void *user);

/* Fill cfg with the default pins above, pio0 and 48 kHz. */
void pmod_i2s2_default_config(pmod_i2s2_config_t *cfg);

/* Set up pins, PIO and DMA. Returns false if the pins or rate cannot be used
 * or no free state machines / DMA channels are left. */
bool pmod_i2s2_init(const pmod_i2s2_config_t *cfg, pmod_i2s2_process_fn process, void *user);

/* Start the clocks and the audio stream (output starts with silence). */
void pmod_i2s2_start(void);

/* Stop the clocks and the stream. */
void pmod_i2s2_stop(void);

/* Sample rate actually produced, in Hz (may differ from the requested one). */
float pmod_i2s2_get_sample_rate(void);

/* Number of blocks processed since start (useful as a heartbeat). */
uint32_t pmod_i2s2_get_block_count(void);

#ifdef __cplusplus
}
#endif

#endif /* PMOD_I2S2_H */
