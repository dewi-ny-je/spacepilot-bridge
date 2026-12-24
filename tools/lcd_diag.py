"""Diagnostics for the spacepilot_enterprise firmware (Windows, no dependencies).

    lcd_diag.py              status
    lcd_diag.py invert       swap black and white on the SpacePilot
    lcd_diag.py pattern      show the test pattern
    lcd_diag.py redraw       send the whole screen again
    lcd_diag.py bootloader   restart the board as the RPI-RP2 drive
    lcd_diag.py dump FILE    save the last picture 3DxWare sent (SpaceLCD .bulk format)
    lcd_diag.py show         print the SpacePilot's screen contents as text
    lcd_diag.py keys [SEC]   show the raw numbers of the keys you press
"""
import ctypes
import struct
import subprocess
import sys
import time
from ctypes import wintypes as w

k = ctypes.WinDLL("kernel32", use_last_error=True)
hid = ctypes.WinDLL("hid", use_last_error=True)
k.CreateFileW.restype = w.HANDLE
k.CreateFileW.argtypes = [w.LPCWSTR, w.DWORD, w.DWORD, w.LPVOID, w.DWORD, w.DWORD, w.HANDLE]
for f in (hid.HidD_GetFeature, hid.HidD_SetFeature):
    f.argtypes = [w.HANDLE, w.LPVOID, w.ULONG]
    f.restype = w.BOOLEAN


def open_diag():
    ids = subprocess.run(
        ["powershell", "-NoProfile", "-Command",
         "(Get-PnpDevice -PresentOnly | ? InstanceId -like 'HID\\VID_256F&PID_C633&MI_02*').InstanceId"],
        capture_output=True, text=True).stdout.split()
    if not ids:
        sys.exit("spacepilot_enterprise not found on USB")
    path = "\\\\?\\" + ids[0].replace("\\", "#") + "#{4d1e55b2-f16f-11cf-88cb-001111000030}"
    h = k.CreateFileW(path, 0, 3, None, 3, 0, None)
    if h in (None, ctypes.c_void_p(-1).value):
        sys.exit(f"cannot open the diagnostics interface, error {ctypes.get_last_error()}")
    return h


def get(h, rid):
    b = ctypes.create_string_buffer(bytes([rid]) + bytes(63), 64)
    if not hid.HidD_GetFeature(h, b, 64):
        sys.exit(f"read failed, error {ctypes.get_last_error()}")
    return b.raw[1:]


def put(h, rid, data):
    b = ctypes.create_string_buffer(bytes([rid]) + data.ljust(63, b"\0"), 64)
    if not hid.HidD_SetFeature(h, b, 64):
        sys.exit(f"write failed, error {ctypes.get_last_error()}")


def peek(h, what, size):
    out = b""
    while len(out) < size:
        put(h, 2, struct.pack("<BH", what, len(out)))
        out += get(h, 2)
    return out[:size]


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else "status"
    h = open_diag()
    simple = {"invert": b"SPi", "pattern": b"SPt", "redraw": b"SPr", "bootloader": b"SPb"}
    if cmd in simple:
        put(h, 1, simple[cmd])
        print("ok")
    elif cmd == "dump":
        header = peek(h, 1, 512)
        size = struct.unpack_from("<H", header, 2)[0]
        with open(sys.argv[2], "wb") as f:
            f.write(header + peek(h, 2, size))
        print(f"{512 + size} bytes")
    elif cmd == "show":
        fb = peek(h, 0, 240 * 8)
        for y in range(0, 64, 2):
            print("".join(" ▀▄█"[(fb[y // 8 * 240 + x] >> (y % 8) & 1) | (fb[y // 8 * 240 + x] >> (y % 8 + 1) & 1) << 1]
                          for x in range(240)))
    elif cmd == "keys":
        seconds = float(sys.argv[2]) if len(sys.argv) > 2 else 40
        print(f"Press the keys one at a time, you have {seconds:.0f} seconds", flush=True)
        names = ["1", "2", "3", "4", "5", "6", "T", "L", "R", "F", "Esc", "Alt", "Shift", "Ctrl", "Fit",
                 "Panel", "+", "-", "Dom", "3D Lock", "Config"]
        seen = peek(h, 3, 66)[0]
        raw_seen = peek(h, 4, 65)[0]
        end = time.time() + seconds
        while time.time() < end:
            log = peek(h, 3, 66)
            while seen != log[0]:
                bit, dst = log[2 + 2 * (seen % 32):][:2]
                to = {0xFF: "nothing", 0xF0: "speed up", 0xF1: "speed down"}.get(dst, f"Enterprise key {dst + 1}")
                print(f"raw {bit:2d} (assumed: {names[bit] if bit < len(names) else '?'}) -> {to}; "
                      f"speed {log[1] * 10}%", flush=True)
                seen = (seen + 1) & 0xFF
            raw = peek(h, 4, 65)
            while raw_seen != raw[0]:
                e = raw[1 + 8 * (raw_seen % 8):][:8]
                print(f"    message {e[0]} bytes: {e[1:1 + min(e[0], 7)].hex(' ')}", flush=True)
                raw_seen = (raw_seen + 1) & 0xFF
            time.sleep(0.02)
    elif cmd == "status":
        s = get(h, 1)
        (magic, ver, src, sp, dis, inv, grid, rx, raw, ok, bad, fok, fbad, resync, eff, pos) = \
            struct.unpack_from("<2s6B4I3H2B", s)
        if magic != b"SP":
            sys.exit("unexpected answer: " + s.hex())
        print(f"SpacePilot attached: {bool(src)} (LCD model: {bool(sp)}), inverted: {bool(inv)}")
        print(f"LCD reports to SpacePilot: {ok} ok, {bad} failed{', GAVE UP' if dis else ''}")
        print(f"From 3DxWare: {rx} bytes, {fok} pictures ok, {fbad} bad, {resync} resyncs")
        print(f"Last picture: effect 0x{eff:02x}, {raw} bytes unpacked, key page: {bool(grid)}")
        off = struct.calcsize("<2s6B4I3H2B")
        kinds = {2: "out", 3: "set feature", 0x83: "get feature", 0x81: "get input", 0x82: "get out", 0: "out"}
        for i in range(8):
            t, rid, v = s[off + 3 * ((pos + i) % 8):][:3]
            if t or rid:
                print(f"  {kinds.get(t, hex(t))} report 0x{rid:02x} value 0x{v:02x}")
    else:
        sys.exit(__doc__)


main()
