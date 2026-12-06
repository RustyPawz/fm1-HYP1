#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal (from fm1-x0x)
# Copyright (C) 2026 RedtailWorks (Windows: SCSI pass-through; the double-click mode)
"""fm1_rescue: put stock firmware back on an FM-1 through the chip's own update mode (the
mask-ROM "UBOOT"), from Windows, a Mac or Linux, with no extra hardware.

Windows: no driver to install. The update mode is a USB disk to Windows, and the commands go to it through
Windows' own SCSI pass-through (as jl-uboot-tool's scsiio does, github.com/kagaimiq/jl-uboot-tool), which
needs an administrator. Built as FM-1-Unbricker.exe (PyInstaller, asking for the administrator itself):
double-click it with no arguments and it finds or downloads M-VAVE's firmware, waits for the FM-1, checks,
backs up and asks before it writes.

  FM-1-Unbricker.exe                                         # the double-click mode
  python fm1_rescue.py V15.fwsc V16.fwsc [--write]           # in an administrator's terminal

For an FM-1 whose firmware crashes at start-up, or one left in the chip's update mode (a firmware without an
update path, such as examples/hwtest). X0X 0.2-beta crashed at once, and after two failed
boots enters UBOOT, which shows up on USB as "WL80UBOOT1.00" (4C4A:8057). macOS then takes it for a
disk, upsets it, and it reboots into the crash a few seconds later; this script waits for it,
takes it away from macOS (hence sudo) and keeps it.

  python3 -m venv ~/fm1-rescue && ~/fm1-rescue/bin/pip install pyusb libusb-package
  sudo ~/fm1-rescue/bin/python fm1_rescue.py V15.fwsc V16.fwsc            # check and back up, write nothing
  sudo ~/fm1-rescue/bin/python fm1_rescue.py V15.fwsc V16.fwsc --write    # then write stock

The packages are M-VAVE's FM-1 firmware (m-vave.com/download, PC Firmware): only the exact files in STOCK
are accepted. Each version brings its own bootloader (M-UPGRADE rewrites the flash head when it installs
V16), and this script never writes the head, so it writes the version whose head the FM-1 already has:
give it every version you have, and it picks. The protocol and the write policy are FM-1-transporter's (github.com/kurogedelic/
FM-1-transporter, docs/PROTOCOL.md), which were verified on hardware:

  1. JieLi's flash loader (wl82loader.bin, from github.com/kagaimiq/jl-uboot-tool, downloaded
     and checked against its hash) is loaded into RAM and started;
  2. the chip key must be 980F and the flash 856014 (Puya P25Q80) or B36014 (UC25HQ80, the newer
     units'), both 1 MiB, or nothing is done;
  3. the whole flash is read and saved as a backup before anything else;
  4. the package whose head [0, 0x4000) equals the FM-1's is chosen (none: nothing is written);
  5. only 4 KiB sectors in [0x4000, end of its app area) that differ from it are written (V15's area
     ends at 0x93000, V16's at 0xA9000; the bootloader below 0x4000 and the device data above the area
     are never touched), each erased, written and read back;
  6. a final full read must equal the expected image; then the FM-1 restarts into stock.
"""
import argparse
import hashlib
import os
import struct
import sys
import time
import urllib.request

VID, PID = 0x4C4A, 0x8057
STOCK = {"db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a": "V15",    # FM-1_015
         "d017fb65e70aca97ee29d944470c3515a74581df5c0576bf70de917c7b2b61d5": "V16"}    # FM-1_016, 2026-10-23
LOADER_URL = ("https://raw.githubusercontent.com/kagaimiq/jl-uboot-tool/"
              "c32b28e7a04f873f526ba929cb1bae9f05442fe9/data/loaderblobs/usb/wl82loader.bin")
LOADER_SHA256 = "d41da6126760c9d66660bcc0cac8d27d221806c5e369a8036921efe68dca5376"
LOADER_ADDR, LOADER_ARG = 0x1C02000, 0x0001

FLASH_SIZE = 0x100000
FLASH_IDS = (0x856014, 0xB36014)     # Puya P25Q80 (stock), UC25HQ80 (newer units, fm1-base#35): both 1 MiB
APP_MAX = 0xE0000          # the .fwsc flash entry is raw flash [0, end): V15 0x93000, V16 0xA9000
WRITE_MIN = 0x4000         # flash header, SPL, isd_config: never written
SECTOR = 0x1000
IO = 512

# ROM UBOOT1.00
CMD_WRITE_MEMORY, CMD_READ_MEMORY, CMD_JUMP = 0xFB06, 0xFD07, 0xFB08
# loader
CMD_ERASE_SECTOR, CMD_WRITE_FLASH, CMD_READ_FLASH = 0xFB01, 0xFB04, 0xFD05
CMD_READ_KEY, CMD_GET_ONLINE_DEVICE, CMD_RUN_APP = 0xFC09, 0xFC0A, 0xFC0C


class Fail(Exception):
    pass


# ------------------------------------------------------------------ maths ---
def crc16(data, crc=0):
    """CRC-16/XMODEM (poly 0x1021, no reflection)"""
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


MAGIC = bytes([0xC3, 0xCF, 0xC0, 0xE8, 0xCE, 0xD2, 0xB0, 0xAE,
               0xC4, 0xE3, 0xA3, 0xAC, 0xD3, 0xF1, 0xC1, 0xD6])


def crc_cipher(buf):
    """JieLi's CrcDecode cipher, key 0xFFFFFFFF (in place)"""
    crc = crc16(b"\xFF\xFF", 0xFFFF)
    for i in range(len(buf)):
        crc = crc16(MAGIC[i % 16:i % 16 + 1], crc)
        buf[i] ^= crc & 0xFF


def enc(buf, key=0xFFFF):
    """JieLi ENC stream cipher (in place)"""
    for i in range(len(buf)):
        buf[i] ^= key & 0xFF
        key = ((key << 1) ^ (0x1021 if key & 0x8000 else 0)) & 0xFFFF


# ---------------------------------------------------------------- package ---
def package_flash_image(raw):
    """The .fwsc's type-0 entry: raw flash [0, the end of its app area). Layout as tools/fm1pkg_make.py writes it:
    the logical image is the .fwsc without the marker byte after each of its first 20 0x2F-byte
    blocks; it starts with a 0x40-byte header and a list of 0x50-byte entries, each ENC'd."""
    logical = bytearray()
    for i in range(20):
        logical += raw[i * 0x30:i * 0x30 + 0x2F]
    logical += raw[20 * 0x30:]
    hdr = bytearray(logical[0:0x40])
    enc(hdr)
    n = struct.unpack_from("<H", hdr, 8)[0]
    if hdr[16:22] != b"AC791N" or not 0 < n < 16:
        raise Fail("not an FM-1 package (header)")
    for i in range(n):
        e = bytearray(logical[0x40 + i * 0x50:0x40 + (i + 1) * 0x50])
        enc(e)
        typ, _, dcrc, _, off, size = struct.unpack_from("<HHHHII", e, 0)
        if typ == 0:
            data = bytes(logical[off:off + size])
            if len(data) != size or crc16(data) != dcrc:
                raise Fail("package flash entry: bad CRC")
            return data
    raise Fail("package has no flash entry")


# -------------------------------------------------------------- transport ---
class Bot:
    """USB mass storage bulk-only transport: one SCSI-style command per call."""

    def __init__(self, dev, usb):
        self.dev, self.usb, self.tag = dev, usb, 1
        cfg = dev.get_active_configuration() if self._configured() else None
        if cfg is None:
            dev.set_configuration()
            cfg = dev.get_active_configuration()
        intf = cfg[(0, 0)]
        self.intf = intf.bInterfaceNumber
        util = usb.util
        self.ep_out = util.find_descriptor(intf, custom_match=lambda e: util.endpoint_direction(
            e.bEndpointAddress) == util.ENDPOINT_OUT and util.endpoint_type(e.bmAttributes) == util.ENDPOINT_TYPE_BULK)
        self.ep_in = util.find_descriptor(intf, custom_match=lambda e: util.endpoint_direction(
            e.bEndpointAddress) == util.ENDPOINT_IN and util.endpoint_type(e.bmAttributes) == util.ENDPOINT_TYPE_BULK)
        if self.ep_out is None or self.ep_in is None:
            raise Fail("no bulk endpoints")
        util.claim_interface(dev, self.intf)

    def _configured(self):
        try:
            self.dev.get_active_configuration()
            return True
        except self.usb.core.USBError:
            return False

    def reset_recovery(self):
        """Bulk-only mass storage reset, then clear both halts (what a host does after a stall)."""
        try:
            self.dev.ctrl_transfer(0x21, 0xFF, 0, self.intf, None, timeout=2000)
        except self.usb.core.USBError:
            pass
        for ep in (self.ep_in, self.ep_out):
            try:
                self.dev.clear_halt(ep)
            except self.usb.core.USBError:
                pass

    def xfer(self, cdb, data_out=None, n_in=0, timeout=5000):
        tag = self.tag
        self.tag = (self.tag + 1) & 0xFFFFFFFF
        length = len(data_out) if data_out is not None else n_in
        flags = 0x80 if n_in else 0x00
        cbw = struct.pack("<4sIIBBB", b"USBC", tag, length, flags, 0, len(cdb)) + bytes(cdb).ljust(16, b"\0")
        self.ep_out.write(cbw, timeout)
        got = b""
        if data_out is not None and len(data_out):
            self.ep_out.write(bytes(data_out), timeout)
        elif n_in:
            got = bytes(self.ep_in.read(n_in, timeout))
        csw = bytes(self.ep_in.read(13, timeout))
        sig, ctag, _, status = struct.unpack("<4sIIB", csw)
        if sig != b"USBS" or ctag != tag:
            raise Fail(f"bad status block ({csw.hex()})")
        if status != 0:
            raise Fail(f"command failed (status {status})")
        return got


class WinScsi:
    """Windows: one SCSI command per DeviceIoControl(IOCTL_SCSI_PASS_THROUGH_DIRECT) on the disk Windows made
    of the update mode (PhysicalDriveN). The same calls as Bot."""

    IOCTL = 0x4D014
    OUT, IN, NONE = 0, 1, 2

    def __init__(self, path):
        import ctypes
        from ctypes import wintypes as w
        self.ct, self.path = ctypes, path

        class SPTD(ctypes.Structure):
            _fields_ = [("Length", w.USHORT), ("ScsiStatus", w.BYTE), ("PathId", w.BYTE), ("TargetId", w.BYTE),
                        ("Lun", w.BYTE), ("CdbLength", w.BYTE), ("SenseInfoLength", w.BYTE), ("DataIn", w.BYTE),
                        ("DataTransferLength", w.DWORD), ("TimeOutValue", w.DWORD), ("DataBuffer", ctypes.c_void_p),
                        ("SenseInfoOffset", w.DWORD), ("Cdb", w.BYTE * 16)]

        class WithSense(ctypes.Structure):
            _fields_ = [("sptd", SPTD), ("pad", w.DWORD), ("sense", w.BYTE * 32)]

        self.SPTD, self.WithSense = SPTD, WithSense
        k32 = ctypes.WinDLL("kernel32", use_last_error=True)
        self.CreateFileW = k32.CreateFileW
        self.CreateFileW.restype = w.HANDLE
        self.CreateFileW.argtypes = [w.LPCWSTR, w.DWORD, w.DWORD, ctypes.c_void_p, w.DWORD, w.DWORD, w.HANDLE]
        self.DeviceIoControl = k32.DeviceIoControl
        self.DeviceIoControl.restype = w.BOOL
        self.DeviceIoControl.argtypes = [w.HANDLE, w.DWORD, ctypes.c_void_p, w.DWORD, ctypes.c_void_p, w.DWORD,
                                         ctypes.POINTER(w.DWORD), ctypes.c_void_p]
        self.CloseHandle = k32.CloseHandle
        h = self.CreateFileW(path, 0xC0000000, 3, None, 3, 0, None)    # read | write, share both, open existing
        if h is None or h == w.HANDLE(-1).value:
            err = ctypes.get_last_error()
            raise PermissionError(path) if err == 5 else OSError(err, ctypes.FormatError(err), path)
        self.h = h

    def close(self):
        if self.h:
            self.CloseHandle(self.h)
            self.h = None

    def reset_recovery(self):
        pass                                                 # Windows' USB storage driver does its own

    def xfer(self, cdb, data_out=None, n_in=0, timeout=5000):
        ct = self.ct
        q = self.WithSense()
        t = q.sptd
        t.Length = ct.sizeof(self.SPTD)
        t.CdbLength = len(cdb)
        t.SenseInfoLength = 32
        t.SenseInfoOffset = self.WithSense.sense.offset
        t.TimeOutValue = max(1, (timeout + 999) // 1000)
        for i, b in enumerate(bytes(cdb)):
            t.Cdb[i] = b
        buf = None
        if data_out is not None and len(data_out):
            buf = ct.create_string_buffer(bytes(data_out), len(data_out))
            t.DataIn, t.DataTransferLength = self.OUT, len(data_out)
        elif n_in:
            buf = ct.create_string_buffer(n_in)
            t.DataIn, t.DataTransferLength = self.IN, n_in
        else:
            t.DataIn = self.NONE
        t.DataBuffer = ct.cast(buf, ct.c_void_p) if buf is not None else None
        got = ct.c_ulong(0)
        if not self.DeviceIoControl(self.h, self.IOCTL, ct.byref(q), ct.sizeof(q), ct.byref(q), ct.sizeof(q),
                                    ct.byref(got), None):
            err = ct.get_last_error()
            raise Fail(f"the FM-1 did not answer ({ct.FormatError(err).strip()})")
        if t.ScsiStatus != 0:
            raise Fail(f"command failed (status {t.ScsiStatus})")
        if n_in:
            if t.DataTransferLength < n_in:
                raise Fail(f"short read ({t.DataTransferLength} of {n_in})")
            return bytes(buf.raw[:n_in])
        return b""


def open_windows(timeout):
    """Wait for the update mode's disk: each PhysicalDriveN asked who it is (INQUIRY), WL82 UBOOT taken."""
    print("waiting for the FM-1 in update mode ...")
    t0, denied = time.time(), False
    while time.time() - t0 < timeout:
        for i in range(32):
            path = f"\\\\.\\PhysicalDrive{i}"
            try:
                dev = WinScsi(path)
            except PermissionError:
                denied = True
                continue
            except OSError:
                continue
            try:
                r = dev.xfer(bytes([0x12, 0, 0, 0, 36, 0]), n_in=36, timeout=2000)
                if r[8:16].decode(errors="replace").strip() == "WL82" and r[16:21] == b"UBOOT":
                    print(f"found it after {time.time() - t0:.1f} s ({path})")
                    return dev
            except Fail:
                pass
            dev.close()
        if denied:
            raise Fail("Windows refused: run it as an administrator (right-click, Run as administrator)")
        time.sleep(0.3)
    raise Fail("the FM-1 did not appear in update mode")


def cdb_for(cmd, args=b""):
    return (struct.pack(">H", cmd) + bytes(args)).ljust(16, b"\xFF")


# ----------------------------------------------------------------- device ---
class Uboot:
    def __init__(self, bot):
        self.bot = bot

    def inquiry(self):
        r = self.bot.xfer(bytes([0x12, 0, 0, 0, 36, 0]), n_in=36)
        return r[8:16].decode(errors="replace").strip(), r[16:32].decode(errors="replace").strip()

    def cmd(self, cmd, args=b""):
        r = self.bot.xfer(cdb_for(cmd, args), n_in=16)
        if struct.unpack(">H", r[0:2])[0] != cmd:
            raise Fail(f"command {cmd:04X} answered as {r[0:2].hex()}")
        return r[2:]

    def write_block(self, cmd, addr, data):
        args = struct.pack(">IH", addr, len(data)) + b"\0" + struct.pack("<H", crc16(data))
        self.bot.xfer(cdb_for(cmd, args), data_out=data)

    def start_loader(self, blob):
        for off in range(0, len(blob), IO):                  # shipped already ciphered: send raw
            self.write_block(CMD_WRITE_MEMORY, LOADER_ADDR + off, blob[off:off + IO])
        self.cmd(CMD_JUMP, struct.pack(">IH", LOADER_ADDR, LOADER_ARG))

    def chip(self):
        p = self.cmd(CMD_READ_KEY, struct.pack(">I", 0x00AC6900))
        k = bytearray([p[5], p[4]])
        crc_cipher(k)
        key = k[0] | k[1] << 8
        p = self.cmd(CMD_GET_ONLINE_DEVICE)
        return key, p[0], struct.unpack_from("<I", p, 2)[0]

    def read(self, addr, n):
        out = bytearray()
        while len(out) < n:
            k = min(IO, n - len(out))
            out += self.bot.xfer(cdb_for(CMD_READ_FLASH, struct.pack(">IH", addr + len(out), k)), n_in=k)
        return bytes(out)

    def write_sector(self, addr, data, end):
        if addr < WRITE_MIN or addr >= end or end > APP_MAX or addr % SECTOR or len(data) != SECTOR:
            raise Fail(f"refusing to write {addr:#x}")
        self.cmd(CMD_ERASE_SECTOR, struct.pack(">I", addr))
        for off in range(0, SECTOR, IO):
            self.write_block(CMD_WRITE_FLASH, addr + off, data[off:off + IO])
        if self.read(addr, SECTOR) != data:
            raise Fail(f"sector {addr:#07x} did not verify")

    def run_app(self):
        try:
            self.cmd(CMD_RUN_APP, struct.pack(">I", 1))
        except Exception:
            pass                                             # it may reset before it answers


# ------------------------------------------------------------------- flow ---
def rescue(dev, packages, loader, write, backup_dir, say=print, confirm=None):
    """Everything in one session: the FM-1 leaves UBOOT (and crashes again) as soon as it is let go.
    packages: [(name, flash image)], the stock versions to choose from by the FM-1's head."""
    vendor, product = dev.inquiry()
    say(f"  device: {vendor} {product}")
    if vendor != "WL82":
        raise Fail(f"not a WL82 UBOOT ({vendor!r})")
    dev.start_loader(loader)
    key, typ, fid = dev.chip()
    say(f"  chip key {key:04X}, flash type {typ}, id {fid:06X}")
    if (key, typ) != (0x980F, 3) or fid not in FLASH_IDS:
        raise Fail("this is not the FM-1's chip and flash (expected key 980F, type 3, id 856014 or B36014); "
                   "nothing written")
    say("  reading the whole flash ...")
    t0 = time.time()
    now = dev.read(0, FLASH_SIZE)
    path = os.path.join(backup_dir, time.strftime("fm1-backup-%Y%m%d-%H%M%S.bin"))
    with open(path, "wb") as f:
        f.write(now)
    say(f"  backup saved: {path} ({time.time() - t0:.1f} s)")
    match = [(n, im) for n, im in packages if im[:WRITE_MIN] == now[:WRITE_MIN]]
    if not match:
        raise Fail("the protected head of the flash is not " + " or ".join(n for n, _ in packages)
                   + "'s: not writing; send this output and the backup")
    name, image = match[0]
    end = len(image)
    say(f"  the FM-1's bootloader is {name}'s")
    diff = [a for a in range(WRITE_MIN, end, SECTOR) if image[a:a + SECTOR] != now[a:a + SECTOR]]
    say(f"  {len(diff)} of {end // SECTOR} firmware sectors differ from {name}")
    if not write and confirm is not None:
        write = keep_alive(dev, confirm)
    if not write:
        say(f"  check passed. Nothing written: run again with --write to put {name} back.")
        return False
    # high to low: X0X's start-up code (low in the app area: its watchdog and its crash counter,
    # which bring it back to update mode) is the last thing replaced if the write is cut short
    for i, a in enumerate(reversed(diff)):
        for attempt in range(3):
            try:
                dev.write_sector(a, image[a:a + SECTOR], end)
                break
            except Fail as e:
                if attempt == 2:
                    raise Fail(f"{e}; the FM-1 is still in update mode: run the script again")
        say(f"\r  writing {i + 1}/{len(diff)}", end="")
    say("")
    say("  final read ...")
    expect = image + now[end:]
    final = dev.read(0, FLASH_SIZE)
    if final != expect:
        bad = [a for a in range(0, FLASH_SIZE, SECTOR) if final[a:a + SECTOR] != expect[a:a + SECTOR]]
        raise Fail("final read differs in sectors " + " ".join(f"{a:#07x}" for a in bad)
                   + "; run the script again with --write")
    say(f"  flash now holds {name}. Restarting the FM-1 ...")
    dev.run_app()
    return True


def keep_alive(dev, confirm):
    """Ask while the loader is kept busy (it resets the chip after ~3 s without a command)."""
    import threading
    stop, lost = threading.Event(), []

    def run():
        while not stop.wait(1.0):
            try:
                dev.cmd(CMD_GET_ONLINE_DEVICE)
            except Exception as e:
                lost.append(e)
                return
    t = threading.Thread(target=run, daemon=True)
    t.start()
    try:
        answer = confirm()
    finally:
        stop.set()
        t.join()
    if lost:
        raise Fail(f"the FM-1 dropped out while waiting ({lost[0]}); run it again")
    return answer


def get_loader(path):
    if path:
        blob = open(path, "rb").read()
    else:
        print("downloading JieLi's flash loader (wl82loader.bin) ...")
        with urllib.request.urlopen(LOADER_URL, timeout=30) as r:
            blob = r.read()
    if hashlib.sha256(blob).hexdigest() != LOADER_SHA256:
        raise Fail("wl82loader.bin: unexpected contents")
    return blob


def backend(usb):
    """libusb: pip's libusb-package (no Homebrew needed), else the system's or Homebrew's"""
    try:
        import libusb_package
        b = libusb_package.get_libusb1_backend()
        if b is not None:
            return b
    except ImportError:
        pass
    import usb.backend.libusb1 as lb
    for path in (None, "/opt/homebrew/lib/libusb-1.0.dylib", "/usr/local/lib/libusb-1.0.dylib"):
        b = lb.get_backend() if path is None else (lb.get_backend(find_library=lambda _: path)
                                                   if os.path.exists(path) else None)
        if b is not None:
            return b
    raise Fail("libusb not found: pip install libusb-package")


def open_device(usb, timeout):
    """Wait for 4C4A:8057 and take it from macOS's mass storage driver."""
    print("waiting for the FM-1 in update mode (switch it on, or wait for it to cycle) ...")
    be = backend(usb)
    t0 = time.time()
    while time.time() - t0 < timeout:
        dev = usb.core.find(idVendor=VID, idProduct=PID, backend=be)
        if dev is not None:
            print(f"found it after {time.time() - t0:.1f} s")
            try:
                try:
                    if dev.is_kernel_driver_active(0):
                        dev.detach_kernel_driver(0)
                except (NotImplementedError, usb.core.USBError) as e:
                    if getattr(e, "errno", None) not in (None, 2):
                        print(f"  (could not detach macOS's driver: {e})")
                bot = Bot(dev, usb)
                try:
                    Uboot(bot).inquiry()
                except Exception:
                    bot.reset_recovery()
                return bot
            except Exception as e:
                print(f"  could not open it ({e}); waiting for the next cycle")
                time.sleep(1.0)
                continue
        time.sleep(0.02)
    raise Fail("the FM-1 did not appear in update mode")


def ask():
    print("\n  Everything checks out, and the backup is saved.")
    try:
        return input("  Type yes and press Return to put the stock firmware back: ").strip().lower() == "yes"
    except EOFError:
        return False


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("package", nargs="*", help="M-VAVE's FM-1 .fwsc files (V15, V16: every one you have); "
                                               "none: find or download them, and ask before writing")
    ap.add_argument("--write", action="store_true", help="write stock (without it: check and back up only)")
    ap.add_argument("--ask", action="store_true", help="after the check and the backup, ask before writing")
    ap.add_argument("--loader", help="a local wl82loader.bin instead of downloading it")
    ap.add_argument("--wait", type=float, default=120, help="seconds to wait for the FM-1 (default 120)")
    ap.add_argument("--tries", type=int, default=5, help="attempts if it drops out mid-way (default 5)")
    args = ap.parse_args()
    if not args.package:                             # the double-click mode
        args.package, args.ask, args.wait = fetch_stock(), True, max(args.wait, 300)
        print("\n  Now put the FM-1 in update mode: switch it on and hold OCT- and OCT+ together for 5 seconds")
        print("  (or, if it crashes at start-up, just plug it in and switch it on).\n")
    try:
        packages = []
        for path in args.package:
            raw = open(path, "rb").read()
            name = STOCK.get(hashlib.sha256(raw).hexdigest())
            if name is None:
                raise Fail(f"{path} is not one of M-VAVE's FM-1 packages ({', '.join(STOCK.values())}; sha256 mismatch)")
            image = package_flash_image(raw)
            if len(image) % SECTOR or not WRITE_MIN < len(image) <= APP_MAX:
                raise Fail(f"{path}: unexpected flash entry size")
            if all(name != n for n, _ in packages):
                packages.append((name, image))
        loader = get_loader(args.loader)
        backup_dir = os.path.dirname(os.path.abspath(args.package[0]))
        if sys.platform == "win32":
            return run_windows(args, packages, loader, backup_dir)
        if os.geteuid() != 0:
            raise Fail("run it with sudo: the system has to give the device up")
        try:
            import usb.core
            import usb.util
        except ImportError:
            raise Fail("pyusb is missing: ~/fm1-rescue/bin/pip install pyusb libusb-package")
        for attempt in range(1, args.tries + 1):
            bot = open_device(usb, args.wait)
            try:
                rescue(Uboot(bot), packages, loader, args.write, backup_dir,
                       say=lambda *a, **k: print(*a, **k, flush=True),
                       confirm=ask if args.ask else None)
                return 0
            except (Fail, usb.core.USBError) as e:
                print(f"\n  attempt {attempt}: {e}")
                if isinstance(e, Fail) and "not writing" in str(e) or "not the FM-1" in str(e):
                    return 1
            finally:
                try:
                    usb.util.dispose_resources(bot.dev)
                except Exception:
                    pass
        raise Fail("gave up; send this whole output")
    except Fail as e:
        print(f"fm1_rescue: {e}")
        return 1


def run_windows(args, packages, loader, backup_dir):
    for attempt in range(1, args.tries + 1):
        dev = open_windows(args.wait)
        try:
            rescue(Uboot(dev), packages, loader, args.write, backup_dir,
                   say=lambda *a, **k: print(*a, **k, flush=True),
                   confirm=ask if args.ask else None)
            return 0
        except Fail as e:
            print(f"\n  attempt {attempt}: {e}")
            if "not writing" in str(e) or "not the FM-1" in str(e):
                return 1
        finally:
            dev.close()
    raise Fail("gave up; send this whole output")


# M-VAVE's FM-1 firmware: V16 from M-VAVE, V15 (no longer there) from the Internet Archive (as fm1_rescue.sh)
MVAVE = "https://yms-file-store.oss-cn-hongkong.aliyuncs.com/software/firmware/FM-1.fwsc"
SOURCES = [("V16", MVAVE), ("V15", "https://web.archive.org/web/20261009203224id_/" + MVAVE)]


def fetch_stock():
    """Each stock version: a copy in ~/fm1-rescue, Downloads or the Desktop (found by its sha256), else downloaded.
    Returns their paths in ~/fm1-rescue (the backup goes there too)."""
    home = os.path.expanduser("~")
    work = os.path.join(home, "fm1-rescue")
    os.makedirs(work, exist_ok=True)
    want = {name: sha for sha, name in STOCK.items()}
    places = [work, os.path.join(home, "Downloads"), os.path.join(home, "Desktop")]
    if getattr(sys, "frozen", False):
        places.insert(0, os.path.dirname(sys.executable))
    out = []
    for name, url in SOURCES:
        dest = os.path.join(work, f"FM-1-{name}.fwsc")
        found = None
        for d in places:
            try:
                files = [os.path.join(d, f) for f in os.listdir(d) if f.lower().endswith(".fwsc")]
            except OSError:
                continue
            for f in files:
                try:
                    if os.path.getsize(f) < 4 << 20 and hashlib.sha256(open(f, "rb").read()).hexdigest() == want[name]:
                        found = f
                        break
                except OSError:
                    pass
            if found:
                break
        if found is None:
            print(f"downloading the stock firmware (M-VAVE's FM-1 {name}) ...")
            try:
                with urllib.request.urlopen(url, timeout=60) as r:
                    data = r.read()
            except Exception as e:
                print(f"  (could not get {name}: {e})")
                continue
            if hashlib.sha256(data).hexdigest() != want[name]:
                print(f"  (could not get {name}: not the expected file)")
                continue
            open(dest, "wb").write(data)
        elif os.path.abspath(found) != os.path.abspath(dest):
            open(dest, "wb").write(open(found, "rb").read())
        out.append(dest)
    if not out:
        raise SystemExit("fm1_rescue: could not get M-VAVE's firmware. Nothing was done; send this output.")
    print("stock firmware: " + ", ".join(out))
    return out


if __name__ == "__main__":
    code = main()
    if getattr(sys, "frozen", False):                # the .exe: keep the window open to read it
        try:
            input("\nPress Return to close this window.")
        except EOFError:
            pass
    sys.exit(code)
