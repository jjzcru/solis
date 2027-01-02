/* solis_store.h in the simulator: a small table in memory, saved to a text file
 * after every change so values survive restarts and hot reloads. With no file
 * (the tests), it lives in memory only. It keeps NVS's rules: names of at most
 * 15 characters, and one type per key. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sim_platform.h"
#include "solis_store.h"

#define MAX_ENTRIES 512

typedef enum { TYPE_I32 = 'i', TYPE_STR = 's', TYPE_BLOB = 'b' } entry_type_t;

typedef struct {
    char ns[SOLIS_STORE_NAME_MAX + 1];
    char key[SOLIS_STORE_NAME_MAX + 1];
    entry_type_t type;
    int32_t i32;
    unsigned char *data; /* strings include their terminator */
    size_t size;
} entry_t;

static entry_t entries[MAX_ENTRIES];
static size_t count;
static char file_path[1024];

static void clear(void)
{
    for (size_t i = 0; i < count; i++) {
        free(entries[i].data);
    }
    count = 0;
}

static bool valid(const char *ns, const char *key)
{
    return ns && key && ns[0] && key[0] && strlen(ns) <= SOLIS_STORE_NAME_MAX &&
           strlen(key) <= SOLIS_STORE_NAME_MAX;
}

static entry_t *find(const char *ns, const char *key)
{
    for (size_t i = 0; i < count; i++) {
        if (strcmp(entries[i].ns, ns) == 0 &&
            strcmp(entries[i].key, key) == 0) {
            return &entries[i];
        }
    }
    return NULL;
}

/* ---- the file: one entry per line, "ns<TAB>key<TAB>type<TAB>value", bytes in hex ---- */

static void save(void)
{
    if (!file_path[0]) {
        return;
    }
    char tmp[sizeof file_path + 8];
    snprintf(tmp, sizeof tmp, "%s.tmp", file_path);
    FILE *f = fopen(tmp, "w");
    if (!f) {
        fprintf(stderr, "store: can't write %s\n", tmp);
        return;
    }
    for (size_t i = 0; i < count; i++) {
        const entry_t *e = &entries[i];
        fprintf(f, "%s\t%s\t%c\t", e->ns, e->key, e->type);
        if (e->type == TYPE_I32) {
            fprintf(f, "%d", (int)e->i32);
        } else {
            for (size_t j = 0; j < e->size; j++) {
                fprintf(f, "%02x", e->data[j]);
            }
        }
        fputc('\n', f);
    }
    /* Write, then rename over the old file, so a crash never leaves half a file. */
    if (fclose(f) == 0) {
        rename(tmp, file_path);
    }
}

static void load(void)
{
    FILE *f = fopen(file_path, "r");
    if (!f) {
        return; /* nothing saved yet */
    }
    char line[8192];
    while (count < MAX_ENTRIES && fgets(line, sizeof line, f)) {
        char ns[64], key[64], type;
        int consumed = 0;
        if (sscanf(line, "%63[^\t]\t%63[^\t]\t%c\t%n", ns, key, &type,
                   &consumed) != 3 ||
            !valid(ns, key)) {
            continue;
        }
        entry_t *e = &entries[count];
        *e = (entry_t){.type = (entry_type_t)type};
        snprintf(e->ns, sizeof e->ns, "%.*s", SOLIS_STORE_NAME_MAX, ns);
        snprintf(e->key, sizeof e->key, "%.*s", SOLIS_STORE_NAME_MAX, key);
        const char *value = line + consumed;
        if (type == TYPE_I32) {
            e->i32 = (int32_t)strtol(value, NULL, 10);
        } else if (type == TYPE_STR || type == TYPE_BLOB) {
            size_t hex = strspn(value, "0123456789abcdef");
            e->size = hex / 2;
            e->data = malloc(e->size ? e->size : 1);
            for (size_t j = 0; j < e->size; j++) {
                sscanf(value + 2 * j, "%2hhx", &e->data[j]);
            }
        } else {
            continue;
        }
        count++;
    }
    fclose(f);
}

void sim_store_open(const char *path)
{
    clear();
    snprintf(file_path, sizeof file_path, "%s", path ? path : "");
    if (file_path[0]) {
        load();
    }
}

/* ---- solis_store.h ---- */

/* Finds the entry to write, creating it; NULL if the key holds another type or the table is full. */
static entry_t *slot(const char *ns, const char *key, entry_type_t type)
{
    entry_t *e = find(ns, key);
    if (e) {
        if (e->type != type) {
            return NULL;
        }
        free(e->data);
        e->data = NULL;
        return e;
    }
    if (count == MAX_ENTRIES) {
        return NULL;
    }
    e = &entries[count++];
    *e = (entry_t){.type = type};
    snprintf(e->ns, sizeof e->ns, "%s", ns);
    snprintf(e->key, sizeof e->key, "%s", key);
    return e;
}

static bool set_bytes(const char *ns, const char *key, entry_type_t type,
                      const void *value, size_t size)
{
    if (!valid(ns, key) || !value) {
        return false;
    }
    entry_t *e = slot(ns, key, type);
    if (!e) {
        return false;
    }
    e->data = malloc(size ? size : 1);
    memcpy(e->data, value, size);
    e->size = size;
    save();
    return true;
}

bool solis_store_get_i32(const char *ns, const char *key, int32_t *out)
{
    entry_t *e = valid(ns, key) ? find(ns, key) : NULL;
    if (!e || e->type != TYPE_I32) {
        return false;
    }
    *out = e->i32;
    return true;
}

bool solis_store_set_i32(const char *ns, const char *key, int32_t value)
{
    if (!valid(ns, key)) {
        return false;
    }
    entry_t *e = slot(ns, key, TYPE_I32);
    if (!e) {
        return false;
    }
    e->i32 = value;
    e->size = 0;
    save();
    return true;
}

bool solis_store_get_str(const char *ns, const char *key, char *out,
                         size_t size)
{
    entry_t *e = valid(ns, key) ? find(ns, key) : NULL;
    if (!e || e->type != TYPE_STR || e->size > size) {
        return false;
    }
    memcpy(out, e->data, e->size);
    return true;
}

bool solis_store_set_str(const char *ns, const char *key, const char *value)
{
    return value && set_bytes(ns, key, TYPE_STR, value, strlen(value) + 1);
}

bool solis_store_get_blob(const char *ns, const char *key, void *out,
                          size_t *size)
{
    entry_t *e = valid(ns, key) ? find(ns, key) : NULL;
    if (!e || e->type != TYPE_BLOB || !size || e->size > *size) {
        return false;
    }
    memcpy(out, e->data, e->size);
    *size = e->size;
    return true;
}

bool solis_store_set_blob(const char *ns, const char *key, const void *value,
                          size_t size)
{
    return set_bytes(ns, key, TYPE_BLOB, value, size);
}

static void drop(entry_t *e)
{
    free(e->data);
    *e = entries[--count];
}

bool solis_store_erase(const char *ns, const char *key)
{
    if (!valid(ns, key)) {
        return false;
    }
    entry_t *e = find(ns, key);
    if (e) {
        drop(e);
        save();
    }
    return true;
}

static bool listed(const char *key, const char *const *names, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (strcmp(names[i], key) == 0) {
            return true;
        }
    }
    return false;
}

bool solis_store_erase_ns(const char *ns, const char *const *keep, size_t n)
{
    if (!valid(ns, "k")) {
        return false;
    }
    for (size_t i = count; i-- > 0;) { /* backwards: the last one fills a gap */
        if (strcmp(entries[i].ns, ns) == 0 &&
            !listed(entries[i].key, keep, n)) {
            drop(&entries[i]);
        }
    }
    save();
    return true;
}

bool solis_store_erase_all(void)
{
    clear();
    save();
    return true;
}
