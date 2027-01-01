/* sim_host.h through SDL, for the simulators with a window. */

#include <SDL2/SDL.h>

#include "sim_host.h"
#include "solis_log.h"

sim_keys_t sim_host_keys(void)
{
    /* Keys only arrive once SDL has a window. */
    if (!SDL_WasInit(SDL_INIT_VIDEO)) {
        return (sim_keys_t){0};
    }
    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    return (sim_keys_t){
        .left = keys[SDL_SCANCODE_LEFT],
        .right = keys[SDL_SCANCODE_RIGHT],
        .up = keys[SDL_SCANCODE_UP],
        .down = keys[SDL_SCANCODE_DOWN],
        .spin_left = keys[SDL_SCANCODE_Q],
        .spin_right = keys[SDL_SCANCODE_E],
        .jolt = keys[SDL_SCANCODE_SPACE],
        .arm_down = keys[SDL_SCANCODE_R],
        .cable = keys[SDL_SCANCODE_C],
    };
}

bool sim_host_has_speakers(void)
{
    return SDL_WasInit(SDL_INIT_VIDEO) != 0;
}

void sim_host_play(const int16_t *samples, size_t count, int rate)
{
    static SDL_AudioDeviceID audio;
    if (!audio) {
        SDL_AudioSpec want = {.freq = rate,
                              .format = AUDIO_S16SYS,
                              .channels = 1,
                              .samples = 1024};
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0 ||
            !(audio = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0))) {
            SOLIS_LOGW("sim", "no audio: %s", SDL_GetError());
            return;
        }
        SDL_PauseAudioDevice(audio, 0);
    }
    SDL_ClearQueuedAudio(audio);
    SDL_QueueAudio(audio, samples, (Uint32)(count * sizeof *samples));
}
