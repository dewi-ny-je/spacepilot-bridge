/* test_lcd.c - host-side tests of the LCD conversion (src/lcd.c, inflate.c).
 *   ./test_lcd [capture.bulk ...]
 * A simulated SpacePilot screen executes the generated reports and must end up
 * identical to the frame buffer.  Captures are also written as <name>.pbm. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/lcd.h"

static uint8_t screen[LCD_PAGES][LCD_W];
static uint8_t file[LCD_HEADER_LEN + 65536];

static int drain(void)
{
    static int page, col;
    uint8_t b[8], n;
    int packets = 0;
    while ((n = lcd_next_packet(b)) != 0) {
        assert(n <= 8 && ++packets < 5000);
        if (b[0] == 0x0c) {
            assert(n == 4 && b[1] < LCD_PAGES && b[2] < LCD_W);
            page = b[1];
            col = b[2];
        } else if (b[0] == 0x0d) {
            assert(n == 8 && col + 7 <= LCD_W);
            memcpy(&screen[page][col], b + 1, 7);
            col += 7;
        } else {
            assert(b[0] == 0x0e && n >= 3 && (n & 1));
            for (int i = 1; i < n; i += 2) {
                assert(b[i] > 0 && col + b[i] <= LCD_W);
                memset(&screen[page][col], b[i + 1], b[i]);
                col += b[i];
            }
        }
    }
    return packets;
}

static void check_screen(void)
{
    uint8_t fb[LCD_PAGES][LCD_W];
    assert(lcd_peek(0, 0, &fb[0][0], sizeof(fb)) == sizeof(fb));
    assert(memcmp(fb, screen, sizeof(fb)) == 0);
}

static void feed(const uint8_t *p, size_t len, size_t packet, uint32_t now)
{
    while (len) {
        size_t n = len < packet ? len : packet;
        size_t used = lcd_rx(p, n, now);
        if (used == 0) {
            lcd_process(NULL);
        }
        p += used;
        len -= used;
    }
    lcd_process(NULL);
}

/* a frame made of stored deflate blocks */
static size_t make_stored(uint8_t effect, uint16_t colour, size_t pixels)
{
    size_t raw = pixels * 2, o = LCD_HEADER_LEN;
    memset(file, 0, sizeof(file));
    file[o++] = 1;
    file[o++] = raw & 255; file[o++] = raw >> 8;
    file[o++] = ~raw & 255; file[o++] = (~raw >> 8) & 255;
    for (size_t i = 0; i < pixels; i++) {
        file[o++] = colour & 255;
        file[o++] = colour >> 8;
    }
    size_t len = o - LCD_HEADER_LEN;
    file[0] = effect; file[1] = 0x0f; file[2] = len & 255; file[3] = len >> 8;
    return o;
}

int main(int argc, char **argv)
{
    lcd_init();
    lcd_test_pattern();
    int full = drain();
    check_screen();
    assert(drain() == 0);                       /* nothing left to do */
    printf("test pattern: %d packets\n", full);

    lcd_invalidate();
    memset(screen, 0x55, sizeof(screen));
    assert(drain() == full);
    check_screen();

    lcd_set_invert(true);
    drain();
    assert(screen[3][1] != 0 );
    lcd_set_invert(false);
    drain();
    check_screen();

    size_t n = make_stored(0x11, 0x1234, 640 * 20);
    feed(file, n, 64, 0);
    assert(lcd_stats.frames_ok == 1 && lcd_stats.raw_len == 640 * 20 * 2);
    drain();
    check_screen();

    /* truncated frame, then a good one after the timeout */
    feed(file, n / 2, 64, 1000);
    feed(file, n, 64, 3000);
    assert(lcd_stats.frames_ok == 2 && lcd_stats.resyncs == 1);

    /* garbage and corrupt data must be survived */
    uint8_t junk[64];
    memset(junk, 0xee, sizeof(junk));
    feed(junk, sizeof(junk), 64, 3001);
    file[LCD_HEADER_LEN] = 7;
    feed(file, n, 64, 3002);
    assert(lcd_stats.frames_bad == 1);
    srand(1);
    for (int k = 0; k < 300; k++) {
        size_t len = 200 + rand() % 2000;
        for (size_t i = 0; i < len; i++) {
            file[LCD_HEADER_LEN + i] = rand();
        }
        file[2] = len & 255; file[3] = len >> 8;
        feed(file, LCD_HEADER_LEN + len, 64, 3003);
        drain();
        check_screen();
    }

    for (int i = 1; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        assert(f);
        size_t len = fread(file, 1, sizeof(file), f);
        fclose(f);
        /* captures of overlays may be cut short by the capturing tool */
        size_t need = LCD_HEADER_LEN + (file[2] | file[3] << 8);
        lcd_init();
        feed(file, len < need ? len : need, 64, 10000 * i);
        int p = drain();
        check_screen();
        const char *base = strrchr(argv[i], '/') ? strrchr(argv[i], '/') + 1 : argv[i];
        printf("%-28s effect=%02x ok=%u bad=%u grid=%u raw=%u packets=%d\n", base, file[0], lcd_stats.frames_ok,
               lcd_stats.frames_bad, lcd_stats.is_grid, (unsigned) lcd_stats.raw_len, p);
        char name[256];
        snprintf(name, sizeof(name), "%s.pbm", base);
        f = fopen(name, "w");
        if (f) {
            fprintf(f, "P1\n%d %d\n", LCD_W, LCD_H);
            for (int y = 0; y < LCD_H; y++) {
                for (int x = 0; x < LCD_W; x++) {
                    fprintf(f, "%d ", screen[y >> 3][x] >> (y & 7) & 1);
                }
                fprintf(f, "\n");
            }
            fclose(f);
        }
    }
    printf("lcd tests passed\n");
    return 0;
}
