# AGENTS.md

## PicoCalc I2C keyboard-controller client

This repository contains a Pico SDK client for the ClockworkPi PicoCalc STM32 keyboard controller. The controller firmware is in the upstream
[PicoCalc `picocalc_keyboard` directory](https://github.com/clockworkpi/PicoCalc/tree/master/Code/picocalc_keyboard).

The local driver is [src/i2ckbd/i2ckbd.c](src/i2ckbd/i2ckbd.c), with declarations and configuration in [src/i2ckbd/i2ckbd.h](src/i2ckbd/i2ckbd.h).

## Hardware/configuration

- Controller I2C address: `0x1F`
- Pico I2C bus: `i2c1`
- SDA: GPIO 6
- SCL: GPIO 7
- Clock: 10 kHz (`I2C_KBD_SPEED`)
- GPIO pull-ups are enabled by `init_i2c_kbd()`.

When changing these values, update `i2ckbd.h` and verify the Pico board's I2C pin mapping and controller firmware. The 10 kHz setting may be intentional for a dual-I2C/pico hardware arrangement; do not silently raise it without hardware/protocol verification.

## Controller register protocol

The upstream controller is an I2C slave. Register selection and write/read operations use the following convention:

- Bit 7 set in the first byte is the controller's write mask.
- The other seven bits select a register.
- `rcv_data[0] & ~WRITE_MASK` gives the register number.
- Controller register `0x09` is FIFO.
- Controller register `0x0A` is keyboard backlight.
- Controller register `0x0B` is battery.

The upstream firmware's `receiveEvent()` callback also buffers a two-byte response for `requestEvent()`. For register reads/writes from the Pico, a typical transaction is therefore:

1. Write the register byte, and for writes add `0x80`.
2. For a write, optionally send a value byte.
3. Read/request up to two bytes from the controller.

Do not add `0x80` to register read requests. This bit is protocol write metadata, not part of the register number.

Useful read/write constants should be named rather than repeated as magic values. Preserve protocol behavior if refactoring.

## Keyboard FIFO (`0x09`)

The FIFO register returns keyboard events as two bytes:

```text
reply[0] = key state
reply[1] = key code
```

Upstream key states include idle, pressed, hold, and released. [i2ckbd.c](src/i2ckbd/i2ckbd.c) currently:

- Writes `0x09`.
- Reads two bytes.
- Stores both bytes in a `uint16_t`.
- Assumes little-endian layout so `buff & 0xff` is state and `buff >> 8` is key.
- Returns only pressed-state events (`state == 1`) and `-1` otherwise.
- Has special handling for `0x7e02` and `0x7e03`, described as Ctrl/ modifier handling.
- Converts lowercase letters to ASCII control characters if its local Ctrl state is active.

Prefer explicit `uint8_t reply[2]` handling when modifying this code. It makes the upstream `[state, key]` protocol clear and avoids relying on `uint16_t` storage and target byte order.

Preserve or document key-state behavior explicitly if adding releases, hold/repeat, and modifier support. The controller also has a richer keyboard/modifier protocol than the local Ctrl-only interpretation.

## Battery (`0x0B`)

The controller's battery response is `[0x0B, battery_status]` in the protocol/firmware version represented in the upstream code:

- Low seven bits are battery percentage.
- Bit 7 indicates charging.

For example:

- `0x32` = 50%, not charging
- `0xB2` = 50%, charging

The current [i2ckbd.c](src/i2ckbd/i2ckbd.c) `read_battery()` reads two bytes into a `uint16_t` and returns the packed value. It does not currently return just percentage or expose charging status. Callers must not assume that its return value is a plain 0–100 percentage.

When refactoring, prefer an explicit response buffer and an API that documents or separates:

- battery percentage: `status & 0x7f`
- charging: `(status & 0x80) != 0`

Also account for the controller's policy for disconnected batteries and invalid/negative percentage values. Verify against the controller firmware used by the target hardware.

## Keyboard backlight (`0x0A`)

Keyboard backlight writes use register `0x0A` plus the write-mask bit:

```text
write register byte = 0x80 | 0x0A
write value byte = backlight level
```

The local `set_kbd_backlight()` implementation:

- Uses a two-byte write `[0x8A, value]`.
- Sets bit 7 of the register byte with `bitSet`.
- Reads two bytes afterward.
- Does not use the backlight read value.

Upstream `receiveEvent()` writes the supplied value to `REG_ID_BK2`, then applies it using `kbd_backlight_update(0)`.

The controller's backlight implementation has code that constrains values and maps out-of-range values to zero. Confirm allowed levels and scaling for the controller firmware before changing `set_kbd_backlight()` or exposing it in application code.

## Local implementation cautions

- The I2C operations use fixed 16 ms sleeps and 500 ms Pico I2C timeouts. 16 ms should be treated as polling timing, not a controller timing guarantee.
- The code checks Pico I2C timeout/generic error constants but should continue to distinguish write and read failures clearly.
- The error text in `set_kbd_backlight()` is copied and misleading: it says `read_battery i2c write error` from backlight write/read paths.
- `i2ckbd.h` exposes Arduino-like `bitRead`, `bitClear`, and `bitSet` macros. `bitSet` is currently used to construct the protocol write mask.
- The local source includes `<pico/stdio.h>` and uses `printf`; link/configure its target with the Pico SDK target libraries and include paths required by the whole i2ckbd target.
- The local I2C library CMake file must be included from the top-level build before an executable links/uses it.

## Source-compatibility rules

Before changing protocol handling:

1. Identify the upstream controller firmware/register behavior for the target hardware.
2. Preserve the I2C address and register/write-mask convention.
3. Prefer explicit byte buffers and named register constants.
4. Test keyboard press/release/hold, battery percentage/charging, backlight write/read, and I2C error paths on hardware.
5. Do not infer protocol fields that upstream firmware or hardware documentation does not establish.

## PicoCalc LCD/terminal client

The local LCD and small terminal-display driver is [src/lcdspi/lcdspi.c](src/lcdspi/lcdspi.c), with hardware configuration and declarations in [src/lcdspi/lcdspi.h](src/lcdspi/lcdspi.h). It came from the upstream PicoCalc hello-world sample; that sample [main.c](https://raw.githubusercontent.com/clockworkpi/PicoCalc/master/Code/picocalc_helloworld/main.c) calls `lcd_init()`, `lcd_clear()`, `lcd_print_string()`, `lcd_putc()`, and `lcd_getc()`.

### Role

The source combines:

- Pico SDK SPI initialization.
- ILI9488 controller setup.
- Low-level drawing primitives.
- Font rendering.
- A small character-terminal/cursor implementation.
- Scrolling.
- LCD memory read/write support.
- Character input by delegating to `read_i2c_kbd()`.

It is an embedded graphics/terminal sample, not a complete general-purpose graphics stack.

### Hardware/configuration

- SPI: `spi1`
- SCK: GPIO 10
- MOSI/TX: GPIO 11
- MISO/RX: GPIO 12
- Chip select: GPIO 13
- D/C: GPIO 14
- Reset: GPIO 15
- ILI9488 mode enabled
- Logical resolution: 320 x 320
- Normal SPI clock: 25 MHz
- LCD read clock: reduced to 6 MHz

The D/C line distinguishes controller commands from display data. CS selects the controller, and reset initializes it. GPIO 12 is configured for SPI receive but ordinary write-only text output does not require LCD memory reads.

Many ILI9341-named constants and 565 comments in the source appear inherited from related display code. With `ILI9488` enabled, use the ILI9488-specific setup and RGB byte path as authoritative for this target, and verify rather than assuming that legacy names describe ILI9488 behavior.

### Initialization

`lcd_init()`:

1. Initializes LCD GPIO and `spi1`.
2. Resets and configures the ILI9488.
3. Initializes font dimensions and the screen character grid.
4. Sets the default foreground to green and background to black.

`lcd_spi_init()` initializes SPI and control pins. `pico_lcd_init()` sends ILI9488 gamma, power, interface-format, frame-rate, inversion, sleep-exit, display-on, and memory-access configuration commands.

The reset sequence drives reset high, low, high again, with the source's 10 ms, 10 ms, and 200 ms delays.

### SPI command/data helpers

- `spi_write_command()` sets D/C low and sends one command byte.
- `spi_write_data()` sets D/C high and sends one data byte.
- `spi_write_cd()` sends a command followed by a variable number of data bytes.
- `spi_write_data24()` sends three-byte 24-bit-style RGB data.
- `hw_send_spi()` writes bytes.
- `hw_read_spi()` reads bytes.
- `hw1_swap_spi()` performs a blocking SPI transfer, but hardcodes `spi1`.

Keep SPI and GPIO pin selection consistent with `Pico_LCD_SPI_MOD`, `Pico_LCD_SCK`, `Pico_LCD_TX`, and `Pico_LCD_RX`.

### Display memory regions

`define_region_spi()` sets a rectangular controller memory region:

- Column-address command `0x2A`
- Page-address command `0x2B`
- Memory-write `0x2C` for writes
- Memory-read `0x2E` for reads

Subsequent pixel writes or reads operate within that region.

### Drawing primitives

- `draw_rect_spi()` fills a rectangle, clips it to the 320 x 320 area, and sends either one pixel or repeated scanline data.
- `lcd_clear()` is a full-screen black rectangle.
- `draw_buffer_spi()` writes RGB bytes from a buffer into a rectangular region.
- `read_buffer_spi()` reads LCD memory for a region. It lowers the SPI read speed to 6 MHz and restores the configured speed afterward.
- `draw_bitmap_spi()` takes a packed 1-bit bitmap, clips it, scales it, and sends foreground or background RGB pixels.
- The declared `spi_draw_pixel()` API should be treated cautiously: verify that its implementation is present and linked if callers rely on it.

The ILI9341 565 comments coexist with enabled ILI9488 RGB sample data. Do not copy 565 assumptions into ILI9488 color conversion without validating the controller configuration and pixel format.

### Font and text rendering

`fonts/font1.h` contains an embedded 8 x 12 bitmap font. The font header layout is:

- byte 0: character width (8)
- byte 1: character height (12)
- byte 2: first character (normally space, `0x20`)
- byte 3: character/range count

Glyphs are packed 1-bit bitmaps. `set_font()` derives:

- `gui_font_width`
- `gui_font_height`
- characters per row
- character rows

Unsupported characters are rendered as a background-colored rectangle.

`lcd_print_char()` locates the glyph for the current cursor and calls `draw_bitmap_spi()`. The ILI9488 path sends foreground/background RGB triplets.

### Terminal/cursor behavior

Static state in `lcdspi.c` maintains foreground/background, cursor X/Y, font/grid dimensions, and a 320 x 3-byte line buffer.

`display_put_c()` implements the small terminal engine:

- wraps before a character would cross the right edge;
- handles backspace;
- handles carriage return;
- handles newline and vertical cursor movement;
- handles tab as spaces to a 2-character tab stop;
- renders printable characters through `lcd_print_char()`.

When the cursor reaches the bottom, `scroll_lcd_spi()` moves displayed rows upward and clears the newly exposed bottom line. Negative scroll values implement reverse scrolling.

- `lcd_print_string()` prints a NUL-terminated string character-by-character.
- `lcd_put_char()` is a thin character-output wrapper.
- `lcd_put_char()`'s `flush` parameter is not currently used.

This is separate from Pico SDK `stdout`; it does not appear to install LCD as an automatic Pico SDK output target. The upstream sample commonly uses `printf()` for USB/UART and calls `lcd_print_string()` separately for visible output.

### Character-device and keyboard integration

`lcd_putc()` ignores `devn` and sends the character to `display_put_c()`. `lcd_getc()` ignores `devn` and returns `read_i2c_kbd()`.

Thus `lcd_getc()`/`lcd_putc()` resemble generic character-device `getc`/`putc`, but in this implementation:

- output is LCD text;
- input comes from the I2C keyboard;
- `devn` is not used.

A typical upstream loop polls:

```c
int c = lcd_getc(0);
if (c != -1 && c > 0) {
    lcd_putc(0, c);
}
sleep_ms(20);
```

### LCD source cautions

- `lcd_sleeping()` is declared in `lcdspi.h` but no implementation is present in `lcdspi.c`.
- Coordinate and font code uses old-style clipping and arithmetic; validate edge cases and last-pixel boundaries.
- The LCD read path uses a dummy read and 6 MHz; verify it against the actual ILI9488/read timing.
- Some ILI9341-named constants and 565 comments coexist with ILI9488 18/24-bit-oriented data and are likely legacy from other display code.
- The source uses Pico SDK flash-placement functions and direct hardware-register operations; it is not a portable display abstraction.
- Nested LCD and I2C CMake library files are not automatically reached unless included by the top-level build.
