#include "preempt.h"
#include "console.h"
#include "log.h"

static enum log_level minimum_level = LOG_INFO;

void log_set_level(enum log_level minimum)
{
    PREEMPT_GUARD();
    if ((unsigned)minimum <= LOG_PANIC)
        minimum_level = minimum;
}

static void write_line(enum log_level level, const char *message, const char *suffix)
{
    PREEMPT_GUARD();
    static const char *const prefixes[] = {
        [LOG_DEBUG] = "[DEBUG] ",
        [LOG_INFO]  = "[INFO] ",
        [LOG_WARN]  = "[WARN] ",
        [LOG_ERROR] = "[ERROR] ",
        [LOG_PANIC] = "[PANIC] ",
    };
    if ((unsigned)level > LOG_PANIC || level < minimum_level)
        return;

    console_write(prefixes[level]);
    console_write(message);
    console_write(suffix);
    console_write("\r\n");
}

void log_write(enum log_level level, const char *message)
{
    write_line(level, message, "");
}

void log_hex(enum log_level level, const char *label, uint64_t value)
{
    char suffix[] = " 0x0000000000000000";
    for (int i = sizeof(suffix) - 2; i >= 3; --i) {
        suffix[i] = "0123456789abcdef"[value & 15];
        value >>= 4;
    }
    write_line(level, label, suffix);
}
