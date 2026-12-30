#include "solis_app.h"

static void create(lv_obj_t *screen)
{
    lv_obj_t *label = lv_label_create(screen);
    lv_label_set_text(label, "Hello World!");
    lv_obj_center(label);
}

const solis_app_t hello_app = {
    .id = "hello",
    .name = "Hello",
    .icon = SOLIS_ICON_HOUSE,
    .color = 0x30D158,
    .create = create,
};
