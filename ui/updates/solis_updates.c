#include "solis_updates.h"

#include "lvgl.h"
#include "solis_battery.h"
#include "solis_log.h"
#include "solis_store.h"

#define TICK_MS 1000

static const char *TAG = "updates";
static lv_timer_t *timer;
static bool automatic;
static bool kept, restarting, checking;
static uint32_t started, waited_from, wait_ms;

const char *solis_updates_version(void)
{
    return SOLIS_VERSION;
}

bool solis_updates_online(void)
{
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    return solis_platform_wifi_state(ssid, sizeof ssid) ==
           SOLIS_WIFI_CONNECTED;
}

static bool busy(solis_update_state_t state)
{
    return state == SOLIS_UPDATE_CHECKING || state == SOLIS_UPDATE_INSTALLING ||
           state == SOLIS_UPDATE_INSTALLED;
}

static void wait_for(uint32_t ms)
{
    waited_from = lv_tick_get();
    wait_ms = ms;
}

void solis_updates_check(void)
{
    solis_update_t update;
    solis_platform_update(&update);
    if (busy(update.state) || !solis_updates_online()) {
        return;
    }
    checking = true;
    wait_for(SOLIS_UPDATES_EVERY_MS);
    solis_platform_update_check(SOLIS_VERSION);
}

bool solis_updates_available(void)
{
    solis_update_t update;
    solis_platform_update(&update);
    return update.state == SOLIS_UPDATE_AVAILABLE ||
           update.state == SOLIS_UPDATE_INSTALL_FAILED;
}

bool solis_updates_enough_battery(void)
{
    solis_status_t status;
    solis_platform_status(&status);
    return status.plugged || status.battery_percent < 0 ||
           status.battery_percent >= SOLIS_UPDATES_MIN_BATTERY;
}

void solis_updates_install(void)
{
    if (solis_updates_available() && solis_updates_online() &&
        solis_updates_enough_battery()) {
        solis_platform_update_install();
    }
}

static void tick(lv_timer_t *t)
{
    (void)t;
    if (!kept && lv_tick_elaps(started) >= SOLIS_UPDATES_KEEP_MS) {
        kept = true;
        solis_platform_update_keep();
    }

    solis_update_t update;
    solis_platform_update(&update);
    if (update.state == SOLIS_UPDATE_INSTALLING) {
        lv_display_trigger_activity(NULL); /* the screen stays on, to show it */
    }
    if (update.state == SOLIS_UPDATE_INSTALLED && !restarting) {
        restarting = true;
        SOLIS_LOGI(TAG, "restarting into %s", update.info.version);
        solis_battery_save();
        solis_platform_restart();
        return;
    }
    if (checking && !busy(update.state)) {
        checking = false;
        if (update.state == SOLIS_UPDATE_CHECK_FAILED) {
            wait_for(SOLIS_UPDATES_RETRY_MS);
        }
    }
    if (automatic && lv_tick_elaps(waited_from) >= wait_ms) {
        solis_updates_check();
    }
}

bool solis_updates_auto(void)
{
    return automatic;
}

void solis_updates_set_auto(bool on)
{
    automatic = on;
    solis_store_set_i32(SOLIS_UPDATES_NS, "auto", on);
}

void solis_updates_start(void)
{
    int32_t saved = 1;
    solis_store_get_i32(SOLIS_UPDATES_NS, "auto", &saved);
    automatic = saved != 0;
    kept = restarting = checking = false;
    started = lv_tick_get();
    wait_for(SOLIS_UPDATES_FIRST_MS);
    timer = lv_timer_create(tick, TICK_MS, NULL);
}

void solis_updates_stop(void)
{
    if (timer) {
        lv_timer_delete(timer);
        timer = NULL;
    }
}
