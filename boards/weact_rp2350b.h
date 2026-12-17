/*
 * Board definition for the WeAct Studio RP2350B Core Board (V1.0).
 *
 * Based on the upstream Pico SDK header boards/weact_studio_rp2350b_core.h
 * (BSD-3-Clause, Raspberry Pi Ltd) and checked against the board schematic
 * (HDK/RP2350B_SCH.pdf):
 *   - U8 blue user LED : GPIO25 -> R19 5.1k -> LED -> GND  (active high)
 *   - SW3 user key     : GPIO23 -> button -> GND           (active low, needs pull-up)
 *   - SW1 BOOT, SW2 RUN (reset)
 *   - Y1 ABM8-272-T3   : 12 MHz crystal on XIN/XOUT
 *   - U6 QSPI flash on QSPI_SS (W25Q-family, 16 MB on the common variant)
 *   - U7 optional QSPI PSRAM, chip select on GPIO0 (via R14 0R)
 *
 * NOTE: also included by the assembler, so preprocessor directives only.
 */

#ifndef _BOARDS_WEACT_RP2350B_H
#define _BOARDS_WEACT_RP2350B_H

pico_board_cmake_set(PICO_PLATFORM, rp2350)

// For board detection
#define WEACT_STUDIO_RP2350B_CORE
#define BSP_BOARD_WEACT_RP2350B

// --- BOARD SPECIFIC ---
#define BSP_LED_PIN            25
#define BSP_LED_ACTIVE_LEVEL   1   // GPIO high = LED on
#define BSP_KEY_PIN            23
#define BSP_KEY_ACTIVE_LEVEL   0   // pressed = GPIO low
#define BSP_PSRAM_CS_PIN       0
#define BSP_XOSC_HZ            12000000u

// Keep the upstream names too, so code written for the upstream board works.
#define WEACT_STUDIO_RP2350B_USER_SW_PIN  BSP_KEY_PIN
#define WEACT_STUDIO_RP2350B_PSRAM_CS_PIN BSP_PSRAM_CS_PIN

// --- UART ---
#ifndef PICO_DEFAULT_UART
#define PICO_DEFAULT_UART 0
#endif
#ifndef PICO_DEFAULT_UART_TX_PIN
#define PICO_DEFAULT_UART_TX_PIN 12
#endif
#ifndef PICO_DEFAULT_UART_RX_PIN
#define PICO_DEFAULT_UART_RX_PIN 13
#endif

// --- LED ---
#ifndef PICO_DEFAULT_LED_PIN
#define PICO_DEFAULT_LED_PIN BSP_LED_PIN
#endif

// --- I2C ---
#ifndef PICO_DEFAULT_I2C
#define PICO_DEFAULT_I2C 0
#endif
#ifndef PICO_DEFAULT_I2C_SDA_PIN
#define PICO_DEFAULT_I2C_SDA_PIN 8
#endif
#ifndef PICO_DEFAULT_I2C_SCL_PIN
#define PICO_DEFAULT_I2C_SCL_PIN 9
#endif

// --- SPI ---
#ifndef PICO_DEFAULT_SPI
#define PICO_DEFAULT_SPI 0
#endif
#ifndef PICO_DEFAULT_SPI_SCK_PIN
#define PICO_DEFAULT_SPI_SCK_PIN 18
#endif
#ifndef PICO_DEFAULT_SPI_TX_PIN
#define PICO_DEFAULT_SPI_TX_PIN 19
#endif
#ifndef PICO_DEFAULT_SPI_RX_PIN
#define PICO_DEFAULT_SPI_RX_PIN 16
#endif
#ifndef PICO_DEFAULT_SPI_CSN_PIN
#define PICO_DEFAULT_SPI_CSN_PIN 17
#endif

// --- FLASH ---
#define PICO_BOOT_STAGE2_CHOOSE_W25Q080 1

#ifndef PICO_FLASH_SPI_CLKDIV
#define PICO_FLASH_SPI_CLKDIV 2
#endif

// Override with -DPICO_FLASH_SIZE_BYTES=... if your board has a smaller flash.
pico_board_cmake_set_default(PICO_FLASH_SIZE_BYTES, (16 * 1024 * 1024))
#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (16 * 1024 * 1024)
#endif

// --- PSRAM (U7, optional footprint) ---
#ifndef PICO_PSRAM_CS_PIN
#define PICO_PSRAM_CS_PIN BSP_PSRAM_CS_PIN
#endif

pico_board_cmake_set_default(PICO_PSRAM_SIZE_BYTES, (8 * 1024 * 1024))
#ifndef PICO_PSRAM_SIZE_BYTES
#define PICO_PSRAM_SIZE_BYTES (8 * 1024 * 1024)
#endif

// --- RP2350 VARIANT ---
// 0 means RP2350B (QFN-80, 48 GPIOs).
#define PICO_RP2350A 0

pico_board_cmake_set_default(PICO_RP2350_A2_SUPPORTED, 1)
#ifndef PICO_RP2350_A2_SUPPORTED
#define PICO_RP2350_A2_SUPPORTED 1
#endif

#endif
