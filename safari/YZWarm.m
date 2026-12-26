/* the code of the engine is 50 mb, and ios lets go of all of it when the app ends. the next start takes each page from the flash again when it is
   needed first and checks its signature, 0.4 s of the first page on an iphone 5. the pages that were in use when the app was left are read ahead on a
   thread of low priority, while the interface of the app comes up */
#include "YZWarm.h"
#include <dlfcn.h>
#include <fcntl.h>
#include <mach-o/loader.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

enum { PAGE = 4096, MAGIC = 0x31575a59 };
typedef struct {
    uint32_t magic, pages;
    int64_t size, changed;
} head;
/* a list serves this many starts, then the pages are looked up again */
enum { STARTS = 20 };
static char place[1024];
/* what was read ahead looks like what was needed, so only an app that started without it can tell */
static int ahead;

/* the text of the library this is a part of, and what tells this build from another */
static const char *text(head *mark) {
    Dl_info info;
    struct stat file;
    if (!dladdr((const void *)&text, &info) || stat(info.dli_fname, &file))
        return NULL;
    const struct mach_header *header = info.dli_fbase;
    if (header->magic != MH_MAGIC)
        return NULL;
    const struct load_command *command = (const void *)(header + 1);
    for (uint32_t i = 0; i < header->ncmds; ++i, command = (const void *)((const char *)command + command->cmdsize)) {
        const struct segment_command *segment = (const void *)command;
        if (command->cmd != LC_SEGMENT || strcmp(segment->segname, "__TEXT"))
            continue;
        mark->magic = MAGIC;
        mark->pages = segment->filesize / PAGE;
        mark->size = file.st_size;
        mark->changed = file.st_mtime;
        return info.dli_fbase;
    }
    return NULL;
}

void yz_warm_save(void) {
    head mark;
    const char *base = *place && !ahead ? text(&mark) : NULL;
    char *seen = base ? malloc(mark.pages) : NULL;
    uint8_t *bits = seen ? calloc(mark.pages / 8 + 1, 1) : NULL;
    if (bits && !mincore((void *)base, (size_t)mark.pages * PAGE, seen)) {
        unsigned count = 0, there = 0;
        for (uint32_t i = 0; i < mark.pages; ++i) {
            /* the system reads the neighbours of a page along with it, they are there but nobody asked for them */
            there += seen[i] & MINCORE_INCORE;
            if (seen[i] & MINCORE_REFERENCED) {
                bits[i / 8] |= 1 << i % 8;
                ++count;
            }
        }
        if (getenv("YOZORA_POOL_TRACE"))
            fprintf(stderr, "warm: %u of %u pages used, %u there\n", count, mark.pages, there);
        char draft[sizeof place + 4];
        snprintf(draft, sizeof draft, "%s.n", place);
        FILE *file = count > mark.pages / 50 ? fopen(draft, "w") : NULL;
        if (file) {
            int good = fwrite(&mark, sizeof mark, 1, file) == 1 && fputc(0, file) == 0 && fwrite(bits, mark.pages / 8 + 1, 1, file) == 1;
            if (fclose(file) || !good || rename(draft, place))
                unlink(draft);
        }
    }
    free(bits);
    free(seen);
}

static void *read_ahead(void *unused) {
    (void)unused;
    head mark, saved;
    const char *base = text(&mark);
    FILE *file = base ? fopen(place, "r+") : NULL;
    int starts;
    uint8_t *bits = file ? calloc(mark.pages / 8 + 1, 1) : NULL;
    if (bits && fread(&saved, sizeof saved, 1, file) == 1 && !memcmp(&saved, &mark, sizeof mark) && (starts = fgetc(file)) >= 0 && starts < STARTS
        && fread(bits, mark.pages / 8 + 1, 1, file) == 1) {
        ahead = 1;
        fseek(file, sizeof mark, SEEK_SET);
        fputc(starts + 1, file);
        fflush(file);
        for (uint32_t i = 0; i < mark.pages;) {
            uint32_t end = i;
            while (end < mark.pages && end - i < 64 && bits[end / 8] >> end % 8 & 1)
                ++end;
            if (end == i) {
                ++i;
                continue;
            }
            madvise((void *)(base + (size_t)i * PAGE), (size_t)(end - i) * PAGE, MADV_WILLNEED);
            for (; i < end; ++i)
                (void)*(const volatile char *)(base + (size_t)i * PAGE);
        }
    }
    free(bits);
    if (file)
        fclose(file);
    return NULL;
}

void yz_warm_start(const char *path) {
    if (snprintf(place, sizeof place, "%s", path) >= (int)sizeof place) {
        *place = 0;
        return;
    }
    pthread_attr_t attributes;
    struct sched_param parameter = { .sched_priority = 20 };
    pthread_t thread;
    pthread_attr_init(&attributes);
    pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    pthread_attr_setinheritsched(&attributes, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedparam(&attributes, &parameter);
    pthread_create(&thread, &attributes, read_ahead, NULL);
    pthread_attr_destroy(&attributes);
}
