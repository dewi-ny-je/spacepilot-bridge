/*
 * usb_descriptors.c - the emulated SpaceMouse Pro Wireless (cabled).
 *
 * The HID report descriptor is the reverse-engineered one used by the
 * AndunHH/spacemouse project (SpaceMouseHID.h), which is known to be accepted
 * by 3DxWare on Windows and by spacenavd on Linux.  It matches the Wireshark
 * capture of a real SpaceMouse Wireless for reports 1, 3 and 4.
 */
#include <string.h>

#include "pico/unique_id.h"
#include "tusb.h"

#include "config.h"
#include "usb_descriptors.h"
#if BRIDGE_ENTERPRISE
#include "bridge.h"
#include "enterprise.h"
#endif

/* ------------------------------------------------------------------------- */
/* HID report descriptor                                                     */
/* ------------------------------------------------------------------------- */

const uint8_t desc_hid_report[] = {
    0x05, 0x01,        /* Usage Page (Generic Desktop)                  */
    0x09, 0x08,        /* Usage (Multi-axis Controller)                 */
    0xA1, 0x01,        /* Collection (Application)                      */

    /* Report 1: six axes */
    0xA1, 0x00,        /*   Collection (Physical)                       */
    0x85, 0x01,        /*     Report ID (1)                             */
    0x16, 0xA2, 0xFE,  /*     Logical Minimum (-350)                    */
    0x26, 0x5E, 0x01,  /*     Logical Maximum (350)                     */
    0x36, 0x88, 0xFA,  /*     Physical Minimum (-1400)                  */
    0x46, 0x78, 0x05,  /*     Physical Maximum (1400)                   */
    0x55, 0x0C,        /*     Unit Exponent (-4)                        */
    0x65, 0x11,        /*     Unit (SI Linear, Centimeter)              */
    0x09, 0x30,        /*     Usage (X)                                 */
    0x09, 0x31,        /*     Usage (Y)                                 */
    0x09, 0x32,        /*     Usage (Z)                                 */
    0x09, 0x33,        /*     Usage (Rx)                                */
    0x09, 0x34,        /*     Usage (Ry)                                */
    0x09, 0x35,        /*     Usage (Rz)                                */
    0x75, 0x10,        /*     Report Size (16)                          */
    0x95, 0x06,        /*     Report Count (6)                          */
    0x81, 0x02,        /*     Input (Data,Var,Abs)                      */
    0xC0,              /*   End Collection                              */

#if BRIDGE_ENTERPRISE
    /* Reports 0x1C / 0x1D: up to six key numbers (short / long press) */
#define KEY_ARRAY(id) \
    0xA1, 0x00,        /*   Collection (Physical)                       */ \
    0x85, (id),        /*     Report ID                                 */ \
    0x15, 0x00,        /*     Logical Minimum (0)                       */ \
    0x26, 0xFF, 0x00,  /*     Logical Maximum (255)                     */ \
    0x05, 0x09,        /*     Usage Page (Button)                       */ \
    0x19, 0x00,        /*     Usage Minimum (0)                         */ \
    0x29, 0xFF,        /*     Usage Maximum (255)                       */ \
    0x75, 0x10,        /*     Report Size (16)                          */ \
    0x95, 0x06,        /*     Report Count (6)                          */ \
    0x81, 0x00,        /*     Input (Data,Array)                        */ \
    0xC0               /*   End Collection                              */
    KEY_ARRAY(ENT_REPORT_KEYS),
    KEY_ARRAY(ENT_REPORT_LONG_KEYS),
#else
    /* Report 3: buttons */
    0xA1, 0x00,        /*   Collection (Physical)                       */
    0x85, 0x03,        /*     Report ID (3)                             */
    0x15, 0x00,        /*     Logical Minimum (0)                       */
    0x25, 0x01,        /*     Logical Maximum (1)                       */
    0x75, 0x01,        /*     Report Size (1)                           */
    0x95, 0x20,        /*     Report Count (32)                         */
    0x05, 0x09,        /*     Usage Page (Button)                       */
    0x19, 0x01,        /*     Usage Minimum (Button 1)                  */
    0x29, 0x20,        /*     Usage Maximum (Button 32)                 */
    0x81, 0x02,        /*     Input (Data,Var,Abs)                      */
    0xC0,              /*   End Collection                              */
#endif

    /* Report 4: LED (output) */
    0xA1, 0x02,        /*   Collection (Logical)                        */
    0x85, 0x04,        /*     Report ID (4)                             */
    0x05, 0x08,        /*     Usage Page (LEDs)                         */
    0x09, 0x4B,        /*     Usage (Generic Indicator)                 */
    0x15, 0x00,        /*     Logical Minimum (0)                       */
    0x25, 0x01,        /*     Logical Maximum (1)                       */
    0x95, 0x01,        /*     Report Count (1)                          */
    0x75, 0x01,        /*     Report Size (1)                           */
    0x91, 0x02,        /*     Output (Data,Var,Abs)                     */
    0x95, 0x01,        /*     Report Count (1)                          */
    0x75, 0x07,        /*     Report Size (7)                           */
    0x91, 0x03,        /*     Output (Const,Var,Abs)  - padding         */
    0xC0,              /*   End Collection                              */

#if BRIDGE_ENTERPRISE
    /* Feature reports 3DxWare uses on the Enterprise (IDs and lengths from the
     * SpaceLCD project's USB captures). */
#define VENDOR_FEATURE(id, len) 0x85, (id), 0x09, (id), 0x95, (len), 0xB1, 0x02
    0x06, 0x00, 0xFF,  /*   Usage Page (Vendor)                         */
    0x15, 0x00,        /*   Logical Minimum (0)                         */
    0x26, 0xFF, 0x00,  /*   Logical Maximum (255)                       */
    0x75, 0x08,        /*   Report Size (8)                             */
    VENDOR_FEATURE(0x08, 7),
    VENDOR_FEATURE(0x0F, 1),
    VENDOR_FEATURE(0x11, 1),
    VENDOR_FEATURE(0x13, 1),
    VENDOR_FEATURE(0x14, 4),
    VENDOR_FEATURE(0x15, 1),
#endif

    0xC0               /* End Collection                                */
};

const uint16_t desc_hid_report_len = sizeof(desc_hid_report);

#if BRIDGE_ENTERPRISE
const uint8_t desc_diag_report[] = {
    0x06, 0x42, 0xFF,  /* Usage Page (Vendor 0xFF42)                    */
    0x09, 0x01,        /* Usage (1)                                     */
    0xA1, 0x01,        /* Collection (Application)                      */
    0x15, 0x00,        /*   Logical Minimum (0)                         */
    0x26, 0xFF, 0x00,  /*   Logical Maximum (255)                       */
    0x75, 0x08,        /*   Report Size (8)                             */
    VENDOR_FEATURE(DIAG_REPORT_STATUS, DIAG_REPORT_LEN),
    VENDOR_FEATURE(DIAG_REPORT_PEEK, DIAG_REPORT_LEN),
    0xC0               /* End Collection                                */
};
const uint16_t desc_diag_report_len = sizeof(desc_diag_report);

/* Microsoft OS 2.0 descriptors: load WinUSB for the display interface and
 * register it under the interface GUIDs that 3DxWare may look for. */
#define MS_OS_20_LEN 0x14E
#define W(c) (c), 0x00
const uint8_t desc_ms_os_20[] = {
    U16_TO_U8S_LE(0x000A), U16_TO_U8S_LE(MS_OS_20_SET_HEADER_DESCRIPTOR), U32_TO_U8S_LE(0x06030000),
    U16_TO_U8S_LE(MS_OS_20_LEN),
    U16_TO_U8S_LE(0x0008), U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_CONFIGURATION), 0, 0,
    U16_TO_U8S_LE(MS_OS_20_LEN - 0x0A),
    U16_TO_U8S_LE(0x0008), U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_FUNCTION), ENT_ITF_DISPLAY, 0,
    U16_TO_U8S_LE(MS_OS_20_LEN - 0x0A - 0x08),
    U16_TO_U8S_LE(0x0014), U16_TO_U8S_LE(MS_OS_20_FEATURE_COMPATBLE_ID),
    'W', 'I', 'N', 'U', 'S', 'B', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    U16_TO_U8S_LE(MS_OS_20_LEN - 0x0A - 0x08 - 0x08 - 0x14), U16_TO_U8S_LE(MS_OS_20_FEATURE_REG_PROPERTY),
    U16_TO_U8S_LE(0x0007), U16_TO_U8S_LE(0x002A), /* REG_MULTI_SZ, name length */
    W('D'), W('e'), W('v'), W('i'), W('c'), W('e'), W('I'), W('n'), W('t'), W('e'), W('r'), W('f'), W('a'),
    W('c'), W('e'), W('G'), W('U'), W('I'), W('D'), W('s'), W(0),
    U16_TO_U8S_LE(0x00EC), /* data length */
    /* {D3492828-4138-4FD4-B3EC-DB99135EAE86} */
    W('{'), W('D'), W('3'), W('4'), W('9'), W('2'), W('8'), W('2'), W('8'), W('-'), W('4'), W('1'), W('3'),
    W('8'), W('-'), W('4'), W('F'), W('D'), W('4'), W('-'), W('B'), W('3'), W('E'), W('C'), W('-'), W('D'),
    W('B'), W('9'), W('9'), W('1'), W('3'), W('5'), W('E'), W('A'), W('E'), W('8'), W('6'), W('}'), W(0),
    /* {0519129B-586C-413B-AD97-714E914539AB} */
    W('{'), W('0'), W('5'), W('1'), W('9'), W('1'), W('2'), W('9'), W('B'), W('-'), W('5'), W('8'), W('6'),
    W('C'), W('-'), W('4'), W('1'), W('3'), W('B'), W('-'), W('A'), W('D'), W('9'), W('7'), W('-'), W('7'),
    W('1'), W('4'), W('E'), W('9'), W('1'), W('4'), W('5'), W('3'), W('9'), W('A'), W('B'), W('}'), W(0),
    /* {2652523E-F2ED-448D-85BE-ED940F934EB6} */
    W('{'), W('2'), W('6'), W('5'), W('2'), W('5'), W('2'), W('3'), W('E'), W('-'), W('F'), W('2'), W('E'),
    W('D'), W('-'), W('4'), W('4'), W('8'), W('D'), W('-'), W('8'), W('5'), W('B'), W('E'), W('-'), W('E'),
    W('D'), W('9'), W('4'), W('0'), W('F'), W('9'), W('3'), W('4'), W('E'), W('B'), W('6'), W('}'), W(0),
    W(0)
};
_Static_assert(sizeof(desc_ms_os_20) == MS_OS_20_LEN, "MS OS 2.0 descriptor length");
const uint16_t desc_ms_os_20_len = sizeof(desc_ms_os_20);

#define BOS_LEN (TUD_BOS_DESC_LEN + TUD_BOS_MICROSOFT_OS_DESC_LEN)
static const uint8_t desc_bos[] = {
    TUD_BOS_DESCRIPTOR(BOS_LEN, 1),
    TUD_BOS_MS_OS_20_DESCRIPTOR(MS_OS_20_LEN, ENT_MS_VENDOR_CODE),
};

uint8_t const *tud_descriptor_bos_cb(void)
{
    return desc_bos;
}
#endif /* BRIDGE_ENTERPRISE */

/* ------------------------------------------------------------------------- */
/* Device descriptor                                                         */
/* ------------------------------------------------------------------------- */

static const tusb_desc_device_t desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
#if BRIDGE_ENTERPRISE
    .bcdUSB = 0x0210, /* 2.1: has a BOS descriptor */
#else
    .bcdUSB = 0x0200,
#endif
    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,

    .idVendor = BRIDGE_USB_VID,
    .idProduct = BRIDGE_USB_PID,
    .bcdDevice = BRIDGE_USB_BCD_DEVICE,

    .iManufacturer = 0x01,
    .iProduct = 0x02,
    .iSerialNumber = 0x03,

    .bNumConfigurations = 0x01,
};

uint8_t const *tud_descriptor_device_cb(void)
{
    return (uint8_t const *) &desc_device;
}

/* ------------------------------------------------------------------------- */
/* Configuration descriptor                                                  */
/* ------------------------------------------------------------------------- */

#if BRIDGE_ENTERPRISE
/* Same interface and endpoint layout as the real device, plus diagnostics. */
#define EPNUM_DISPLAY  0x01
#define EPNUM_HID_OUT  0x03
#define EPNUM_HID_IN   0x82
#define EPNUM_DIAG_IN  0x84

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + 9 + 7 + TUD_HID_INOUT_DESC_LEN + TUD_HID_DESC_LEN)

static const uint8_t desc_configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, 3, 0, CONFIG_TOTAL_LEN, 0, 500),

    /* display: one bulk OUT endpoint */
    9, TUSB_DESC_INTERFACE, ENT_ITF_DISPLAY, 0, 1, TUSB_CLASS_VENDOR_SPECIFIC, 0, 0, 0,
    7, TUSB_DESC_ENDPOINT, EPNUM_DISPLAY, TUSB_XFER_BULK, U16_TO_U8S_LE(64), 0,

    TUD_HID_INOUT_DESCRIPTOR(ENT_ITF_HID, 0, HID_ITF_PROTOCOL_NONE, sizeof(desc_hid_report),
                             EPNUM_HID_OUT, EPNUM_HID_IN, CFG_TUD_HID_EP_BUFSIZE, 1),
    TUD_HID_DESCRIPTOR(ENT_ITF_DIAG, 0, HID_ITF_PROTOCOL_NONE, sizeof(desc_diag_report),
                       EPNUM_DIAG_IN, CFG_TUD_HID_EP_BUFSIZE, 100),
};
#else
#define EPNUM_HID_OUT 0x02
#define EPNUM_HID_IN  0x81

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_INOUT_DESC_LEN)

static const uint8_t desc_configuration[] = {
    /* config number, interface count, string index, total length, attribute, power in mA */
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, CONFIG_TOTAL_LEN, 0, 100),

    /* interface number, string index, protocol, report descriptor len,
     * EP out & in address, size & polling interval */
    TUD_HID_INOUT_DESCRIPTOR(0, 0, HID_ITF_PROTOCOL_NONE, sizeof(desc_hid_report),
                             EPNUM_HID_OUT, EPNUM_HID_IN, CFG_TUD_HID_EP_BUFSIZE, 1),
};
#endif

uint8_t const *tud_descriptor_configuration_cb(uint8_t index)
{
    (void) index;
    return desc_configuration;
}

/* ------------------------------------------------------------------------- */
/* String descriptors                                                        */
/* ------------------------------------------------------------------------- */

enum {
    STRID_LANGID = 0,
    STRID_MANUFACTURER,
    STRID_PRODUCT,
    STRID_SERIAL,
};

static uint16_t _desc_str[32 + 1];

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void) langid;
    size_t chr_count;

    switch (index) {
    case STRID_LANGID:
        _desc_str[1] = 0x0409; /* English (US) */
        chr_count = 1;
        break;

    case STRID_SERIAL: {
        char serial[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
        pico_get_unique_board_id_string(serial, sizeof(serial));
        chr_count = strlen(serial);
        for (size_t i = 0; i < chr_count; i++) {
            _desc_str[1 + i] = (uint16_t) serial[i];
        }
        break;
    }

    case STRID_MANUFACTURER:
    case STRID_PRODUCT: {
        const char *str = (index == STRID_MANUFACTURER) ? BRIDGE_USB_MANUFACTURER : BRIDGE_USB_PRODUCT;
        chr_count = strlen(str);
        if (chr_count > 32) {
            chr_count = 32;
        }
        for (size_t i = 0; i < chr_count; i++) {
            _desc_str[1 + i] = (uint16_t) str[i];
        }
        break;
    }

    default:
        return NULL;
    }

    /* first byte is length (including header), second byte is string type */
    _desc_str[0] = (uint16_t) ((TUSB_DESC_STRING << 8) | (2 * chr_count + 2));
    return _desc_str;
}
