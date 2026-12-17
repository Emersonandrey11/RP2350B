/*
 * Blink: toggles the blue user LED (GPIO25) every 500 ms.
 * Hold the KEY button (GPIO23) to blink 5x faster.
 * Also prints the LED state over USB serial.
 */
#include <stdio.h>

#include "pico/stdlib.h"
#include "bsp/board.h"

#define BLINK_SLOW_MS 500
#define BLINK_FAST_MS 100

int main(void)
{
    stdio_init_all();
    bsp_init();

    while (true) {
        bsp_led_toggle();
        printf("LED %s\n", bsp_led_get() ? "on" : "off");
        sleep_ms(bsp_key_pressed() ? BLINK_FAST_MS : BLINK_SLOW_MS);
    }
}
