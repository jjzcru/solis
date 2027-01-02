/* The watch's name and its hotspot's (solis_name.h). */
#include <stdio.h>
#include <string.h>

#include "solis_name.h"

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            fprintf(stderr, "line %d: %s\n", __LINE__, #condition);            \
            return 1;                                                          \
        }                                                                      \
    } while (0)

static const char *clean(const char *typed)
{
    static char out[SOLIS_NAME_MAX + 1];
    memset(out, 'x', sizeof out);
    solis_name_clean(typed, out);
    return out;
}

static const char *ssid(const char *name, const char *tail)
{
    static char out[SOLIS_SSID_MAX + 1];
    memset(out, 'x', sizeof out);
    solis_name_ssid(name, tail, out);
    return out;
}

static int test_clean(void)
{
    CHECK(strcmp(clean("Ana"), "Ana") == 0);
    CHECK(strcmp(clean("  Ana's watch  "), "Ana's watch") == 0);
    CHECK(strcmp(clean("Ana\n\tB\x7F"), "AnaB") == 0);
    CHECK(strcmp(clean(""), "Solis") == 0);
    CHECK(strcmp(clean(" \n "), "Solis") == 0);
    /* As long as fits, and no space left at the cut. */
    CHECK(strlen(clean("123456789 123456789 1234567890")) == SOLIS_NAME_MAX);
    CHECK(strcmp(clean("12345678901234567890123456 xyz"),
                 "12345678901234567890123456") == 0);
    /* Not cutting a character in two: this one's two bytes go over. */
    CHECK(strcmp(clean("12345678901234567890123456\xC3\xB1"),
                 "12345678901234567890123456") == 0);
    CHECK(strcmp(clean("1234567890123456789012345\xC3\xB1"),
                 "1234567890123456789012345\xC3\xB1") == 0);
    /* Far too long. */
    char endless[500];
    memset(endless, 'w', sizeof endless - 1);
    endless[sizeof endless - 1] = '\0';
    CHECK(strlen(clean(endless)) == SOLIS_NAME_MAX);
    return 0;
}

static int test_ssid(void)
{
    CHECK(strcmp(ssid("Solis", "416D"), "Solis-416D") == 0);
    /* The longest name there is fits whole. */
    const char *longest = "123456789012345678901234567";
    CHECK(strlen(longest) == SOLIS_NAME_MAX);
    CHECK(strlen(ssid(longest, "416D")) == SOLIS_SSID_MAX);
    CHECK(strcmp(ssid(longest, "416D") + SOLIS_NAME_MAX, "-416D") == 0);
    /* One longer still, which shouldn't get here: the tail stays. */
    const char *over = ssid("12345678901234567890123456\xC3\xB1zz", "416D");
    CHECK(strlen(over) <= SOLIS_SSID_MAX);
    CHECK(strcmp(over, "12345678901234567890123456-416D") == 0);
    CHECK(strcmp(ssid("A", "99416D"), "A-416D") == 0);
    return 0;
}

static int test_qr(void)
{
    char qr[SOLIS_NAME_QR_MAX];
    CHECK(solis_name_wifi_qr("Solis-416D", "abc234", qr, sizeof qr));
    CHECK(strcmp(qr, "WIFI:T:WPA;S:Solis-416D;P:abc234;;") == 0);
    CHECK(solis_name_wifi_qr("a;b,c:d\"e\\f", "p;", qr, sizeof qr));
    CHECK(strcmp(qr, "WIFI:T:WPA;S:a\\;b\\,c\\:d\\\"e\\\\f;P:p\\;;;") == 0);
    /* The worst name fits. */
    char worst[SOLIS_SSID_MAX + 1];
    memset(worst, ';', SOLIS_SSID_MAX);
    worst[SOLIS_SSID_MAX] = '\0';
    CHECK(solis_name_wifi_qr(worst, "abcdefghjk", qr, sizeof qr));
    char small[40];
    CHECK(!solis_name_wifi_qr(worst, "abcdefghjk", small, sizeof small));
    return 0;
}

int main(void)
{
    if (test_clean() || test_ssid() || test_qr()) {
        return 1;
    }
    puts("ok");
    return 0;
}
