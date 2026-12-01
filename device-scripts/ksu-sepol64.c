/*
 * Freestanding 64-bit ARM64 helper to call KernelSU CMD_SET_SEPOLICY
 * with native 64-bit struct sepol_data pointers on 32-bit-userspace / 64-bit-kernel devices (Moto e20 aruba).
 */
typedef unsigned int u32;
typedef unsigned long u64;
typedef long i64;

#define KERNEL_SU_OPTION 0xDEADBEEFU
#define CMD_SET_SEPOLICY 8UL
#define CMD_NORMAL_PERM  1U
#define CMD_TYPE_ATTR    5U

#define SYS_write 64
#define SYS_exit  93
#define SYS_prctl 167

struct sepol_data {
    u32 cmd;
    u32 subcmd;
    const char *sepol1;
    const char *sepol2;
    const char *sepol3;
    const char *sepol4;
    const char *sepol5;
    const char *sepol6;
    const char *sepol7;
};

static inline i64 sc5(u64 nr, u64 a0, u64 a1, u64 a2, u64 a3, u64 a4) {
    register u64 x8 __asm__("x8") = nr;
    register u64 x0 __asm__("x0") = a0;
    register u64 x1 __asm__("x1") = a1;
    register u64 x2 __asm__("x2") = a2;
    register u64 x3 __asm__("x3") = a3;
    register u64 x4 __asm__("x4") = a4;
    __asm__ volatile("svc #0"
                     : "+r"(x0)
                     : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4)
                     : "memory");
    return (i64)x0;
}

static void writes(const char *s) {
    u64 n = 0;
    while (s[n]) n++;
    sc5(SYS_write, 1, (u64)s, n, 0, 0);
}

static int apply_rule(struct sepol_data *d) {
    u32 reply = 0;
    sc5(SYS_prctl, KERNEL_SU_OPTION, CMD_SET_SEPOLICY, 0, (u64)d, (u64)&reply);
    return (reply == KERNEL_SU_OPTION) ? 0 : 1;
}

void _start(void) {
    const char *domains[] = {
        "appdomain",
        "untrusted_app",
        "untrusted_app_29",
        "untrusted_app_27",
        "untrusted_app_25",
    };
    const char *perms[] = {
        "getattr", "open", "read", "write", "ioctl", "append",
    };

    int ok = 0, fail = 0;
    for (u64 i = 0; i < sizeof(domains) / sizeof(domains[0]); i++) {
        for (u64 j = 0; j < sizeof(perms) / sizeof(perms[0]); j++) {
            struct sepol_data d = {
                .cmd = CMD_NORMAL_PERM,
                .subcmd = 1,
                .sepol1 = domains[i],
                .sepol2 = "device",
                .sepol3 = "chr_file",
                .sepol4 = perms[j],
            };
            if (apply_rule(&d) == 0) ok++;
            else fail++;
        }
    }

    struct sepol_data attr = {
        .cmd = CMD_TYPE_ATTR,
        .subcmd = 1,
        .sepol1 = "device",
        .sepol2 = "mlstrustedobject",
    };
    if (apply_rule(&attr) == 0) ok++;
    else fail++;

    if (ok > 0) {
        writes("ksu-sepol64: OK\n");
    } else {
        writes("ksu-sepol64: FAIL\n");
    }
    sc5(SYS_exit, (ok > 0) ? 0 : 1, 0, 0, 0, 0);
    __builtin_unreachable();
}
