// Minimal logging with level filtering and timestamps.
#include "log.h"

#include <time.h>
#include <string.h>
#include <pthread.h>

static log_level_t current_level = LOG_INFO;
static FILE *out = NULL;
static pthread_mutex_t log_lock = PTHREAD_MUTEX_INITIALIZER;

static const char *level_str(log_level_t lvl) {
    switch (lvl) {
    case LOG_DEBUG: return "DEBUG";
    case LOG_INFO: return "INFO";
    case LOG_WARN: return "WARN";
    case LOG_ERROR: return "ERROR";
    default: return "?";
    }
}

void log_set_level(log_level_t lvl) { current_level = lvl; }

void log_set_file(FILE *f) { out = f; }

void log_msg(log_level_t lvl, const char *fmt, ...) {
    if (lvl < current_level) return;
    if (!out) out = stderr;
    pthread_mutex_lock(&log_lock);
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm;
    localtime_r(&ts.tv_sec, &tm);
    char buf[32];
    strftime(buf, sizeof(buf), "%H:%M:%S", &tm);
    fprintf(out, "[%s.%03ld] %s: ", buf, ts.tv_nsec / 1000000, level_str(lvl));
    va_list ap;
    va_start(ap, fmt);
    vfprintf(out, fmt, ap);
    va_end(ap);
    fputc('\n', out);
    fflush(out);
    pthread_mutex_unlock(&log_lock);
}

