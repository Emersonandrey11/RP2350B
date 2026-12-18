/*
 * Digilent Pmod I2S2 driver: PIO I2S master (full duplex) + ring-buffer DMA.
 *
 * Data path
 *   ADC -> PIO RX FIFO -> DMA (rx_ch) -> rx_ring[2 blocks] --+
 *                                                            | process() in DMA IRQ
 *   DAC <- PIO TX FIFO <- DMA (tx_ch) <- tx_ring[2 blocks] <-+
 *
 * Both DMA channels use the RP2350 TRIGGER_SELF count mode: after each block
 * the channel re-arms itself and raises an interrupt, and the address ring
 * wrap brings it back to the start of its 2-block buffer. No DMA reprogramming
 * is ever needed, and the CPU only runs the process callback.
 *
 * Both channels move one word per I2S slot (they are paced by the same state
 * machine), so when rx block h is complete the tx channel has just moved on to
 * block h ^ 1 and block h of tx_ring is free to write for one block period.
 * Audio latency is therefore 2 blocks plus the FIFO depth.
 */
#include "pmod_i2s2.h"

#include <assert.h>
#include <string.h>

#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/pio.h"

#include "pmod_i2s2.pio.h"

#define BLOCK_WORDS  (PMOD_I2S2_BLOCK_FRAMES * 2u)   /* 2 channels per frame */
#define RING_WORDS   (BLOCK_WORDS * 2u)              /* double buffer */
#define RING_BYTES   (RING_WORDS * sizeof(int32_t))

static_assert((PMOD_I2S2_BLOCK_FRAMES & (PMOD_I2S2_BLOCK_FRAMES - 1)) == 0,
              "PMOD_I2S2_BLOCK_FRAMES must be a power of two");
static_assert(RING_BYTES >= 8 && RING_BYTES <= 32768, "ring size out of DMA range");

/* The DMA ring wrap needs each ring aligned to its own size. */
static int32_t rx_ring[RING_WORDS] __attribute__((aligned(RING_BYTES)));
static int32_t tx_ring[RING_WORDS] __attribute__((aligned(RING_BYTES)));

static struct {
    PIO pio;
    uint sm_mclk, sm_i2s;
    uint off_mclk, off_i2s;
    int rx_ch, tx_ch;
    pmod_i2s2_process_fn process;
    void *user;
    float sample_rate;
    volatile uint32_t blocks;
    bool initialised;
} s;

static uint ring_size_bits(void)
{
    uint bits = 0;
    while ((1u << bits) < RING_BYTES) {
        bits++;
    }
    return bits;
}

static void __isr dma_irq_handler(void)
{
    if (!dma_channel_get_irq1_status((uint)s.rx_ch)) {
        return;  /* shared IRQ: not ours */
    }
    dma_channel_acknowledge_irq1((uint)s.rx_ch);

    /* The channel has already re-triggered itself and is writing the other
     * half, so the half that just completed is the one it is NOT in. */
    uintptr_t wr = dma_channel_hw_addr((uint)s.rx_ch)->write_addr;
    uint writing = (uint)((wr - (uintptr_t)rx_ring) / sizeof(int32_t)) / BLOCK_WORDS;
    uint done = (writing & 1u) ^ 1u;

    const int32_t *in = &rx_ring[done * BLOCK_WORDS];
    int32_t *out = &tx_ring[done * BLOCK_WORDS];

    if (s.process) {
        s.process(in, out, PMOD_I2S2_BLOCK_FRAMES, s.user);
    } else {
        memcpy(out, in, BLOCK_WORDS * sizeof(int32_t));
    }
    s.blocks++;
}

void pmod_i2s2_default_config(pmod_i2s2_config_t *cfg)
{
    cfg->pio = pio0;
    cfg->mclk_base_pin = PMOD_I2S2_MCLK_BASE_PIN;
    cfg->clk_base_pin = PMOD_I2S2_CLK_BASE_PIN;
    cfg->dout_pin = PMOD_I2S2_DOUT_PIN;
    cfg->din_pin = PMOD_I2S2_DIN_PIN;
    cfg->sample_rate_hz = 48000;
}

/* A PIO block sees 32 GPIOs at a time: GPIO 0..31 (base 0) or 16..47 (base 16). */
static bool select_gpio_base(PIO pio, uint lo, uint hi)
{
    uint base;
    if (hi < 32) {
        base = 0;
    } else if (lo >= 16 && hi < 48) {
        base = 16;
    } else {
        return false;  /* pins span more than one 32-pin window */
    }
    if (pio_get_gpio_base(pio) == base) {
        return true;
    }
    return pio_set_gpio_base(pio, base) == PICO_OK;  /* fails if the PIO already has programs */
}

bool pmod_i2s2_init(const pmod_i2s2_config_t *cfg, pmod_i2s2_process_fn process, void *user)
{
    if (s.initialised || cfg->sample_rate_hz == 0) {
        return false;
    }

    /* ---- Clock plan: PIO MCLK divider N, Fs = clk_sys / (512 * N) ---- */
    uint32_t sys_hz = clock_get_hz(clk_sys);
    uint32_t n = (sys_hz + 256u * cfg->sample_rate_hz) / (512u * cfg->sample_rate_hz);
    if (n == 0 || 2u * n > 0xffffu) {
        return false;
    }

    /* ---- Pins ---- */
    uint pins[] = {cfg->mclk_base_pin, cfg->mclk_base_pin + 1, cfg->clk_base_pin,
                   cfg->clk_base_pin + 3, cfg->dout_pin, cfg->din_pin};
    uint lo = pins[0], hi = pins[0];
    for (size_t i = 1; i < count_of(pins); i++) {
        lo = MIN(lo, pins[i]);
        hi = MAX(hi, pins[i]);
    }
    if (hi >= NUM_BANK0_GPIOS || !select_gpio_base(cfg->pio, lo, hi)) {
        return false;
    }

    PIO pio = cfg->pio;
    int sm_mclk = pio_claim_unused_sm(pio, false);
    int sm_i2s = pio_claim_unused_sm(pio, false);
    if (sm_mclk < 0 || sm_i2s < 0 || !pio_can_add_program(pio, &i2s_mclk_program)) {
        goto fail_sm;
    }
    s.off_mclk = (uint)pio_add_program(pio, &i2s_mclk_program);
    if (!pio_can_add_program(pio, &i2s_duplex_program)) {
        pio_remove_program(pio, &i2s_mclk_program, s.off_mclk);
        goto fail_sm;
    }
    s.off_i2s = (uint)pio_add_program(pio, &i2s_duplex_program);

    s.pio = pio;
    s.sm_mclk = (uint)sm_mclk;
    s.sm_i2s = (uint)sm_i2s;
    s.process = process;
    s.user = user;
    s.sample_rate = (float)sys_hz / (512.0f * (float)n);

    /* GPIO mux to PIO. MCLK runs at ~12.5 MHz: use fast slew and 8 mA so the
     * edges survive a short jumper wire. */
    for (uint i = 0; i < 2; i++) {
        pio_gpio_init(pio, cfg->mclk_base_pin + i);
        gpio_set_slew_rate(cfg->mclk_base_pin + i, GPIO_SLEW_RATE_FAST);
        gpio_set_drive_strength(cfg->mclk_base_pin + i, GPIO_DRIVE_STRENGTH_8MA);
    }
    for (uint i = 0; i < 4; i++) {
        pio_gpio_init(pio, cfg->clk_base_pin + i);
    }
    pio_gpio_init(pio, cfg->dout_pin);
    pio_gpio_init(pio, cfg->din_pin);
    gpio_pull_down(cfg->din_pin);  /* defined level if the Pmod is unplugged */

    /* ---- MCLK state machine: PIO clock = sys / N, MCLK = sys / (2N) ---- */
    pio_sm_set_consecutive_pindirs(pio, s.sm_mclk, cfg->mclk_base_pin, 2, true);
    pio_sm_config c = i2s_mclk_program_get_default_config(s.off_mclk);
    sm_config_set_set_pins(&c, cfg->mclk_base_pin, 2);
    sm_config_set_clkdiv_int_frac8(&c, n, 0);
    pio_sm_init(pio, s.sm_mclk, s.off_mclk, &c);

    /* ---- I2S state machine: 4 PIO cycles per bit, 64 bits per frame,
     *      PIO clock = sys / 2N  ->  SCLK = sys / 8N = 64 Fs, MCLK / SCLK = 4 ---- */
    pio_sm_set_consecutive_pindirs(pio, s.sm_i2s, cfg->clk_base_pin, 4, true);
    pio_sm_set_consecutive_pindirs(pio, s.sm_i2s, cfg->dout_pin, 1, true);
    pio_sm_set_consecutive_pindirs(pio, s.sm_i2s, cfg->din_pin, 1, false);
    c = i2s_duplex_program_get_default_config(s.off_i2s);
    sm_config_set_sideset_pins(&c, cfg->clk_base_pin);
    sm_config_set_out_pins(&c, cfg->dout_pin, 1);
    sm_config_set_in_pins(&c, cfg->din_pin);
    sm_config_set_out_shift(&c, false, true, 32);  /* MSB first, autopull */
    sm_config_set_in_shift(&c, false, true, 32);   /* MSB first, autopush */
    sm_config_set_clkdiv_int_frac8(&c, 2u * n, 0);
    pio_sm_init(pio, s.sm_i2s, s.off_i2s + i2s_duplex_offset_entry_point, &c);
    pio_sm_exec(pio, s.sm_i2s, pio_encode_set(pio_x, 30));

    /* ---- DMA ---- */
    s.rx_ch = dma_claim_unused_channel(false);
    s.tx_ch = dma_claim_unused_channel(false);
    if (s.rx_ch < 0 || s.tx_ch < 0) {
        if (s.rx_ch >= 0) dma_channel_unclaim((uint)s.rx_ch);
        if (s.tx_ch >= 0) dma_channel_unclaim((uint)s.tx_ch);
        pio_remove_program(pio, &i2s_duplex_program, s.off_i2s);
        pio_remove_program(pio, &i2s_mclk_program, s.off_mclk);
        goto fail_sm;
    }
    memset(rx_ring, 0, sizeof rx_ring);
    memset(tx_ring, 0, sizeof tx_ring);

    dma_channel_config dc = dma_channel_get_default_config((uint)s.rx_ch);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_32);
    channel_config_set_read_increment(&dc, false);
    channel_config_set_write_increment(&dc, true);
    channel_config_set_ring(&dc, true, ring_size_bits());
    channel_config_set_dreq(&dc, pio_get_dreq(pio, s.sm_i2s, false));
    dma_channel_configure((uint)s.rx_ch, &dc, rx_ring, &pio->rxf[s.sm_i2s],
                          dma_encode_transfer_count_with_self_trigger(BLOCK_WORDS), false);

    dc = dma_channel_get_default_config((uint)s.tx_ch);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_32);
    channel_config_set_read_increment(&dc, true);
    channel_config_set_write_increment(&dc, false);
    channel_config_set_ring(&dc, false, ring_size_bits());
    channel_config_set_dreq(&dc, pio_get_dreq(pio, s.sm_i2s, true));
    dma_channel_configure((uint)s.tx_ch, &dc, &pio->txf[s.sm_i2s], tx_ring,
                          dma_encode_transfer_count_with_self_trigger(BLOCK_WORDS), false);

    /* Only the rx channel interrupts; it paces the processing. */
    irq_add_shared_handler(DMA_IRQ_1, dma_irq_handler, PICO_SHARED_IRQ_HANDLER_DEFAULT_ORDER_PRIORITY);
    irq_set_enabled(DMA_IRQ_1, true);

    s.initialised = true;
    return true;

fail_sm:
    if (sm_mclk >= 0) pio_sm_unclaim(pio, (uint)sm_mclk);
    if (sm_i2s >= 0) pio_sm_unclaim(pio, (uint)sm_i2s);
    return false;
}

void pmod_i2s2_start(void)
{
    if (!s.initialised) {
        return;
    }
    PIO pio = s.pio;
    s.blocks = 0;

    dma_channel_acknowledge_irq1((uint)s.rx_ch);
    dma_channel_set_irq1_enabled((uint)s.rx_ch, true);

    /* Start both channels: tx pre-fills the TX FIFO with silence while the
     * state machines are still stopped. */
    dma_start_channel_mask((1u << s.rx_ch) | (1u << s.tx_ch));

    /* Start MCLK and I2S on the same cycle with their dividers in phase. */
    uint32_t mask = (1u << s.sm_mclk) | (1u << s.sm_i2s);
    pio_enable_sm_mask_in_sync(pio, mask);
}

void pmod_i2s2_stop(void)
{
    if (!s.initialised) {
        return;
    }
    PIO pio = s.pio;
    pio_set_sm_mask_enabled(pio, (1u << s.sm_mclk) | (1u << s.sm_i2s), false);

    dma_channel_set_irq1_enabled((uint)s.rx_ch, false);
    dma_channel_abort((uint)s.rx_ch);
    dma_channel_abort((uint)s.tx_ch);
    dma_channel_acknowledge_irq1((uint)s.rx_ch);

    /* Back to the state pmod_i2s2_init() left: pointers at the ring start,
     * empty FIFOs, I2S program at its entry point with X = 30. */
    dma_channel_set_write_addr((uint)s.rx_ch, rx_ring, false);
    dma_channel_set_read_addr((uint)s.tx_ch, tx_ring, false);
    dma_channel_set_transfer_count((uint)s.rx_ch, dma_encode_transfer_count_with_self_trigger(BLOCK_WORDS), false);
    dma_channel_set_transfer_count((uint)s.tx_ch, dma_encode_transfer_count_with_self_trigger(BLOCK_WORDS), false);
    memset(tx_ring, 0, sizeof tx_ring);

    pio_sm_clear_fifos(pio, s.sm_i2s);
    pio_sm_restart(pio, s.sm_i2s);
    pio_sm_restart(pio, s.sm_mclk);
    pio_sm_exec(pio, s.sm_i2s, pio_encode_jmp(s.off_i2s + i2s_duplex_offset_entry_point));
    pio_sm_exec(pio, s.sm_i2s, pio_encode_set(pio_x, 30));
    pio_sm_exec(pio, s.sm_mclk, pio_encode_jmp(s.off_mclk));
}

float pmod_i2s2_get_sample_rate(void)
{
    return s.sample_rate;
}

uint32_t pmod_i2s2_get_block_count(void)
{
    return s.blocks;
}
