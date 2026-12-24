/* lcd.c - see lcd.h */
#include "lcd.h"

#include <string.h>

#include "inflate.h"

#define SRC_W 640
#define SRC_H 150
#define EFFECT_PARTIAL 0x18      /* zero pixels are transparent */
#define RX_TIMEOUT_MS  500

/* Geometry of the 3DxWare key page: title bar plus 2 rows of 6 cells. */
#define TITLE_X 200
#define TITLE_Y 5
#define TITLE_H 14
#define CELL_W  99               /* the last cell ends at the screen edge */
#define CELL_H  58
#define DIVIDER_X 324            /* vertical bar between the two key blocks */
static const uint16_t cell_x[6] = { 1, 106, 211, 331, 436, 541 };
static const uint8_t cell_y[2] = { 27, 91 };

/* Where they go on the SpacePilot, at the original size. */
#define OUT_CELL_W 39
#define OUT_CELL_H 24
#define SCALED_H   56            /* 640x150 -> 240x56 */

lcd_stats_t lcd_stats;

/* --- receiving ------------------------------------------------------------ */

static uint8_t header[LCD_HEADER_LEN];
static uint8_t payload[LCD_MAX_PAYLOAD];
static uint32_t rx_pos;          /* bytes of the current frame, header included */
static uint32_t payload_len;
static bool frame_ready;
static uint32_t last_rx_ms;

/* --- luminance of the parts that are used --------------------------------- */

static uint8_t title[TITLE_H][LCD_W];
static uint8_t cells[2][6][CELL_H][CELL_W];
static uint8_t scaled[SCALED_H][LCD_W];
static uint8_t divider[2];

static uint8_t row_lum[SRC_W], row_opaque[SRC_W];
static uint16_t acc_sum[LCD_W], acc_cnt[LCD_W];
static uint32_t src_x, src_y;
static uint8_t half;
static bool have_half, partial;
static void (*yield_fn)(void);

/* --- output --------------------------------------------------------------- */

static uint8_t fb[LCD_PAGES][LCD_W], sent[LCD_PAGES][LCD_W];
static bool sent_valid[LCD_PAGES][LCD_W];
static int cur_page = -1, cur_col;
static bool inverted;

void lcd_init(void)
{
    memset(&lcd_stats, 0, sizeof(lcd_stats));
    memset(fb, 0, sizeof(fb));
    rx_pos = 0;
    frame_ready = false;
    lcd_invalidate();
}

size_t lcd_rx(const uint8_t *data, size_t len, uint32_t now_ms)
{
    size_t used = 0;
    if (frame_ready) {
        return 0;
    }
    if (rx_pos > 0 && (uint32_t) (now_ms - last_rx_ms) > RX_TIMEOUT_MS) {
        rx_pos = 0; /* the rest of that frame is not coming */
        lcd_stats.resyncs++;
    }
    last_rx_ms = now_ms;

    while (used < len && !frame_ready) {
        size_t n = len - used;
        if (rx_pos < LCD_HEADER_LEN) {
            if (n > LCD_HEADER_LEN - rx_pos) {
                n = LCD_HEADER_LEN - rx_pos;
            }
            memcpy(header + rx_pos, data + used, n);
            rx_pos += n;
            used += n;
            if (rx_pos >= 2 && ((header[0] & 0xf0) != 0x10 || header[1] != 0x0f)) {
                rx_pos = 0; /* not a frame: skip this packet */
                lcd_stats.resyncs++;
                lcd_stats.rx_bytes += len;
                return len;
            }
            if (rx_pos == LCD_HEADER_LEN) {
                payload_len = header[2] | (uint32_t) header[3] << 8;
                if (payload_len == 0) {
                    rx_pos = 0;
                }
            }
        } else {
            uint32_t off = rx_pos - LCD_HEADER_LEN;
            if (n > payload_len - off) {
                n = payload_len - off;
            }
            if (off + n <= LCD_MAX_PAYLOAD) {
                memcpy(payload + off, data + used, n);
            }
            rx_pos += n;
            used += n;
            if (rx_pos == LCD_HEADER_LEN + payload_len) {
                rx_pos = 0;
                if (payload_len > LCD_MAX_PAYLOAD) {
                    lcd_stats.frames_bad++;
                } else {
                    frame_ready = true;
                }
            }
        }
    }
    lcd_stats.rx_bytes += used;
    return used;
}

/* ------------------------------------------------------------------------- */

static void copy_opaque(uint8_t *dst, uint32_t x0, uint32_t w)
{
    for (uint32_t i = 0; i < w; i++) {
        if (row_opaque[x0 + i]) {
            dst[i] = row_lum[x0 + i];
        }
    }
}

static void finish_row(void)
{
    const uint32_t y = src_y;

    if (y >= TITLE_Y && y < TITLE_Y + TITLE_H) {
        copy_opaque(title[y - TITLE_Y], TITLE_X, LCD_W);
    }
    for (int r = 0; r < 2; r++) {
        if (y >= cell_y[r] && y < (uint32_t) cell_y[r] + CELL_H) {
            for (int c = 0; c < 6; c++) {
                copy_opaque(cells[r][c][y - cell_y[r]], cell_x[c], CELL_W);
            }
            if (y == cell_y[r] + CELL_H / 2u) {
                copy_opaque(&divider[r], DIVIDER_X, 1);
            }
        }
    }

    for (uint32_t x = 0; x < SRC_W; x++) {
        if (row_opaque[x]) {
            uint32_t ox = x * LCD_W / SRC_W;
            acc_sum[ox] += row_lum[x];
            acc_cnt[ox]++;
        }
    }
    uint32_t oy = y * SCALED_H / SRC_H;
    if (y + 1 == SRC_H || (y + 1) * SCALED_H / SRC_H != oy) {
        for (int x = 0; x < LCD_W; x++) {
            if (acc_cnt[x]) {
                scaled[oy][x] = (uint8_t) (acc_sum[x] / acc_cnt[x]);
            }
        }
        memset(acc_sum, 0, sizeof(acc_sum));
        memset(acc_cnt, 0, sizeof(acc_cnt));
    }
}

static void pixel_sink(const uint8_t *data, size_t len)
{
    lcd_stats.raw_len += len;
    for (size_t i = 0; i < len && src_y < SRC_H; i++) {
        if (!have_half) {
            half = data[i];
            have_half = true;
            continue;
        }
        have_half = false;
        uint32_t v = half | (uint32_t) data[i] << 8;
        /* BGR565: red in the low bits */
        uint32_t r = (v & 31) << 3, g = (v >> 5 & 63) << 2, b = (v >> 11) << 3;
        row_lum[src_x] = (uint8_t) ((r * 77 + g * 150 + b * 29) >> 8);
        row_opaque[src_x] = !partial || v != 0;
        if (++src_x == SRC_W) {
            finish_row();
            src_x = 0;
            src_y++;
        }
    }
    if (yield_fn) {
        yield_fn();
    }
}

/* Most common brightness, i.e. the background. */
static int background(const uint8_t *p, size_t n)
{
    uint16_t hist[32] = { 0 };
    int best = 0;
    for (size_t i = 0; i < n; i++) {
        hist[p[i] >> 3]++;
    }
    for (int i = 1; i < 32; i++) {
        if (hist[i] > hist[best]) {
            best = i;
        }
    }
    return best * 8 + 4;
}

static inline bool differs(int v, int bg, int threshold)
{
    int d = v - bg;
    return d > threshold || d < -threshold;
}

static uint8_t next_fb[LCD_PAGES][LCD_W];

static inline void plot(int x, int y, bool on)
{
    if (x >= 0 && x < LCD_W && y >= 0 && y < LCD_H) {
        if (on) {
            next_fb[y >> 3][x] |= (uint8_t) (1u << (y & 7));
        } else {
            next_fb[y >> 3][x] &= (uint8_t) ~(1u << (y & 7));
        }
    }
}

static void render_cell(const uint8_t cell[CELL_H][CELL_W], int ox, int oy)
{
    const int bg = background(&cell[0][0], CELL_H * CELL_W);
    int x0 = CELL_W, x1 = -1, y0 = CELL_H, y1 = -1;
    for (int y = 0; y < CELL_H; y++) {
        for (int x = 0; x < CELL_W; x++) {
            if (differs(cell[y][x], bg, 40)) {
                if (x < x0) { x0 = x; }
                if (x > x1) { x1 = x; }
                if (y < y0) { y0 = y; }
                if (y > y1) { y1 = y; }
            }
        }
    }
    if (x1 < 0) {
        return; /* empty */
    }
    if (y1 - y0 + 1 > OUT_CELL_H + 4) {
        /* Icon with a label below: there is only room for the icon.  Cut at
         * the tallest blank gap, then find the icon's own width. */
        int gap_at = 0, gap_len = 0, run = 0;
        for (int y = y0; y <= y1; y++) {
            bool ink = false;
            for (int x = x0; x <= x1 && !ink; x++) {
                ink = differs(cell[y][x], bg, 40);
            }
            run = ink ? 0 : run + 1;
            if (run > gap_len) {
                gap_len = run;
                gap_at = y - run + 1;
            }
        }
        if (gap_len >= 2) {
            y1 = gap_at - 1;
            int nx0 = x1, nx1 = x0;
            for (int y = y0; y <= y1; y++) {
                for (int x = x0; x <= x1; x++) {
                    if (differs(cell[y][x], bg, 40)) {
                        if (x < nx0) { nx0 = x; }
                        if (x > nx1) { nx1 = x; }
                    }
                }
            }
            x0 = nx0;
            x1 = nx1;
        }
    }
    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    /* centre it; a long label keeps its beginning */
    int dx = w < OUT_CELL_W ? (OUT_CELL_W - w) / 2 : 0;
    int dy = (OUT_CELL_H - h) / 2;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w && dx + x < OUT_CELL_W; x++) {
            if (dy + y >= 0 && dy + y < OUT_CELL_H && differs(cell[y0 + y][x0 + x], bg, 40)) {
                plot(ox + dx + x, oy + dy + y, true);
            }
        }
    }
}

static bool looks_like_key_page(int title_bg)
{
    int cell_bg = background(&cells[0][0][0][0], CELL_H * CELL_W);
    return !differs(divider[0], title_bg, 12) && !differs(divider[1], title_bg, 12) &&
           differs(cell_bg, title_bg, 16);
}

static void render(void)
{
    memset(next_fb, 0, sizeof(next_fb));
    const int title_bg = background(&title[0][0], sizeof(title));
    lcd_stats.is_grid = looks_like_key_page(title_bg);

    if (lcd_stats.is_grid) {
        for (int y = 0; y < TITLE_H; y++) {
            for (int x = 0; x < LCD_W; x++) {
                plot(x, y, !differs(title[y][x], title_bg, 60));
            }
        }
        for (int r = 0; r < 2; r++) {
            for (int c = 0; c < 6; c++) {
                render_cell(cells[r][c], c * 40, 15 + r * 25);
            }
        }
        for (int x = 0; x < LCD_W; x++) {
            plot(x, 39, true);
        }
        for (int c = 1; c < 6; c++) {
            for (int y = TITLE_H; y < LCD_H; y++) {
                plot(c * 40 - 1, y, true);
            }
        }
    } else {
        /* splash screens, logos, anything else: the whole picture, shrunk */
        const int bg = background(&scaled[0][0], sizeof(scaled));
        for (int y = 0; y < SCALED_H; y++) {
            for (int x = 0; x < LCD_W; x++) {
                plot(x, y + (LCD_H - SCALED_H) / 2, differs(scaled[y][x], bg, 40));
            }
        }
    }
    memcpy(fb, next_fb, sizeof(fb));
}

void lcd_process(void (*yield)(void))
{
    if (!frame_ready) {
        return;
    }
    yield_fn = yield;
    src_x = src_y = 0;
    have_half = false;
    partial = header[0] == EFFECT_PARTIAL;
    memset(acc_sum, 0, sizeof(acc_sum));
    memset(acc_cnt, 0, sizeof(acc_cnt));
    lcd_stats.last_effect = header[0];
    lcd_stats.raw_len = 0;
    if (inflate_raw(payload, payload_len, pixel_sink) && src_y > 0) {
        lcd_stats.frames_ok++;
        render();
    } else {
        lcd_stats.frames_bad++;
    }
    frame_ready = false;
}

/* ------------------------------------------------------------------------- */

void lcd_test_pattern(void)
{
    memset(next_fb, 0, sizeof(next_fb));
    for (int x = 0; x < LCD_W; x++) {
        plot(x, 0, true);
        plot(x, LCD_H - 1, true);
        plot(x, x * (LCD_H - 1) / (LCD_W - 1), true);
        plot(x, LCD_H - 1 - x * (LCD_H - 1) / (LCD_W - 1), true);
    }
    for (int y = 0; y < LCD_H; y++) {
        plot(0, y, true);
        plot(LCD_W - 1, y, true);
    }
    /* solid block in the top left corner, to spot mirroring */
    for (int y = 4; y < 14; y++) {
        for (int x = 40; x < 60; x++) {
            plot(x, y, true);
        }
    }
    memcpy(fb, next_fb, sizeof(fb));
}

void lcd_set_invert(bool invert)
{
    inverted = invert;
}

bool lcd_get_invert(void)
{
    return inverted;
}

void lcd_invalidate(void)
{
    memset(sent_valid, 0, sizeof(sent_valid));
    cur_page = -1;
}

static inline uint8_t want(int page, int col)
{
    return inverted ? (uint8_t) ~fb[page][col] : fb[page][col];
}

static inline bool dirty(int page, int col)
{
    return !sent_valid[page][col] || sent[page][col] != want(page, col);
}

static void mark(int page, int col, uint8_t v)
{
    sent[page][col] = v;
    sent_valid[page][col] = true;
}

uint8_t lcd_next_packet(uint8_t buf[8])
{
    /* carry on from the cursor if there is something to do right there */
    bool found = cur_page >= 0 && cur_col < LCD_W && dirty(cur_page, cur_col);
    for (int p = 0; p < LCD_PAGES && !found; p++) {
        for (int c = 0; c < LCD_W; c++) {
            if (dirty(p, c)) {
                cur_page = p;
                cur_col = c;
                buf[0] = 0x0c;
                buf[1] = (uint8_t) p;
                buf[2] = (uint8_t) c;
                buf[3] = 0;
                return 4;
            }
        }
    }
    if (!found) {
        return 0;
    }

    uint8_t pat[3], rep[3];
    int runs = 0, c = cur_col;
    while (c < LCD_W) {
        uint8_t v = want(cur_page, c);
        if (runs > 0 && pat[runs - 1] == v) {
            rep[runs - 1]++;
        } else {
            if (runs == 3) {
                break;
            }
            pat[runs] = v;
            rep[runs++] = 1;
        }
        c++;
    }

    if (c - cur_col >= 7 || LCD_W - cur_col < 7) {
        uint8_t n = 1;
        buf[0] = 0x0e;
        for (int i = 0; i < runs; i++) {
            buf[n++] = rep[i];
            buf[n++] = pat[i];
            while (rep[i]--) {
                mark(cur_page, cur_col++, pat[i]);
            }
        }
        return n;
    }
    buf[0] = 0x0d;
    for (int i = 0; i < 7; i++) {
        uint8_t v = want(cur_page, cur_col);
        buf[1 + i] = v;
        mark(cur_page, cur_col++, v);
    }
    return 8;
}

size_t lcd_peek(uint8_t what, uint32_t offset, uint8_t *buf, size_t len)
{
    const uint8_t *p;
    size_t size;
    switch (what) {
    case 0: p = &fb[0][0]; size = sizeof(fb); break;
    case 1: p = header; size = sizeof(header); break;
    case 2: p = payload; size = payload_len < sizeof(payload) ? payload_len : sizeof(payload); break;
    default: return 0;
    }
    if (offset >= size) {
        return 0;
    }
    if (len > size - offset) {
        len = size - offset;
    }
    memcpy(buf, p + offset, len);
    return len;
}
