/* enterprise.c - see enterprise.h */
#include "enterprise.h"

#include <string.h>

#include "pico/bootrom.h"
#include "pico/time.h"
#include "pico/unique_id.h"
#include "tusb.h"

#include "bridge.h"
#include "lcd.h"
#include "usb_descriptors.h"

typedef struct __attribute__((packed)) {
    uint8_t magic[2], version;
    uint8_t source_attached, is_spacepilot, lcd_disabled, inverted, is_grid;
    uint32_t rx_bytes, raw_len, lcd_ok, lcd_failed;
    uint16_t frames_ok, frames_bad, resyncs;
    uint8_t last_effect, log_pos;
    uint8_t log[8][3];   /* last control reports: direction|type, id, byte 1 */
} diag_status_t;
_Static_assert(sizeof(diag_status_t) <= DIAG_REPORT_LEN, "status too long");

static uint8_t ctl_log[8][3];
static uint8_t ctl_pos;
static uint8_t peek_what;
static uint16_t peek_offset;
static bool boot_requested;

static void log_ctl(uint8_t kind, uint8_t id, uint8_t v)
{
    /* the periodic keep-alive would push everything else out */
    uint8_t *last = ctl_log[(ctl_pos + 7) & 7];
    if (last[0] == kind && last[1] == id && last[2] == v) {
        return;
    }
    uint8_t *e = ctl_log[ctl_pos++ & 7];
    e[0] = kind;
    e[1] = id;
    e[2] = v;
}

/* ------------------------------------------------------------------------- */
/* HID control requests                                                      */
/* ------------------------------------------------------------------------- */

static uint16_t diag_get(uint8_t report_id, uint8_t *buf, uint16_t len)
{
    if (len > DIAG_REPORT_LEN) {
        len = DIAG_REPORT_LEN;
    }
    memset(buf, 0, len);
    if (report_id == DIAG_REPORT_STATUS) {
        diag_status_t d = {
            .magic = { 'S', 'P' }, .version = 1,
            .source_attached = bridge_source_attached(),
            .is_spacepilot = lcd_link.is_spacepilot, .lcd_disabled = lcd_link.disabled,
            .inverted = lcd_get_invert(), .is_grid = lcd_stats.is_grid,
            .rx_bytes = lcd_stats.rx_bytes, .raw_len = lcd_stats.raw_len,
            .lcd_ok = lcd_link.ok, .lcd_failed = lcd_link.failed,
            .frames_ok = lcd_stats.frames_ok, .frames_bad = lcd_stats.frames_bad,
            .resyncs = lcd_stats.resyncs, .last_effect = lcd_stats.last_effect,
            .log_pos = ctl_pos,
        };
        memcpy(d.log, ctl_log, sizeof(d.log));
        memcpy(buf, &d, len < sizeof(d) ? len : sizeof(d));
        return len;
    }
    if (report_id == DIAG_REPORT_PEEK) {
        if (peek_what == 3 || peek_what == 4) {
            const uint8_t *p = peek_what == 3 ? (const uint8_t *) &bridge_key_log : (const uint8_t *) &bridge_raw_log;
            size_t size = peek_what == 3 ? sizeof(bridge_key_log) : sizeof(bridge_raw_log);
            if (peek_offset < size) {
                size_t n = size - peek_offset;
                memcpy(buf, p + peek_offset, n < len ? n : len);
            }
        } else {
            lcd_peek(peek_what, peek_offset, buf, len);
        }
        return len;
    }
    return 0;
}

static void diag_set(uint8_t report_id, const uint8_t *buf, uint16_t len)
{
    if (report_id == DIAG_REPORT_PEEK && len >= 3) {
        peek_what = buf[0];
        peek_offset = (uint16_t) (buf[1] | buf[2] << 8);
    } else if (report_id == DIAG_REPORT_STATUS && len >= 3 && buf[0] == 'S' && buf[1] == 'P') {
        switch (buf[2]) {
        case DIAG_CMD_INVERT: lcd_set_invert(!lcd_get_invert()); break;
        case DIAG_CMD_PATTERN: lcd_test_pattern(); break;
        case DIAG_CMD_REDRAW: lcd_invalidate(); break;
        case DIAG_CMD_BOOTLOADER: boot_requested = true; break;
        default: break;
        }
    }
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type,
                               uint8_t *buffer, uint16_t reqlen)
{
    if (instance == ENT_HID_DIAG) {
        return diag_get(report_id, buffer, reqlen);
    }
    log_ctl((uint8_t) (0x80 | report_type), report_id, 0);
    if (report_type != HID_REPORT_TYPE_FEATURE) {
        return bridge_get_report(report_id, buffer, reqlen);
    }
    if (report_id == 0x08 && reqlen >= 7) {
        /* 3DxWare reads this first.  The first bytes are what a real device
         * was seen to answer; the rest differs per device, so it is derived
         * from this board's own ID. */
        pico_unique_board_id_t id;
        pico_get_unique_board_id(&id);
        buffer[0] = 0x4b;
        buffer[1] = 0x00;
        buffer[2] = 0x01;
        memcpy(buffer + 3, id.id + PICO_UNIQUE_BOARD_ID_SIZE_BYTES - 4, 4);
        return 7;
    }
    return 0;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type,
                           uint8_t const *buffer, uint16_t bufsize)
{
    if (instance == ENT_HID_DIAG) {
        diag_set(report_id, buffer, bufsize);
        return;
    }
    if (report_id == 0 && bufsize >= 2) {   /* interrupt OUT: ID is in the data */
        report_id = buffer[0];
        buffer++;
        bufsize--;
    }
    log_ctl((uint8_t) report_type, report_id, bufsize ? buffer[0] : 0);
    if (report_type != HID_REPORT_TYPE_FEATURE && report_id == BRIDGE_OUT_REPORT_LED && bufsize >= 1) {
        bridge_host_set_led((buffer[0] & 0x01) != 0);
    }
    /* Features 0x0f (?), 0x11 (backlight), 0x13..0x15 (?) are accepted and
     * ignored: the SpacePilot has no known equivalent. */
}

/* ------------------------------------------------------------------------- */
/* Display interface                                                         */
/* ------------------------------------------------------------------------- */

/* Tells Windows to load WinUSB for the display interface. */
bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request)
{
    if (stage != CONTROL_STAGE_SETUP) {
        return true;
    }
    if (request->bmRequestType_bit.type == TUSB_REQ_TYPE_VENDOR && request->bRequest == ENT_MS_VENDOR_CODE &&
        request->wIndex == 7) {
        return tud_control_xfer(rhport, request, (void *) (uintptr_t) desc_ms_os_20, desc_ms_os_20_len);
    }
    return false;
}

void enterprise_task(void (*yield)(void))
{
    static uint8_t buf[64];
    static size_t have, pos;

    if (boot_requested) {
        static uint32_t since;
        uint32_t now = to_ms_since_boot(get_absolute_time());
        if (since == 0) {
            since = now | 1;
        } else if (now - since > 100) { /* let the request finish first */
            reset_usb_boot(0, 0);
        }
    }

    for (int i = 0; i < 8; i++) {
        if (pos == have) {
            pos = 0;
            have = tud_vendor_available() ? tud_vendor_read(buf, sizeof(buf)) : 0;
            if (have == 0) {
                break;
            }
        }
        size_t used = lcd_rx(buf + pos, have - pos, to_ms_since_boot(get_absolute_time()));
        pos += used;
        if (used == 0) {
            break; /* frame complete, more to come */
        }
    }
    /* While this runs nothing is read, so the computer is held off. */
    lcd_process(yield);
}
