#pragma once

#include <stdbool.h>

typedef struct {
    bool battery_present;
    int percent;   /* 0..100, or -1 without a battery or a reading */
    bool charging; /* only ever true while usb_powered */
    bool usb_powered;
} power_state_t;

/* Finds the AXP2101 on the board's I2C bus. False if it isn't there. */
bool power_init(void);

/* Watches the power button (PWR): `callback` gets each press, from the
 * driver's own task (so it should only hand the press over, not handle it).
 * False if the chip isn't there. */
bool power_watch_button(void (*callback)(bool long_press));

/* Reads the current state. False if the chip didn't answer. */
bool power_read(power_state_t *out);

/* Turns every supply off, the processor's included. PWR turns the board on
 * again. Returns only if it couldn't, or in the moment before the power goes. */
void power_off(void);
