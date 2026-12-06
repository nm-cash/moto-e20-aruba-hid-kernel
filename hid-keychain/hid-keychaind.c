/*
 * hid-keychaind — Standalone freestanding ARM64 static loopback-only (127.0.0.1:8787)
 * Moto e20 (aruba) v3 Control & USB HID Keychain Server:
 *   - Tab 1 (Keychain): LATAM / ES / US USB HID Keyboard + 5-120ms delay slider + Gadget/UFP controls
 *   - Tab 2 (Radios):   Kernel Air-Gap Kill-Switch (/sys/kernel/aruba_airgap/)
 *   - Tab 3 (Bateria):  Adaptive 80% Power-Path Bypass + 14d/10-cycle 100% Calibration + SoH Telemetry
 *
 * Build:
 *   clang --target=aarch64-linux-gnu -O2 -nostdlib -static -fuse-ld=ld.lld -o hid-keychaind hid-keychaind.c
 */

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long      u64;
typedef long               i64;

/* Linux ARM64 syscall numbers */
#define SYS_faccessat    48
#define SYS_openat       56
#define SYS_close        57
#define SYS_read         63
#define SYS_write        64
#define SYS_ppoll        73
#define SYS_exit         93
#define SYS_nanosleep    101
#define SYS_clock_gettime 113
#define SYS_rt_sigaction 134
#define SYS_socket       198
#define SYS_bind         200
#define SYS_listen       201
#define SYS_accept       202
#define SYS_setsockopt   208
#define SYS_clone        220
#define SYS_execve       221
#define SYS_wait4        260

#define AT_FDCWD         (-100)
#define O_RDONLY         0
#define O_WRONLY         1
#define O_CREAT          0100
#define O_TRUNC          01000
#define F_OK             0

#define AF_INET          2
#define SOCK_STREAM      1
#define SOL_SOCKET       1
#define SO_REUSEADDR     2
#define POLLIN           0x0001
#define SIGPIPE          13
#define SIGCHLD          17
#define SIG_IGN          ((void *)1)
#define CLOCK_REALTIME   0

#define PORT_NUM         8787
#define STATE_PATH       "/data/adb/aruba-health.conf"

struct sockaddr_in {
    u16 sin_family;
    u16 sin_port;
    u32 sin_addr;
    u8  sin_zero[8];
};

struct timespec {
    i64 tv_sec;
    i64 tv_nsec;
};

struct pollfd {
    int fd;
    short events;
    short revents;
};

struct k_sigaction {
    void *handler;
    u64 flags;
    void *restorer;
    u64 mask;
};

static inline i64 sc6(u64 nr, u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5) {
    register u64 x8 __asm__("x8") = nr;
    register u64 x0 __asm__("x0") = a0;
    register u64 x1 __asm__("x1") = a1;
    register u64 x2 __asm__("x2") = a2;
    register u64 x3 __asm__("x3") = a3;
    register u64 x4 __asm__("x4") = a4;
    register u64 x5 __asm__("x5") = a5;
    __asm__ volatile("svc #0"
                     : "+r"(x0)
                     : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5)
                     : "memory");
    return (i64)x0;
}

static inline i64 sys_openat(int dfd, const char *p, int flags, int mode) {
    return sc6(SYS_openat, (u64)dfd, (u64)p, (u64)flags, (u64)mode, 0, 0);
}
static inline i64 sys_close(int fd) { return sc6(SYS_close, (u64)fd, 0, 0, 0, 0, 0); }
static inline i64 sys_read(int fd, void *buf, u64 len) { return sc6(SYS_read, (u64)fd, (u64)buf, len, 0, 0, 0); }
static inline i64 sys_write(int fd, const void *buf, u64 len) { return sc6(SYS_write, (u64)fd, (u64)buf, len, 0, 0, 0); }
static inline i64 sys_access(const char *p) { return sc6(SYS_faccessat, (u64)AT_FDCWD, (u64)p, F_OK, 0, 0, 0); }
static inline void sys_msleep(u64 ms) {
    struct timespec ts = { (i64)(ms / 1000), (i64)((ms % 1000) * 1000000UL) };
    sc6(SYS_nanosleep, (u64)&ts, 0, 0, 0, 0, 0);
}
static inline i64 sys_time_sec(void) {
    struct timespec ts = {0, 0};
    sc6(SYS_clock_gettime, CLOCK_REALTIME, (u64)&ts, 0, 0, 0, 0);
    return ts.tv_sec;
}

/* ==================== STRING & FORMAT HELPERS ==================== */
static u64 slen(const char *s) {
    u64 n = 0;
    while (s[n]) n++;
    return n;
}

static void write_all(int fd, const char *buf, u64 len) {
    u64 off = 0;
    while (off < len) {
        i64 r = sys_write(fd, buf + off, len - off);
        if (r <= 0) break;
        off += (u64)r;
    }
}

static int startswith(const char *s, const char *pre) {
    while (*pre) {
        if (*s++ != *pre++) return 0;
    }
    return 1;
}

static int ci_eq_n(const char *a, const char *b, u64 n) {
    for (u64 i = 0; i < n; i++) {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return 0;
    }
    return 1;
}

static const char *find_header(const char *req, u64 req_len, const char *name, u64 *out_len) {
    u64 nlen = slen(name);
    for (u64 i = 0; i + nlen + 1 < req_len; i++) {
        if ((i == 0 || req[i - 1] == '\n') && ci_eq_n(req + i, name, nlen) && req[i + nlen] == ':') {
            u64 v = i + nlen + 1;
            while (v < req_len && (req[v] == ' ' || req[v] == '\t')) v++;
            u64 e = v;
            while (e < req_len && req[e] != '\r' && req[e] != '\n') e++;
            *out_len = e - v;
            return req + v;
        }
    }
    *out_len = 0;
    return 0;
}

static u64 parse_uint(const char *s, u64 len) {
    u64 v = 0;
    for (u64 i = 0; i < len; i++) {
        if (s[i] < '0' || s[i] > '9') break;
        v = v * 10 + (u64)(s[i] - '0');
    }
    return v;
}

static i64 parse_i64(const char *s) {
    i64 sign = 1, v = 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '-') { sign = -1; s++; }
    else if (*s == '+') { s++; }
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (i64)(*s - '0');
        s++;
    }
    return sign * v;
}

static u64 buf_str(char *dst, u64 pos, u64 cap, const char *s) {
    while (*s && pos + 1 < cap) dst[pos++] = *s++;
    dst[pos] = 0;
    return pos;
}

static u64 buf_jstr(char *dst, u64 pos, u64 cap, const char *s) {
    if (pos + 1 < cap) dst[pos++] = '"';
    while (*s && pos + 2 < cap) {
        char c = *s++;
        if (c == '"' || c == '\\') c = ' ';
        if ((u8)c < 0x20) continue;
        dst[pos++] = c;
    }
    if (pos + 1 < cap) dst[pos++] = '"';
    dst[pos] = 0;
    return pos;
}

static u64 buf_i64(char *dst, u64 pos, u64 cap, i64 v) {
    char tmp[28];
    u64 n = 0;
    u64 uv;
    if (v < 0) {
        if (pos + 1 < cap) dst[pos++] = '-';
        uv = (u64)(-(v + 1)) + 1;
    } else {
        uv = (u64)v;
    }
    if (uv == 0) tmp[n++] = '0';
    else {
        while (uv > 0) { tmp[n++] = (char)('0' + (uv % 10)); uv /= 10; }
    }
    while (n > 0 && pos + 1 < cap) dst[pos++] = tmp[--n];
    dst[pos] = 0;
    return pos;
}

static u64 buf_u64(char *dst, u64 pos, u64 cap, u64 uv) {
    char tmp[28];
    u64 n = 0;
    if (uv == 0) tmp[n++] = '0';
    else {
        while (uv > 0) { tmp[n++] = (char)('0' + (uv % 10)); uv /= 10; }
    }
    while (n > 0 && pos + 1 < cap) dst[pos++] = tmp[--n];
    dst[pos] = 0;
    return pos;
}

/* ==================== SYSFS & PROCESS HELPERS ==================== */
static int read_file_str(const char *path, char *out, u64 cap) {
    int fd = (int)sys_openat(AT_FDCWD, path, O_RDONLY, 0);
    if (fd < 0) {
        if (cap > 0) out[0] = 0;
        return -1;
    }
    i64 r = sys_read(fd, out, cap - 1);
    sys_close(fd);
    if (r < 0) { out[0] = 0; return -1; }
    u64 n = (u64)r;
    out[n] = 0;
    while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r' || out[n - 1] == ' ')) {
        out[--n] = 0;
    }
    return (int)n;
}

static int read_file_i64(const char *path, i64 *out) {
    char b[64];
    if (read_file_str(path, b, sizeof(b)) <= 0) return -1;
    *out = parse_i64(b);
    return 0;
}

static int write_file_str(const char *path, const char *s) {
    int fd = (int)sys_openat(AT_FDCWD, path, O_WRONLY, 0);
    if (fd < 0) return -1;
    i64 r = sys_write(fd, s, slen(s));
    sys_close(fd);
    return (r >= 0) ? 0 : -1;
}

static void run_sh_cmd(const char *cmd) {
    i64 pid = sc6(SYS_clone, SIGCHLD, 0, 0, 0, 0, 0);
    if (pid == 0) {
        const char *argv[] = { "/system/bin/sh", "-c", cmd, 0 };
        const char *envp[] = { "PATH=/system/bin:/vendor/bin:/data/adb/ksu/bin", 0 };
        sc6(SYS_execve, (u64)argv[0], (u64)argv, (u64)envp, 0, 0, 0);
        sc6(SYS_exit, 127, 0, 0, 0, 0, 0);
    } else if (pid > 0) {
        int st = 0;
        sc6(SYS_wait4, (u64)pid, (u64)&st, 0, 0, 0, 0);
    }
}

static void run_gadget_mode(const char *mode) {
    i64 pid = sc6(SYS_clone, SIGCHLD, 0, 0, 0, 0, 0);
    if (pid == 0) {
        const char *argv[] = { "/system/bin/sh", "/data/adb/setup-hid-gadget.sh", mode, 0 };
        const char *envp[] = { "PATH=/system/bin:/vendor/bin:/data/adb/ksu/bin", 0 };
        sc6(SYS_execve, (u64)argv[0], (u64)argv, (u64)envp, 0, 0, 0);
        sc6(SYS_exit, 127, 0, 0, 0, 0, 0);
    } else if (pid > 0) {
        int st = 0;
        sc6(SYS_wait4, (u64)pid, (u64)&st, 0, 0, 0, 0);
    }
}

/* ==================== PERSISTENT HEALTH & AIR-GAP STATE ==================== */
struct aruba_state {
    int airgap_wcn;
    int airgap_modem;
    int batt_enabled;
    int batt_limit;
    int batt_resume;
    u64 cal_interval_days;
    i64 last_cal_epoch;
    u64 total_charged_uah;
    u64 charged_since_cal_uah;
    u64 cal_count;
    u64 last_soh_x10;
    i64 prev_charge_counter;
    int was_calibrating;
    i64 last_save_epoch;
    i64 last_tick_epoch;
};

static struct aruba_state g_st = {
    .airgap_wcn = 1,
    .airgap_modem = 1,
    .batt_enabled = 1,
    .batt_limit = 80,
    .batt_resume = 75,
    .cal_interval_days = 14,
    .last_cal_epoch = 0,
    .total_charged_uah = 0,
    .charged_since_cal_uah = 0,
    .cal_count = 0,
    .last_soh_x10 = 1000,
    .prev_charge_counter = -1,
    .was_calibrating = 0,
    .last_save_epoch = 0,
    .last_tick_epoch = 0,
};

static void state_save(void) {
    char buf[512];
    u64 p = 0;
    p = buf_str(buf, p, sizeof(buf), "airgap_wcn=");            p = buf_i64(buf, p, sizeof(buf), g_st.airgap_wcn);           p = buf_str(buf, p, sizeof(buf), "\n");
    p = buf_str(buf, p, sizeof(buf), "airgap_modem=");          p = buf_i64(buf, p, sizeof(buf), g_st.airgap_modem);         p = buf_str(buf, p, sizeof(buf), "\n");
    p = buf_str(buf, p, sizeof(buf), "batt_enabled=");          p = buf_i64(buf, p, sizeof(buf), g_st.batt_enabled);         p = buf_str(buf, p, sizeof(buf), "\n");
    p = buf_str(buf, p, sizeof(buf), "batt_limit=");            p = buf_i64(buf, p, sizeof(buf), g_st.batt_limit);           p = buf_str(buf, p, sizeof(buf), "\n");
    p = buf_str(buf, p, sizeof(buf), "batt_resume=");           p = buf_i64(buf, p, sizeof(buf), g_st.batt_resume);          p = buf_str(buf, p, sizeof(buf), "\n");
    p = buf_str(buf, p, sizeof(buf), "cal_interval_days=");     p = buf_u64(buf, p, sizeof(buf), g_st.cal_interval_days);    p = buf_str(buf, p, sizeof(buf), "\n");
    p = buf_str(buf, p, sizeof(buf), "last_cal_epoch=");        p = buf_i64(buf, p, sizeof(buf), g_st.last_cal_epoch);       p = buf_str(buf, p, sizeof(buf), "\n");
    p = buf_str(buf, p, sizeof(buf), "total_charged_uah=");     p = buf_u64(buf, p, sizeof(buf), g_st.total_charged_uah);    p = buf_str(buf, p, sizeof(buf), "\n");
    p = buf_str(buf, p, sizeof(buf), "charged_since_cal_uah="); p = buf_u64(buf, p, sizeof(buf), g_st.charged_since_cal_uah);p = buf_str(buf, p, sizeof(buf), "\n");
    p = buf_str(buf, p, sizeof(buf), "cal_count=");             p = buf_u64(buf, p, sizeof(buf), g_st.cal_count);            p = buf_str(buf, p, sizeof(buf), "\n");
    p = buf_str(buf, p, sizeof(buf), "last_soh_x10=");          p = buf_u64(buf, p, sizeof(buf), g_st.last_soh_x10);         p = buf_str(buf, p, sizeof(buf), "\n");

    int fd = (int)sys_openat(AT_FDCWD, STATE_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) {
        write_all(fd, buf, p);
        sys_close(fd);
        g_st.last_save_epoch = sys_time_sec();
    }
}

static void state_load(void) {
    char buf[1024];
    int fd = (int)sys_openat(AT_FDCWD, STATE_PATH, O_RDONLY, 0);
    i64 now = sys_time_sec();
    if (fd < 0) {
        g_st.last_cal_epoch = now;
        state_save();
        return;
    }
    i64 r = sys_read(fd, buf, sizeof(buf) - 1);
    sys_close(fd);
    if (r <= 0) {
        g_st.last_cal_epoch = now;
        return;
    }
    buf[r] = 0;

    char *p = buf;
    while (*p) {
        char *line = p;
        while (*p && *p != '\n') p++;
        if (*p == '\n') *p++ = 0;
        if (startswith(line, "airgap_wcn="))            g_st.airgap_wcn = (int)parse_i64(line + 11);
        else if (startswith(line, "airgap_modem="))     g_st.airgap_modem = (int)parse_i64(line + 13);
        else if (startswith(line, "batt_enabled="))     g_st.batt_enabled = (int)parse_i64(line + 13);
        else if (startswith(line, "batt_limit="))       g_st.batt_limit = (int)parse_i64(line + 11);
        else if (startswith(line, "batt_resume="))      g_st.batt_resume = (int)parse_i64(line + 12);
        else if (startswith(line, "cal_interval_days="))g_st.cal_interval_days = (u64)parse_i64(line + 18);
        else if (startswith(line, "last_cal_epoch="))   g_st.last_cal_epoch = parse_i64(line + 15);
        else if (startswith(line, "total_charged_uah="))g_st.total_charged_uah = (u64)parse_i64(line + 18);
        else if (startswith(line, "charged_since_cal_uah=")) g_st.charged_since_cal_uah = (u64)parse_i64(line + 22);
        else if (startswith(line, "cal_count="))        g_st.cal_count = (u64)parse_i64(line + 10);
        else if (startswith(line, "last_soh_x10="))     g_st.last_soh_x10 = (u64)parse_i64(line + 13);
    }
    if (g_st.last_cal_epoch <= 0) g_st.last_cal_epoch = now;
    if (g_st.cal_interval_days < 3 || g_st.cal_interval_days > 60) g_st.cal_interval_days = 14;
    if (g_st.batt_limit < 50 || g_st.batt_limit > 100) g_st.batt_limit = 80;
    if (g_st.batt_resume < 40 || g_st.batt_resume >= g_st.batt_limit) g_st.batt_resume = g_st.batt_limit - 5;
}

static void apply_airgap_wcn(int block) {
    g_st.airgap_wcn = block ? 1 : 0;
    write_file_str("/sys/kernel/aruba_airgap/wcn_block", g_st.airgap_wcn ? "1\n" : "0\n");
    if (g_st.airgap_wcn) {
        write_file_str("/sys/class/rfkill/rfkill0/state", "0\n");
        /* Stop spinning WCN/BT/Wi-Fi/FM daemons; keep gpsd + vendor.gnss_service_sprd idle (0% CPU, 0 wakelocks) so lcs_client & system_server never spin.
         * Restart vendor.gnss_service_sprd AFTER stopping vendor.wcnd so its boot-time socket doesn't spin in an EOF loop. */
        run_sh_cmd("for s in vendor.wcnd vendor.sprd.hardware.wcn@1.0-service "
                   "vendor.bluetooth-1-1 vendor.wifi_hal_legacy wificond "
                   "vendor.sprd.broadcastradio-hal2; do stop $s 2>/dev/null; done; "
                   "stop vendor.gnss_service_sprd 2>/dev/null; start vendor.gnss_service_sprd 2>/dev/null");
    } else {
        run_sh_cmd("for s in vendor.wcnd vendor.sprd.hardware.wcn@1.0-service "
                   "vendor.bluetooth-1-1 vendor.wifi_hal_legacy wificond "
                   "vendor.sprd.broadcastradio-hal2; do start $s 2>/dev/null; done");
    }
}

static void apply_airgap_modem(int block) {
    g_st.airgap_modem = block ? 1 : 0;
    if (g_st.airgap_modem) {
        /* Stop spinning Unisoc modem/network/log daemons; keep vendor.ril-daemon alive (0% CPU) to prevent com.android.phone ANRs */
        run_sh_cmd("for s in vendor.modem_control vendor.sprd.hardware.network@1.0-service "
                   "vendor.sprd.hardware.cplog_connmgr@1.0-service vendor.sprd.hardware.log@1.0-service "
                   "vendor.mlogservice vendor.refnotify vendor.engpcclientlte slogmodem "
                   "modemlog_connmgr_service ims_bridged linkturbonative sprd_networkcontrol "
                   "ext_data ju_ipsec_server ylog log_service; do stop $s 2>/dev/null; done");
        write_file_str("/sys/kernel/aruba_airgap/modem_block", "1\n");
        /* Release leaked sysfs wakelock held by vendor.modem_control prior to stop (does not auto-release on exit) */
        write_file_str("/sys/power/wake_unlock", "modem_control\n");
        sys_msleep(300);
        write_file_str("/sys/power/wake_unlock", "modem_control\n");
    } else {
        write_file_str("/sys/kernel/aruba_airgap/modem_block", "0\n");
        run_sh_cmd("start vendor.modem_control 2>/dev/null; sleep 1; "
                   "for s in vendor.sprd.hardware.network@1.0-service vendor.refnotify "
                   "vendor.ril-daemon; do start $s 2>/dev/null; done");
    }
}

static void apply_battery_policy(void) {
    char num[16];
    write_file_str("/sys/kernel/aruba_battery/enabled", g_st.batt_enabled ? "1\n" : "0\n");
    buf_i64(num, 0, sizeof(num), g_st.batt_limit);
    write_file_str("/sys/kernel/aruba_battery/limit_soc", num);
    buf_i64(num, 0, sizeof(num), g_st.batt_resume);
    write_file_str("/sys/kernel/aruba_battery/resume_soc", num);
}

static void battery_health_tick(void) {
    i64 now = sys_time_sec();
    g_st.last_tick_epoch = now;

    /* Defensively ensure leaked modem_control sysfs wakelock never blocks Deep Sleep while Air-Gap is active */
    if (g_st.airgap_modem) {
        write_file_str("/sys/power/wake_unlock", "modem_control\n");
    }

    i64 cc = 0, full = 0, design = 0, temp = 250, online = 0, cal = 0;
    int dirty = 0;

    if (read_file_i64("/sys/class/power_supply/battery/charge_counter", &cc) == 0 && cc > 0) {
        if (g_st.prev_charge_counter > 0 && cc > g_st.prev_charge_counter) {
            u64 delta = (u64)(cc - g_st.prev_charge_counter);
            if (delta < 500000UL) { /* ignore sudden calibration jumps */
                g_st.total_charged_uah += delta;
                g_st.charged_since_cal_uah += delta;
            }
        }
        g_st.prev_charge_counter = cc;
    }

    read_file_i64("/sys/class/power_supply/battery/charge_full", &full);
    read_file_i64("/sys/class/power_supply/battery/charge_full_design", &design);
    read_file_i64("/sys/class/power_supply/battery/temp", &temp);
    read_file_i64("/sys/class/power_supply/battery/online", &online);
    read_file_i64("/sys/kernel/aruba_battery/calibrate_once", &cal);

    if (full > 0 && design > 0) {
        u64 soh = ((u64)full * 1000UL) / (u64)design;
        if (soh > 1000) soh = 1000;
        g_st.last_soh_x10 = soh;
    }

    /* Detect kernel completion of 100% + 15-min absorption calibration */
    if (g_st.was_calibrating && cal == 0) {
        g_st.was_calibrating = 0;
        g_st.last_cal_epoch = now;
        g_st.charged_since_cal_uah = 0;
        g_st.cal_count++;
        dirty = 1;
    } else if (cal != 0) {
        g_st.was_calibrating = 1;
    }

    /* Auto-schedule 100% recalibration every cal_interval_days OR 10 equivalent cycles */
    if (g_st.batt_enabled && cal == 0 && online == 1 && temp < 360) {
        int due_time = (now > g_st.last_cal_epoch &&
                        (u64)(now - g_st.last_cal_epoch) >= g_st.cal_interval_days * 86400UL);
        int due_cycles = (design > 0 && g_st.charged_since_cal_uah >= (u64)design * 10UL);
        if (due_time || due_cycles) {
            if (write_file_str("/sys/kernel/aruba_battery/calibrate_once", "1\n") == 0) {
                g_st.was_calibrating = 1;
                dirty = 1;
            }
        }
    }

    if (dirty || (now - g_st.last_save_epoch >= 600)) {
        state_save();
    }
}

/* ==================== USB HID KEYBOARD MAPS ==================== */
#define MOD_NONE   0x00
#define MOD_LCTRL  0x01
#define MOD_LSHIFT 0x02
#define MOD_LALT   0x04
#define MOD_RALT   0x40 /* AltGr */

enum layout_id {
    LAYOUT_LATAM = 0,
    LAYOUT_ES    = 1,
    LAYOUT_US    = 2
};

struct hid_key {
    u8 mod;
    u8 code;
    u8 dead;
};

static int send_hid_key(int fd, u8 mod, u8 code, u64 delay_ms) {
    u8 mod_only[8] = { mod, 0, 0, 0, 0, 0, 0, 0 };
    u8 down[8]     = { mod, 0, code, 0, 0, 0, 0, 0 };
    u8 up[8]       = { 0, 0, 0, 0, 0, 0, 0, 0 };
    u64 mod_d;
    if (delay_ms < 5) delay_ms = 5;
    if (delay_ms > 200) delay_ms = 200;
    mod_d = delay_ms / 2;
    if (mod_d < 5) mod_d = 5;

    if (mod != 0) {
        /* Real keyboard sequence: modifier down -> modifier+key -> modifier only -> all up */
        if (sys_write(fd, mod_only, 8) != 8) return -1;
        sys_msleep(mod_d);
        if (sys_write(fd, down, 8) != 8) return -1;
        sys_msleep(delay_ms);
        if (sys_write(fd, mod_only, 8) != 8) return -1;
        sys_msleep(mod_d);
        if (sys_write(fd, up, 8) != 8) return -1;
        sys_msleep(delay_ms);
    } else {
        u64 hold = (code == 0x28 && delay_ms < 60) ? 60 : delay_ms;
        if (sys_write(fd, down, 8) != 8) return -1;
        sys_msleep(hold);
        if (sys_write(fd, up, 8) != 8) return -1;
        sys_msleep(delay_ms);
    }
    return 0;
}

static int lookup_key(int layout, u32 cp, struct hid_key *k) {
    k->mod = 0; k->code = 0; k->dead = 0;

    if (cp >= 'a' && cp <= 'z') { k->code = (u8)(0x04 + (cp - 'a')); return 1; }
    if (cp >= 'A' && cp <= 'Z') { k->mod = MOD_LSHIFT; k->code = (u8)(0x04 + (cp - 'A')); return 1; }
    if (cp >= '1' && cp <= '9') { k->code = (u8)(0x1e + (cp - '1')); return 1; }
    if (cp == '0')  { k->code = 0x27; return 1; }
    if (cp == ' ')  { k->code = 0x2c; return 1; }
    if (cp == '\t') { k->code = 0x2b; return 1; }
    if (cp == '\n') { k->code = 0x28; return 1; }
    if (cp == '\r') { return 0; }

    if (layout == LAYOUT_US) {
        switch (cp) {
            case '!': k->mod = MOD_LSHIFT; k->code = 0x1e; return 1;
            case '@': k->mod = MOD_LSHIFT; k->code = 0x1f; return 1;
            case '#': k->mod = MOD_LSHIFT; k->code = 0x20; return 1;
            case '$': k->mod = MOD_LSHIFT; k->code = 0x21; return 1;
            case '%': k->mod = MOD_LSHIFT; k->code = 0x22; return 1;
            case '^': k->mod = MOD_LSHIFT; k->code = 0x23; return 1;
            case '&': k->mod = MOD_LSHIFT; k->code = 0x24; return 1;
            case '*': k->mod = MOD_LSHIFT; k->code = 0x25; return 1;
            case '(': k->mod = MOD_LSHIFT; k->code = 0x26; return 1;
            case ')': k->mod = MOD_LSHIFT; k->code = 0x27; return 1;
            case '-': k->code = 0x2d; return 1;
            case '_': k->mod = MOD_LSHIFT; k->code = 0x2d; return 1;
            case '=': k->code = 0x2e; return 1;
            case '+': k->mod = MOD_LSHIFT; k->code = 0x2e; return 1;
            case '[': k->code = 0x2f; return 1;
            case '{': k->mod = MOD_LSHIFT; k->code = 0x2f; return 1;
            case ']': k->code = 0x30; return 1;
            case '}': k->mod = MOD_LSHIFT; k->code = 0x30; return 1;
            case '\\': k->code = 0x31; return 1;
            case '|': k->mod = MOD_LSHIFT; k->code = 0x31; return 1;
            case ';': k->code = 0x33; return 1;
            case ':': k->mod = MOD_LSHIFT; k->code = 0x33; return 1;
            case '\'': k->code = 0x34; return 1;
            case '"': k->mod = MOD_LSHIFT; k->code = 0x34; return 1;
            case '`': k->code = 0x35; return 1;
            case '~': k->mod = MOD_LSHIFT; k->code = 0x35; return 1;
            case ',': k->code = 0x36; return 1;
            case '<': k->mod = MOD_LSHIFT; k->code = 0x36; return 1;
            case '.': k->code = 0x37; return 1;
            case '>': k->mod = MOD_LSHIFT; k->code = 0x37; return 1;
            case '/': k->code = 0x38; return 1;
            case '?': k->mod = MOD_LSHIFT; k->code = 0x38; return 1;
        }
        return 0;
    }

    switch (cp) {
        case '!': k->mod = MOD_LSHIFT; k->code = 0x1e; return 1;
        case '"': k->mod = MOD_LSHIFT; k->code = 0x1f; return 1;
        case '$': k->mod = MOD_LSHIFT; k->code = 0x21; return 1;
        case '%': k->mod = MOD_LSHIFT; k->code = 0x22; return 1;
        case '&': k->mod = MOD_LSHIFT; k->code = 0x23; return 1;
        case '/': k->mod = MOD_LSHIFT; k->code = 0x24; return 1;
        case '(': k->mod = MOD_LSHIFT; k->code = 0x25; return 1;
        case ')': k->mod = MOD_LSHIFT; k->code = 0x26; return 1;
        case '=': k->mod = MOD_LSHIFT; k->code = 0x27; return 1;
        case '\'': k->code = 0x2d; return 1;
        case '?': k->mod = MOD_LSHIFT; k->code = 0x2d; return 1;
        case '+': k->code = 0x30; return 1;
        case '*': k->mod = MOD_LSHIFT; k->code = 0x30; return 1;
        case ',': k->code = 0x36; return 1;
        case ';': k->mod = MOD_LSHIFT; k->code = 0x36; return 1;
        case '.': k->code = 0x37; return 1;
        case ':': k->mod = MOD_LSHIFT; k->code = 0x37; return 1;
        case '-': k->code = 0x38; return 1;
        case '_': k->mod = MOD_LSHIFT; k->code = 0x38; return 1;
        case '<': k->code = 0x64; return 1;
        case '>': k->mod = MOD_LSHIFT; k->code = 0x64; return 1;
        case 0x00F1: k->code = 0x33; return 1;
        case 0x00D1: k->mod = MOD_LSHIFT; k->code = 0x33; return 1;
    }

    if (layout == LAYOUT_LATAM) {
        switch (cp) {
            case '|': k->code = 0x35; return 1;
            case '@': k->mod = MOD_RALT; k->code = 0x14; return 1;
            case '#': k->mod = MOD_LSHIFT; k->code = 0x20; return 1;
            case '~': k->mod = MOD_RALT; k->code = 0x30; return 1;
            case '\\': k->mod = MOD_RALT; k->code = 0x2d; return 1;
            case 0x00BF: k->code = 0x2e; return 1;
            case 0x00A1: k->mod = MOD_LSHIFT; k->code = 0x2e; return 1;
            case '{': k->code = 0x34; return 1;
            case '[': k->mod = MOD_LSHIFT; k->code = 0x34; return 1;
            case '^': k->mod = MOD_RALT; k->code = 0x34; k->dead = 1; return 1;
            case '}': k->code = 0x31; return 1;
            case ']': k->mod = MOD_LSHIFT; k->code = 0x31; return 1;
            case '`': k->mod = MOD_RALT; k->code = 0x31; k->dead = 1; return 1;
            case 0x00B0: k->mod = MOD_LSHIFT; k->code = 0x35; return 1;
        }
    } else if (layout == LAYOUT_ES) {
        switch (cp) {
            case '|': k->mod = MOD_RALT; k->code = 0x1e; return 1;
            case '@': k->mod = MOD_RALT; k->code = 0x1f; return 1;
            case '#': k->mod = MOD_RALT; k->code = 0x20; return 1;
            case '~': k->mod = MOD_RALT; k->code = 0x21; return 1;
            case '\\': k->mod = MOD_RALT; k->code = 0x35; return 1;
            case 0x00A1: k->code = 0x2e; return 1;
            case 0x00BF: k->mod = MOD_LSHIFT; k->code = 0x2e; return 1;
            case '`': k->code = 0x2f; k->dead = 1; return 1;
            case '^': k->mod = MOD_LSHIFT; k->code = 0x2f; k->dead = 1; return 1;
            case '[': k->mod = MOD_RALT; k->code = 0x2f; return 1;
            case ']': k->mod = MOD_RALT; k->code = 0x30; return 1;
            case '{': k->mod = MOD_RALT; k->code = 0x34; return 1;
            case '}': k->mod = MOD_RALT; k->code = 0x31; return 1;
            case 0x00E7: k->code = 0x31; return 1;
            case 0x00C7: k->mod = MOD_LSHIFT; k->code = 0x31; return 1;
        }
    }
    return 0;
}

static int type_utf8(int layout, u64 delay_ms, const u8 *buf, u64 len) {
    int fd = (int)sys_openat(AT_FDCWD, "/dev/hidg0", O_WRONLY, 0);
    if (fd < 0) return -1;

    u64 i = 0;
    while (i < len) {
        u32 cp = 0;
        u8 b = buf[i];
        if (b < 0x80) {
            cp = b; i += 1;
        } else if ((b & 0xE0) == 0xC0 && i + 1 < len) {
            cp = ((u32)(b & 0x1F) << 6) | (u32)(buf[i + 1] & 0x3F); i += 2;
        } else if ((b & 0xF0) == 0xE0 && i + 2 < len) {
            cp = ((u32)(b & 0x0F) << 12) | ((u32)(buf[i + 1] & 0x3F) << 6) | (u32)(buf[i + 2] & 0x3F); i += 3;
        } else {
            i += 1; continue;
        }

        struct hid_key k;
        if (lookup_key(layout, cp, &k)) {
            /* Give UEFI/GRUB input buffer time to settle before pressing Enter */
            if (cp == '\n' && i > 1) sys_msleep(250);
            if (send_hid_key(fd, k.mod, k.code, delay_ms) < 0) { sys_close(fd); return -2; }
            if (k.dead) {
                if (send_hid_key(fd, MOD_NONE, 0x2c, delay_ms) < 0) { sys_close(fd); return -2; }
            }
        }
    }
    sys_close(fd);
    return 0;
}

static int send_special(const char *key, u64 len, u64 delay_ms) {
    u8 mod = 0, code = 0;
    if (len == 3 && ci_eq_n(key, "tab", 3))       { code = 0x2b; }
    else if (len == 5 && ci_eq_n(key, "enter", 5)){ code = 0x28; }
    else if (len == 3 && ci_eq_n(key, "esc", 3))  { code = 0x29; }
    else if (len == 9 && ci_eq_n(key, "backspace", 9)) { code = 0x2a; }
    else if (len == 5 && ci_eq_n(key, "space", 5)){ code = 0x2c; }
    else if (len == 12 && ci_eq_n(key, "ctrl_alt_del", 12)) { mod = MOD_LCTRL | MOD_LALT; code = 0x4c; }
    else return -3;

    int fd = (int)sys_openat(AT_FDCWD, "/dev/hidg0", O_WRONLY, 0);
    if (fd < 0) return -1;
    int r = send_hid_key(fd, mod, code, delay_ms);
    sys_close(fd);
    return r;
}

/* ==================== SYSTEM TELEMETRY JSON ==================== */
static u64 build_system_json(char *out, u64 cap) {
    char typec[48] = "n/a";
    char ag_status[160] = "";
    char wcn_pwr[16] = "0x0";
    char modem_st[24] = "unknown";
    char b_state[32] = "n/a";
    char b_psy_st[32] = "Unknown";

    i64 wcn_blk = -1, mod_blk = -1;
    i64 b_en = 0, b_lim = 80, b_res = 75, b_cal = 0;
    i64 soc = 0, vnow = 0, vocv = 0, cnow = 0, temp = 0, full = 0, design = 0, online = 0, chg_en = 0;

    read_file_str("/sys/class/typec/port0/port_type", typec, sizeof(typec));
    read_file_i64("/sys/kernel/aruba_airgap/wcn_block", &wcn_blk);
    read_file_i64("/sys/kernel/aruba_airgap/modem_block", &mod_blk);
    if (read_file_str("/sys/kernel/aruba_airgap/status", ag_status, sizeof(ag_status)) > 0) {
        char *p = ag_status;
        while (*p) {
            char *ln = p;
            while (*p && *p != '\n') p++;
            if (*p == '\n') *p++ = 0;
            if (startswith(ln, "wcn_power_state=")) buf_str(wcn_pwr, 0, sizeof(wcn_pwr), ln + 16);
            else if (startswith(ln, "modem_status=")) buf_str(modem_st, 0, sizeof(modem_st), ln + 13);
        }
    }

    read_file_i64("/sys/kernel/aruba_battery/enabled", &b_en);
    read_file_i64("/sys/kernel/aruba_battery/limit_soc", &b_lim);
    read_file_i64("/sys/kernel/aruba_battery/resume_soc", &b_res);
    read_file_i64("/sys/kernel/aruba_battery/calibrate_once", &b_cal);
    read_file_str("/sys/kernel/aruba_battery/state", b_state, sizeof(b_state));

    read_file_i64("/sys/class/power_supply/battery/capacity", &soc);
    read_file_i64("/sys/class/power_supply/battery/voltage_now", &vnow);
    read_file_i64("/sys/class/power_supply/sc27xx-fgu/voltage_ocv", &vocv);
    read_file_i64("/sys/class/power_supply/battery/current_now", &cnow);
    read_file_i64("/sys/class/power_supply/battery/temp", &temp);
    read_file_i64("/sys/class/power_supply/battery/charge_full", &full);
    read_file_i64("/sys/class/power_supply/battery/charge_full_design", &design);
    read_file_i64("/sys/class/power_supply/battery/online", &online);
    read_file_str("/sys/class/power_supply/battery/status", b_psy_st, sizeof(b_psy_st));
    read_file_i64("/sys/class/power_supply/charger/charge_enabled", &chg_en);

    u64 cycles_x100 = (design > 0) ? ((g_st.total_charged_uah * 100UL) / (u64)design) : 0;
    i64 now = sys_time_sec();
    i64 elapsed = (now > g_st.last_cal_epoch) ? (now - g_st.last_cal_epoch) : 0;
    i64 interval_s = (i64)(g_st.cal_interval_days * 86400UL);
    i64 days_to_cal = (elapsed >= interval_s) ? 0 : ((interval_s - elapsed + 86399) / 86400);

    u64 p = 0;
    p = buf_str(out, p, cap, "{\"hidg0\":");
    p = buf_str(out, p, cap, (sys_access("/dev/hidg0") == 0) ? "true" : "false");
    p = buf_str(out, p, cap, ",\"typec\":"); p = buf_jstr(out, p, cap, typec);

    p = buf_str(out, p, cap, ",\"airgap\":{\"wcn_block\":"); p = buf_i64(out, p, cap, wcn_blk);
    p = buf_str(out, p, cap, ",\"wcn_power\":"); p = buf_jstr(out, p, cap, wcn_pwr);
    p = buf_str(out, p, cap, ",\"modem_block\":"); p = buf_i64(out, p, cap, mod_blk);
    p = buf_str(out, p, cap, ",\"modem_status\":"); p = buf_jstr(out, p, cap, modem_st);

    p = buf_str(out, p, cap, "},\"battery\":{\"enabled\":"); p = buf_i64(out, p, cap, b_en);
    p = buf_str(out, p, cap, ",\"state\":"); p = buf_jstr(out, p, cap, b_state);
    p = buf_str(out, p, cap, ",\"psy_status\":"); p = buf_jstr(out, p, cap, b_psy_st);
    p = buf_str(out, p, cap, ",\"limit_soc\":"); p = buf_i64(out, p, cap, b_lim);
    p = buf_str(out, p, cap, ",\"resume_soc\":"); p = buf_i64(out, p, cap, b_res);
    p = buf_str(out, p, cap, ",\"calibrate_once\":"); p = buf_i64(out, p, cap, b_cal);
    p = buf_str(out, p, cap, ",\"capacity\":"); p = buf_i64(out, p, cap, soc);
    p = buf_str(out, p, cap, ",\"voltage_mv\":"); p = buf_i64(out, p, cap, vnow / 1000);
    p = buf_str(out, p, cap, ",\"ocv_mv\":"); p = buf_i64(out, p, cap, vocv / 1000);
    p = buf_str(out, p, cap, ",\"current_ma\":"); p = buf_i64(out, p, cap, cnow / 1000);
    p = buf_str(out, p, cap, ",\"temp_dc\":"); p = buf_i64(out, p, cap, temp);
    p = buf_str(out, p, cap, ",\"charge_full_mah\":"); p = buf_i64(out, p, cap, full / 1000);
    p = buf_str(out, p, cap, ",\"design_mah\":"); p = buf_i64(out, p, cap, design / 1000);
    p = buf_str(out, p, cap, ",\"soh_x10\":"); p = buf_u64(out, p, cap, g_st.last_soh_x10);
    p = buf_str(out, p, cap, ",\"cycles_x100\":"); p = buf_u64(out, p, cap, cycles_x100);
    p = buf_str(out, p, cap, ",\"cal_count\":"); p = buf_u64(out, p, cap, g_st.cal_count);
    p = buf_str(out, p, cap, ",\"days_to_cal\":"); p = buf_i64(out, p, cap, days_to_cal);
    p = buf_str(out, p, cap, ",\"online\":"); p = buf_i64(out, p, cap, online);
    p = buf_str(out, p, cap, ",\"chg_en\":"); p = buf_i64(out, p, cap, chg_en);
    p = buf_str(out, p, cap, "}}");
    return p;
}

/* ==================== EMBEDDED 3-TAB MOBILE WEB UI ==================== */
static const char INDEX_HTML[] =
"<!DOCTYPE html><html lang='es'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1,maximum-scale=1'>"
"<title>Moto e20 Aruba v3</title>"
"<style>"
"*{box-sizing:border-box;font-family:system-ui,-apple-system,sans-serif}"
"body{margin:0;padding:12px;background:#0f1419;color:#e7e9ea}"
".hdr{display:flex;align-items:center;justify-content:space-between;gap:6px;margin-bottom:10px}"
".hdr h1{font-size:1.05rem;margin:0;white-space:nowrap}"
".badges{display:flex;gap:5px;flex-wrap:wrap;justify-content:flex-end}"
".badge{font-size:.7rem;padding:3px 8px;border-radius:999px;font-weight:700}"
".ok{background:#123c24;color:#4ade80}.err{background:#451a1a;color:#f87171}.inf{background:#1e3a5f;color:#93c5fd}.wrn{background:#4a2e0b;color:#fbbf24}"
".tabs{display:flex;gap:6px;margin-bottom:12px;background:#19212a;padding:4px;border-radius:10px;border:1px solid #2b3642}"
".tab{flex:1;padding:9px 6px;border:0;border-radius:7px;background:transparent;color:#94a3b8;font-weight:700;font-size:.88rem;cursor:pointer}"
".tab.act{background:#2563eb;color:#fff}"
".pane{display:none}.pane.act{display:block}"
".card{background:#19212a;border:1px solid #2b3642;border-radius:12px;padding:12px;margin-bottom:11px}"
"label{display:block;font-size:.82rem;color:#94a3b8;margin-bottom:4px}"
"select,input[type=text],input[type=password],textarea{width:100%;padding:10px;border-radius:8px;border:1px solid #334155;background:#0b0f14;color:#f8fafc;font-size:1rem}"
"input[type=range]{width:100%;accent-color:#2563eb;height:28px;margin:2px 0}"
".sl-top{display:flex;justify-content:space-between;align-items:center;margin-top:8px}"
".sl-val{font-weight:700;color:#60a5fa;font-size:.9rem}"
".chips{display:flex;gap:6px;margin-top:4px}"
".chip{flex:1;padding:6px 4px;border-radius:6px;border:1px solid #334155;background:#0b0f14;color:#cbd5e1;font-size:.76rem;font-weight:600;cursor:pointer}"
".row{display:flex;gap:8px;margin-top:8px}"
"button{flex:1;padding:10px 8px;border:0;border-radius:8px;font-weight:700;font-size:.88rem;cursor:pointer;background:#2563eb;color:#fff}"
"button.sec{background:#334155}button.warn{background:#b45309}button.go{background:#16a34a}button.red{background:#b91c1c}"
"button:active{opacity:.8}"
".pw-wrap{display:flex;gap:6px}.pw-wrap input{flex:1}.pw-wrap button{flex:0 0 50px}"
".chk{display:flex;align-items:center;gap:8px;margin-top:8px;font-size:.83rem;color:#cbd5e1}"
".chk input{width:auto}"
".grid{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:8px}"
".kpi{background:#0b0f14;border:1px solid #26313d;border-radius:8px;padding:8px 10px}"
".kpi .k{font-size:.72rem;color:#94a3b8}.kpi .v{font-size:1rem;font-weight:700;color:#f8fafc;margin-top:2px}"
".sub{font-size:.78rem;color:#94a3b8;margin-top:6px;line-height:1.35}"
"#msg{font-size:.83rem;min-height:1.2em;color:#93c5fd;margin-top:6px}"
"</style></head><body>"

"<div class='hdr'><h1>&#128273; Moto e20 v3</h1>"
"<div class='badges'><span id='b_hid' class='badge err'>HID OFF</span>"
"<span id='b_ag' class='badge ok'>AIR-GAP</span>"
"<span id='b_bat' class='badge inf'>--%</span></div></div>"

"<div class='tabs'>"
"<button class='tab act' id='t_key' onclick=\"swTab('key')\">Keychain</button>"
"<button class='tab' id='t_rad' onclick=\"swTab('rad')\">Radios</button>"
"<button class='tab' id='t_bat' onclick=\"swTab('bat')\">Bater&iacute;a</button>"
"</div>"

/* ---- TAB 1: KEYCHAIN ---- */
"<div id='p_key' class='pane act'>"
"<div class='card'>"
"<label for='layout'>Teclado del PC destino (Host)</label>"
"<select id='layout'>"
"<option value='latam'>Espa&ntilde;ol Latinoam&eacute;rica (LATAM)</option>"
"<option value='es'>Espa&ntilde;ol Espa&ntilde;a (ES)</option>"
"<option value='us'>Ingl&eacute;s Estados Unidos (US / GRUB / BIOS)</option>"
"</select>"
"<div class='sl-top'><label for='delay' style='margin:0'>Retardo entre teclas</label><span class='sl-val' id='dval'>10 ms</span></div>"
"<input id='delay' type='range' min='5' max='120' step='5' value='10'>"
"<div class='chips'>"
"<button class='chip' type='button' onclick='setD(10)'>SO (10 ms)</button>"
"<button class='chip' type='button' onclick='setD(45)'>GRUB (45 ms)</button>"
"<button class='chip' type='button' onclick='setD(80)'>BIOS (80 ms)</button>"
"</div>"
"<div class='row'>"
"<button class='sec' onclick=\"gadget('adb+hid')\">HID+ADB</button>"
"<button class='warn' onclick=\"gadget('hid-only')\">Solo HID</button>"
"<button class='sec' onclick=\"gadget('ufp')\">Forzar UFP</button>"
"<button class='sec' onclick=\"gadget('reset')\">USB Stock</button>"
"</div>"
"<div class='sub'>USB-C port_type: <strong id='tc_st'>...</strong></div>"
"<div id='msg'></div>"
"</div>"

"<div class='card'>"
"<label for='user'>Usuario (KeePassDX Magikeyboard)</label>"
"<input id='user' type='text' autocomplete='username' autocapitalize='off' autocorrect='off' spellcheck='false' placeholder='Usuario / Email'>"
"<div class='row'><button onclick='sendField(\"user\",false)'>Enviar Usuario</button>"
"<button class='sec' onclick='sendField(\"user\",true)'>Usuario + Tab</button></div>"
"<label for='pass' style='margin-top:10px'>Contrase&ntilde;a (oculta)</label>"
"<div class='pw-wrap'><input id='pass' type='password' autocomplete='current-password' autocapitalize='off' autocorrect='off' spellcheck='false' placeholder='Contrase&ntilde;a'>"
"<button class='sec' type='button' onclick='togglePw()'>&#128065;</button></div>"
"<label class='chk'><input id='clr' type='checkbox' checked> Borrar campo autom&aacute;ticamente tras enviar</label>"
"<div class='row'><button class='go' onclick='sendField(\"pass\",false)'>Enviar Clave</button>"
"<button class='go' onclick='sendField(\"pass\",true)'>Clave + Enter</button></div>"
"<div class='row'><button onclick='sendBoth()'>Usuario + Tab + Clave + Enter</button></div>"
"</div>"

"<div class='card'>"
"<label>Teclas especiales</label>"
"<div class='row'>"
"<button class='sec' onclick=\"key('tab')\">Tab</button>"
"<button class='sec' onclick=\"key('enter')\">Enter</button>"
"<button class='sec' onclick=\"key('esc')\">Esc</button>"
"<button class='sec' onclick=\"key('backspace')\">Bksp</button>"
"</div>"
"<div class='row'>"
"<button class='sec' onclick=\"key('space')\">Space</button>"
"<button class='warn' onclick=\"key('ctrl_alt_del')\">Ctrl+Alt+Del</button>"
"</div></div>"

"<div class='card'>"
"<label for='free'>Texto libre / prueba</label>"
"<textarea id='free' rows='2' autocapitalize='off' autocorrect='off' spellcheck='false' placeholder='Texto libre para enviar al PC...'></textarea>"
"<div class='row'><button onclick='sendField(\"free\",false)'>Enviar Texto</button>"
"<button class='sec' onclick=\"document.getElementById('free').value=''\">Limpiar</button></div>"
"</div></div>"

/* ---- TAB 2: RADIOS (KERNEL AIR-GAP) ---- */
"<div id='p_rad' class='pane'>"
"<div class='card'>"
"<label>Kill-Switch Maestro de Radios (Nivel Kernel)</label>"
"<div class='row'>"
"<button class='go' onclick=\"setAg('all',1)\">&#128274; Bloquear TODAS</button>"
"<button class='red' onclick=\"setAg('all',0)\">&#128275; Desbloquear TODAS</button>"
"</div>"
"<div id='ag_msg' class='sub'>Arranque Air-Gap ON por defecto incluso tras factory reset.</div>"
"</div>"

"<div class='card'>"
"<label>WCN — Wi-Fi / Bluetooth / FM / GNSS (Marlin3)</label>"
"<div class='grid'>"
"<div class='kpi'><div class='k'>Bloqueo Kernel</div><div class='v' id='ag_wcn'>...</div></div>"
"<div class='kpi'><div class='k'>Energ&iacute;a HW (power_state)</div><div class='v' id='ag_wpwr'>...</div></div>"
"</div>"
"<div class='row'>"
"<button class='go' onclick=\"setAg('wcn',1)\">Apagar WCN (OFF)</button>"
"<button class='sec' onclick=\"setAg('wcn',0)\">Permitir WCN</button>"
"</div></div>"

"<div class='card'>"
"<label>M&oacute;dem Celular — LTE / 3G / 2G (cptl)</label>"
"<div class='grid'>"
"<div class='kpi'><div class='k'>Bloqueo Kernel</div><div class='v' id='ag_mod'>...</div></div>"
"<div class='kpi'><div class='k'>Estado Coprocesador</div><div class='v' id='ag_mst'>...</div></div>"
"</div>"
"<div class='row'>"
"<button class='go' onclick=\"setAg('modem',1)\">Apagar M&oacute;dem (OFF)</button>"
"<button class='sec' onclick=\"setAg('modem',0)\">Permitir M&oacute;dem</button>"
"</div>"
"<div class='sub'>Al desbloquear el m&oacute;dem se reinician <code>modem_control</code> y <code>urild</code> autom&aacute;ticamente sin reiniciar el tel&eacute;fono.</div>"
"</div></div>"

/* ---- TAB 3: BATERIA INTELIGENTE ---- */
"<div id='p_bat' class='pane'>"
"<div class='card'>"
"<label>Protecci&oacute;n Adaptativa de Bater&iacute;a (Estilo Android 15+)</label>"
"<div class='grid'>"
"<div class='kpi'><div class='k'>Estado Pol&iacute;tica</div><div class='v' id='bt_st'>...</div></div>"
"<div class='kpi'><div class='k'>Carga / USB</div><div class='v' id='bt_soc'>...</div></div>"
"<div class='kpi'><div class='k'>Corriente Bater&iacute;a</div><div class='v' id='bt_cur'>...</div></div>"
"<div class='kpi'><div class='k'>Temperatura</div><div class='v' id='bt_tmp'>...</div></div>"
"<div class='kpi'><div class='k'>Voltaje / OCV</div><div class='v' id='bt_vol'>...</div></div>"
"<div class='kpi'><div class='k'>Salud Est. (SoH)</div><div class='v' id='bt_soh'>...</div></div>"
"<div class='kpi'><div class='k'>Ciclos Equiv.</div><div class='v' id='bt_cyc'>...</div></div>"
"<div class='kpi'><div class='k'>Pr&oacute;x. Calibraci&oacute;n</div><div class='v' id='bt_cal'>...</div></div>"
"</div>"
"<div class='row'>"
"<button class='go' onclick=\"setBat('enable')\">Protecci&oacute;n 80% ON</button>"
"<button class='sec' onclick=\"setBat('disable')\">Desactivar (100%)</button>"
"</div>"
"<div class='row'>"
"<button class='warn' onclick=\"setBat('calibrate')\">Calibrar 100% una vez</button>"
"<button class='sec' onclick=\"setBat('cancel_cal')\">Cancelar calibraci&oacute;n</button>"
"</div>"
"<div id='bt_msg' class='sub'>Tope 80% (hist&eacute;resis 75%, 4.15 V max) con bypass power-path en BQ2560x (~0 mA en celda), throttling t&eacute;rmico 38/42 &deg;C y calibraci&oacute;n autom&aacute;tica al 100% (+15 min absorci&oacute;n) cada 14 d&iacute;as o 10 ciclos.</div>"
"</div></div>"

"<script>"
"const ls=document.getElementById('layout'),dl=document.getElementById('delay'),dval=document.getElementById('dval'),msg=document.getElementById('msg');"
"const saved=localStorage.getItem('hid_layout'); if(saved) ls.value=saved;"
"const savedD=localStorage.getItem('hid_delay'); if(savedD){dl.value=savedD;dval.textContent=savedD+' ms';}"
"ls.onchange=()=>localStorage.setItem('hid_layout',ls.value);"
"dl.oninput=()=>{dval.textContent=dl.value+' ms';localStorage.setItem('hid_delay',dl.value);};"
"function setD(v){dl.value=v;dval.textContent=v+' ms';localStorage.setItem('hid_delay',v);}"
"function swTab(t){['key','rad','bat'].forEach(x=>{document.getElementById('t_'+x).classList.toggle('act',x===t);document.getElementById('p_'+x).classList.toggle('act',x===t);});localStorage.setItem('aruba_tab',t);}"
"const stTab=localStorage.getItem('aruba_tab'); if(stTab&&['key','rad','bat'].includes(stTab)) swTab(stTab);"
"async function poll(){try{const r=await fetch('/api/system');const j=await r.json();"
"const bh=document.getElementById('b_hid'); bh.textContent=j.hidg0?'HID OK':'HID OFF'; bh.className='badge '+(j.hidg0?'ok':'err');"
"const allAg=(j.airgap.wcn_block===1&&j.airgap.modem_block===1);"
"const ba=document.getElementById('b_ag'); ba.textContent=allAg?'AIR-GAP ON':'RADIOS ON'; ba.className='badge '+(allAg?'ok':'wrn');"
"const bb=document.getElementById('b_bat'); bb.textContent=j.battery.capacity+'%'; bb.className='badge '+(j.battery.state==='bypass_limit'?'ok':'inf');"
"document.getElementById('tc_st').textContent=j.typec;"
"document.getElementById('ag_wcn').textContent=j.airgap.wcn_block?'BLOQUEADO':'Permitido';"
"document.getElementById('ag_wpwr').textContent=j.airgap.wcn_power+(j.airgap.wcn_power==='0x0'?' (OFF)':' (ON)');"
"document.getElementById('ag_mod').textContent=j.airgap.modem_block?'BLOQUEADO':'Permitido';"
"document.getElementById('ag_mst').textContent=j.airgap.modem_status;"
"const b=j.battery;"
"document.getElementById('bt_st').textContent=b.state+(b.enabled?' ('+b.limit_soc+'%)':'');"
"document.getElementById('bt_soc').textContent=b.capacity+'% ('+b.psy_status+')';"
"document.getElementById('bt_cur').textContent=b.current_ma+' mA (chg='+b.chg_en+')';"
"document.getElementById('bt_tmp').textContent=(b.temp_dc/10).toFixed(1)+' C';"
"document.getElementById('bt_vol').textContent=(b.voltage_mv/1000).toFixed(3)+'V / '+(b.ocv_mv/1000).toFixed(3)+'V';"
"document.getElementById('bt_soh').textContent=(b.soh_x10/10).toFixed(1)+'% ('+b.charge_full_mah+'/'+b.design_mah+' mAh)';"
"document.getElementById('bt_cyc').textContent=(b.cycles_x100/100).toFixed(2)+' (cals: '+b.cal_count+')';"
"document.getElementById('bt_cal').textContent=b.calibrate_once?'EN CURSO (100%)':('En '+b.days_to_cal+' d');"
"}catch(e){}}"
"function togglePw(){const p=document.getElementById('pass');p.type=p.type==='password'?'text':'password';}"
"async function postText(txt){const r=await fetch('/api/type',{method:'POST',headers:{'X-Layout':ls.value,'X-Delay':dl.value,'Content-Type':'text/plain;charset=utf-8'},body:txt});"
"if(!r.ok){msg.textContent='Error: /dev/hidg0 OFF (pulsa Solo HID o HID+ADB)';return false;}msg.textContent='Enviado ('+ls.value.toUpperCase()+', '+dl.value+'ms)';return true;}"
"async function key(k){const r=await fetch('/api/key',{method:'POST',headers:{'X-Key':k,'X-Delay':dl.value}});msg.textContent=r.ok?'Tecla: '+k:'Error /dev/hidg0';}"
"async function sendField(id,extra){const el=document.getElementById(id);if(!el.value){msg.textContent='Campo vacio';return;}"
"let t=el.value;if(extra)t+=(id==='user'?'\\t':'\\n');if(await postText(t)){if(id==='pass'&&document.getElementById('clr').checked)el.value='';}}"
"async function sendBoth(){const u=document.getElementById('user'),p=document.getElementById('pass');"
"if(!u.value&&!p.value){msg.textContent='Completa usuario o clave';return;}"
"const t=u.value+'\\t'+p.value+'\\n';if(await postText(t)){if(document.getElementById('clr').checked){p.value='';u.value='';}}}"
"async function gadget(m){msg.textContent='Aplicando '+m+'...';await fetch('/api/gadget',{method:'POST',headers:{'X-Mode':m}});setTimeout(poll,1200);msg.textContent='Modo '+m+' aplicado';}"
"async function setAg(t,v){document.getElementById('ag_msg').textContent='Aplicando '+t+'='+v+'...';await fetch('/api/airgap',{method:'POST',headers:{'X-Target':t,'X-Val':String(v)}});setTimeout(poll,800);document.getElementById('ag_msg').textContent='Air-Gap actualizado ('+t+'='+v+')';}"
"async function setBat(a){document.getElementById('bt_msg').textContent='Aplicando '+a+'...';await fetch('/api/battery',{method:'POST',headers:{'X-Action':a}});setTimeout(poll,800);document.getElementById('bt_msg').textContent='Politica de bateria actualizada ('+a+')';}"
"poll();setInterval(poll,3000);"
"</script></body></html>";

static void send_resp(int fd, const char *status, const char *ctype, const char *body, u64 blen) {
    char hdr[256];
    const char *p1 = "HTTP/1.1 ";
    const char *p2 = "\r\nContent-Type: ";
    const char *p3 = "\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: ";
    const char *p4 = "\r\n\r\n";

    u64 n = 0;
    for (u64 i = 0; p1[i]; i++) hdr[n++] = p1[i];
    for (u64 i = 0; status[i]; i++) hdr[n++] = status[i];
    for (u64 i = 0; p2[i]; i++) hdr[n++] = p2[i];
    for (u64 i = 0; ctype[i]; i++) hdr[n++] = ctype[i];
    for (u64 i = 0; p3[i]; i++) hdr[n++] = p3[i];

    char num[24];
    u64 ni = 0, tmp = blen;
    if (tmp == 0) num[ni++] = '0';
    else {
        while (tmp > 0) { num[ni++] = (char)('0' + (tmp % 10)); tmp /= 10; }
    }
    while (ni > 0) hdr[n++] = num[--ni];
    for (u64 i = 0; p4[i]; i++) hdr[n++] = p4[i];

    write_all(fd, hdr, n);
    if (blen > 0) write_all(fd, body, blen);
}

static u8 req_buf[16384];
static char json_buf[2048];

static void handle_client(int cfd) {
    u64 total = 0, hdr_end = 0, clen = 0;

    while (total < sizeof(req_buf) - 1) {
        i64 r = sys_read(cfd, req_buf + total, sizeof(req_buf) - 1 - total);
        if (r <= 0) break;
        total += (u64)r;
        req_buf[total] = 0;
        if (hdr_end == 0) {
            for (u64 i = 0; i + 3 < total; i++) {
                if (req_buf[i] == '\r' && req_buf[i + 1] == '\n' &&
                    req_buf[i + 2] == '\r' && req_buf[i + 3] == '\n') {
                    hdr_end = i + 4;
                    u64 cl_len = 0;
                    const char *cl = find_header((const char *)req_buf, hdr_end, "Content-Length", &cl_len);
                    if (cl) clen = parse_uint(cl, cl_len);
                    break;
                }
            }
        }
        if (hdr_end > 0 && total >= hdr_end + clen) break;
    }

    if (hdr_end == 0) return;

    const char *req = (const char *)req_buf;
    if (startswith(req, "GET / ") || startswith(req, "GET /index.html ")) {
        send_resp(cfd, "200 OK", "text/html; charset=utf-8", INDEX_HTML, sizeof(INDEX_HTML) - 1);
    } else if (startswith(req, "GET /api/status ")) {
        const char *j = (sys_access("/dev/hidg0") == 0) ? "{\"hidg0\":true}" : "{\"hidg0\":false}";
        send_resp(cfd, "200 OK", "application/json", j, slen(j));
    } else if (startswith(req, "GET /api/system ")) {
        u64 jlen = build_system_json(json_buf, sizeof(json_buf));
        send_resp(cfd, "200 OK", "application/json", json_buf, jlen);
    } else if (startswith(req, "POST /api/type ")) {
        u64 llen = 0, dlen = 0;
        const char *lh = find_header(req, hdr_end, "X-Layout", &llen);
        const char *dh = find_header(req, hdr_end, "X-Delay", &dlen);
        int layout = LAYOUT_LATAM;
        if (lh && llen == 2 && ci_eq_n(lh, "es", 2)) layout = LAYOUT_ES;
        else if (lh && llen == 2 && ci_eq_n(lh, "us", 2)) layout = LAYOUT_US;
        u64 delay_ms = (dh && dlen > 0) ? parse_uint(dh, dlen) : 10;

        u64 body_len = (total > hdr_end) ? (total - hdr_end) : 0;
        if (clen > 0 && body_len > clen) body_len = clen;
        int rc = type_utf8(layout, delay_ms, req_buf + hdr_end, body_len);
        const char *resp = (rc == 0) ? "{\"ok\":true}" : "{\"ok\":false}";
        send_resp(cfd, (rc == 0) ? "200 OK" : "500 Error", "application/json", resp, slen(resp));
    } else if (startswith(req, "POST /api/key ")) {
        u64 klen = 0, dlen = 0;
        const char *kh = find_header(req, hdr_end, "X-Key", &klen);
        const char *dh = find_header(req, hdr_end, "X-Delay", &dlen);
        u64 delay_ms = (dh && dlen > 0) ? parse_uint(dh, dlen) : 10;
        int ok = (kh && send_special(kh, klen, delay_ms) == 0);
        const char *resp = ok ? "{\"ok\":true}" : "{\"ok\":false}";
        send_resp(cfd, ok ? "200 OK" : "500 Error", "application/json", resp, slen(resp));
    } else if (startswith(req, "POST /api/gadget ")) {
        u64 mlen = 0;
        const char *mh = find_header(req, hdr_end, "X-Mode", &mlen);
        if (mh && mlen == 8 && ci_eq_n(mh, "hid-only", 8)) run_gadget_mode("hid-only");
        else if (mh && mlen == 3 && ci_eq_n(mh, "ufp", 3)) run_gadget_mode("ufp");
        else if (mh && mlen == 5 && ci_eq_n(mh, "reset", 5)) run_gadget_mode("reset");
        else run_gadget_mode("adb+hid");
        const char *ok = "{\"ok\":true}";
        send_resp(cfd, "200 OK", "application/json", ok, slen(ok));
    } else if (startswith(req, "POST /api/airgap ")) {
        u64 tlen = 0, vlen = 0;
        const char *th = find_header(req, hdr_end, "X-Target", &tlen);
        const char *vh = find_header(req, hdr_end, "X-Val", &vlen);
        int val = (vh && vlen > 0 && vh[0] == '0') ? 0 : 1;
        if (th && tlen == 3 && ci_eq_n(th, "wcn", 3)) {
            apply_airgap_wcn(val);
        } else if (th && tlen == 5 && ci_eq_n(th, "modem", 5)) {
            apply_airgap_modem(val);
        } else {
            apply_airgap_wcn(val);
            apply_airgap_modem(val);
        }
        state_save();
        const char *ok = "{\"ok\":true}";
        send_resp(cfd, "200 OK", "application/json", ok, slen(ok));
    } else if (startswith(req, "POST /api/battery ")) {
        u64 alen = 0;
        const char *ah = find_header(req, hdr_end, "X-Action", &alen);
        if (ah && alen == 6 && ci_eq_n(ah, "enable", 6)) {
            g_st.batt_enabled = 1;
            apply_battery_policy();
            state_save();
        } else if (ah && alen == 7 && ci_eq_n(ah, "disable", 7)) {
            g_st.batt_enabled = 0;
            apply_battery_policy();
            state_save();
        } else if (ah && alen == 9 && ci_eq_n(ah, "calibrate", 9)) {
            g_st.batt_enabled = 1;
            apply_battery_policy();
            write_file_str("/sys/kernel/aruba_battery/calibrate_once", "1\n");
            g_st.was_calibrating = 1;
            state_save();
        } else if (ah && alen == 10 && ci_eq_n(ah, "cancel_cal", 10)) {
            write_file_str("/sys/kernel/aruba_battery/calibrate_once", "0\n");
            g_st.was_calibrating = 0;
            state_save();
        }
        const char *ok = "{\"ok\":true}";
        send_resp(cfd, "200 OK", "application/json", ok, slen(ok));
    } else {
        const char *nf = "Not Found";
        send_resp(cfd, "404 Not Found", "text/plain", nf, slen(nf));
    }
}

void _start(void) {
    struct k_sigaction sa = { .handler = SIG_IGN, .flags = 0, .restorer = 0, .mask = 0 };
    sc6(SYS_rt_sigaction, SIGPIPE, (u64)&sa, 0, 8, 0, 0);

    /* Load persistent Air-Gap + Battery policy and sync kernel sysfs */
    state_load();
    apply_airgap_wcn(g_st.airgap_wcn);
    apply_airgap_modem(g_st.airgap_modem);
    apply_battery_policy();
    battery_health_tick();

    int sfd = (int)sc6(SYS_socket, AF_INET, SOCK_STREAM, 0, 0, 0, 0);
    if (sfd < 0) sc6(SYS_exit, 1, 0, 0, 0, 0, 0);

    int one = 1;
    sc6(SYS_setsockopt, (u64)sfd, SOL_SOCKET, SO_REUSEADDR, (u64)&one, sizeof(one), 0);

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port   = (u16)(((PORT_NUM & 0xFF) << 8) | ((PORT_NUM >> 8) & 0xFF));
    /* Strictly 127.0.0.1 (loopback only, never exposed to Wi-Fi/network) */
    addr.sin_addr   = 0x0100007FU;

    if (sc6(SYS_bind, (u64)sfd, (u64)&addr, sizeof(addr), 0, 0, 0) < 0) {
        sc6(SYS_exit, 2, 0, 0, 0, 0, 0);
    }
    if (sc6(SYS_listen, (u64)sfd, 16, 0, 0, 0, 0) < 0) {
        sc6(SYS_exit, 3, 0, 0, 0, 0, 0);
    }

    for (;;) {
        struct pollfd pfd = { .fd = sfd, .events = POLLIN, .revents = 0 };
        struct timespec tmo = { .tv_sec = 60, .tv_nsec = 0 };
        i64 pr = sc6(SYS_ppoll, (u64)&pfd, 1, (u64)&tmo, 0, 8, 0);
        if (pr > 0 && (pfd.revents & POLLIN)) {
            int cfd = (int)sc6(SYS_accept, (u64)sfd, 0, 0, 0, 0, 0);
            if (cfd >= 0) {
                handle_client(cfd);
                sys_close(cfd);
            }
        }
        if (sys_time_sec() - g_st.last_tick_epoch >= 60) {
            battery_health_tick();
        }
    }
}
