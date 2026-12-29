#ifndef WEBSIX_LOG_H
#define WEBSIX_LOG_H

#include <stdarg.h>
#include <stddef.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the core log: a line goes to stderr, which the app captures for the log screen and keeps in a file. one
   event is one line "HH:MM:SS.mmm L category: message", L is D, I, W or E, the category names a part of the
   browser (mse, media, caps, notify), no line break so a line filters alone. a message past
   WEBSIX_LOG_LINE_MAX is cut with "..." */

typedef enum {
    WEBSIX_LOG_DEBUG = 0,
    WEBSIX_LOG_INFO,
    WEBSIX_LOG_WARN,
    WEBSIX_LOG_ERROR
} websix_log_level;

#define WEBSIX_LOG_LINE_MAX 1024
#define WEBSIX_LOG_CATEGORY_MAX 16
/* the length of the part of a line before the category: the time, the level and the spaces */
#define WEBSIX_LOG_PREFIX 15

/* lines under the minimum are not written. INFO until the app asks for more */
void websix_log_set_minimum(int level);
websix_log_level websix_log_minimum(void);

void websix_log(websix_log_level level, const char *category, const char *format, ...) __attribute__((format(printf, 3, 4)));
void websix_vlog(websix_log_level level, const char *category, const char *format, va_list arguments) __attribute__((format(printf, 3, 0)));

/* the line for a moment and a message, with its new line, into out of capacity bytes (WEBSIX_LOG_LINE_MAX + 1
   are enough). returns the length, 0 when capacity is 0 */
size_t websix_log_format(char *out, size_t capacity, time_t seconds, int milliseconds, websix_log_level level, const char *category, const char *format,
                         va_list arguments) __attribute__((format(printf, 7, 0)));

/* reads the head of a line of this format: 1 with level, category (at most WEBSIX_LOG_CATEGORY_MAX
   characters) and message offset, 0 for another kind of line (NSLog, a page console) */
int websix_log_parse(const char *line, size_t length, websix_log_level *level, char *category, size_t category_capacity, size_t *message_offset);

#ifdef __cplusplus
}
#endif
#endif
