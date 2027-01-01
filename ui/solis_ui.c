#include "solis_ui.h"

#include "lvgl.h"
#include "solis_action.h"
#include "solis_battery.h"
#include "solis_battery_alert.h"
#include "solis_battery_charging.h"
#include "solis_launcher.h"
#include "solis_power_off.h"
#include "solis_screen.h"
#include "solis_settings.h"
#include "solis_updates.h"

void solis_ui_init(void)
{
    solis_settings_apply(); /* saved brightness and time zone, before anything is shown */
    solis_battery_start();
    solis_launcher_start();
    solis_screen_start();
    solis_updates_start();
}

void solis_ui_button(solis_button_t button, solis_press_t press)
{
    lv_display_trigger_activity(NULL); /* a press counts as use, like a touch */
    bool woke = solis_screen_wake_fully(); /* it had lit up by itself, dimly */
    if (solis_power_off_visible()) {
        solis_power_off_close(); /* any button cancels it */
        return;
    }
    if (button == SOLIS_BUTTON_PWR && press == SOLIS_PRESS_LONG) {
        solis_power_off_show();
        return;
    }
    if (button == SOLIS_BUTTON_PWR) {
        if (press == SOLIS_PRESS_CLICK && !woke) {
            solis_screen_set_on(
                !solis_screen_is_on()); /* like a phone's side button */
        }
        return;
    }
    if (!solis_screen_is_on()) {
        solis_screen_set_on(
            true); /* a press on a dark screen wakes it, and does only that */
        return;
    }
    if (solis_battery_charging_visible()) {
        solis_battery_charging_close(); /* what's in front goes first */
        return;
    }
    if (solis_battery_alert_visible()) {
        solis_battery_alert_close();
        return;
    }
    solis_launcher_button(button, press);
}

void solis_ui_deinit(void)
{
    solis_updates_stop();
    solis_action_stop();
    solis_power_off_close();
    solis_screen_stop();
    solis_launcher_stop();
    solis_battery_stop();
    solis_settings_stop();
}
