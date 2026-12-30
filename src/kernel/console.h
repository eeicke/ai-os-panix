#pragma once
#include "bootinfo.h"

// Output always goes to serial. A usable framebuffer adds a second display.
void console_init(const struct framebuffer *fb);
void console_write(const char *text);
