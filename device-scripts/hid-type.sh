#!/system/bin/sh
# Minimal pure-sh US-layout USB HID keyboard typer for /dev/hidg0 testing on Android
# Usage: su -c 'sh /data/local/tmp/hid-type.sh "Hello123!"'
set -e

DEV="/dev/hidg0"
TEXT="${1:-}"

if [ ! -e "$DEV" ]; then
    echo "[!] $DEV not found. Run setup-hid-gadget.sh first." >&2
    exit 1
fi

if [ -z "$TEXT" ]; then
    echo "Usage: $0 \"text to type\"" >&2
    exit 1
fi

send_key() {
    # $1 = modifier hex (e.g. 00 or 02 for LShift), $2 = keycode hex
    printf "\\x$1\\x00\\x$2\\x00\\x00\\x00\\x00\\x00" > "$DEV"
    printf '\x00\x00\x00\x00\x00\x00\x00\x00' > "$DEV"
}

i=1
len=${#TEXT}
while [ "$i" -le "$len" ]; do
    ch="$(printf '%s' "$TEXT" | cut -c "$i")"
    case "$ch" in
        a) send_key 00 04 ;; b) send_key 00 05 ;; c) send_key 00 06 ;; d) send_key 00 07 ;;
        e) send_key 00 08 ;; f) send_key 00 09 ;; g) send_key 00 0a ;; h) send_key 00 0b ;;
        i) send_key 00 0c ;; j) send_key 00 0d ;; k) send_key 00 0e ;; l) send_key 00 0f ;;
        m) send_key 00 10 ;; n) send_key 00 11 ;; o) send_key 00 12 ;; p) send_key 00 13 ;;
        q) send_key 00 14 ;; r) send_key 00 15 ;; s) send_key 00 16 ;; t) send_key 00 17 ;;
        u) send_key 00 18 ;; v) send_key 00 19 ;; w) send_key 00 1a ;; x) send_key 00 1b ;;
        y) send_key 00 1c ;; z) send_key 00 1d ;;
        A) send_key 02 04 ;; B) send_key 02 05 ;; C) send_key 02 06 ;; D) send_key 02 07 ;;
        E) send_key 02 08 ;; F) send_key 02 09 ;; G) send_key 02 0a ;; H) send_key 02 0b ;;
        I) send_key 02 0c ;; J) send_key 02 0d ;; K) send_key 02 0e ;; L) send_key 02 0f ;;
        M) send_key 02 10 ;; N) send_key 02 11 ;; O) send_key 02 12 ;; P) send_key 02 13 ;;
        Q) send_key 02 14 ;; R) send_key 02 15 ;; S) send_key 02 16 ;; T) send_key 02 17 ;;
        U) send_key 02 18 ;; V) send_key 02 19 ;; W) send_key 02 1a ;; X) send_key 02 1b ;;
        Y) send_key 02 1c ;; Z) send_key 02 1d ;;
        1) send_key 00 1e ;; 2) send_key 00 1f ;; 3) send_key 00 20 ;; 4) send_key 00 21 ;;
        5) send_key 00 22 ;; 6) send_key 00 23 ;; 7) send_key 00 24 ;; 8) send_key 00 25 ;;
        9) send_key 00 26 ;; 0) send_key 00 27 ;;
        '!') send_key 02 1e ;; '@') send_key 02 1f ;; '#') send_key 02 20 ;; '$') send_key 02 21 ;;
        '%') send_key 02 22 ;; '^') send_key 02 23 ;; '&') send_key 02 24 ;; '*') send_key 02 25 ;;
        '(') send_key 02 26 ;; ')') send_key 02 27 ;;
        ' ') send_key 00 2c ;; '-') send_key 00 2d ;; '_') send_key 02 2d ;; '=') send_key 00 2e ;;
        '+') send_key 02 2e ;; '[') send_key 00 2f ;; '{') send_key 02 2f ;; ']') send_key 00 30 ;;
        '}') send_key 02 30 ;; ';') send_key 00 33 ;; ':') send_key 02 33 ;; ',') send_key 00 36 ;;
        '<') send_key 02 36 ;; '.') send_key 00 37 ;; '>') send_key 02 37 ;; '/') send_key 00 38 ;;
        '?') send_key 02 38 ;;
    esac
    i=$((i + 1))
done
