#include "direct.h"
#include "preempt.h"
#include "console.h"
#include "font.h"
#include "platform.h"

// Fit the 5x7 font into an 8x12 glyph with room for spacing and the cursor.
enum { WIDTH = 10, HEIGHT = 16, INK = 0xeeeeee };
static volatile uint32_t *pixels;
static uint64_t stride;
static unsigned columns, rows, column, row;

static void cursor(uint32_t color)
{
    uint64_t start = (row * HEIGHT + HEIGHT - 2) * stride + column * WIDTH;
    for (unsigned x = 0; x < WIDTH - 2; ++x)
        pixels[start + x] = color;
}

void console_init(const struct framebuffer *fb)
{
    pixels = 0;
    if ((fb->pixel_format != PIXEL_RGBX && fb->pixel_format != PIXEL_BGRX) ||
        !fb->base_address || fb->width < WIDTH || fb->height < HEIGHT ||
        fb->pixels_per_scanline < fb->width ||
        (uint64_t)fb->pixels_per_scanline * fb->height > fb->size / 4)
        return;

    pixels = phys_to_virt(fb->base_address);
    stride = fb->pixels_per_scanline;
    columns = fb->width / WIDTH;
    rows = fb->height / HEIGHT;
    row = column = 0;
    for (unsigned y = 0; y < fb->height; ++y)
        for (unsigned x = 0; x < fb->width; ++x)
            pixels[y * stride + x] = 0;
    cursor(INK);
}

static void newline(void)
{
    column = 0;
    if (row + 1 < rows) {
        ++row;
        return;
    }

    // Copy upward, leaving firmware scanline padding untouched.
    for (unsigned y = 0; y < rows * HEIGHT; ++y) {
        volatile uint32_t *line = pixels + y * stride;
        for (unsigned x = 0; x < columns * WIDTH; ++x)
            line[x] = y < row * HEIGHT ? line[HEIGHT * stride + x] : 0;
    }
}

static void draw(char ch)
{
    static const uint8_t source_x[] = {0, 0, 1, 2, 2, 3, 4, 4};
    static const uint8_t source_y[] = {0, 0, 1, 2, 2, 3, 3, 4, 4, 5, 6, 6};
    const uint8_t *glyph = font[ch - ' '];
    for (unsigned y = 0; y < sizeof(source_y); ++y) {
        uint64_t start = (row * HEIGHT + y) * stride + column * WIDTH;
        for (unsigned x = 0; x < sizeof(source_x); ++x)
            pixels[start + x] = glyph[source_x[x]] & (1u << source_y[y]) ? INK : 0;
    }
}

void console_write(const char *text)
{
    PREEMPT_GUARD();
    serial_write(text);
    if (!pixels)
        return;

    cursor(0);
    while (*text) {
        char ch = *text++;
        if (ch == '\r') {
            column = 0;
        } else if (ch == '\n') {
            newline();
        } else if (ch == '\b') {
            if (column)
                --column;
            else if (row) {
                --row;
                column = columns - 1;
            }
        } else if (ch >= ' ' && ch <= '~') {
            draw(ch);
            if (++column == columns)
                newline();
        }
    }
    cursor(INK);
}
