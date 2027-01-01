/* The speaker: the ES8311 codec and amplifier, through the BSP and esp_codec_dev.
 *
 * Sounds play on their own task, so the UI never waits for one. They're worked out
 * once, at startup, and the task then goes ahead of drawing (LVGL's is 6): the
 * speaker keeps only 65 ms in reserve, and a sound worked out as it played broke
 * up whenever something was being drawn. The codec is opened for each sound and
 * closed after, so the amplifier is off (silent, and not drawing power) the rest
 * of the time. */
#include "sound.h"

#include <stdlib.h>

#include "bsp/esp-bsp.h"
#include "esp_codec_dev.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "solis_chime.h"
#include "solis_platform.h"

#define CHUNK 512 /* samples written at a time */
#define PREPARE_PRIORITY tskIDLE_PRIORITY /* startup goes first */
#define PLAY_PRIORITY 7
/* Silence around each sound: for the amplifier to come on, and for the last of it
 * to leave the speaker's buffers before they're switched off. */
#define BEFORE (SOLIS_CHIME_RATE * 60 / 1000)
#define AFTER (SOLIS_CHIME_RATE * 120 / 1000)

static const char *TAG = "sound";
static esp_codec_dev_handle_t speaker;
static QueueHandle_t requests;
static volatile int volume = 60;

static struct {
    int16_t *samples; /* NULL: no memory for it, so it's silent */
    int count;
} sounds[SOLIS_SOUND_COUNT];

static void prepare(solis_sound_t sound)
{
    const int length = solis_chime_samples(sound);
    const int count = BEFORE + length + AFTER;
    int16_t *samples = calloc((size_t)count, sizeof *samples);
    if (!samples) {
        ESP_LOGW(TAG, "no memory for sound %d", sound);
        return;
    }
    for (int i = 0; i < length; i++) {
        samples[BEFORE + i] = solis_chime_sample(sound, i);
    }
    sounds[sound].samples = samples;
    sounds[sound].count = count;
}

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
    for (int i = 0; i < sounds[sound].count; i += CHUNK) {
        int n = sounds[sound].count - i < CHUNK ? sounds[sound].count - i : CHUNK;
        if (esp_codec_dev_write(speaker, sounds[sound].samples + i,
                                n * (int)sizeof(int16_t)) != ESP_CODEC_DEV_OK) {
            ESP_LOGW(TAG, "the speaker stopped taking sound");
            break;
        }
    }
    esp_codec_dev_close(speaker);
}

static void sound_task(void *arg)
{
    (void)arg;
    for (int i = 0; i < SOLIS_SOUND_COUNT; i++) {
        prepare((solis_sound_t)i);
    }
    ESP_LOGI(TAG, "ready");
    vTaskPrioritySet(NULL, PLAY_PRIORITY);
    solis_sound_t sound;
    for (;;) {
        if (xQueueReceive(requests, &sound, portMAX_DELAY) == pdTRUE &&
            volume > 0 && sounds[sound].samples) {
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
        xTaskCreate(sound_task, "sound", 4096, NULL, PREPARE_PRIORITY, NULL) != pdPASS) {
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
