/*
 * Hot reload for the simulator, included by main.c when SOLIS_HOT is defined.
 *
 * ui/ is built as a loadable library (SOLIS_UI_HOT_PATH) that doesn't contain
 * LVGL: it uses the LVGL, SDL window and platform code in this executable. When
 * the library is rebuilt, the new one is loaded, the old UI is torn down with
 * solis_ui_deinit, the old library is unloaded, and the new UI starts and
 * reopens the app that was on screen. The window never closes.
 *
 * What resets on every reload: state kept in the apps' own static variables.
 * What needs a restart: changes to simulator/ (this code is not reloaded).
 */
#include <dlfcn.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "src/misc/lv_timer_private.h"

#define HOT_POLL_MS 250

static void *ui_lib;
static char ui_lib_copy[1024];
static struct stat ui_lib_loaded; /* the build we're running */
static struct stat ui_lib_seen; /* the last one we noticed, waiting to settle */
static unsigned ui_lib_generation;

static const solis_app_t *find_app(const char *id);

static bool same_file_version(const struct stat *a, const struct stat *b)
{
    return a->st_mtimespec.tv_sec == b->st_mtimespec.tv_sec &&
           a->st_mtimespec.tv_nsec == b->st_mtimespec.tv_nsec &&
           a->st_size == b->st_size;
}

static bool copy_file(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb");
    FILE *out = in ? fopen(to, "wb") : NULL;
    bool ok = in && out;
    char buf[1 << 16];
    size_t n;
    while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0) {
        ok = fwrite(buf, 1, n, out) == n;
    }
    if (in) {
        fclose(in);
    }
    if (out && fclose(out) != 0) {
        ok = false;
    }
    return ok;
}

/* The linker rewrites the library in place, and dlopen caches by path, so each
 * build is loaded from its own copy. */
static void *open_copy(char *copy_path, size_t len)
{
    snprintf(copy_path, len, "%s.%d.%u", SOLIS_UI_HOT_PATH, (int)getpid(),
             ui_lib_generation++);
    if (!copy_file(SOLIS_UI_HOT_PATH, copy_path)) {
        fprintf(stderr, "hot reload: can't copy %s\n", SOLIS_UI_HOT_PATH);
        return NULL;
    }
    void *lib = dlopen(copy_path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        fprintf(stderr, "hot reload: %s\n", dlerror());
        unlink(copy_path);
    }
    return lib;
}

static bool find_api(void *lib, ui_api_t *out)
{
    *out = (ui_api_t){
        .init = (void (*)(void))dlsym(lib, "solis_ui_init"),
        .deinit = (void (*)(void))dlsym(lib, "solis_ui_deinit"),
        .open =
            (void (*)(const solis_app_t *))dlsym(lib, "solis_launcher_open"),
        .recents = (void (*)(void))dlsym(lib, "solis_launcher_recents"),
        .button = (void (*)(solis_button_t, solis_press_t))dlsym(
            lib, "solis_ui_button"),
        .current =
            (const solis_app_t *(*)(void))dlsym(lib, "solis_launcher_current"),
        .apps = (const solis_app_t *const *)dlsym(lib, "solis_apps"),
        .app_count = (const size_t *)dlsym(lib, "solis_app_count"),
    };
    bool ok = out->init && out->deinit && out->open && out->recents &&
              out->button && out->current && out->apps && out->app_count;
    if (!ok) {
        fprintf(stderr, "hot reload: %s is missing a UI function\n",
                SOLIS_UI_HOT_PATH);
    }
    return ok;
}

static void remove_copy(void)
{
    if (ui_lib_copy[0]) {
        unlink(ui_lib_copy);
    }
}

static bool ui_load(void)
{
    if (stat(SOLIS_UI_HOT_PATH, &ui_lib_loaded) != 0) {
        fprintf(
            stderr,
            "hot reload: %s not found; build it with: cmake --build build\n",
            SOLIS_UI_HOT_PATH);
        return false;
    }
    ui_lib_seen = ui_lib_loaded;
    ui_lib = open_copy(ui_lib_copy, sizeof ui_lib_copy);
    if (!ui_lib || !find_api(ui_lib, &ui)) {
        return false;
    }
    atexit(remove_copy);
    printf("hot reload: watching %s\n", SOLIS_UI_HOT_PATH);
    return true;
}

/* True if an LVGL timer still runs code from `lib`: unloading it would crash. */
static bool timers_use(void *lib_base)
{
    for (lv_timer_t *t = lv_timer_get_next(NULL); t; t = lv_timer_get_next(t)) {
        Dl_info info;
        if (dladdr((void *)t->timer_cb, &info) && info.dli_fbase == lib_base) {
            return true;
        }
    }
    return false;
}

static void reload(void)
{
    char next_copy[sizeof ui_lib_copy];
    void *next_lib = open_copy(next_copy, sizeof next_copy);
    ui_api_t next;
    if (!next_lib) {
        return; /* keep running the current build */
    }
    if (!find_api(next_lib, &next)) {
        dlclose(next_lib);
        unlink(next_copy);
        return;
    }

    /* The app on screen, by id: its struct lives in the library being unloaded. */
    char app_id[64] = "";
    const solis_app_t *current = ui.current();
    if (current) {
        snprintf(app_id, sizeof app_id, "%s", current->id);
    }

    Dl_info info;
    dladdr((void *)ui.init, &info);
    void *old_base = info.dli_fbase;

    ui.deinit();
    if (timers_use(old_base)) {
        /* An app's destroy missed an lv_timer. Keep its code loaded rather than crash. */
        fprintf(stderr,
                "hot reload: a timer from the old build is still running "
                "(an app's destroy didn't delete it); keeping the old build in "
                "memory\n");
    } else {
        dlclose(ui_lib);
        unlink(ui_lib_copy);
    }

    ui_lib = next_lib;
    snprintf(ui_lib_copy, sizeof ui_lib_copy, "%s", next_copy);
    ui = next;
    ui.init();
    if (app_id[0]) {
        const solis_app_t *app = find_app(app_id);
        if (app) {
            ui.open(app);
        }
    }
    printf("hot reload: reloaded%s%s\n", app_id[0] ? ", reopened " : "",
           app_id);
    fflush(stdout);
}

/* Called from the main loop. Reloads once a new build has stopped changing. */
static void hot_reload_poll(void)
{
    static uint32_t last_poll;
    if (lv_tick_elaps(last_poll) < HOT_POLL_MS) {
        return;
    }
    last_poll = lv_tick_get();

    struct stat now;
    if (stat(SOLIS_UI_HOT_PATH, &now) != 0 ||
        same_file_version(&now, &ui_lib_loaded)) {
        return;
    }
    if (!same_file_version(&now, &ui_lib_seen)) {
        ui_lib_seen = now; /* still being written: check again next poll */
        return;
    }
    ui_lib_loaded = now;
    reload();
}
