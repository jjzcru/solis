#pragma once

/*
 * Everything the UI needs from the hardware goes through here.
 * firmware/ implements it with the real device, simulator/ with stand-ins.
 */

/* Short name of where the UI is running, shown on screen. */
const char *solis_platform_name(void);
