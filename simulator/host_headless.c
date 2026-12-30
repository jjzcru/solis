/* sim_host.h with no window, keyboard or speakers. */

#include "sim_host.h"

sim_keys_t sim_host_keys(void)
{
    return (sim_keys_t){0};
}

bool sim_host_has_speakers(void)
{
    return false;
}

void sim_host_play(const int16_t *samples, size_t count, int rate)
{
    (void)samples;
    (void)count;
    (void)rate;
}
