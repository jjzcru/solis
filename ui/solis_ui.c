#include "solis_ui.h"
#include "solis_launcher.h"

void solis_ui_init(void)
{
    solis_launcher_start();
}

void solis_ui_deinit(void)
{
    solis_launcher_stop();
}
