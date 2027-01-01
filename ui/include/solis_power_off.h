#pragma once

/*
 * The power off screen, as on an iPhone: holding PWR shows a slider that turns
 * the watch off, so it can't happen by accident. Cancel, or a button press,
 * closes it. (Holding PWR for several seconds more turns the board off in its
 * power chip, whatever the software does.)
 */

#include <stdbool.h>

/* How long to wait for the power to go before saying it didn't. */
#define SOLIS_POWER_OFF_WAIT_MS 2000

void solis_power_off_show(void);
void solis_power_off_close(void);
bool solis_power_off_visible(void);
