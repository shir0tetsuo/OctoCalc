/*
 * Simple 320 x 320 RGB565 framebuffer for OctoCalc.
 *
 * This module owns a single, off-screen frame.  It is deliberately independent
 * of the LCD/SPI code: applications draw into the buffer, and a separate LCD
 * flush routine copies a full frame or dirty region to the ILI9488.  Keeping
 * composition and transport separate makes clipping, scrolling, sprites, and
 * text rendering easier to reason about.
 *
 * Storage:
 *   320 * 320 * sizeof(uint16_t) = 204800 bytes.
 *
 * RGB565 layout:
 *   red:   bits 15..11 (5 bits)
 *   green: bits 10..5  (6 bits)
 *   blue:  bits 4..0   (5 bits)
 *
 * The buffer is one static .bss allocation.  This is only appropriate for a
 * target/build that has enough SRAM (or has been configured to place this
 * allocation in suitable PSRAM).  A future PSRAM-backed implementation should
 * keep this API and change only the storage/flush internals.
 */

#include "buffer.h"

#include <stdlib.h>

/*
 * A 320 x 320 RGB565 frame.  Static storage avoids an allocation failure at
 * runtime and makes ownership of the buffer explicit.
 */
static framebuffer_color_t framebuffer_storage[LCD_WIDTH * LCD_HEIGHT];

/* Convert absolute 320 x 320 coordinates to a linear framebuffer index. */
static inline size_t framebuffer_index(int32_t x, int32_t y)
{
    return (size_t) y * (size_t) LCD_WIDTH + (size_t) x;
}

/* Check an individual point before reading or writing the backing array. */
static inline bool framebuffer_contains(int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 &&
           x < (int32_t) LCD_WIDTH &&
           y < (int32_t) LCD_HEIGHT;
}

/*
 * Normalize a rectangle to its in-bounds portion.  The in-place normalized
 * coordinates make all following drawing loops simple and prevent negative or
 * oversized indexes.
 */
static bool framebuffer_clip_rect(int32_t *x1, int32_t *y1,
                                  int32_t *x2, int32_t *y2)
{
    int32_t tmp;

    /* Swap reversed coordinates independently on each axis. */
    if (*x2 < *x1) {
        tmp = *x1;
        *x1 = *x2;
        *x2 = tmp;
    }
    if (*y2 < *y1) {
        tmp = *y1;
        *y1 = *y2;
        *y2 = tmp;
    }

    /* Reject rectangles that do not intersect the 320 x 320 buffer. */
    if (*x1 >= (int32_t) LCD_WIDTH || *x2 < 0 ||
        *y1 >= (int32_t) LCD_HEIGHT || *y2 < 0) {
        return false;
    }

    /* Clip each edge to the backing array. */
    if (*x1 < 0) *x1 = 0;
    if (*y1 < 0) *y1 = 0;
    if (*x2 >= (int32_t) LCD_WIDTH) *x2 = (int32_t) LCD_WIDTH - 1;
    if (*y2 >= (int32_t) LCD_HEIGHT) *y2 = (int32_t) LCD_HEIGHT - 1;
    return true;
}

void framebuffer_init(void)
{
    /*
     * One fill handles all backing storage.  Applications may call init
     * repeatedly; doing so deliberately resets the entire frame.
     */
    framebuffer_clear(0);
}

void framebuffer_clear(framebuffer_color_t color)
{
    for (size_t i = 0; i < framebuffer_pixel_count(); ++i) {
        framebuffer_storage[i] = color;
    }
}

framebuffer_color_t framebuffer_rgb(uint8_t red, uint8_t green, uint8_t blue)
{
    /*
     * Downsample RGB888 to RGB565.  RGB888 red and blue use the upper five
     * bits; green uses the upper six bits.
     */
    return (framebuffer_color_t) (
        ((uint16_t) (red & 0xf8) << 8) |
        ((uint16_t) (green & 0xfc) << 3) |
        ((uint16_t) blue >> 3)
    );
}

framebuffer_color_t framebuffer_get_pixel(int32_t x, int32_t y)
{
    /*
     * Reads outside the buffer have no meaningful pixel.  Black is returned
     * as a deterministic sentinel rather than allowing an out-of-bounds read.
     */
    if (!framebuffer_contains(x, y)) {
        return 0;
    }
    return framebuffer_storage[framebuffer_index(x, y)];
}

void framebuffer_set_pixel(int32_t x, int32_t y, framebuffer_color_t color)
{
    if (!framebuffer_contains(x, y)) {
        return;
    }
    framebuffer_storage[framebuffer_index(x, y)] = color;
}

void framebuffer_fill_rect(int32_t x1, int32_t y1, int32_t x2, int32_t y2,
                           framebuffer_color_t color)
{
    if (!framebuffer_clip_rect(&x1, &y1, &x2, &y2)) {
        return;
    }

    /*
     * Increment the linear index once per row.  This is faster and less error-
     * prone than multiplying x and y for every pixel.
     */
    for (int32_t y = y1; y <= y2; ++y) {
        size_t index = framebuffer_index(x1, y);
        for (int32_t x = x1; x <= x2; ++x) {
            framebuffer_storage[index++] = color;
        }
    }
}

void framebuffer_draw_line(int32_t x1, int32_t y1, int32_t x2, int32_t y2,
                           framebuffer_color_t color)
{
    /*
     * Bresenham's algorithm uses only integer additions/subtractions.  Normal
     * LCD-sized coordinates and modest nearby coordinates remain below the
     * 32-bit range used for the accumulator.
     */
    int32_t dx = abs(x2 - x1);
    int32_t sx = x1 < x2 ? 1 : -1;
    int32_t dy = -abs(y2 - y1);
    int32_t sy = y1 < y2 ? 1 : -1;
    int32_t error = dx + dy;

    for (;;) {
        framebuffer_set_pixel(x1, y1, color);
        if (x1 == x2 && y1 == y2) {
            break;
        }

        int32_t twice_error = 2 * error;
        if (twice_error >= dy) {
            error += dy;
            x1 += sx;
        }
        if (twice_error <= dx) {
            error += dx;
            y1 += sy;
        }
    }
}

void framebuffer_draw_bitmap(int32_t x, int32_t y,
                             const framebuffer_bitmap_t *bitmap,
                             framebuffer_color_t foreground,
                             framebuffer_color_t background,
                             bool transparent)
{
    if (bitmap == NULL || bitmap->pixels == NULL) {
        return;
    }

    /*
     * A source row is padded to whole bytes.  The source index for
     * (source_x, source_y) is:
     *
     *   source_y * bytes_per_row + source_x / 8
     *
     * Bit 7 is pixel 0 in a source row (MSB-first).
     */
    const size_t bytes_per_row = ((size_t) bitmap->width + 7u) / 8u;

    for (uint32_t source_y = 0; source_y < bitmap->height; ++source_y) {
        int32_t destination_y = y + (int32_t) source_y;
        if (destination_y < 0 || destination_y >= (int32_t) LCD_HEIGHT) {
            continue;
        }

        for (uint32_t source_x = 0; source_x < bitmap->width; ++source_x) {
            int32_t destination_x = x + (int32_t) source_x;
            if (destination_x < 0 || destination_x >= (int32_t) LCD_WIDTH) {
                continue;
            }

            size_t source_index =
                (size_t) source_y * bytes_per_row + source_x / 8u;
            uint8_t source_byte = bitmap->pixels[source_index];
            uint8_t bit_index = (uint8_t) (7u - (source_x % 8u));
            bool set = ((source_byte >> bit_index) & 1u) != 0;

            if (set) {
                framebuffer_set_pixel(destination_x, destination_y, foreground);
            } else if (!transparent) {
                framebuffer_set_pixel(destination_x, destination_y, background);
            }
        }
    }
}

framebuffer_color_t *framebuffer_data(void)
{
    return framebuffer_storage;
}

size_t framebuffer_pixel_count(void)
{
    return (size_t) LCD_WIDTH * (size_t) LCD_HEIGHT;
}