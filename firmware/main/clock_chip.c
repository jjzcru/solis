/* The PCF85063A clock chip, on boards that have one: the 1.75 does, the 1.75C
 * doesn't. Without it, all of this does nothing. Registers, from NXP's data sheet:
 *
 *   0x00 CONTROL_1  bit 5: the clock is stopped, bit 1: 12-hour mode
 *   0x04..0x0A      seconds (bit 7: the time was lost), minutes, hours, day,
 *                   weekday, month, year, in decimal digits (rtc_time.c)
 */
#include "clock_chip.h"

#include <sys/time.h>
#include <time.h>

#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "rtc_time.h"

#define PCF85063_ADDRESS 0x51
#define REG_CONTROL_1 0x00
#define CONTROL_1_STOP (1 << 5)
#define CONTROL_1_12_HOUR (1 << 1)
#define REG_SECONDS 0x04
#define OLDEST 1735689600 /* 2025-01-01: before it, nobody set the clock */
#define TIMEOUT_MS 50

static const char *TAG = "rtc";
static i2c_master_dev_handle_t chip;
static esp_timer_handle_t saver;

static void save(void *arg)
{
    (void)arg;
    uint8_t data[1 + RTC_TIME_REGISTERS] = {REG_SECONDS};
    time_t now = time(NULL);
    /* All seven at once: the chip holds its count meanwhile. */
    if (now < OLDEST || !rtc_time_encode(now, data + 1) ||
        i2c_master_transmit(chip, data, sizeof data, TIMEOUT_MS) != ESP_OK) {
        ESP_LOGW(TAG, "couldn't save the time");
        return;
    }
    ESP_LOGI(TAG, "time saved");
}

void clock_chip_save(void)
{
    if (saver) {
        esp_timer_stop(saver); /* one on its way is replaced */
        esp_timer_start_once(saver, 1000);
    }
}

/* Running, and counting 24 hours. */
static bool check_mode(void)
{
    uint8_t reg = REG_CONTROL_1, mode;
    if (i2c_master_transmit_receive(chip, &reg, 1, &mode, 1, TIMEOUT_MS) !=
        ESP_OK) {
        return false;
    }
    uint8_t wanted = mode & (uint8_t)~(CONTROL_1_STOP | CONTROL_1_12_HOUR);
    const uint8_t data[2] = {REG_CONTROL_1, wanted};
    return wanted == mode ||
           i2c_master_transmit(chip, data, sizeof data, TIMEOUT_MS) == ESP_OK;
}

void clock_chip_init(void)
{
    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = PCF85063_ADDRESS,
        .scl_speed_hz = 400000,
    };
    if (i2c_master_bus_add_device(bsp_i2c_get_handle(), &config, &chip) !=
        ESP_OK) {
        ESP_LOGW(TAG, "can't add the clock chip to the I2C bus");
        return;
    }
    uint8_t reg = REG_SECONDS, data[RTC_TIME_REGISTERS];
    if (!check_mode() ||
        i2c_master_transmit_receive(chip, &reg, 1, data, sizeof data,
                                    TIMEOUT_MS) != ESP_OK) {
        ESP_LOGI(TAG, "no clock chip: the time is lost at power off");
        i2c_master_bus_rm_device(chip);
        return;
    }
    const esp_timer_create_args_t timer = {.callback = save, .name = "rtc"};
    if (esp_timer_create(&timer, &saver) != ESP_OK) {
        saver = NULL;
    }
    int64_t epoch;
    if (!rtc_time_decode(data, &epoch) || epoch < OLDEST) {
        ESP_LOGI(TAG, "the clock chip doesn't have the time yet");
        return;
    }
    const struct timeval now = {.tv_sec = (time_t)epoch};
    settimeofday(&now, NULL);
    ESP_LOGI(TAG, "time restored: %02X:%02X:%02X UTC", data[2], data[1],
             data[0]);
}
