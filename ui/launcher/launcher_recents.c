/* Recents: one card per running app, as in Brookesia's Phone system. Cards are
 * round here, since every app screen is. Swipe sideways to browse, up to close,
 * tap to open; the trash button closes everything. */
#include "launcher_internal.h"
#include "solis_platform.h"
#include "solis_ui.h"

#define CARD_SIZE 186 /* Brookesia: 40% of the screen */
#define CARD_GAP 20
#define CLOSE_TRAVEL 60
#define TITLE_ICON_SIZE 28
#define TRASH_SIZE 56

typedef struct {
    lv_point_t start;
    bool dragging; /* moved vertically: not a tap, and not a scroll */
} card_drag_t;

static card_drag_t drag;

static void after_close(void)
{
    if (launcher_task_count() == 0) {
        solis_launcher_home(); /* Brookesia hides recents once it's empty */
    }
}

static void on_card_event(lv_event_t *e)
{
    lv_obj_t *card = lv_event_get_current_target(e);
    const solis_app_t *app = lv_event_get_user_data(e);
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    int32_t dx = p.x - drag.start.x;
    int32_t dy = p.y - drag.start.y;

    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        drag.start = p;
        drag.dragging = false;
        break;

    case LV_EVENT_PRESSING:
        if (dy < 0 && LV_ABS(dy) > LV_ABS(dx)) {
            drag.dragging = drag.dragging || dy < -10;
            lv_obj_set_style_translate_y(card, dy, 0);
            lv_obj_set_style_opa(card, (lv_opa_t)LV_MAX(80, 255 + dy), 0);
        }
        break;

    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (drag.dragging && dy <= -CLOSE_TRAVEL) {
            /* The card shows the app's snapshot, which closing frees: remove it first. */
            lv_obj_clean(card);
            lv_obj_add_flag(card, LV_OBJ_FLAG_HIDDEN);
            lv_obj_delete_async(card); /* not now: we're inside its event */
            solis_launcher_close(app);
            after_close();
        } else {
            lv_obj_set_style_translate_y(card, 0, 0);
            lv_obj_set_style_opa(card, LV_OPA_COVER, 0);
        }
        break;

    case LV_EVENT_CLICKED:
        if (!drag.dragging) {
            solis_launcher_open(app);
        }
        break;

    default:
        break;
    }
}

static void create_card(lv_obj_t *row, const launcher_task_t *task)
{
    lv_obj_t *card = lv_obj_create(row);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, CARD_SIZE, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, 12, 0);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(card, on_card_event, LV_EVENT_ALL, (void *)task->app);

    /* Title: small icon and name. */
    lv_obj_t *title = lv_obj_create(card);
    lv_obj_remove_style_all(title);
    lv_obj_set_size(title, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(title, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(title, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(title, 8, 0);
    lv_obj_remove_flag(title, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *icon = lv_obj_create(title);
    lv_obj_remove_style_all(icon);
    lv_obj_set_size(icon, TITLE_ICON_SIZE, TITLE_ICON_SIZE);
    lv_obj_set_style_radius(icon, 8, 0);
    lv_obj_set_style_bg_color(icon, lv_color_hex(task->app->color), 0);
    lv_obj_set_style_bg_opa(icon, LV_OPA_COVER, 0);
    lv_obj_remove_flag(icon, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *symbol = lv_label_create(icon);
    lv_obj_set_style_text_font(symbol, &solis_icons_16, 0);
    lv_obj_set_style_text_color(symbol, lv_color_white(), 0);
    lv_label_set_text(symbol, task->app->icon);
    lv_obj_center(symbol);

    lv_obj_t *name = lv_label_create(title);
    lv_obj_set_style_text_font(name, &lv_font_montserrat_16, 0);
    lv_label_set_text(name, task->app->name);

    /* The snapshot, clipped to a circle; the big icon if there isn't one. */
    lv_obj_t *frame = lv_obj_create(card);
    lv_obj_remove_style_all(frame);
    lv_obj_set_size(frame, CARD_SIZE, CARD_SIZE);
    lv_obj_set_style_radius(frame, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_clip_corner(frame, true, 0);
    lv_obj_set_style_bg_color(frame, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(frame, lv_color_hex(LAUNCHER_BAR_COLOR), 0);
    lv_obj_set_style_border_width(frame, 3, 0);
    lv_obj_set_style_border_post(frame, true, 0);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE);

    if (task->snapshot) {
        lv_obj_t *image = lv_image_create(frame);
        lv_image_set_src(image, task->snapshot);
        lv_image_set_scale(image,
                           LV_SCALE_NONE * CARD_SIZE / SOLIS_SCREEN_SIZE);
        lv_obj_set_size(image, CARD_SIZE, CARD_SIZE);
        lv_image_set_inner_align(image, LV_IMAGE_ALIGN_CENTER);
        lv_obj_center(image);
    } else {
        lv_obj_set_style_bg_color(frame, lv_color_hex(task->app->color), 0);
        lv_obj_t *big = lv_label_create(frame);
        lv_obj_set_style_text_font(big, &solis_icons_48, 0);
        lv_obj_set_style_text_color(big, lv_color_white(), 0);
        lv_label_set_text(big, task->app->icon);
        lv_obj_center(big);
    }
}

static void on_trash(lv_event_t *e)
{
    /* Remove the cards (and their snapshots) before the apps are closed. */
    lv_obj_clean(lv_event_get_user_data(e));
    solis_launcher_close_all();
    after_close();
}

static void create_memory_label(lv_obj_t *screen)
{
    uint32_t free_kb;
    uint32_t total_kb;
    if (!solis_platform_memory(&free_kb, &total_kb)) {
        return;
    }
    lv_obj_t *label = lv_label_create(screen);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(LAUNCHER_SUBTLE_COLOR), 0);
    lv_label_set_text_fmt(label, "%lu KB free of %lu KB",
                          (unsigned long)free_kb, (unsigned long)total_kb);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 40);
}

lv_obj_t *launcher_recents_create(void)
{
    lv_obj_t *screen = launcher_screen_create(LAUNCHER_BG_COLOR, LAUNCHER_TEXT_COLOR);
    create_memory_label(screen);

    lv_obj_t *row = lv_obj_create(screen);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, SOLIS_SCREEN_SIZE, 260);
    lv_obj_align(row, LV_ALIGN_CENTER, 0, -6);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    /* Padding so the first and last cards can sit in the middle. */
    lv_obj_set_style_pad_hor(row, (SOLIS_SCREEN_SIZE - CARD_SIZE) / 2, 0);
    lv_obj_set_style_pad_column(row, CARD_GAP, 0);
    lv_obj_set_scroll_dir(row, LV_DIR_HOR);
    lv_obj_set_scroll_snap_x(row, LV_SCROLL_SNAP_CENTER);
    lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);

    for (size_t i = 0; i < launcher_task_count(); i++) {
        create_card(row, launcher_task(i));
    }

    lv_obj_t *trash = lv_button_create(screen);
    lv_obj_set_size(trash, TRASH_SIZE, TRASH_SIZE);
    lv_obj_set_style_radius(trash, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(trash, lv_color_hex(LAUNCHER_BAR_COLOR), 0);
    lv_obj_set_style_shadow_width(trash, 0, 0);
    lv_obj_align(trash, LV_ALIGN_BOTTOM_MID, 0, -48);
    lv_obj_add_event_cb(trash, on_trash, LV_EVENT_CLICKED, row);
    lv_obj_t *trash_icon = lv_label_create(trash);
    lv_obj_set_style_text_font(trash_icon, &solis_icons_32, 0);
    lv_label_set_text(trash_icon, SOLIS_ICON_TRASH);
    lv_obj_center(trash_icon);
    return screen;
}
