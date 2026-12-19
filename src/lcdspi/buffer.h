#ifndef OCTOCALC_BUFFER_H
#define OCTOCALC_BUFFER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "lcdspi.h"

/*
 * The framebuffer stores RGB565 pixels in native 16-bit values.  A pixel in
 * RGB565 format has 5 red bits, 6 green bits, and 5 blue bits:
 *
 *   bit 15  12 11       5 4      0
 *   [ rrr rr ][ gggggg ][ bbbbb ]
 *
 * RGB888 values passed to the helpers are converted on entry rather than
 * storing 24-bit pixels.  The in-memory format is intentionally the smallest
 * practical format for a 320 x 320 display: 320 * 320 * 2 = 204800 bytes.
 */
typedef uint16_t framebuffer_color_t;

/*
 * A 1-bit bitmap uses one bit per pixel.  Bits are row-major and the first
 * (leftmost) pixel is the most-significant bit of each byte.  Rows are padded
 * to a whole-byte boundary.  For example, an 8-pixel-wide row occupies one
 * byte, while a 9-pixel-wide row occupies two bytes.
 */
typedef struct {
    uint16_t width;
    uint16_t height;
    const uint8_t *pixels;
} framebuffer_bitmap_t;

/*
 * Initialize the framebuffer module.  This clears every pixel and is therefore
 * required before the buffer is used.  Initialization is deliberately
 * separate from drawing so applications can choose when to pay for the 205 KB
 * clear operation (about 320 * 320 writes).
 */
void framebuffer_init(void);

/*
 * Clear the entire framebuffer to an RGB565 color.
 */
void framebuffer_clear(framebuffer_color_t color);

/* Convert an 8-bit RGB888 color to RGB565. */
framebuffer_color_t framebuffer_rgb(uint8_t red, uint8_t green, uint8_t blue);

/* Read/write one pixel.  Out-of-bounds writes are ignored. */
framebuffer_color_t framebuffer_get_pixel(int32_t x, int32_t y);
void framebuffer_set_pixel(int32_t x, int32_t y, framebuffer_color_t color);

/*
 * Fill a rectangle.  Reversed or off-screen rectangles are clipped safely.
 * An off-screen rectangle is a no-op.
 */
void framebuffer_fill_rect(int32_t x1, int32_t y1, int32_t x2, int32_t y2,
                           framebuffer_color_t color);

/*
 * Draw a line using Bresenham's integer-only line algorithm.
 */
void framebuffer_draw_line(int32_t x1, int32_t y1, int32_t x2, int32_t y2,
                           framebuffer_color_t color);

/*
 * Draw a row-major, 1-bit bitmap.
 *
 * Set pixels use foreground; clear pixels use background.  If transparent is
 * true, clear pixels are left unchanged.  The source is clipped to the
 * framebuffer, and source bits are read using MSB-first, row-major indexing.
 */
void framebuffer_draw_bitmap(int32_t x, int32_t y,
                             const framebuffer_bitmap_t *bitmap,
                             framebuffer_color_t foreground,
                             framebuffer_color_t background,
                             bool transparent);

/* Return the backing buffer for a LCD flush implementation. */
framebuffer_color_t *framebuffer_data(void);

/* Return the number of framebuffer entries. */
size_t framebuffer_pixel_count(void);

#endif
