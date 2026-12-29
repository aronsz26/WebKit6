#define _POSIX_C_SOURCE 200809L
#include "websix_pagesave.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PATH_CAPACITY 1280

size_t websix_base64_encode(const unsigned char *data, size_t length, char *out, size_t capacity)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (!out || !capacity)
        return 0;
    out[0] = '\0';
    if (length && !data)
        return 0;
    size_t groups = (length + 2) / 3;
    if (groups > (SIZE_MAX - 1) / 4 || capacity < groups * 4 + 1)
        return 0;
    size_t written = 0;
    size_t i = 0;
    while (i + 3 <= length) {
        unsigned long value = ((unsigned long)data[i] << 16) | ((unsigned long)data[i + 1] << 8) | data[i + 2];
        out[written++] = digits[(value >> 18) & 63];
        out[written++] = digits[(value >> 12) & 63];
        out[written++] = digits[(value >> 6) & 63];
        out[written++] = digits[value & 63];
        i += 3;
    }
    if (length - i == 1) {
        unsigned long value = (unsigned long)data[i] << 16;
        out[written++] = digits[(value >> 18) & 63];
        out[written++] = digits[(value >> 12) & 63];
        out[written++] = '=';
        out[written++] = '=';
    } else if (length - i == 2) {
        unsigned long value = ((unsigned long)data[i] << 16) | ((unsigned long)data[i + 1] << 8);
        out[written++] = digits[(value >> 18) & 63];
        out[written++] = digits[(value >> 12) & 63];
        out[written++] = digits[(value >> 6) & 63];
        out[written++] = '=';
    }
    out[written] = '\0';
    return written;
}

static int valid_dir(const char *dir)
{
    return dir && dir[0] && strlen(dir) <= 700;
}

static int valid_id(const char *id)
{
    if (!id || strlen(id) != WEBSIX_PAGESAVE_ID_LENGTH)
        return 0;
    for (int i = 0; i < WEBSIX_PAGESAVE_ID_LENGTH; i++) {
        if (!((id[i] >= '0' && id[i] <= '9') || (id[i] >= 'a' && id[i] <= 'f')))
            return 0;
    }
    return 1;
}

static int build(char *out, size_t capacity, const char *dir, const char *id, const char *suffix)
{
    int written = snprintf(out, capacity, "%s/%s%s", dir, id, suffix);
    return written > 0 && (size_t)written < capacity;
}

static int ensure_dir(const char *dir)
{
    return (mkdir(dir, 0755) == 0 || errno == EEXIST) ? 0 : -1;
}

/* writes next to the target and renames, so a reader sees the old file or the new one */
static int write_file(const char *path, const char *data, size_t length)
{
    char temp[PATH_CAPACITY];
    if (snprintf(temp, sizeof temp, "%s.tmp", path) >= (int)sizeof temp)
        return -1;
    FILE *file = fopen(temp, "wb");
    if (!file)
        return -1;
    int ok = length == 0 || fwrite(data, 1, length, file) == length;
    ok = fflush(file) == 0 && ok;
    ok = fclose(file) == 0 && ok;
    if (!ok || rename(temp, path) != 0) {
        unlink(temp);
        return -1;
    }
    return 0;
}

static char *read_file(const char *path, uint64_t max, size_t *length)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return NULL;
    struct stat info;
    if (fstat(fileno(file), &info) != 0 || info.st_size < 0 || (uint64_t)info.st_size > max) {
        fclose(file);
        return NULL;
    }
    size_t size = (size_t)info.st_size;
    char *text = malloc(size + 1);
    if (!text) {
        fclose(file);
        return NULL;
    }
    size_t got = size ? fread(text, 1, size, file) : 0;
    fclose(file);
    if (got != size) {
        free(text);
        return NULL;
    }
    text[size] = '\0';
    if (length)
        *length = size;
    return text;
}

/* copies text into a field of capacity bytes: line breaks and tabs become spaces, a text that is too long is cut where a UTF-8 character begins */
static void field_copy(char *field, size_t capacity, const char *text)
{
    size_t length = strlen(text);
    if (length >= capacity) {
        length = capacity - 1;
        while (length && ((unsigned char)text[length] & 0xC0) == 0x80)
            length--;
    }
    for (size_t i = 0; i < length; i++) {
        char c = text[i];
        field[i] = (c == '\n' || c == '\r' || c == '\t') ? ' ' : c;
    }
    field[length] = '\0';
}

static uint64_t total_bytes(const char *dir)
{
    DIR *directory = opendir(dir);
    if (!directory)
        return 0;
    uint64_t total = 0;
    struct dirent *entry;
    while ((entry = readdir(directory)) != NULL) {
        size_t length = strlen(entry->d_name);
        if (length != WEBSIX_PAGESAVE_ID_LENGTH + 5 || strcmp(entry->d_name + WEBSIX_PAGESAVE_ID_LENGTH, ".html") != 0)
            continue;
        char path[PATH_CAPACITY];
        struct stat info;
        if (snprintf(path, sizeof path, "%s/%s", dir, entry->d_name) < (int)sizeof path && stat(path, &info) == 0 && info.st_size > 0)
            total += (uint64_t)info.st_size;
    }
    closedir(directory);
    return total;
}

static int count_pages(const char *dir)
{
    DIR *directory = opendir(dir);
    if (!directory)
        return 0;
    int count = 0;
    struct dirent *entry;
    while ((entry = readdir(directory)) != NULL) {
        size_t length = strlen(entry->d_name);
        if (length == WEBSIX_PAGESAVE_ID_LENGTH + 5 && strcmp(entry->d_name + WEBSIX_PAGESAVE_ID_LENGTH, ".html") == 0)
            count++;
    }
    closedir(directory);
    return count;
}

websix_pagesave_status websix_pagesave_save(const char *dir, const char *url, const char *title, int64_t saved_at, const char *html, size_t length,
                                            char *id, size_t capacity)
{
    static const char digits[] = "0123456789abcdef";
    if (id && capacity)
        id[0] = '\0';
    if (!valid_dir(dir) || !url || !url[0] || !title || !html || !length || !id || capacity < WEBSIX_PAGESAVE_ID_LENGTH + 1)
        return WEBSIX_PAGESAVE_BAD_ARGUMENT;
    if (length > WEBSIX_PAGESAVE_PAGE_BYTES_MAX)
        return WEBSIX_PAGESAVE_TOO_LARGE;
    if (ensure_dir(dir) != 0)
        return WEBSIX_PAGESAVE_SYSTEM;
    if (count_pages(dir) >= WEBSIX_PAGESAVE_PAGES_MAX || total_bytes(dir) + length > WEBSIX_PAGESAVE_TOTAL_BYTES_MAX)
        return WEBSIX_PAGESAVE_FULL;
    /* the id mixes the address and the time, and the length of the text, so two saves of one page in one second differ only when the page does */
    uint64_t hash = 1469598103934665603ULL;
    for (const unsigned char *c = (const unsigned char *)url; *c; c++) {
        hash ^= *c;
        hash *= 1099511628211ULL;
    }
    uint64_t mix = (uint64_t)saved_at ^ ((uint64_t)length << 40);
    for (int shift = 0; shift < 64; shift += 8) {
        hash ^= (mix >> shift) & 0xFF;
        hash *= 1099511628211ULL;
    }
    char made[WEBSIX_PAGESAVE_ID_LENGTH + 1];
    for (int i = 0; i < WEBSIX_PAGESAVE_ID_LENGTH; i++)
        made[i] = digits[(hash >> (60 - 4 * i)) & 0xF];
    made[WEBSIX_PAGESAVE_ID_LENGTH] = '\0';
    char page[PATH_CAPACITY], meta[PATH_CAPACITY];
    if (!build(page, sizeof page, dir, made, ".html") || !build(meta, sizeof meta, dir, made, ".meta"))
        return WEBSIX_PAGESAVE_BAD_ARGUMENT;
    char clean_url[WEBSIX_PAGESAVE_URL_MAX], clean_title[WEBSIX_PAGESAVE_TITLE_MAX];
    field_copy(clean_url, sizeof clean_url, url);
    field_copy(clean_title, sizeof clean_title, title);
    char text[WEBSIX_PAGESAVE_URL_MAX + WEBSIX_PAGESAVE_TITLE_MAX + 96];
    int written = snprintf(text, sizeof text, "%s\n%s\n%lld\n%llu\n", clean_url, clean_title, (long long)saved_at, (unsigned long long)length);
    if (written <= 0 || (size_t)written >= sizeof text)
        return WEBSIX_PAGESAVE_BAD_ARGUMENT;
    /* the text goes first: a meta without a page is skipped by the list, a page without a meta is not a page of the library */
    if (write_file(page, html, length) != 0)
        return WEBSIX_PAGESAVE_SYSTEM;
    if (write_file(meta, text, (size_t)written) != 0) {
        unlink(page);
        return WEBSIX_PAGESAVE_SYSTEM;
    }
    memcpy(id, made, sizeof made);
    return WEBSIX_PAGESAVE_OK;
}

static int newest_first(const void *a, const void *b)
{
    const websix_saved_page *x = a, *y = b;
    if (x->saved_at != y->saved_at)
        return x->saved_at < y->saved_at ? 1 : -1;
    return strcmp(x->id, y->id);
}

/* the four lines of a meta file */
static int parse_meta(char *text, websix_saved_page *page)
{
    char *lines[4];
    char *cursor = text;
    for (int i = 0; i < 4; i++) {
        lines[i] = cursor;
        char *end = strchr(cursor, '\n');
        if (!end)
            return 0;
        *end = '\0';
        cursor = end + 1;
    }
    if (!lines[0][0])
        return 0;
    field_copy(page->url, sizeof page->url, lines[0]);
    field_copy(page->title, sizeof page->title, lines[1]);
    char *stop = NULL;
    errno = 0;
    long long when = strtoll(lines[2], &stop, 10);
    if (errno || stop == lines[2] || *stop)
        return 0;
    unsigned long long size = strtoull(lines[3], &stop, 10);
    if (stop == lines[3] || *stop)
        return 0;
    page->saved_at = when;
    page->bytes = size;
    return 1;
}

int websix_pagesave_list(const char *dir, websix_saved_page *items, int max)
{
    if (!valid_dir(dir) || !items || max < 0)
        return -1;
    DIR *directory = opendir(dir);
    if (!directory)
        return errno == ENOENT ? 0 : -1;
    int count = 0;
    struct dirent *entry;
    while (count < max && (entry = readdir(directory)) != NULL) {
        size_t length = strlen(entry->d_name);
        if (length != WEBSIX_PAGESAVE_ID_LENGTH + 5 || strcmp(entry->d_name + WEBSIX_PAGESAVE_ID_LENGTH, ".meta") != 0)
            continue;
        char id[WEBSIX_PAGESAVE_ID_LENGTH + 1];
        memcpy(id, entry->d_name, WEBSIX_PAGESAVE_ID_LENGTH);
        id[WEBSIX_PAGESAVE_ID_LENGTH] = '\0';
        if (!valid_id(id))
            continue;
        char path[PATH_CAPACITY], page_path[PATH_CAPACITY];
        if (!build(path, sizeof path, dir, id, ".meta") || !build(page_path, sizeof page_path, dir, id, ".html") || access(page_path, F_OK) != 0)
            continue;
        char *text = read_file(path, 4096, NULL);
        if (!text)
            continue;
        websix_saved_page *page = &items[count];
        memset(page, 0, sizeof *page);
        if (parse_meta(text, page)) {
            memcpy(page->id, id, sizeof id);
            count++;
        }
        free(text);
    }
    closedir(directory);
    qsort(items, (size_t)count, sizeof *items, newest_first);
    return count;
}

char *websix_pagesave_read(const char *dir, const char *id, size_t *length)
{
    if (length)
        *length = 0;
    if (!valid_dir(dir) || !valid_id(id))
        return NULL;
    char path[PATH_CAPACITY];
    if (!build(path, sizeof path, dir, id, ".html"))
        return NULL;
    return read_file(path, WEBSIX_PAGESAVE_PAGE_BYTES_MAX, length);
}

websix_pagesave_status websix_pagesave_remove(const char *dir, const char *id)
{
    if (!valid_dir(dir) || !valid_id(id))
        return WEBSIX_PAGESAVE_BAD_ARGUMENT;
    char page[PATH_CAPACITY], meta[PATH_CAPACITY];
    if (!build(page, sizeof page, dir, id, ".html") || !build(meta, sizeof meta, dir, id, ".meta"))
        return WEBSIX_PAGESAVE_BAD_ARGUMENT;
    /* the meta goes first: a page whose meta is gone is not listed, whatever happens next */
    int meta_result = unlink(meta);
    int meta_error = errno;
    if (unlink(page) != 0) {
        if (errno == ENOENT)
            return meta_result == 0 ? WEBSIX_PAGESAVE_OK : WEBSIX_PAGESAVE_MISSING;
        return WEBSIX_PAGESAVE_SYSTEM;
    }
    if (meta_result != 0 && meta_error != ENOENT)
        return WEBSIX_PAGESAVE_SYSTEM;
    return WEBSIX_PAGESAVE_OK;
}
