#include "solis_ui.h"
#include "solis_launcher.h"
#include "solis_settings.h"

void solis_ui_init(void)
{
    solis_settings_apply(); /* saved brightness and time zone, before anything is shown */
    solis_launcher_start();
}

void solis_ui_button(solis_button_t button, solis_press_t press)
{
    solis_launcher_button(button, press);
}

void solis_ui_deinit(void)
{
    solis_launcher_stop();
    solis_settings_stop();
}
