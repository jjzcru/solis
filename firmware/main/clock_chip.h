#pragma once

/* The clock chip, which keeps the time while the watch is off, if the board has
 * one. It holds UTC. */

/* Finds it, and sets the system's clock from it if it has the time. Needs the
 * I2C bus. */
void clock_chip_init(void);

/* Saves the system's clock in it, in a moment, from a task of its own: call it
 * from anywhere, after setting the clock. */
void clock_chip_save(void);
