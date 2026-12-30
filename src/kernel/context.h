#pragma once

// The architecture stores its switch frame on the thread's own stack.
void *context_create(void *stack_top, void (*start)(void));
void context_switch(void **save, void *resume);
