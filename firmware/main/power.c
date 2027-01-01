/* The AXP2101 power chip: battery level, charging, USB power, and the power
 * button (PWR).
 *
 * The AXP2101 also generates the supply rails that power the ESP32 and the
 * screen, and writing the wrong register can cut them. So this driver reads,
 * and writes only two registers, both about interrupts (write_irq_reg refuses
 * any other): turning on the PWR button's interrupt flags, and clearing them.
 * The one exception is power_off, which is meant to cut them.
 * Registers, as in Waveshare's 01_AXP2101 example:
 *
 *   0x00 STATUS1   bit 5: USB (VBUS) power good, bit 3: battery present
 *   0x01 STATUS2   bits 7..5: 001 charging, 010 discharging, 000 standby
 *   0x03 IC_TYPE   0x4A for the AXP2101
 *   0x10 COMMON_CONFIG  bit 0: power off (written by power_off alone)
 *   0x41 INTEN2    interrupt enables; bit 3: PWR short press, bit 2: long press
 *   0x49 INTSTS2   the same flags, set by a press; written 1 to clear
 *   0xA4 BAT_PERCENT  the chip's fuel gauge, 0..100
 *
 * The chip's interrupt pin isn't needed: a task reads INTSTS2 ten times a
 * second. Holding PWR for several seconds powers the board off, in the chip
 * itself, whatever the software does.
 */
#include "power.h"

#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define AXP2101_ADDRESS 0x34
#define REG_STATUS1 0x00
#define REG_STATUS2 0x01
#define REG_IC_TYPE 0x03
#define REG_COMMON_CONFIG 0x10
#define COMMON_CONFIG_POWER_OFF (1 << 0)
#define REG_INTEN2 0x41
#define REG_INTSTS2 0x49
#define PKEY_LONG (1 << 2) /* in INTEN2 and INTSTS2 */
#define PKEY_SHORT (1 << 3)
#define BUTTON_POLL_MS 100
#define REG_BAT_PERCENT 0xA4
#define AXP2101_IC_TYPE 0x4A
#define TIMEOUT_MS 50

static const char *TAG = "power";
static i2c_master_dev_handle_t pmu;

static bool read_reg(uint8_t reg, uint8_t *value)
{
    return pmu && i2c_master_transmit_receive(pmu, &reg, 1, value, 1,
                                              TIMEOUT_MS) == ESP_OK;
}

/* The only writes this driver makes, but for power_off: to the interrupt enable and status
 * registers. Anything else is refused. */
static bool write_irq_reg(uint8_t reg, uint8_t value)
{
    if (!pmu || (reg != REG_INTEN2 && reg != REG_INTSTS2)) {
        return false;
    }
    const uint8_t data[2] = {reg, value};
    return i2c_master_transmit(pmu, data, sizeof data, TIMEOUT_MS) == ESP_OK;
}

static void (*on_button)(bool long_press);

static void button_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(BUTTON_POLL_MS));
        uint8_t status;
        if (!read_reg(REG_INTSTS2, &status) ||
            !(status & (PKEY_SHORT | PKEY_LONG))) {
            continue;
        }
        write_irq_reg(REG_INTSTS2,
                      status & (PKEY_SHORT | PKEY_LONG)); /* clear just those */
        if (on_button) {
            if (status & PKEY_SHORT) {
                on_button(false);
            }
            if (status & PKEY_LONG) {
                on_button(true);
            }
        }
    }
}

bool power_watch_button(void (*callback)(bool long_press))
{
    uint8_t enabled;
    if (!read_reg(REG_INTEN2, &enabled) ||
        !write_irq_reg(REG_INTSTS2,
                       PKEY_SHORT |
                           PKEY_LONG) || /* forget presses from before */
        !write_irq_reg(REG_INTEN2, enabled | PKEY_SHORT | PKEY_LONG)) {
        ESP_LOGW(TAG, "can't watch the power button");
        return false;
    }
    on_button = callback;
    if (xTaskCreate(button_task, "pwr button", 2560, NULL, 3, NULL) != pdPASS) {
        ESP_LOGW(TAG, "can't start the power button task");
        return false;
    }
    ESP_LOGI(TAG, "watching the power button");
    return true;
}

bool power_init(void)
{
    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AXP2101_ADDRESS,
        .scl_speed_hz = 400000,
    };
    if (i2c_master_bus_add_device(bsp_i2c_get_handle(), &config, &pmu) !=
        ESP_OK) {
        ESP_LOGW(TAG, "can't add the AXP2101 to the I2C bus");
        pmu = NULL;
        return false;
    }
    uint8_t type = 0;
    if (!read_reg(REG_IC_TYPE, &type) || type != AXP2101_IC_TYPE) {
        ESP_LOGW(TAG, "no AXP2101 at 0x%02X (chip type 0x%02X)",
                 AXP2101_ADDRESS, type);
        i2c_master_bus_rm_device(pmu);
        pmu = NULL;
        return false;
    }
    power_state_t state;
    power_read(&state);
    ESP_LOGI(TAG, "AXP2101: battery %s, %d%%, %s, USB %s",
             state.battery_present ? "present" : "absent", state.percent,
             state.charging ? "charging" : "not charging",
             state.usb_powered ? "connected" : "not connected");
    return true;
}

bool power_read(power_state_t *out)
{
    *out = (power_state_t){.percent = -1};
    uint8_t status1, status2, percent;
    if (!read_reg(REG_STATUS1, &status1) || !read_reg(REG_STATUS2, &status2)) {
        return false;
    }
    out->usb_powered = (status1 >> 5) & 1;
    out->battery_present = (status1 >> 3) & 1;
    /* The direction bits alone aren't trusted: without USB there's nothing to
     * charge from, whatever they say. */
    out->charging = out->usb_powered && (status2 >> 5) == 0x01;
    if (out->battery_present && read_reg(REG_BAT_PERCENT, &percent) &&
        percent <= 100) {
        out->percent = percent;
    }
    return true;
}

void power_off(void)
{
    uint8_t config;
    if (!read_reg(REG_COMMON_CONFIG, &config)) {
        ESP_LOGE(TAG, "can't power off: the chip didn't answer");
        return;
    }
    /* The other bits (a reset, what happens to the supplies) as they were. */
    const uint8_t data[2] = {REG_COMMON_CONFIG,
                             config | COMMON_CONFIG_POWER_OFF};
    esp_err_t err = i2c_master_transmit(pmu, data, sizeof data, TIMEOUT_MS);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "can't power off: %s", esp_err_to_name(err));
    }
}
