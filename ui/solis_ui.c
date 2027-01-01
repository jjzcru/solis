#include "solis_ui.h"

#include "lvgl.h"
#include "solis_battery.h"
#include "solis_battery_alert.h"
#include "solis_launcher.h"
#include "solis_screen.h"
#include "solis_settings.h"

void solis_ui_init(void)
{
    solis_settings_apply(); /* saved brightness and time zone, before anything is shown */
    solis_battery_start();
    solis_launcher_start();
    solis_screen_start();
}

void solis_ui_button(solis_button_t button, solis_press_t press)
{
    lv_display_trigger_activity(NULL); /* a press counts as use, like a touch */
    if (button == SOLIS_BUTTON_PWR) {
        if (press == SOLIS_PRESS_CLICK) {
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
    if (solis_battery_alert_visible()) {
        solis_battery_alert_close(); /* what's in front goes first */
        return;
    }
    solis_launcher_button(button, press);
}

void solis_ui_deinit(void)
{
    solis_screen_stop();
    solis_launcher_stop();
    solis_battery_stop();
    solis_settings_stop();
}
