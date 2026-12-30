#pragma once

/* Mounts NVS. Call once at boot, before the UI starts (apps load from the store). */
void store_init(void);
