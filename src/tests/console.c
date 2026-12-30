#include <assert.h>
#include "console.h"
#include "platform.h"

void serial_write(const char *text)
{
    (void)text;
}

int main(void)
{
    // Two rows of two characters with one padding pixel per scanline.
    uint32_t screen[32][21] = {0};
    struct framebuffer fb = {
        .base_address = (uintptr_t)screen, .size = sizeof(screen),
        .width = 20, .height = 32, .pixels_per_scanline = 21,
        .pixel_format = PIXEL_BGRX,
    };
    for (unsigned y = 0; y < 32; ++y)
        screen[y][20] = 123;

    console_init(&fb);
    console_write("AB");
    assert(screen[0][10] && screen[30][0]);
    console_write("\b \b");
    assert(!screen[0][10] && screen[14][10]);
    console_write("\r\nB\r\n");
    assert(screen[0][0] && !screen[16][0] && screen[30][0]);
    for (unsigned y = 0; y < 32; ++y)
        assert(screen[y][20] == 123);

    fb.pixel_format = PIXEL_NONE;
    console_init(&fb);
    console_write("B");
    assert(!screen[16][0] && screen[30][0]);
}
