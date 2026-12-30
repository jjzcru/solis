/* The app registry. To add an app:
 *   1. Create ui/apps/<id>/<id>.c exporting `const solis_app_t <id>_app`.
 *   2. Add the file to SOLIS_UI_SRCS in ui/CMakeLists.txt.
 *   3. Declare it and add it to the list below, in the order the launcher shows. */
#include "solis_app.h"

extern const solis_app_t face_app;
extern const solis_app_t counter_app;
extern const solis_app_t about_app;
extern const solis_app_t settings_app;
extern const solis_app_t hello_app;

const solis_app_t *const solis_apps[] = {
    &face_app, &counter_app, &hello_app, &settings_app, &about_app,
};

const size_t solis_app_count = sizeof solis_apps / sizeof solis_apps[0];
