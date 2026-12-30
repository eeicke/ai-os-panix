#pragma once
#include <stdbool.h>

bool keyboard_init(void);
// Nonblocking, single consumer. Returns zero if no character is queued.
char keyboard_read(void);
