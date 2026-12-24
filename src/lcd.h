/*
 * lcd.h - shows the SpaceMouse Enterprise's 640x150 colour screen on the
 * original SpacePilot's 240x64 monochrome one.  Hardware independent.
 *
 * In:  the byte stream 3DxWare writes to the Enterprise's bulk endpoint, i.e.
 *      a 512-byte header plus a raw-deflate BGR565 bitmap (format documented
 *      by TheHoodedFoot/SpaceLCD).
 * Out: SpacePilot HID feature reports 0x0c (position), 0x0d (7 columns) and
 *      0x0e (run lengths), as documented by jtsiomb/3dxdisp.
 */
#ifndef BRIDGE_LCD_H
#define BRIDGE_LCD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LCD_W      240
#define LCD_H      64
#define LCD_PAGES  (LCD_H / 8)

#define LCD_HEADER_LEN  512
#define LCD_MAX_PAYLOAD (28 * 1024)  /* real frames are 2-10 KB */

typedef struct {
    uint32_t rx_bytes;
    uint16_t frames_ok, frames_bad, resyncs;
    uint8_t last_effect;
    uint8_t is_grid;       /* the last frame was recognised as the 12-key page */
    uint32_t raw_len;      /* decompressed size of the last frame */
} lcd_stats_t;

extern lcd_stats_t lcd_stats;

void lcd_init(void);

/* --- computer side -------------------------------------------------------- */

/* Feed received bytes.  Returns how many were consumed; anything less than len
 * means a complete frame is waiting for lcd_process(). */
size_t lcd_rx(const uint8_t *data, size_t len, uint32_t now_ms);

/* Decode a waiting frame.  Calls `yield` regularly, as this takes a while. */
void lcd_process(void (*yield)(void));

/* --- SpacePilot side ------------------------------------------------------ */

void lcd_test_pattern(void);
void lcd_set_invert(bool invert);
bool lcd_get_invert(void);

/* The screen contents are unknown: send everything again. */
void lcd_invalidate(void);

/* Next feature report (report ID first, at most 8 bytes); 0 = up to date. */
uint8_t lcd_next_packet(uint8_t buf[8]);

/* --- debugging ------------------------------------------------------------ */

/* 0 = SpacePilot frame buffer, 1 = last header, 2 = last payload */
size_t lcd_peek(uint8_t what, uint32_t offset, uint8_t *buf, size_t len);

#endif
