/*
 * Board support for the WeAct Studio RP2350B Core Board.
 *
 * Thin layer over the Pico SDK: pin numbers and active levels come from
 * boards/weact_rp2350b.h, so application code never hard-codes them.
 */
#ifndef BSP_BOARD_H
#define BSP_BOARD_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Initialise the on-board LED (off) and the user key (input, pull-up). */
void bsp_init(void);

/* User LED (blue, GPIO25). */
void bsp_led_set(bool on);
void bsp_led_toggle(void);
bool bsp_led_get(void);

/* User key (KEY, GPIO23). Returns true while the key is pressed. */
bool bsp_key_pressed(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_BOARD_H */
