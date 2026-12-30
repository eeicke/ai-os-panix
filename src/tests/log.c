#include <assert.h>
#include <string.h>
#include "log.h"
#include "platform.h"

static char output[256];

void serial_write(const char *text)
{
    assert(strlen(output) + strlen(text) < sizeof(output));
    strcat(output, text);
}

int main(void)
{
    log_debug("hidden");
    log_info("ready");
    log_set_level(LOG_DEBUG);
    log_debug("details");
    log_set_level(LOG_WARN);
    log_info("hidden");
    log_warn("low memory");
    log_set_level(LOG_ERROR);
    log_warn("hidden");
    log_error("fault");
    log_hex(LOG_ERROR, "RIP", 0xffff800000000abc);
    log_set_level(LOG_PANIC);
    log_error("hidden");
    log_write(LOG_PANIC, "halt");
    assert(strcmp(output, "[INFO] ready\r\n"
                          "[DEBUG] details\r\n"
                          "[WARN] low memory\r\n"
                          "[ERROR] fault\r\n"
                          "[ERROR] RIP 0xffff800000000abc\r\n"
                          "[PANIC] halt\r\n") == 0);
}
