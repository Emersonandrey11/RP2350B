# Digilent Pmod I2S2 on the WeAct RP2350B

The [Pmod I2S2](https://digilent.com/reference/pmod/pmodi2s2/reference-manual)
has a Cirrus **CS4344** 24-bit DAC (line out, J1 top row) and a Cirrus
**CS5343** 24-bit ADC (line in, J1 bottom row). The RP2350B is the I2S master
for both: one PIO block makes every clock, so line in and line out run from
the same clock and never drift.

![Wiring diagram](img/pmod_i2s2_wiring.png)

## Wiring

All signals are on the **left header** of the WeAct board (GP26 to GP33),
away from the LED (GP25), KEY (GP23), the default UART/I2C/SPI pins and the
ADC pins (GP40 to GP47).

| RP2350B pin | Signal           | Pmod I2S2 J1 pin | Pmod signal |
|-------------|------------------|------------------|-------------|
| GP26        | MCLK             | 1                | D/A MCLK    |
| GP29        | LRCK             | 2                | D/A LRCK    |
| GP28        | SCLK             | 3                | D/A SCLK    |
| GP32        | data out         | 4                | D/A SDIN    |
| GND         | ground           | 5                | GND         |
| 3V3         | 3.3 V            | 6                | VCC         |
| GP27        | MCLK             | 7                | A/D MCLK    |
| GP31        | LRCK             | 8                | A/D LRCK    |
| GP30        | SCLK             | 9                | A/D SCLK    |
| GP33        | data in          | 10               | A/D SDOUT   |
| GND         | ground           | 11               | GND         |
| 3V3         | 3.3 V            | 12               | VCC         |

On the WeAct left header the pins sit in pairs: GP26/GP25, GP28/GP27,
GP30/GP29, GP32/GP31, GP34/GP33 (even numbers on the outer column), and 3V3 and
GND are at the bottom of the same header.

**Jumper JP1** on the Pmod I2S2 must be on **SLV** (slave): the ADC then takes
MCLK, SCLK and LRCK from the RP2350B. In MST the ADC would drive its own LRCK
and SCLK onto GP30/GP31.

Each converter gets its own clock wires, so the wiring is one jumper per Pmod
pin and nothing has to be split. Keep the jumpers short (under about 15 cm):
MCLK is 12.5 MHz. The driver sets the MCLK pins to fast slew and 8 mA drive.

## Clocks

| Clock | Frequency (clk_sys 150 MHz) | How it is made |
|-------|-----------------------------|----------------|
| MCLK  | 12.5 MHz = 256 Fs           | PIO SM, divider 6, 2 cycles per period |
| SCLK  | 3.125 MHz = 64 Fs           | PIO SM, divider 12, 4 cycles per bit |
| LRCK  | 48.828 kHz = Fs             | same SM, 32 bits per channel |

All dividers are integers of clk_sys, so the sample rate is
`clk_sys / (512 × N)`. A 12 MHz crystal cannot give exactly 48.000 kHz with an
integer divider at 150 MHz; the closest is 48.828 kHz, which is inside the
CS5343 single-speed range (43 to 54 kHz) and the CS4344 range. For a
passthrough the exact rate does not matter because in and out share the clock.
`pmod_i2s2_get_sample_rate()` returns the rate in use.

Format: Philips I2S, 24-bit samples in 32-bit slots, LRCK low = left.

## Firmware

- Driver: `drivers/pmod_i2s2` (CMake target `pmod_i2s2`)
  - `pmod_i2s2.pio`: `i2s_mclk` and `i2s_duplex` PIO programs
  - `pmod_i2s2.c`: pins, PIO, and two DMA channels in the RP2350
    `TRIGGER_SELF` mode over 2-block ring buffers. Your callback runs in the
    DMA interrupt once per block of 32 frames (about 0.66 ms).
- Example: `examples/audio_passthrough`
  - Copies LINE IN to LINE OUT, about 1.4 ms latency, with +30 dB of gain
    followed by a peak limiter (no clipping) and the left input on both outputs
    (`PASSTHROUGH_GAIN_DB`, `MONO_FROM_LEFT` in `main.c`). The line out has no
    amplifier of its own, so a quiet source needs the gain.
  - Type `+` or `-` in the USB serial terminal to change the gain in 3 dB steps.
  - KEY cycles passthrough -> 1 kHz test tone (-12 dBFS, both channels) -> mute.
    The test tone checks the output side on its own.
  - The LED is on while there is signal above -50 dBFS (or in test tone) and
    blinks while muted.
  - USB serial prints input peak levels twice a second, for example
    `Fs 48828.1 Hz  blocks 1490  in L -26.0 dBFS  R -70.1 dBFS  gain +30 dB  limiter  -2.1 dB  [passthrough]`
    (limiter = how far it pulled the gain down to avoid clipping), and every 5 s a
    `pins:` line with how often each Pmod pin toggled (0 = pin not driven).
  - Flash without BOOT: `stty -F /dev/ttyACM0 1200` reboots the board into the
    UF2 drive (on Ubuntu it mounts at `/run/media/$USER/RP2350`).
  - A prebuilt `firmware/audio_passthrough.uf2` is kept in the repo.

The pins are set by `PMOD_I2S2_*_PIN` in `pmod_i2s2.h` or at run time through
`pmod_i2s2_config_t`. Rules: the two MCLK pins are consecutive, the four
SCLK/LRCK pins are consecutive in the order D/A SCLK, D/A LRCK, A/D SCLK,
A/D LRCK, and all eight pins must fit in GPIO 0 to 31 or GPIO 16 to 47
(one PIO block sees 32 GPIOs at a time; the driver sets the PIO GPIO base).

## Troubleshooting

| Symptom | Check |
|---------|-------|
| LED blinks fast, `pmod_i2s2_init failed` | PIO0 already in use, or pins outside one 32-GPIO window |
| Levels stay at about -144 dBFS | JP1 on SLV? A/D wires on GP27, GP30, GP31, GP33? Audio source playing? |
| Levels move but no sound out | Press KEY for the test tone. Tone audible: raise the source volume or gain. No tone: check the `pins:` line, then D/A wires (GP26, GP28, GP29, GP32) and 3V3/GND on pins 6 and 5 |
| Only the left input moves | Mono cable or source; `MONO_FROM_LEFT` sends it to both outputs |
| Noise or crackle | Shorten the MCLK wires, add a GND wire next to them |
