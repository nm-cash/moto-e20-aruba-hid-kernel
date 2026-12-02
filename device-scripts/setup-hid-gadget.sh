#!/system/bin/sh
# Setup USB HID Keyboard Gadget (/dev/hidg0) on Moto e20 (aruba / Android 11)
# Run as root (su -c 'sh /data/local/tmp/setup-hid-gadget.sh [adb+hid|hid-only|status|test]')
trap '' HUP
set -e

MODE="${1:-adb+hid}"
G="/config/usb_gadget/g1"
FUNC="$G/functions/hid.0"
CFG="$G/configs/b.1"

show_status() {
    echo "=== UDC ==="
    ls -la /sys/class/udc/ 2>/dev/null || true
    echo "Active UDC: $(cat "$G/UDC" 2>/dev/null || echo none)"
    echo "=== Active config functions ==="
    ls -la "$CFG/" 2>/dev/null || true
    echo "=== /dev/hidg* ==="
    ls -laZ /dev/hidg* 2>/dev/null || echo "No /dev/hidg* node found"
    echo "=== USB-C port_type ==="
    cat /sys/class/typec/port0/port_type 2>/dev/null || true
}

send_test() {
    if [ ! -e /dev/hidg0 ]; then
        echo "[!] /dev/hidg0 does not exist. Run: $0 adb+hid"
        exit 1
    fi
    echo "[*] Sending 'hi' + Enter to /dev/hidg0 in 2 seconds..."
    sleep 2
    # HID Usage IDs: h=0x0b, i=0x0c, Enter=0x28
    printf '\x00\x00\x0b\x00\x00\x00\x00\x00' > /dev/hidg0
    printf '\x00\x00\x00\x00\x00\x00\x00\x00' > /dev/hidg0
    printf '\x00\x00\x0c\x00\x00\x00\x00\x00' > /dev/hidg0
    printf '\x00\x00\x00\x00\x00\x00\x00\x00' > /dev/hidg0
    printf '\x00\x00\x28\x00\x00\x00\x00\x00' > /dev/hidg0
    printf '\x00\x00\x00\x00\x00\x00\x00\x00' > /dev/hidg0
    echo "[+] Test keystrokes sent."
}

force_ufp() {
    # Force USB-C Dual-Role port into Peripheral/Device (UFP/Sink) role for C-to-C connections
    for p in /sys/class/typec/port*; do
        [ -d "$p" ] || continue
        [ -w "$p/port_type" ] && echo "sink" > "$p/port_type" 2>/dev/null || true
        [ -w "$p/data_role" ] && echo "device" > "$p/data_role" 2>/dev/null || true
        [ -w "$p/power_role" ] && echo "sink" > "$p/power_role" 2>/dev/null || true
    done
    for p in /sys/class/dual_role_usb/*; do
        [ -d "$p" ] || continue
        [ -w "$p/data_role" ] && echo "ufp" > "$p/data_role" 2>/dev/null || true
        [ -w "$p/power_role" ] && echo "sink" > "$p/power_role" 2>/dev/null || true
    done
    echo "[+] Requested USB-C Peripheral (UFP/sink) role"
}

case "$MODE" in
    status)
        show_status
        exit 0
        ;;
    test)
        send_test
        exit 0
        ;;
    ufp)
        force_ufp
        exit 0
        ;;
    reset)
        for p in /sys/class/typec/port*; do
            [ -w "$p/port_type" ] && echo "dual" > "$p/port_type" 2>/dev/null || true
        done
        setprop sys.usb.configfs 1
        setprop sys.usb.config none
        sleep 1
        setprop sys.usb.config adb
        echo "[+] Restored stock Android USB (adb)"
        exit 0
        ;;
    adb+hid|hid-only)
        ;;
    *)
        echo "Usage: $0 [adb+hid|hid-only|ufp|reset|status|test]"
        exit 1
        ;;
esac

if [ ! -d "$G" ]; then
    echo "[!] ConfigFS gadget directory $G not found. Is configfs mounted?"
    mount | grep configfs || true
    exit 1
fi

UDC="$(ls /sys/class/udc | head -n 1)"
if [ -z "$UDC" ]; then
    echo "[!] No UDC found in /sys/class/udc"
    exit 1
fi
echo "[*] Using UDC: $UDC"

# 1. Prevent Android's vendor init.ums9230_4h10_go.usb.rc from overwriting f2->hid.0
# Always ensure UDC is rebound even if an intermediate command fails
rebind_udc() {
    if [ -z "$(cat "$G/UDC" 2>/dev/null)" ] && [ -n "$UDC" ]; then
        echo "$UDC" > "$G/UDC" 2>/dev/null || true
    fi
}
trap rebind_udc EXIT

if [ "$MODE" = "hid-only" ]; then
    setprop sys.usb.config hid
else
    setprop sys.usb.config hid,adb
fi

# 2. Prepare HID keyboard function before detaching UDC (keeps swap atomic <10ms)
mkdir -p "$FUNC"
echo 1 > "$FUNC/protocol" 2>/dev/null || true
echo 1 > "$FUNC/subclass" 2>/dev/null || true
echo 8 > "$FUNC/report_length" 2>/dev/null || true
# Standard 63-byte USB HID Boot Keyboard Report Descriptor (63 bytes)
printf '\x05\x01\x09\x06\xa1\x01\x05\x07\x19\xe0\x29\xe7\x15\x00\x25\x01\x75\x01\x95\x08\x81\x02\x95\x01\x75\x08\x81\x03\x95\x05\x75\x01\x05\x08\x19\x01\x29\x05\x91\x02\x95\x01\x75\x03\x91\x03\x95\x06\x75\x08\x15\x00\x25\x65\x05\x07\x19\x00\x29\x65\x81\x00\xc0' > "$FUNC/report_desc" 2>/dev/null || true

# 3. Detach UDC, swap config links (plain ln -s; configfs forbids rename()), and rebind immediately
echo "" > "$G/UDC" 2>/dev/null || echo "none" > "$G/UDC" 2>/dev/null || true

if [ "$MODE" = "hid-only" ]; then
    for f in "$CFG"/f* "$CFG"/hid.*; do
        [ -L "$f" ] && rm -f "$f"
    done
    # Pure UEFI/BIOS-friendly USB Boot Keyboard descriptors (Interface 0 only, no MS OS desc)
    echo 0 > "$G/os_desc/use" 2>/dev/null || true
    echo 0x0200 > "$G/bcdUSB" 2>/dev/null || true
    echo 0x00 > "$G/bDeviceClass" 2>/dev/null || true
    echo 0x00 > "$G/bDeviceSubClass" 2>/dev/null || true
    echo 0x00 > "$G/bDeviceProtocol" 2>/dev/null || true
    echo 0x1d6b > "$G/idVendor" 2>/dev/null || true
    echo 0x0104 > "$G/idProduct" 2>/dev/null || true
    ln -s "$FUNC" "$CFG/f1"
    echo "hid" > "$CFG/strings/0x409/configuration" 2>/dev/null || true
else
    rm -f "$CFG/f2" "$CFG/f3" "$CFG/f4" "$CFG/hid.0"
    [ -L "$CFG/f1" ] || ln -s "$G/functions/ffs.adb" "$CFG/f1"
    ln -s "$FUNC" "$CFG/f2"
    echo "adb_hid" > "$CFG/strings/0x409/configuration" 2>/dev/null || true
fi

# 4. Rebind UDC, request UFP role if on C-to-C DRP link, and sync sys.usb.state
force_ufp
echo "$UDC" > "$G/UDC"
if [ "$MODE" = "hid-only" ]; then
    setprop sys.usb.state hid
else
    setprop sys.usb.state hid,adb
fi

# 6. Wait briefly and relax permissions on /dev/hidg0 for userland apps (e.g. KeePassDX / HID helper)
sleep 1
if [ -e /dev/hidg0 ]; then
    chmod 0666 /dev/hidg0
    echo "[+] SUCCESS: /dev/hidg0 is ready (mode=$MODE)"
    ls -laZ /dev/hidg0
else
    echo "[!] /dev/hidg0 did not appear. Check dmesg | grep -i -E 'hid|gadget|udc|configfs'"
    exit 1
fi
