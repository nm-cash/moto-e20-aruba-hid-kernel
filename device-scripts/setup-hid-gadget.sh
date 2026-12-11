#!/system/bin/sh
# Setup USB HID Keyboard Gadget (/dev/hidg0) on Moto e20 (aruba / Android 11)
# Run as root: setup-hid-gadget.sh [adb+hid|hid-only|ufp|dual|reset|status|test]
trap '' HUP
set -e

MODE="${1:-adb+hid}"
G="/config/usb_gadget/g1"
FUNC="$G/functions/hid.0"
CFG="$G/configs/b.1"
MUSB_SPEED="/sys/devices/platform/soc/soc:aon/64900000.usb/maximum_speed"

show_status() {
    echo "=== UDC ==="
    ls -la /sys/class/udc/ 2>/dev/null || true
    echo "Active UDC: $(cat "$G/UDC" 2>/dev/null || echo none)"
    echo "UDC speed: current=$(cat /sys/class/udc/*/current_speed 2>/dev/null) max=$(cat "$MUSB_SPEED" 2>/dev/null)"
    echo "=== Active config functions ==="
    ls -la "$CFG/" 2>/dev/null || true
    echo "=== HID function attrs ==="
    for f in protocol subclass no_out_endpoint report_length; do
        [ -f "$FUNC/$f" ] && echo "  $f=$(cat "$FUNC/$f" 2>/dev/null)"
    done
    echo "=== /dev/hidg* ==="
    ls -laZ /dev/hidg* 2>/dev/null || echo "No /dev/hidg* node found"
    echo "=== USB-C port_type ==="
    cat /sys/class/typec/port0/port_type 2>/dev/null || true
    echo "=== USB props ==="
    echo "  sys.usb.config=$(getprop sys.usb.config) persist=$(getprop persist.sys.usb.config) adb_enabled=$(settings get global adb_enabled 2>/dev/null)"
}

send_test() {
    if [ ! -e /dev/hidg0 ]; then
        echo "[!] /dev/hidg0 does not exist. Run: $0 adb+hid"
        exit 1
    fi
    echo "[*] Sending 'hi' + Enter to /dev/hidg0 in 2 seconds..."
    sleep 2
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

force_dual() {
    # Switch USB-C port back to Dual-Role (DRP) for OTG / USB-C Ethernet / passive hubs
    for p in /sys/class/typec/port*; do
        [ -d "$p" ] || continue
        [ -w "$p/port_type" ] && echo "dual" > "$p/port_type" 2>/dev/null || true
    done
    echo "[+] Requested USB-C Dual-Role (DRP) mode"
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
    ufp|sink)
        force_ufp
        exit 0
        ;;
    dual|drp)
        force_dual
        exit 0
        ;;
    reset)
        # Restore High-Speed (USB_SPEED_HIGH=3) & stock Android ADB USB profile
        [ -w "$MUSB_SPEED" ] && echo 3 > "$MUSB_SPEED" 2>/dev/null || true
        echo 0x0200 > "$G/bcdUSB" 2>/dev/null || true
        echo 500 > "$CFG/MaxPower" 2>/dev/null || true
        echo 0xc0 > "$CFG/bmAttributes" 2>/dev/null || true
        echo "Unisoc" > "$G/strings/0x409/manufacturer" 2>/dev/null || true
        echo "Unisoc Phone" > "$G/strings/0x409/product" 2>/dev/null || true
        for p in /sys/class/typec/port*; do
            [ -w "$p/port_type" ] && echo "dual" > "$p/port_type" 2>/dev/null || true
        done
        settings put global adb_enabled 1 2>/dev/null || true
        setprop persist.sys.usb.config adb
        setprop sys.usb.configfs 1
        setprop sys.usb.config none
        sleep 1
        setprop sys.usb.config adb
        echo "[+] Restored stock Android USB (adb, high-speed)"
        exit 0
        ;;
    adb+hid|hid-only)
        ;;
    *)
        echo "Usage: $0 [adb+hid|hid-only|ufp|dual|reset|status|test]"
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

rebind_udc() {
    if [ -z "$(cat "$G/UDC" 2>/dev/null)" ] && [ -n "$UDC" ]; then
        echo "$UDC" > "$G/UDC" 2>/dev/null || true
    fi
}
trap rebind_udc EXIT

# 1. Configure USB persistence properties BEFORE touching configfs so Android's
#    UsbDeviceManager does NOT clobber hid-only back to adb+gser when the PC reboots (VBUS toggle).
if [ "$MODE" = "hid-only" ]; then
    OLD_ADB="$(settings get global adb_enabled 2>/dev/null | tr -d '\r')"
    settings put global adb_enabled 0 2>/dev/null || true
    setprop persist.sys.usb.config hid
    setprop sys.usb.config hid
    stop adbd 2>/dev/null || true
    # Wait for Android UsbDeviceManager to finish its async sys.usb.config=none cleanup
    if [ "$OLD_ADB" = "1" ]; then
        sleep 1
    fi
else
    settings put global adb_enabled 1 2>/dev/null || true
    setprop persist.sys.usb.config adb
    setprop sys.usb.config hid,adb
    start adbd 2>/dev/null || true
    # Wait briefly for functionfs adb endpoints if adbd was previously stopped
    i=0
    while [ "$(getprop sys.usb.ffs.ready)" != "1" ] && [ "$i" -lt 20 ]; do
        sleep 0.1
        i=$((i + 1))
    done
fi

# 2. Detach UDC and unlink ALL existing functions FIRST so hid.0 refcnt drops to 0
#    (required before writing no_out_endpoint / protocol / subclass / report_desc).
echo "" > "$G/UDC" 2>/dev/null || echo "none" > "$G/UDC" 2>/dev/null || true
for f in "$CFG"/f* "$CFG"/hid.*; do
    [ -L "$f" ] && rm -f "$f"
done

# 3. Configure HID Boot Keyboard function (strict USB HID 1.11 Boot Protocol, 1 IN endpoint)
mkdir -p "$FUNC"
echo 1 > "$FUNC/protocol" 2>/dev/null || true
echo 1 > "$FUNC/subclass" 2>/dev/null || true
echo 1 > "$FUNC/no_out_endpoint" 2>/dev/null || true
echo 8 > "$FUNC/report_length" 2>/dev/null || true
# Standard 63-byte USB HID Boot Keyboard Report Descriptor
printf '\x05\x01\x09\x06\xa1\x01\x05\x07\x19\xe0\x29\xe7\x15\x00\x25\x01\x75\x01\x95\x08\x81\x02\x95\x01\x75\x08\x81\x03\x95\x05\x75\x01\x05\x08\x19\x01\x29\x05\x91\x02\x95\x01\x75\x03\x91\x03\x95\x06\x75\x08\x15\x00\x25\x65\x05\x07\x19\x00\x29\x65\x81\x00\xc0' > "$FUNC/report_desc" 2>/dev/null || true

# 4. Apply mode-specific USB speed, power budget, and descriptors
if [ "$MODE" = "hid-only" ]; then
    # Pure BIOS/UEFI/GRUB USB 1.1 Full-Speed Boot Keyboard:
    #   - USB_SPEED_FULL (2 = 12 Mbps), bcdUSB=0x0110, bInterval=10ms, bNumEndpoints=1 (IN only)
    #   - Bus-Powered (0x80), MaxPower=100 mA (never trips BIOS hub power budget alongside a physical keyboard)
    #   - No MS OS descriptors, Interface 0 = HID Boot Keyboard (03/01/01)
    [ -w "$MUSB_SPEED" ] && echo 2 > "$MUSB_SPEED" 2>/dev/null || true
    echo 0 > "$G/os_desc/use" 2>/dev/null || true
    echo 0x0110 > "$G/bcdUSB" 2>/dev/null || true
    echo 0x00 > "$G/bDeviceClass" 2>/dev/null || true
    echo 0x00 > "$G/bDeviceSubClass" 2>/dev/null || true
    echo 0x00 > "$G/bDeviceProtocol" 2>/dev/null || true
    echo 0x1d6b > "$G/idVendor" 2>/dev/null || true
    echo 0x0104 > "$G/idProduct" 2>/dev/null || true
    echo 0x0100 > "$G/bcdDevice" 2>/dev/null || true
    echo "Generic" > "$G/strings/0x409/manufacturer" 2>/dev/null || true
    echo "USB Keyboard" > "$G/strings/0x409/product" 2>/dev/null || true
    echo 100 > "$CFG/MaxPower" 2>/dev/null || true
    echo 0xa0 > "$CFG/bmAttributes" 2>/dev/null || true
    ln -s "$FUNC" "$CFG/f1"
    echo "USB Keyboard" > "$CFG/strings/0x409/configuration" 2>/dev/null || true
else
    # High-Speed composite ADB + HID for OS use & development
    [ -w "$MUSB_SPEED" ] && echo 3 > "$MUSB_SPEED" 2>/dev/null || true
    echo 0x0200 > "$G/bcdUSB" 2>/dev/null || true
    echo 0x00 > "$G/bDeviceClass" 2>/dev/null || true
    echo 0x00 > "$G/bDeviceSubClass" 2>/dev/null || true
    echo 0x00 > "$G/bDeviceProtocol" 2>/dev/null || true
    echo 0x18d1 > "$G/idVendor" 2>/dev/null || true
    echo 0x4ee7 > "$G/idProduct" 2>/dev/null || true
    echo 500 > "$CFG/MaxPower" 2>/dev/null || true
    echo 0xc0 > "$CFG/bmAttributes" 2>/dev/null || true
    ln -s "$G/functions/ffs.adb" "$CFG/f1"
    ln -s "$FUNC" "$CFG/f2"
    echo "adb_hid" > "$CFG/strings/0x409/configuration" 2>/dev/null || true
fi

# 5. Force USB-C UFP/Sink role, rebind UDC, and sync sys.usb.state
force_ufp
echo "$UDC" > "$G/UDC"
if [ "$MODE" = "hid-only" ]; then
    setprop sys.usb.state hid
else
    setprop sys.usb.state hid,adb
fi

# 6. Wait briefly and restrict /dev/hidg0 to root-only (0600)
sleep 1
if [ -e /dev/hidg0 ]; then
    chmod 0600 /dev/hidg0
    echo "[+] SUCCESS: /dev/hidg0 is ready (mode=$MODE, root-only 0600)"
    ls -laZ /dev/hidg0
else
    echo "[!] /dev/hidg0 did not appear. Check dmesg | grep -i -E 'hid|gadget|udc|configfs'"
    exit 1
fi
