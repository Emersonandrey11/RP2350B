# RP2350B SDK

Firmware SDK for the **WeAct Studio RP2350B Core Board**, built on top of the
official [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk)
(tested with 2.3.1).

It adds:

- `boards/weact_rp2350b.h`: board definition checked against the schematic
  (LED GPIO25, key GPIO23, 12 MHz crystal, 16 MB flash, PSRAM CS GPIO0).
- `bsp/`: board support library (`bsp_init`, `bsp_led_*`, `bsp_key_pressed`).
- `drivers/`: drivers for external modules (`pmod_i2s2`: Digilent Pmod I2S2 audio).
- `examples/`: ready-to-flash examples.
- `docs/BOARD.md`: board pin map and hardware notes.
- `docs/PMOD_I2S2.md`: Pmod I2S2 wiring diagram and audio notes.

## Layout

```
boards/      board header for the Pico SDK
bsp/         board support library (CMake target: bsp)
drivers/     module drivers (CMake targets: pmod_i2s2, ...)
cmake/       rp2350b_sdk.cmake, the SDK setup included by projects
examples/    blink, audio_passthrough, ...
docs/        hardware notes
```

## Setup (Linux / WSL)

```sh
sudo apt install cmake ninja-build gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib
git clone -b 2.3.1 https://github.com/raspberrypi/pico-sdk ~/pico-sdk
git -C ~/pico-sdk submodule update --init lib/tinyusb
export PICO_SDK_PATH=~/pico-sdk
```

On Windows or macOS the official *Raspberry Pi Pico* VS Code extension
installs the same toolchain; point `PICO_SDK_PATH` at the SDK it downloads.
Alternatively, configure with `-DPICO_SDK_FETCH_FROM_GIT=ON` and the SDK is
downloaded automatically.

## Build

```sh
cmake -S . -B build -G Ninja
cmake --build build
```

Output: `build/examples/blink/blink.uf2`, `build/examples/audio_passthrough/audio_passthrough.uf2`.

## Flash

1. Hold **BOOT**, plug the USB-C cable (or hold BOOT and press **RST**).
2. A drive named `RP2350` appears.
3. Copy `blink.uf2` onto it. The board reboots and the blue LED blinks.

With `picotool`: `picotool load -x build/examples/blink/blink.uf2 -f`.

## Examples

| Example | What it does |
|---------|--------------|
| `blink` | Blue LED toggles every 500 ms, 100 ms while KEY is held; prints the state over USB serial |
| `audio_passthrough` | Pmod I2S2 line in to line out (24 bit, 48.8 kHz, ~1.4 ms, +30 dB with limiter, adjustable over serial); KEY cycles passthrough / test tone / mute; levels over USB serial. Wiring: [docs/PMOD_I2S2.md](docs/PMOD_I2S2.md) |

## Using the SDK in your own project

```cmake
cmake_minimum_required(VERSION 3.13)
include(path/to/rp2350b/cmake/rp2350b_sdk.cmake)
include(path/to/rp2350b/pico_sdk_import.cmake)
project(my_app C CXX ASM)
pico_sdk_init()
rp2350b_sdk_init()

add_executable(my_app main.c)
target_link_libraries(my_app PRIVATE bsp pico_stdlib)   # add pmod_i2s2 for audio
pico_add_extra_outputs(my_app)
```
