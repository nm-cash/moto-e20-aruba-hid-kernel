/*
 * hid-keychaind — Standalone freestanding ARM64 static loopback-only (127.0.0.1:8787)
 * USB HID Keychain web server for rooted Android devices with /dev/hidg0.
 * Supports LATAM (es-LA), ES (es-ES), and US (en-US) host keyboard layouts.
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
#define SYS_openat      56
#define SYS_close       57
#define SYS_read        63
#define SYS_write       64
#define SYS_faccessat   48
#define SYS_exit        93
#define SYS_nanosleep   101
#define SYS_rt_sigaction 134
#define SYS_socket      198
#define SYS_bind        200
#define SYS_listen      201
#define SYS_accept      202
#define SYS_setsockopt  208
#define SYS_clone       220
#define SYS_execve      221
#define SYS_wait4       260

#define AT_FDCWD        (-100)
#define O_WRONLY        1
#define F_OK            0

#define AF_INET         2
#define SOCK_STREAM     1
#define SOL_SOCKET      1
#define SO_REUSEADDR    2
#define SIGPIPE         13
#define SIGCHLD         17
#define SIG_IGN         ((void *)1)

#define PORT_NUM        8787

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
    u8 dead; /* 1 = follow with Space to materialize dead key */
};

static int send_hid_key(int fd, u8 mod, u8 code, u64 delay_ms) {
    u8 down[8] = { mod, 0, code, 0, 0, 0, 0, 0 };
    u8 up[8]   = { 0, 0, 0, 0, 0, 0, 0, 0 };
    if (delay_ms < 5) delay_ms = 5;
    if (delay_ms > 200) delay_ms = 200;
    if (sys_write(fd, down, 8) != 8) return -1;
    sys_msleep(delay_ms);
    if (sys_write(fd, up, 8) != 8) return -1;
    sys_msleep(delay_ms);
    return 0;
}

static int lookup_key(int layout, u32 cp, struct hid_key *k) {
    k->mod = 0; k->code = 0; k->dead = 0;

    /* Common across US / LATAM / ES */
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

    /* Shared symbols between LATAM and ES (XKB latin(type4)) */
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
        case 0x00F1: k->code = 0x33; return 1; /* ñ */
        case 0x00D1: k->mod = MOD_LSHIFT; k->code = 0x33; return 1; /* Ñ */
    }

    if (layout == LAYOUT_LATAM) {
        switch (cp) {
            case '|': k->code = 0x35; return 1;                        /* <TLDE> */
            case '@': k->mod = MOD_RALT; k->code = 0x14; return 1;     /* AltGr+Q (Linux+Win LATAM) */
            case '#': k->mod = MOD_LSHIFT; k->code = 0x20; return 1;   /* Shift+3 */
            case '~': k->mod = MOD_RALT; k->code = 0x30; return 1;     /* AltGr++ */
            case '\\': k->mod = MOD_RALT; k->code = 0x2d; return 1;    /* AltGr+' */
            case 0x00BF: k->code = 0x2e; return 1;                     /* ¿ */
            case 0x00A1: k->mod = MOD_LSHIFT; k->code = 0x2e; return 1;/* ¡ */
            case '{': k->code = 0x34; return 1;                        /* <AC11> */
            case '[': k->mod = MOD_LSHIFT; k->code = 0x34; return 1;   /* Shift+<AC11> */
            case '^': k->mod = MOD_RALT; k->code = 0x34; k->dead = 1; return 1;
            case '}': k->code = 0x31; return 1;                        /* <BKSL> */
            case ']': k->mod = MOD_LSHIFT; k->code = 0x31; return 1;   /* Shift+<BKSL> */
            case '`': k->mod = MOD_RALT; k->code = 0x31; k->dead = 1; return 1;
            case 0x00B0: k->mod = MOD_LSHIFT; k->code = 0x35; return 1;/* ° */
        }
    } else if (layout == LAYOUT_ES) {
        switch (cp) {
            case '|': k->mod = MOD_RALT; k->code = 0x1e; return 1;     /* AltGr+1 */
            case '@': k->mod = MOD_RALT; k->code = 0x1f; return 1;     /* AltGr+2 */
            case '#': k->mod = MOD_RALT; k->code = 0x20; return 1;     /* AltGr+3 */
            case '~': k->mod = MOD_RALT; k->code = 0x21; return 1;     /* AltGr+4 */
            case '\\': k->mod = MOD_RALT; k->code = 0x35; return 1;    /* AltGr+<TLDE> */
            case 0x00A1: k->code = 0x2e; return 1;                     /* ¡ */
            case 0x00BF: k->mod = MOD_LSHIFT; k->code = 0x2e; return 1;/* ¿ */
            case '`': k->code = 0x2f; k->dead = 1; return 1;
            case '^': k->mod = MOD_LSHIFT; k->code = 0x2f; k->dead = 1; return 1;
            case '[': k->mod = MOD_RALT; k->code = 0x2f; return 1;
            case ']': k->mod = MOD_RALT; k->code = 0x30; return 1;
            case '{': k->mod = MOD_RALT; k->code = 0x34; return 1;
            case '}': k->mod = MOD_RALT; k->code = 0x31; return 1;
            case 0x00E7: k->code = 0x31; return 1;                     /* ç */
            case 0x00C7: k->mod = MOD_LSHIFT; k->code = 0x31; return 1;/* Ç */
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
            cp = b;
            i += 1;
        } else if ((b & 0xE0) == 0xC0 && i + 1 < len) {
            cp = ((u32)(b & 0x1F) << 6) | (u32)(buf[i + 1] & 0x3F);
            i += 2;
        } else if ((b & 0xF0) == 0xE0 && i + 2 < len) {
            cp = ((u32)(b & 0x0F) << 12) | ((u32)(buf[i + 1] & 0x3F) << 6) | (u32)(buf[i + 2] & 0x3F);
            i += 3;
        } else {
            i += 1;
            continue;
        }

        struct hid_key k;
        if (lookup_key(layout, cp, &k)) {
            if (send_hid_key(fd, k.mod, k.code, delay_ms) < 0) {
                sys_close(fd);
                return -2;
            }
            if (k.dead) {
                if (send_hid_key(fd, MOD_NONE, 0x2c, delay_ms) < 0) {
                    sys_close(fd);
                    return -2;
                }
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

static void run_gadget_mode(const char *mode) {
    /* fork via clone(SIGCHLD, 0) */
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

/* ==================== EMBEDDED MOBILE WEB UI ==================== */
static const char INDEX_HTML[] =
"<!DOCTYPE html><html lang='es'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1,maximum-scale=1'>"
"<title>Moto e20 USB HID Keychain</title>"
"<style>"
"*{box-sizing:border-box;font-family:system-ui,-apple-system,sans-serif}"
"body{margin:0;padding:14px;background:#0f1419;color:#e7e9ea}"
"h1{font-size:1.15rem;margin:0 0 10px;display:flex;align-items:center;justify-content:space-between}"
".badge{font-size:.75rem;padding:4px 9px;border-radius:999px;font-weight:700}"
".ok{background:#123c24;color:#4ade80}.err{background:#451a1a;color:#f87171}"
".card{background:#19212a;border:1px solid #2b3642;border-radius:12px;padding:12px;margin-bottom:12px}"
"label{display:block;font-size:.82rem;color:#94a3b8;margin-bottom:4px}"
"select,input,textarea{width:100%;padding:11px;border-radius:8px;border:1px solid #334155;background:#0b0f14;color:#f8fafc;font-size:1rem}"
".row{display:flex;gap:8px;margin-top:8px}"
"button{flex:1;padding:11px 10px;border:0;border-radius:8px;font-weight:700;font-size:.92rem;cursor:pointer;background:#2563eb;color:#fff}"
"button.sec{background:#334155}button.warn{background:#b45309}button.go{background:#16a34a}"
"button:active{opacity:.8}"
".pw-wrap{display:flex;gap:6px}.pw-wrap input{flex:1}.pw-wrap button{flex:0 0 54px}"
".chk{display:flex;align-items:center;gap:8px;margin-top:8px;font-size:.85rem;color:#cbd5e1}"
".chk input{width:auto}"
"#msg{font-size:.85rem;min-height:1.2em;color:#93c5fd;margin-top:6px}"
"</style></head><body>"
"<h1><span>&#128273; Moto e20 HID Keychain</span><span id='st' class='badge err'>...</span></h1>"
"<div class='card'>"
"<label for='layout'>Distribuci&oacute;n del teclado del PC destino (Host)</label>"
"<select id='layout'>"
"<option value='latam'>Espa&ntilde;ol Latinoam&eacute;rica (LATAM)</option>"
"<option value='es'>Espa&ntilde;ol Espa&ntilde;a (ES)</option>"
"<option value='us'>Ingl&eacute;s Estados Unidos (US / GRUB / BIOS)</option>"
"</select>"
"<label for='delay' style='margin-top:8px'>Velocidad de tipeo (usar GRUB/BIOS para LUKS o UEFI)</label>"
"<select id='delay'>"
"<option value='10'>Normal / SO (10 ms)</option>"
"<option value='45'>GRUB / UEFI / BIOS (45 ms)</option>"
"<option value='80'>Ultra-lento / BIOS estricta (80 ms)</option>"
"</select>"
"<div class='row'>"
"<button class='sec' onclick=\"gadget('adb+hid')\">HID+ADB</button>"
"<button class='warn' onclick=\"gadget('hid-only')\">Solo HID (UEFI)</button>"
"<button class='sec' onclick=\"gadget('ufp')\">Forzar UFP</button>"
"<button class='sec' onclick=\"gadget('reset')\">USB Stock</button>"
"</div>"
"<div id='msg'></div>"
"</div>"

"<div class='card'>"
"<label for='user'>Usuario (usa KeePassDX Magikeyboard aqu&iacute;)</label>"
"<input id='user' type='text' autocomplete='username' autocapitalize='off' autocorrect='off' spellcheck='false' placeholder='Usuario / Email'>"
"<div class='row'><button onclick='sendField(\"user\",false)'>Enviar Usuario</button>"
"<button class='sec' onclick='sendField(\"user\",true)'>Usuario + Tab</button></div>"
"<label for='pass' style='margin-top:12px'>Contrase&ntilde;a (oculta)</label>"
"<div class='pw-wrap'><input id='pass' type='password' autocomplete='current-password' autocapitalize='off' autocorrect='off' spellcheck='false' placeholder='Contrase&ntilde;a'>"
"<button class='sec' type='button' onclick='togglePw()'>&#128065;</button></div>"
"<label class='chk'><input id='clr' type='checkbox' checked> Borrar campo autom&aacute;ticamente tras enviar</label>"
"<div class='row'><button class='go' onclick='sendField(\"pass\",false)'>Enviar Clave</button>"
"<button class='go' onclick='sendField(\"pass\",true)'>Clave + Enter</button></div>"
"<div class='row'><button onclick='sendBoth()'>Usuario + Tab + Clave + Enter</button></div>"
"</div>"

"<div class='card'>"
"<label>Teclas especiales r&aacute;pidas</label>"
"<div class='row'>"
"<button class='sec' onclick=\"key('tab')\">Tab</button>"
"<button class='sec' onclick=\"key('enter')\">Enter</button>"
"<button class='sec' onclick=\"key('esc')\">Esc</button>"
"<button class='sec' onclick=\"key('backspace')\">Bksp</button>"
"</div>"
"<div class='row'>"
"<button class='sec' onclick=\"key('space')\">Space</button>"
"<button class='warn' onclick=\"key('ctrl_alt_del')\">Ctrl+Alt+Del</button>"
"</div>"
"</div>"

"<div class='card'>"
"<label for='free'>Texto libre / prueba</label>"
"<textarea id='free' rows='2' autocapitalize='off' autocorrect='off' spellcheck='false' placeholder='Texto libre para enviar al PC...'></textarea>"
"<div class='row'><button onclick='sendField(\"free\",false)'>Enviar Texto</button>"
"<button class='sec' onclick=\"document.getElementById('free').value=''\">Limpiar</button></div>"
"</div>"

"<script>"
"const ls=document.getElementById('layout'),dl=document.getElementById('delay'),msg=document.getElementById('msg'),st=document.getElementById('st');"
"const saved=localStorage.getItem('hid_layout'); if(saved) ls.value=saved;"
"const savedD=localStorage.getItem('hid_delay'); if(savedD) dl.value=savedD;"
"ls.onchange=()=>localStorage.setItem('hid_layout',ls.value);"
"dl.onchange=()=>localStorage.setItem('hid_delay',dl.value);"
"async function check(){try{const r=await fetch('/api/status');const j=await r.json();"
"st.textContent=j.hidg0?'/dev/hidg0 OK':'/dev/hidg0 OFF';st.className='badge '+(j.hidg0?'ok':'err');}catch(e){}}"
"function togglePw(){const p=document.getElementById('pass');p.type=p.type==='password'?'text':'password';}"
"async function postText(txt){const r=await fetch('/api/type',{method:'POST',headers:{'X-Layout':ls.value,'X-Delay':dl.value,'Content-Type':'text/plain;charset=utf-8'},body:txt});"
"if(!r.ok){msg.textContent='Error: /dev/hidg0 no disponible (pulsa Solo HID o HID+ADB)';return false;}msg.textContent='Enviado ('+ls.value.toUpperCase()+', '+dl.value+'ms)';return true;}"
"async function key(k){const r=await fetch('/api/key',{method:'POST',headers:{'X-Key':k,'X-Delay':dl.value}});msg.textContent=r.ok?'Tecla: '+k:'Error /dev/hidg0';}"
"async function sendField(id,extra){const el=document.getElementById(id);if(!el.value){msg.textContent='Campo vacio';return;}"
"let t=el.value;if(extra)t+=(id==='user'?'\\t':'\\n');if(await postText(t)){if(id==='pass'&&document.getElementById('clr').checked)el.value='';}}"
"async function sendBoth(){const u=document.getElementById('user'),p=document.getElementById('pass');"
"if(!u.value&&!p.value){msg.textContent='Completa usuario o clave';return;}"
"const t=u.value+'\\t'+p.value+'\\n';if(await postText(t)){if(document.getElementById('clr').checked){p.value='';u.value='';}}}"
"async function gadget(m){msg.textContent='Aplicando '+m+'...';await fetch('/api/gadget',{method:'POST',headers:{'X-Mode':m}});setTimeout(check,1500);msg.textContent='Modo '+m+' aplicado';}"
"check();setInterval(check,3000);"
"</script></body></html>";

static void send_resp(int fd, const char *status, const char *ctype, const char *body, u64 blen) {
    char hdr[256];
    /* Build minimal HTTP/1.1 header */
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

    /* decimal blen */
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

static void handle_client(int cfd) {
    u64 total = 0;
    u64 hdr_end = 0;
    u64 clen = 0;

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
        if (sys_access("/dev/hidg0") == 0) {
            const char *ok = "{\"hidg0\":true}";
            send_resp(cfd, "200 OK", "application/json", ok, slen(ok));
        } else {
            const char *no = "{\"hidg0\":false}";
            send_resp(cfd, "200 OK", "application/json", no, slen(no));
        }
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
        if (rc == 0) {
            const char *ok = "{\"ok\":true}";
            send_resp(cfd, "200 OK", "application/json", ok, slen(ok));
        } else {
            const char *err = "{\"ok\":false}";
            send_resp(cfd, "500 Error", "application/json", err, slen(err));
        }
    } else if (startswith(req, "POST /api/key ")) {
        u64 klen = 0, dlen = 0;
        const char *kh = find_header(req, hdr_end, "X-Key", &klen);
        const char *dh = find_header(req, hdr_end, "X-Delay", &dlen);
        u64 delay_ms = (dh && dlen > 0) ? parse_uint(dh, dlen) : 10;
        if (kh && send_special(kh, klen, delay_ms) == 0) {
            const char *ok = "{\"ok\":true}";
            send_resp(cfd, "200 OK", "application/json", ok, slen(ok));
        } else {
            const char *err = "{\"ok\":false}";
            send_resp(cfd, "500 Error", "application/json", err, slen(err));
        }
    } else if (startswith(req, "POST /api/gadget ")) {
        u64 mlen = 0;
        const char *mh = find_header(req, hdr_end, "X-Mode", &mlen);
        if (mh && mlen == 8 && ci_eq_n(mh, "hid-only", 8)) run_gadget_mode("hid-only");
        else if (mh && mlen == 3 && ci_eq_n(mh, "ufp", 3)) run_gadget_mode("ufp");
        else if (mh && mlen == 5 && ci_eq_n(mh, "reset", 5)) run_gadget_mode("reset");
        else run_gadget_mode("adb+hid");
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
        int cfd = (int)sc6(SYS_accept, (u64)sfd, 0, 0, 0, 0, 0);
        if (cfd < 0) continue;
        handle_client(cfd);
        sys_close(cfd);
    }
}
