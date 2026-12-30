#pragma once
#include <stdint.h>

enum log_level {
    LOG_DEBUG,
    LOG_INFO,
    LOG_WARN,
    LOG_ERROR,
    LOG_PANIC,
};

// Defaults to LOG_INFO. Messages below the minimum are suppressed.
void log_set_level(enum log_level minimum);

// Write one serial line with a level prefix and automatic CRLF.
void log_write(enum log_level level, const char *message);
void log_hex(enum log_level level, const char *label, uint64_t value);

#define log_debug(message) log_write(LOG_DEBUG, (message))
#define log_info(message)  log_write(LOG_INFO, (message))
#define log_warn(message)  log_write(LOG_WARN, (message))
#define log_error(message) log_write(LOG_ERROR, (message))
