#ifndef GFX_H
#define GFX_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "lua.h"

#define GFX_WIDTH  128
#define GFX_HEIGHT 128

// Initialize graphics subsystem (clears framebuffer).
// The LCD itself is started with held_lcd_init().
void gfx_init(void);

// Drawing API (all coordinates clipped to 0..127, colors masked to 0..15)
void gfx_cls(int color);
void gfx_pset(int x, int y, int c);
int  gfx_pget(int x, int y);
void gfx_rect(int x0, int y0, int x1, int y1, int c);
void gfx_rectfill(int x0, int y0, int x1, int y1, int c);
void gfx_line(int x0, int y0, int x1, int y1, int c);
void gfx_circ(int cx, int cy, int r, int c);
void gfx_circfill(int cx, int cy, int r, int c);
void gfx_print(const char *str, int x, int y, int c);
void gfx_print_w(const char *str, int x, int y, int c, int char_w);
int  gfx_text_width(const char *str, int char_w);
// PICO-8 print with full P8SCII control code support. pal: draw palette for
// colours set by \f / \# (NULL = identity). Returns the right-most x reached;
// *end_y (optional) receives the y of the last line.
// cfont: PICO-8 custom font memory (0x5600) or NULL; attrs: print attributes
// byte (0x5f58: bit0 enable, 0x4 wide, 0x8 tall, 0x10 solid bg, 0x20 invert,
// 0x80 custom font).
int  gfx_print_p8(const char *str, int x, int y, int c, const uint8_t *pal,
                  const uint8_t *cfont, uint8_t attrs, int *end_y);
void gfx_flip(void);

// Redirect the 4-bit framebuffer to an external buffer (e.g., PICO-8 screen memory).
// Pass NULL to restore the default internal buffer.
void gfx_set_fb(uint8_t *buf);
uint8_t *gfx_get_fb(void);
// 8 KB scratch buffer (the unused default framebuffer), NULL if in use
uint8_t *gfx_scratch(size_t *len);

// Set display palette for gfx_flip(). Maps framebuffer color index to display color.
// Pass NULL to disable (identity mapping). The pointer must remain valid.
void gfx_set_display_pal(const uint8_t *pal);
const uint8_t *gfx_get_display_pal(void);

// Pointer to the PICO-8 screen mode byte (0x5f2c), read on every flip.
void gfx_set_screen_mode_ptr(const uint8_t *mode);

// Lua library opener
int luaopen_gfx(lua_State *L);

#ifdef __cplusplus
}
#endif

#endif // GFX_H
