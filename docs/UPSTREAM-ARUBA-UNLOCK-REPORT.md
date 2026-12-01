# Hardware Evidence (`XT2155-1`) & KernelSU v0.9.5 ARMv7/ARM64 Fixes for `daddyparodz/moto-e20-aruba-unlock`

*(Ready-to-post Issue / Discussion draft for https://github.com/daddyparodz/moto-e20-aruba-unlock)*

---

## Title
`[Hardware Evidence + KernelSU Fixes] XT2155-1 (RONS31.267-94-14) verified + 32/64-bit sepolicy compat, Shell CapEff=0, and factory-reset sucompat fallback`

## Summary

Thank you for the extraordinarily thorough work on `moto-e20-aruba-unlock` — the exact provenance, `KERNELSU-BUILD.md`, `KNOWN-FAILURES.md`, and paired ARMv7 `manager.apk` + `ksud` made it possible to bring up a custom USB HID Gadget kernel on a **Motorola Moto E20 `XT2155-1`** (`aruba`, Unisoc UMS9230, eMMC, slot `_a`, `RONS31.267-94-14`).

Below are four concrete hardware-verified findings and minimal kernel fixes from this work that may help both `moto-e20-aruba-unlock` and future `aruba` contributors.

---

### 1. Hardware Compatibility Observation on `XT2155-1`

- Device: Motorola Moto E20 **`XT2155-1`** (`ro.product.device=aruba`, `ro.build.display.id=RONS31.267-94-14`, `ro.boot.slot_suffix=_a`, eMMC).
- Bootloader unlock, paired ARMv7 `manager.apk` (`57FB4AAEFF55D4B8A0428738399CCF3D27153FC7F3BC50565B7EDFB291B90AF2`), and ARMv7 `ksud` (`504DBBE6439F82F5624A891DF31885FACB74FAA1AD89FCC302968842403A8AD5`) worked on `XT2155-1`.
- Rebuilding from `MotorolaMobilityLLC/kernel-sprd` tag `MMI-RONS31.267-94-14` (`3b4ca0fee2002a4940b0d9e86ebf8dac96eac418`) using Android Clang `r383902` (`LLVM b397f810...`), stock `IKCONFIG` (`E2A51353...`), and `LOCALVERSION="+-ab8ddaf"` preserves exact kernel module ABI parity (`vermagic = 4.14.199+-ab8ddaf SMP preempt mod_unload modversions aarch64`, `module_layout = 0x36aac43d`).

---

### 2. Bug & Hotfix: `adb shell` Root Gets `CapEff: 0000000000000000` Under `CONFIG_KSU_DEBUG=y`

In upstream KernelSU v0.9.5 (`kernel/allowlist.c`), even after adding `.version = KSU_APP_PROFILE_VER` to `ksu_grant_root_to_shell()`, `.rp_config.use_default` remains `false` and `profile.rp_config.profile.capabilities` is zero-initialized.

**Observed on hardware:**
- `adb shell "su -c 'id; id -Z'"` reports `uid=0(root) context=u:r:su:s0`, **but** `grep CapEff /proc/self/status` reports `CapEff: 0000000000000000`.
- As a result, root shells over ADB fail with `Permission denied` on non-root-owned directories such as `/config/usb_gadget/g1` (`drwxrwx--- shell shell`) or `/data/app` until the user manually opens KernelSU Manager → *Show system apps* → toggles **Shell (`com.android.shell`)** off/on so a default profile is saved to `.allowlist`.

**Minimal fix (`KernelSU/kernel/allowlist.c`):**
```c
static void ksu_grant_root_to_shell()
{
	struct app_profile profile = {
		.version = KSU_APP_PROFILE_VER,
		.allow_su = true,
		.current_uid = 2000,
		.rp_config = {
			.use_default = true,
		},
	};
	strcpy(profile.key, "com.android.shell");
	memcpy(&profile.rp_config.profile, &default_root_profile,
	       sizeof(default_root_profile));
	ksu_set_app_profile(&profile, false);
}
```
Verified on hardware: `CapEff: ffffffffffffffff` from first boot.

---

### 3. Bug & Fix: 32-bit `ksud` Fails `CMD_SET_SEPOLICY` on 64-bit `aruba` Kernel (`sepol: copy src failed.`)

Because `aruba` runs a **64-bit ARM64 kernel** with a **32-bit ARMv7 userspace**, the ARMv7 `ksud` binary passes 4-byte user pointers in `struct sepol_data` to `prctl(0xDEADBEEF, CMD_SET_SEPOLICY, ...)`, while `handle_sepolicy()` in `kernel/selinux/rules.c` expects 8-byte `char __user *` pointers.

**Observed on hardware (`dmesg`) when running `/data/adb/ksud sepolicy patch ...`:**
```text
KernelSU: option: 0xdeadbeef, cmd: 8
KernelSU: sepol: copy src failed.
```
This silently breaks `ksud sepolicy patch/apply`, module `sepolicy.rule` loading, and root apps (such as `Arian04/android-hid-client`) that call `ksud sepolicy patch`.

**Minimal fix (`KernelSU/kernel/selinux/rules.c`):**
Add `#include <linux/compat.h>` and handle `in_compat_syscall()` in `handle_sepolicy()`:
```c
#ifdef CONFIG_COMPAT
struct compat_sepol_data {
	u32 cmd;
	u32 subcmd;
	compat_uptr_t sepol1;
	compat_uptr_t sepol2;
	compat_uptr_t sepol3;
	compat_uptr_t sepol4;
	compat_uptr_t sepol5;
	compat_uptr_t sepol6;
	compat_uptr_t sepol7;
};
#endif
...
	struct sepol_data data;
#ifdef CONFIG_COMPAT
	if (in_compat_syscall()) {
		struct compat_sepol_data cdata;
		if (copy_from_user(&cdata, arg4, sizeof(cdata))) {
			pr_err("sepol: copy compat sepol_data failed.\n");
			return -1;
		}
		data.cmd = cdata.cmd;
		data.subcmd = cdata.subcmd;
		data.sepol1 = compat_ptr(cdata.sepol1);
		data.sepol2 = compat_ptr(cdata.sepol2);
		data.sepol3 = compat_ptr(cdata.sepol3);
		data.sepol4 = compat_ptr(cdata.sepol4);
		data.sepol5 = compat_ptr(cdata.sepol5);
		data.sepol6 = compat_ptr(cdata.sepol6);
		data.sepol7 = compat_ptr(cdata.sepol7);
	} else
#endif
	if (copy_from_user(&data, arg4, sizeof(struct sepol_data))) {
		pr_err("sepol: copy sepol_data failed.\n");
		return -1;
	}
```
Verified on hardware: `/data/adb/ksud sepolicy patch "allow appdomain device chr_file { getattr }"` exits `0` with **zero** `sepol:` errors in `dmesg`.

---

### 4. Manager UID Initialization (`ksud debug set-manager`) & Factory-Reset `sucompat` Fallback

- **Manager UID on kernel swap:** When flashing a newly rebuilt paired kernel over an already-installed `manager.apk` (`me.weishu.kernelsu`, exact same SHA-256 `57fb4aae...`), Manager initially showed as unsupported/incompatible until running:
  ```bash
  adb shell "su -c '/data/adb/ksud debug set-manager'"
  # set manager uid: 4294967295 -> 10204
  ```
  because `track_throne` only re-triggers when Android rewrites `packages.list` (e.g., on an app install/update). Worth documenting as a quick troubleshooting note for rebuilds.
- **Factory-reset-safe `su` fallback (`kernel/sucompat.c`):** Keeping `KSUD_PATH` as `"/data/adb/ksud"` enables full `ksud` boot hooks (`post-fs-data.d`, `service.d`, modules), while checking `kern_path(KSUD_PATH, LOOKUP_FOLLOW, &kp)` after `escape_to_root()` in `ksu_handle_execveat_sucompat()` and falling back to `"/system/bin/sh"` when `/data/adb/ksud` is absent ensures `adb shell su` still bootstraps cleanly right after a factory reset.
- **PATH convenience:** Symlinking `/data/adb/ksud` to `/data/adb/ksu/bin/ksud` allows third-party root apps that check `type ksud` in `$PATH` to detect KernelSU automatically.
