#include "bsp/board.h"

#include <assert.h>

#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/platform_defs.h"

// The SDK clock setup must match the 12 MHz crystal (Y1) on this board.
static_assert(XOSC_HZ == BSP_XOSC_HZ, "XOSC_HZ does not match the board crystal");

#if !defined(BSP_LED_PIN) || !defined(BSP_KEY_PIN)
#error "Build with PICO_BOARD=weact_rp2350b (see cmake/rp2350b_sdk.cmake)"
#endif

static bool led_state;

void bsp_init(void)
{
    gpio_init(BSP_LED_PIN);
    gpio_set_dir(BSP_LED_PIN, GPIO_OUT);
    bsp_led_set(false);

    gpio_init(BSP_KEY_PIN);
    gpio_set_dir(BSP_KEY_PIN, GPIO_IN);
    gpio_pull_up(BSP_KEY_PIN);
}

void bsp_led_set(bool on)
{
    led_state = on;
    gpio_put(BSP_LED_PIN, on ? BSP_LED_ACTIVE_LEVEL : !BSP_LED_ACTIVE_LEVEL);
}

void bsp_led_toggle(void)
{
    bsp_led_set(!led_state);
}

bool bsp_led_get(void)
{
    return led_state;
}

bool bsp_key_pressed(void)
{
    return gpio_get(BSP_KEY_PIN) == BSP_KEY_ACTIVE_LEVEL;
}
