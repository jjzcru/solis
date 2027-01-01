/* Joining a Wi-Fi network: its password typed on the watch, or sent from a phone
 * through the setup hotspot. */
#include "settings_page.h"
#include "settings_ui.h"

/* ---- from a phone ---- */

static bool running; /* the hotspot was, when the page was built */

static void on_portal_stop(lv_event_t *e)
{
    (void)e;
    settings_show(&settings_wifi_page); /* leaving the page closes the hotspot */
}

/* What the phone setup is doing, in a few words. */
static void portal_progress(char *out, size_t size, uint32_t *color)
{
    const char *joining = solis_settings_portal_joining();
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    solis_wifi_state_t state = solis_platform_wifi_state(ssid, sizeof ssid);
    *color = SUBTLE_COLOR;
    if (joining[0] && strcmp(ssid, joining) == 0 &&
        state == SOLIS_WIFI_CONNECTED) {
        snprintf(out, size, "Joined %s", joining);
        *color = 0x30D158;
    } else if (joining[0] && strcmp(ssid, joining) == 0 &&
               state == SOLIS_WIFI_FAILED) {
        snprintf(out, size, "Couldn't join %s", joining);
        *color = DANGER_COLOR;
    } else if (joining[0]) {
        snprintf(out, size, "Joining %s...", joining);
    } else if (solis_platform_portal_clients() > 0) {
        snprintf(out, size, "Phone connected");
        *color = TEXT_COLOR;
    } else {
        snprintf(out, size, "Waiting for your phone");
    }
}

static void build_phone(lv_obj_t *column)
{
    const solis_portal_t *portal = solis_settings_portal();
    running = portal != NULL;
    if (!portal) {
        ui_note(column, "Couldn't start the setup network. Try again, or turn "
                     "Wi-Fi off and on.");
        return;
    }

    /* A QR code phones' cameras read as "join this network". */
    char qr[96];
    int length = snprintf(qr, sizeof qr, "WIFI:T:WPA;S:%s;P:%s;;", portal->ssid,
                          portal->password);
    lv_obj_t *code = lv_qrcode_create(column);
    lv_qrcode_set_size(code, 150);
    lv_qrcode_set_dark_color(code, lv_color_black());
    lv_qrcode_set_light_color(code, lv_color_white());
    lv_obj_set_style_border_color(code, lv_color_white(), 0);
    lv_obj_set_style_border_width(code, 8,
                                  0); /* the quiet zone scanners need */
    lv_obj_set_style_radius(code, 8, 0);
    lv_qrcode_update(code, qr, (uint32_t)length);

    ui_note(column, "Scan with your phone's camera to join the watch's network; "
                 "the setup page opens by itself. "
                 "Or join it by hand:");
    lv_obj_t *details = ui_card(column);
    ui_row(details, NULL, 0, "Network", portal->ssid, false);
    ui_row(details, NULL, 0, "Password", portal->password, false);
    /* "http://" is noise on a small screen. */
    const char *url =
        strncmp(portal->url, "http://", 7) == 0 ? portal->url + 7 : portal->url;
    ui_row(details, NULL, 0, "Then open", url, false);

    char progress[64];
    uint32_t color;
    portal_progress(progress, sizeof progress, &color);
    lv_obj_t *status = ui_card(column);
    lv_obj_t *r = ui_row(status, NULL, 0, progress, NULL, false);
    lv_obj_set_style_text_color(lv_obj_get_child(r, 0), lv_color_hex(color), 0);
    ui_action_row(status, "Stop", DANGER_COLOR, on_portal_stop);
}

static void describe_phone(char *out, size_t size)
{
    uint32_t color;
    portal_progress(out, size, &color);
}

static void update_phone(void)
{
    if (running && !solis_settings_portal()) {
        settings_show(&settings_wifi_page); /* it closed: joined, or too late */
    }
}

static void start_hotspot(void)
{
    solis_settings_portal_start(); /* the page says so if it can't */
}

const settings_page_t settings_wifi_phone_page = {
    .name = "Set up from phone",
    .title = "Phone setup",
    .icon = SOLIS_ICON_DEVICE_MOBILE,
    .color = 0x5E5CE6,
    .parent = &settings_wifi_page,
    .build = build_phone,
    .describe = describe_phone,
    .update = update_phone,
    .opened = start_hotspot,
    .left = solis_settings_portal_stop, /* it lives only while this is shown */
    .starts_over = true,
};

/* ---- with the keyboard ---- */

static struct {
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    lv_obj_t *password;
    lv_obj_t *status;
    bool joining;
} join;

static void on_join(lv_event_t *e)
{
    (void)e;
    const char *password = lv_textarea_get_text(join.password);
    size_t length = strlen(password);
    if (length < 8 || length > 63) {
        /* WPA2 and WPA3 passwords are 8 to 63 characters. */
        lv_label_set_text(join.status,
                          "Wi-Fi passwords have 8 to 63 characters.");
        lv_obj_set_style_text_color(join.status, lv_color_hex(DANGER_COLOR), 0);
        return;
    }
    solis_settings_wifi_join(join.ssid, password);
    join.joining = true;
    lv_label_set_text(join.status, "Joining...");
    lv_obj_set_style_text_color(join.status, lv_color_hex(SUBTLE_COLOR), 0);
}

static void on_cancel(lv_event_t *e)
{
    (void)e;
    settings_show(&settings_wifi_page);
}

static void build_join(lv_obj_t *root)
{
    join.joining = false;

    lv_obj_t *field = lv_textarea_create(root);
    join.password = field;
    lv_obj_set_size(field, 290, 46);
    lv_obj_align(field, LV_ALIGN_TOP_MID, 0, UI_LIST_TOP);
    lv_textarea_set_one_line(field, true);
    lv_textarea_set_password_mode(field, true);
    lv_textarea_set_max_length(field, 63);
    lv_textarea_set_placeholder_text(field, "Password");
    lv_obj_set_style_text_font(field, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(field, lv_color_hex(TEXT_COLOR), 0);
    lv_obj_set_style_text_color(field, lv_color_hex(SUBTLE_COLOR),
                                LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_bg_color(field, lv_color_hex(CARD_COLOR), 0);
    lv_obj_set_style_border_width(field, 0, 0);
    lv_obj_set_style_radius(field, 12, 0);
    lv_obj_set_style_pad_hor(field, 14, 0);
    lv_obj_add_state(field, LV_STATE_FOCUSED); /* show the cursor */

    /* The keyboard sits in the screen's widest band, around the middle: at its
     * top and bottom edges the circle is still about 400 px across. */
    lv_obj_t *keys = lv_keyboard_create(root);
    lv_obj_set_size(keys, 396, 200);
    lv_obj_align(keys, LV_ALIGN_TOP_MID, 0, UI_LIST_TOP + 56);
    lv_keyboard_set_textarea(keys, field);
    lv_obj_set_style_bg_opa(keys, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(keys, 0, 0);
    lv_obj_set_style_pad_gap(keys, 4, 0);
    lv_obj_set_style_bg_color(keys, lv_color_hex(CARD_COLOR), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keys, lv_color_hex(DIVIDER_COLOR),
                              LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(keys, lv_color_hex(TEXT_COLOR), LV_PART_ITEMS);
    lv_obj_set_style_border_width(keys, 0, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(keys, 0, LV_PART_ITEMS);
    lv_obj_set_style_radius(keys, 8, LV_PART_ITEMS);
    /* LVGL draws the control keys (1#, ABC, delete, ✓) as "checked". */
    lv_obj_set_style_bg_color(keys, lv_color_hex(KEY_COLOR),
                              LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(keys, lv_color_hex(TEXT_COLOR),
                                LV_PART_ITEMS | LV_STATE_CHECKED);
    /* The ✓ key joins; the keyboard key goes back. */
    lv_obj_add_event_cb(keys, on_join, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(field, on_join, LV_EVENT_READY,
                        NULL); /* the ↵ key tells the field */
    lv_obj_add_event_cb(keys, on_cancel, LV_EVENT_CANCEL, NULL);

    join.status = ui_text(root, "Type the password, then tap " LV_SYMBOL_OK,
                       &lv_font_montserrat_14, SUBTLE_COLOR);
    lv_obj_set_width(join.status, 270);
    lv_label_set_long_mode(join.status, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(join.status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(join.status, LV_ALIGN_TOP_MID, 0, UI_LIST_TOP + 264);
}

/* While joining from the password page: back to Wi-Fi once joined, or say so. */
static void join_progress(void)
{
    if (!join.joining) {
        return;
    }
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    solis_wifi_state_t state = solis_platform_wifi_state(ssid, sizeof ssid);
    if (strcmp(ssid, join.ssid) != 0 || state == SOLIS_WIFI_CONNECTING) {
        return;
    }
    join.joining = false;
    if (state == SOLIS_WIFI_CONNECTED) {
        settings_show(&settings_wifi_page);
    } else {
        lv_label_set_text(join.status,
                          "Couldn't join. Check the password and try again.");
        lv_obj_set_style_text_color(join.status, lv_color_hex(DANGER_COLOR), 0);
    }
}

void settings_wifi_ask_password(const char *ssid)
{
    snprintf(join.ssid, sizeof join.ssid, "%s", ssid);
    settings_show(&settings_wifi_join_page);
}

const settings_page_t settings_wifi_join_page = {
    .name = join.ssid,
    .parent = &settings_wifi_page,
    .build = build_join,
    .bare = true,
    .update = join_progress,
    .starts_over = true, /* no half-typed password */
};
