/*
 * enterprise.h - extras of the SpaceMouse Enterprise build (BRIDGE_ENTERPRISE):
 * display interface, its feature reports, and a diagnostics HID interface.
 */
#ifndef BRIDGE_ENTERPRISE_H
#define BRIDGE_ENTERPRISE_H

#include <stdint.h>

#define ENT_ITF_DISPLAY 0
#define ENT_ITF_HID     1
#define ENT_ITF_DIAG    2

#define ENT_HID_MOUSE   0   /* TinyUSB HID instance numbers */
#define ENT_HID_DIAG    1

/* Diagnostics interface: vendor page 0xFF42, two 63-byte feature reports. */
#define DIAG_REPORT_STATUS 1   /* get: diag_status_t; set: 'S' 'P' command */
#define DIAG_REPORT_PEEK   2   /* set: what, offset LE16; get: 63 bytes    */
#define DIAG_REPORT_LEN    63

#define DIAG_CMD_INVERT     'i'
#define DIAG_CMD_PATTERN    't'
#define DIAG_CMD_REDRAW     'r'
#define DIAG_CMD_BOOTLOADER 'b'

#define ENT_MS_VENDOR_CODE 0x20

extern const uint8_t desc_diag_report[];
extern const uint16_t desc_diag_report_len;
extern const uint8_t desc_ms_os_20[];
extern const uint16_t desc_ms_os_20_len;

/* usb_host.c */
typedef struct {
    uint32_t ok, failed;
    uint8_t is_spacepilot, disabled;
} lcd_link_t;
extern lcd_link_t lcd_link;

/* Call from the main loop; `yield` keeps USB going while a frame is decoded. */
void enterprise_task(void (*yield)(void));

#endif
