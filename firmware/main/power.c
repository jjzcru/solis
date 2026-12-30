/* The AXP2101 power chip: battery level, charging, USB power. Read-only.
 *
 * The AXP2101 also generates the supply rails that power the ESP32 and the
 * screen, and writing the wrong register can cut them. This driver therefore
 * only ever reads. Registers, as in Waveshare's 01_AXP2101 example:
 *
 *   0x00 STATUS1   bit 5: USB (VBUS) power good, bit 3: battery present
 *   0x01 STATUS2   bits 7..5: 001 charging, 010 discharging, 000 standby
 *   0x03 IC_TYPE   0x4A for the AXP2101
 *   0xA4 BAT_PERCENT  the chip's fuel gauge, 0..100
 */
#include "power.h"

#include "bsp/esp-bsp.h"
#include "esp_log.h"

#define AXP2101_ADDRESS 0x34
#define REG_STATUS1 0x00
#define REG_STATUS2 0x01
#define REG_IC_TYPE 0x03
#define REG_BAT_PERCENT 0xA4
#define AXP2101_IC_TYPE 0x4A
#define TIMEOUT_MS 50

static const char *TAG = "power";
static i2c_master_dev_handle_t pmu;

static bool read_reg(uint8_t reg, uint8_t *value)
{
    return pmu && i2c_master_transmit_receive(pmu, &reg, 1, value, 1, TIMEOUT_MS) == ESP_OK;
}

bool power_init(void)
{
    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AXP2101_ADDRESS,
        .scl_speed_hz = 400000,
    };
    if (i2c_master_bus_add_device(bsp_i2c_get_handle(), &config, &pmu) != ESP_OK) {
        ESP_LOGW(TAG, "can't add the AXP2101 to the I2C bus");
        pmu = NULL;
        return false;
    }
    uint8_t type = 0;
    if (!read_reg(REG_IC_TYPE, &type) || type != AXP2101_IC_TYPE) {
        ESP_LOGW(TAG, "no AXP2101 at 0x%02X (chip type 0x%02X)", AXP2101_ADDRESS, type);
        i2c_master_bus_rm_device(pmu);
        pmu = NULL;
        return false;
    }
    power_state_t state;
    power_read(&state);
    ESP_LOGI(TAG, "AXP2101: battery %s, %d%%, %s, USB %s", state.battery_present ? "present" : "absent",
             state.percent, state.charging ? "charging" : "not charging", state.usb_powered ? "connected" : "not connected");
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
    out->charging = (status2 >> 5) == 0x01;
    if (out->battery_present && read_reg(REG_BAT_PERCENT, &percent) && percent <= 100) {
        out->percent = percent;
    }
    return true;
}
