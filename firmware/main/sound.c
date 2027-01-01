/* The speaker: the ES8311 codec and amplifier, through the BSP and esp_codec_dev.
 *
 * Sounds play on their own task, so the UI never waits for one. The codec is
 * opened for each sound and closed after, so the amplifier is off (silent, and
 * not drawing power) the rest of the time. */
#include "sound.h"

#include "bsp/esp-bsp.h"
#include "esp_codec_dev.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "solis_chime.h"
#include "solis_platform.h"

#define CHUNK 256 /* samples written at a time */

static const char *TAG = "sound";
static esp_codec_dev_handle_t speaker;
static QueueHandle_t requests;
static volatile int volume = 60;

static void play(solis_sound_t sound)
{
    esp_codec_dev_sample_info_t format = {
        .sample_rate = SOLIS_CHIME_RATE,
        .channel = 1,
        .bits_per_sample = 16,
    };
    if (esp_codec_dev_open(speaker, &format) != ESP_CODEC_DEV_OK) {
        ESP_LOGW(TAG, "can't open the speaker");
        return;
    }
    esp_codec_dev_set_out_vol(speaker, volume);
    int16_t samples[CHUNK];
    const int count = solis_chime_samples(sound);
    for (int i = 0; i < count; i += CHUNK) {
        int n = count - i < CHUNK ? count - i : CHUNK;
        for (int k = 0; k < n; k++) {
            samples[k] = solis_chime_sample(sound, i + k);
        }
        esp_codec_dev_write(speaker, samples, n * (int)sizeof samples[0]);
    }
    esp_codec_dev_close(speaker);
}

static void sound_task(void *arg)
{
    (void)arg;
    solis_sound_t sound;
    for (;;) {
        if (xQueueReceive(requests, &sound, portMAX_DELAY) == pdTRUE &&
            volume > 0) {
            play(sound);
        }
    }
}

bool sound_init(void)
{
    speaker = bsp_audio_codec_speaker_init();
    if (!speaker) {
        ESP_LOGW(TAG, "no speaker");
        return false;
    }
    requests = xQueueCreate(2, sizeof(solis_sound_t));
    if (!requests ||
        xTaskCreate(sound_task, "sound", 4096, NULL, 4, NULL) != pdPASS) {
        ESP_LOGW(TAG, "can't start the sound task");
        speaker = NULL;
        return false;
    }
    return true;
}

/* ---- solis_platform_* ---- */

bool solis_platform_sound_available(void)
{
    return speaker != NULL;
}

void solis_platform_set_volume(int percent)
{
    volume = percent < 0 ? 0 : percent > 100 ? 100 : percent;
}

void solis_platform_play(solis_sound_t sound)
{
    if (requests) {
        xQueueSend(requests, &sound,
                   0); /* full: one is already waiting, skip this one */
    }
}
