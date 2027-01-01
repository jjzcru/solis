/* What describes an update (ui/updates/solis_update_info.c). */
#include <stdio.h>
#include <string.h>

#include "solis_update_info.h"

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            fprintf(stderr, "line %d: %s\n", __LINE__, #condition);            \
            return 1;                                                          \
        }                                                                      \
    } while (0)

#define SHA "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
#define VERSION "version 1.2.0\n"
#define BUILD "build 0123456789abcdef\n"
#define SIZE "size 1859920\n"
#define HASH "sha256 " SHA "\n"

static int test_good(void)
{
    solis_update_info_t info;
    CHECK(solis_update_parse(VERSION BUILD SIZE HASH "notes A new face.\n",
                             &info));
    CHECK(strcmp(info.version, "1.2.0") == 0);
    CHECK(strcmp(info.build, "0123456789abcdef") == 0);
    CHECK(info.size == 1859920);
    CHECK(strcmp(info.sha256, SHA) == 0);
    CHECK(strcmp(info.notes, "A new face.") == 0);
    /* Any order, other lines, Windows line ends, no notes, no last line end. */
    CHECK(solis_update_parse("later thing\r\nsize 7\r\n\r\n" BUILD VERSION
                             "sha256 " SHA, &info));
    CHECK(info.size == 7 && info.notes[0] == '\0');
    return 0;
}

static int test_bad(void)
{
    static const char *const bad[] = {
        "",
        "<html>Not found</html>",
        BUILD SIZE HASH,
        VERSION SIZE HASH,
        VERSION BUILD HASH,
        VERSION BUILD SIZE,
        "version \n" BUILD SIZE HASH,
        "version 1234567890123456789012345678901234567890\n" BUILD SIZE HASH,
        "version 1.\x1b[0m\n" BUILD SIZE HASH,
        VERSION "build 0123\n" SIZE HASH,
        VERSION "build 0123456789abcdeX\n" SIZE HASH,
        VERSION BUILD "size 0\n" HASH,
        VERSION BUILD "size -5\n" HASH,
        VERSION BUILD "size 99999999999\n" HASH,
        VERSION BUILD "size 12 \n" HASH,
        VERSION BUILD SIZE "sha256 0123\n",
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        solis_update_info_t info = {.size = 123};
        if (solis_update_parse(bad[i], &info) || info.size != 123) {
            fprintf(stderr, "took bad text %d\n", (int)i);
            return 1;
        }
    }
    return 0;
}

static int test_newer(void)
{
    CHECK(solis_update_is_newer("1.2.0", "1.1.0"));
    CHECK(solis_update_is_newer("1.10.0", "1.9.9")); /* numbers, not letters */
    CHECK(solis_update_is_newer("2.0.0", "1.99.99"));
    CHECK(solis_update_is_newer("1.1.1", "1.1.0"));
    CHECK(!solis_update_is_newer("1.1.0", "1.1.0"));
    CHECK(!solis_update_is_newer("0.3.0", "1.1.0"));
    CHECK(!solis_update_is_newer("1.2", "1.1.0"));
    CHECK(!solis_update_is_newer("1.2.0-beta", "1.1.0"));
    CHECK(!solis_update_is_newer("v1.2.0", "1.1.0"));
    CHECK(!solis_update_is_newer("1.2.0", "unknown"));
    return 0;
}

int main(void)
{
    if (test_good() || test_bad() || test_newer()) {
        return 1;
    }
    puts("ok");
    return 0;
}
