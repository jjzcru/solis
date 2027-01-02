/* Settings -> General: About, Storage (Software Update is in page_update.c), and Language & Region; Date & Time is in
 * page_date_time.c. And Bluetooth, until there's more to it. */
#include "settings_page.h"
#include "settings_ui.h"
#include "solis_updates.h"

static void build_about(lv_obj_t *column)
{
    /* A hero card: the device and the board it runs on. */
    lv_obj_t *hero = ui_card(column);
    lv_obj_set_flex_align(hero, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_ver(hero, 14, 0);
    lv_obj_set_style_pad_row(hero, 4, 0);
    ui_text(hero, SOLIS_ICON_SPHERE, &solis_icons_48, TEXT_COLOR);
    lv_obj_t *own_name =
        ui_text(hero, solis_settings_name(), &lv_font_montserrat_28, TEXT_COLOR);
    lv_obj_set_width(own_name, COLUMN_WIDTH - 24); /* a long one wraps */
    lv_label_set_long_mode(own_name, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(own_name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t *board = ui_text(hero, "Waveshare ESP32-S3\nTouch AMOLED 1.75\"",
                           &lv_font_montserrat_14, SUBTLE_COLOR);
    lv_obj_set_style_text_align(board, LV_TEXT_ALIGN_CENTER, 0);

    static const settings_page_t *const own[] = {&settings_name_page};
    settings_rows(ui_card(column), own, SETTINGS_COUNT(own));

    ui_caption(column, "System");
    lv_obj_t *system = ui_card(column);
    ui_row(system, NULL, 0, "Version", solis_updates_version(), false);
    ui_row(system, NULL, 0, "Platform", solis_platform_name(), false);
    ui_row(system, NULL, 0, "Firmware", solis_platform_version(), false);
    char lvgl[16];
    lv_snprintf(lvgl, sizeof lvgl, "%d.%d.%d", LVGL_VERSION_MAJOR,
                LVGL_VERSION_MINOR, LVGL_VERSION_PATCH);
    ui_row(system, NULL, 0, "LVGL", lvgl, false);
    char apps[8];
    lv_snprintf(apps, sizeof apps, "%d", (int)solis_app_count);
    ui_row(system, NULL, 0, "Apps", apps, false);

    ui_caption(column, "Network");
    lv_obj_t *network = ui_card(column);
    char name[SOLIS_WIFI_SSID_MAX + 1];
    solis_network_info_t info;
    solis_platform_network(&info);
    ui_wide_value(
        ui_row(network, NULL, 0, "Name", settings_wifi_summary(name, sizeof name), false));
    ui_wide_value(ui_row(network, NULL, 0, "MAC address",
                   info.mac[0] ? info.mac : "Unavailable", false));
    ui_wide_value(ui_row(network, NULL, 0, "IPv4", info.ipv4[0] ? info.ipv4 : "None",
                   false));
    if (info.ipv6[0]) {
        ui_tall_row(network, "IPv6", info.ipv6);
    } else {
        ui_row(network, NULL, 0, "IPv6", "None", false);
    }

    ui_caption(column, "Status");
    lv_obj_t *status = ui_card(column);
    uint32_t free_kb, total_kb;
    char memory[32] = "Unavailable";
    if (solis_platform_memory(&free_kb, &total_kb)) {
        lv_snprintf(memory, sizeof memory, "%lu of %lu KB",
                    (unsigned long)free_kb, (unsigned long)total_kb);
    }
    ui_row(status, NULL, 0, "Free memory", memory, false);
    uint32_t s = lv_tick_get() / 1000;
    char uptime[24];
    lv_snprintf(uptime, sizeof uptime, "%02lu:%02lu:%02lu",
                (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60),
                (unsigned long)(s % 60));
    ui_row(status, NULL, 0, "Uptime", uptime, false);
    char battery[24];
    ui_row(status, NULL, 0, "Battery", settings_battery_text(battery, sizeof battery),
        false);
}

/* "512 KB", "1.8 MB". */
static const char *size_text(uint32_t kb, char *out, size_t size)
{
    if (kb < 1024) {
        snprintf(out, size, "%u KB", (unsigned)kb);
    } else {
        unsigned tenths = (unsigned)((kb * 10 + 512) / 1024);
        snprintf(out, size, tenths % 10 ? "%u.%u MB" : "%u MB", tenths / 10,
                 tenths % 10);
    }
    return out;
}

static void storage_row(lv_obj_t *c, const char *title, uint32_t used,
                        uint32_t max)
{
    char a[16], b[16], both[40];
    snprintf(both, sizeof both, "%s of %s", size_text(used, a, sizeof a),
             size_text(max, b, sizeof b));
    ui_row(c, NULL, 0, title, both, false);
    ui_bar(c, max ? LV_MAX((int)(used * 100 / max), 2) : 0, ACCENT_COLOR);
}

static void build_storage(lv_obj_t *column)
{
    solis_storage_t st;
    if (!solis_platform_storage(&st)) {
        ui_unavailable(column, &settings_storage_page,
                       "This device doesn't say.");
        return;
    }
    lv_obj_t *c = ui_card(column);
    storage_row(c, "Solis and apps", st.firmware, st.firmware_max);
    storage_row(c, "Settings and data", st.saved, st.saved_max);
    c = ui_card(column);
    char size[16];
    ui_row(c, NULL, 0, "Flash memory", size_text(st.total, size, sizeof size),
        false);
    ui_row(c, NULL, 0, "Kept for updates",
           size_text(st.updates, size, sizeof size), false);
    ui_row(c, NULL, 0, "Not used yet", size_text(st.files, size, sizeof size),
           false);
}

static void on_month_first(lv_event_t *e)
{
    solis_settings_set_month_first(ui_picked(e) != 0);
    settings_show(&settings_language_page);
}

static void build_language(lv_obj_t *column)
{
    ui_caption(column, "Language");
    lv_obj_t *r = ui_row(ui_card(column), NULL, 0, "English", NULL, false);
    ui_text(r, SOLIS_ICON_CHECK, &solis_icons_24, ACCENT_COLOR);
    ui_note(column, "The only one for now.");
    ui_caption(column, "Region: dates");
    lv_obj_t *c = ui_card(column);
    bool month = solis_settings_month_first();
    ui_option(c, NULL, 0, "31 Dec", !month, on_month_first, 0);
    ui_option(c, NULL, 0, "Dec 31", month, on_month_first, 1);
}

static void build_bluetooth(lv_obj_t *column)
{
    ui_unavailable(column, &settings_bluetooth_page,
                   "The watch's chip has Bluetooth, but this version doesn't "
                   "use it yet.");
}

/* ---- the pages ---- */

static const settings_page_t *const device[] = {
    &settings_about_page,
    &settings_update_page,
    &settings_storage_page,
};
static const settings_page_t *const region[] = {
    &settings_date_time_page,
    &settings_language_page,
};
static const settings_page_t *const reset[] = {
    &settings_reset_page,
};

static void build_general(lv_obj_t *column)
{
    settings_rows(ui_card(column), device, SETTINGS_COUNT(device));
    settings_rows(ui_card(column), region, SETTINGS_COUNT(region));
    settings_rows(ui_card(column), reset, SETTINGS_COUNT(reset));
}

static const char *news(char *out, size_t size)
{
    (void)out;
    (void)size;
    return solis_updates_available() ? "Update" : "";
}

static void describe_general(char *out, size_t size)
{
    out[0] = '\0';
    settings_describe_rows(device, SETTINGS_COUNT(device), out, size);
}

const settings_page_t settings_general_page = {
    .name = "General",
    .icon = SOLIS_ICON_GEAR,
    .color = 0x8E8E93,
    .parent = &settings_home_page,
    .build = build_general,
    .value = news,
    .describe = describe_general,
};

static void describe_about(char *out, size_t size)
{
    char ssid[SOLIS_WIFI_SSID_MAX + 1], battery[24];
    solis_network_info_t info;
    solis_platform_network(&info);
    snprintf(out, size, "%s|%s|%s|%s", settings_wifi_summary(ssid, sizeof ssid),
             info.ipv4, info.ipv6, settings_battery_text(battery, sizeof battery));
}

const settings_page_t settings_about_page = {
    .name = "About",
    .icon = SOLIS_ICON_INFO,
    .color = 0x8E8E93,
    .parent = &settings_general_page,
    .build = build_about,
    .describe = describe_about,
};

const settings_page_t settings_storage_page = {
    .name = "Storage",
    .icon = SOLIS_ICON_HARD_DRIVES,
    .color = 0x8E8E93,
    .parent = &settings_general_page,
    .build = build_storage,
};

const settings_page_t settings_language_page = {
    .name = "Language & Region",
    .title = "Language",
    .icon = SOLIS_ICON_GLOBE,
    .color = 0x0A84FF,
    .parent = &settings_general_page,
    .build = build_language,
};

static const char *unavailable(char *out, size_t size)
{
    (void)out;
    (void)size;
    return "Unavailable";
}

const settings_page_t settings_bluetooth_page = {
    .name = "Bluetooth",
    .icon = SOLIS_ICON_BLUETOOTH,
    .color = 0x0A84FF,
    .parent = &settings_home_page,
    .build = build_bluetooth,
    .value = unavailable,
};
