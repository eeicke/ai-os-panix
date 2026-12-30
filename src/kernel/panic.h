#pragma once

#define PANIC_STRINGIFY_INNER(x) #x
#define PANIC_STRINGIFY(x) PANIC_STRINGIFY_INNER(x)
#define panic(message) \
    panic_at((message), __FILE__ ":" PANIC_STRINGIFY(__LINE__), __func__)
#define KASSERT(condition) do { \
    if (!(condition)) \
        panic("Assertion failed: " #condition); \
} while (0)

_Noreturn void panic_at(const char *message, const char *location, const char *function);
// Exception handlers supply the faulting instruction and registers instead.
_Noreturn void panic_halt(void);
