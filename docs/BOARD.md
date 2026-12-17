# WeAct Studio RP2350B Core Board (V1.0)

Facts below were checked against `HDK/RP2350B_SCH.pdf` from the WeAct
repository. Pin numbers are RP2350B GPIO numbers.

| Function            | Pin / part                | Notes                                          |
|---------------------|---------------------------|------------------------------------------------|
| User LED (blue, U8) | GPIO25                    | Active high, 5.1 kΩ series resistor (R19)      |
| User key (SW3)      | GPIO23                    | Active low, use the internal pull-up           |
| BOOT key (SW1)      | QSPI_SS                   | Hold while plugging USB to enter the UF2 boot drive |
| RUN key (SW2)       | RUN                       | Resets the chip                                |
| Power LED (red, U4) | 3V3                       | Always on                                      |
| Crystal (Y1)        | XIN / XOUT                | 12 MHz, ABM8-272-T3                            |
| QSPI flash (U6)     | QSPI_SS, QSPI_SD0..3      | W25Q family; 16 MB on the common variant       |
| PSRAM (U7)          | CS on GPIO0 (R14 0 Ω)     | Optional footprint; GPIO0 is shared with it    |
| USB                 | USB_DP / USB_DM, Type-C   | 27 Ω series resistors, 5.1 kΩ CC pull-downs    |
| SWD                 | SWCLK / SWDIO header      | 3V3, DIO, CLK, GND header next to the chip     |
| ADC                 | GPIO40..GPIO47            | ADC0..ADC7 (RP2350B only)                      |

Default peripheral pins used by the SDK (`boards/weact_rp2350b.h`):

| Peripheral | Pins                                  |
|------------|---------------------------------------|
| UART0      | TX GPIO12, RX GPIO13                  |
| I2C0       | SDA GPIO8, SCL GPIO9                  |
| SPI0       | SCK GPIO18, TX GPIO19, RX GPIO16, CS GPIO17 |

If your board has a smaller flash, configure with
`-DPICO_FLASH_SIZE_BYTES=<bytes>`.
