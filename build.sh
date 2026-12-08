#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
export BCM_KF=y
export BUILD_DIR="$ROOT_DIR"
export KERNEL_DIR="$BUILD_DIR/kernel/linux-4.19"
export PROFILE_DIR="$BUILD_DIR/targets/96855GW"
export BRCMDRIVERS_DIR="$BUILD_DIR/bcmdrivers"
export SHARED_DIR="$BUILD_DIR/shared"
export INC_BRCMDRIVER_PUB_PATH="$BRCMDRIVERS_DIR/opensource/include"
export INC_BRCMDRIVER_PRIV_PATH="$BRCMDRIVERS_DIR/broadcom/include"
export INC_BRCMSHARED_PUB_PATH="$SHARED_DIR/opensource/include"
export INC_BRCMSHARED_PRIV_PATH="$SHARED_DIR/broadcom/include"
export INC_BRCMBOARDPARMS_PATH="$SHARED_DIR/opensource/boardparms"
export INC_FLASH_PATH="$SHARED_DIR/opensource/flash"
export INC_UTILS_PATH="$SHARED_DIR/opensource/utils"
export BRCM_CHIP=6855
export BRCM_ENDIAN_FLAGS=-l
export BRCM_BOARD=bcm963xx
export PROFILE=96855GW
export LINUX_VER_STR=4.19.294
export BUILD_NAME=HG6371F
export ARCH=arm
export CROSS_COMPILE="${CROSS_COMPILE:-arm-linux-gnueabi-}"
export INSTALL_DIR="${INSTALL_DIR:-$ROOT_DIR/out/install}"

JOBS="${JOBS:-$(nproc 2>/dev/null || echo 8)}"
BPM_ABI_EXPLICIT="${BPM_ABI:-}"
BPM_ABI="${BPM_ABI:-22}"
if [ -n "${STOCK_MODULES_DIR:-}" ]; then
    if [ ! -d "$STOCK_MODULES_DIR" ]; then
        echo "ERROR: STOCK_MODULES_DIR not found: $STOCK_MODULES_DIR" >&2
        exit 2
    fi
    if [ -z "${BPM_KO:-}" ]; then
        BPM_KO="$(find "$STOCK_MODULES_DIR" -name bcm_bpm.ko -print -quit 2>/dev/null || true)"
    fi
fi
if [ -n "${BPM_KO:-}" ] && [ -z "$BPM_ABI_EXPLICIT" ]; then
    if [ ! -f "$BPM_KO" ]; then
        echo "ERROR: BPM_KO not found: $BPM_KO" >&2
        exit 2
    fi
    if "${CROSS_COMPILE}nm" "$BPM_KO" 2>/dev/null | grep -q "bpm_sw_unresv_rx_buf"; then
        BPM_ABI=24
        echo "[AUTO] Detected 24-hook bcm_bpm.ko (has bpm_sw_unresv_rx_buf) -> BPM_ABI=24"
    else
        BPM_ABI=22
        echo "[AUTO] Detected 22-hook bcm_bpm.ko (no bpm_sw_unresv_rx_buf) -> BPM_ABI=22"
    fi
fi

EXTRA_KCFLAGS="${KCFLAGS:-}"
case "$BPM_ABI" in
    22)
        echo "=== Building with BPM_ABI=22 (22-hook gbpm_bind, e.g. 2026-05 batch) ==="
        ;;
    24)
        echo "=== Building with BPM_ABI=24 (24-hook gbpm_bind w/ resv_rx_buf/unresv_rx_buf, e.g. 2024-04 / 2026-09 batches) ==="
        EXTRA_KCFLAGS="${EXTRA_KCFLAGS} -DCONFIG_BCM_BPM_24HOOK"
        ;;
    *)
        echo "ERROR: Unsupported BPM_ABI=$BPM_ABI (expected 22 or 24)" >&2
        exit 2
        ;;
esac

mkdir -p "$ROOT_DIR/out" "$INSTALL_DIR/etc/fw"

if [ ! -f "$KERNEL_DIR/.config" ]; then
    cp "$ROOT_DIR/configs/hg6371f_defconfig" "$KERNEL_DIR/.config"
fi

cd "$KERNEL_DIR"
grep -E "CONFIG_BCM_KF_ARM32_16K_STACK|CONFIG_BCM_KF_NBUFF|CONFIG_BCM_ENET=|CONFIG_BCM96855=|CONFIG_WATCHDOG_NOWAYOUT=" .config || true

make -j"$JOBS" Image V=0 KCFLAGS="$EXTRA_KCFLAGS"

ls -lh vmlinux arch/arm/boot/Image

python3 - "$ROOT_DIR" "$CROSS_COMPILE" << 'PY'
import glob, os, re, subprocess, sys

root = sys.argv[1]
cross = sys.argv[2]
vmlinux = os.path.join(root, "kernel/linux-4.19/vmlinux")
req_file = os.path.join(root, "configs/ko_required_vmlinux_syms.txt")
types_file = os.path.join(root, "configs/ko_required_vmlinux_sym_types.txt")
img_path = os.path.join(root, "kernel/linux-4.19/arch/arm/boot/Image")

nm_out = subprocess.check_output([cross + "nm", "-S", vmlinux], text=True)
ksymtabs = set()
all_syms = {}
sym_info = {}
for line in nm_out.splitlines():
    parts = line.split()
    if len(parts) == 4:
        addr, sz, stype, name = parts
        all_syms[name] = int(addr, 16)
        sym_info[name] = (stype, addr, sz)
        if name.startswith("__ksymtab_"):
            ksymtabs.add(name[len("__ksymtab_"):])
    elif len(parts) == 3:
        addr, stype, name = parts
        all_syms[name] = int(addr, 16)
        sym_info[name] = (stype, addr, "?")
        if name.startswith("__ksymtab_"):
            ksymtabs.add(name[len("__ksymtab_"):])

# 1. All 663 .ko-imported symbols must be exported in __ksymtab_*
req = [l.strip() for l in open(req_file) if l.strip()]
missing = [s for s in req if s not in ksymtabs]
print(f"=== .ko symbol ABI: {len(req)-len(missing)}/{len(req)} matched, missing={missing} ===")
assert not missing, f"Missing symbols: {missing}"

# 2. Verify ELF section class (code vs data/bss) across all 663 symbols
bad = []
for line in open(types_file):
    parts = line.split()
    if len(parts) != 2:
        continue
    sym, want = parts
    st = sym_info.get(sym, ("?",))[0]
    if want == "code" and st not in ("T", "t", "W"):
        bad.append((sym, st, want))
    elif want == "data" and st not in ("D", "d", "B", "b"):
        bad.append((sym, st, want))
assert not bad, f"ABI section-type gate FAILED: {bad}"
print(f"[GATE OK] {len(req)}/{len(req)} symbol section classes (code/data) verified!")

# 3. Verify every compiled phy/*.o.cmd had -D_BYTE_ORDER_LITTLE_ENDIAN_
phy_cmds = glob.glob(os.path.join(root, "bcmdrivers/opensource/phy/.*.o.cmd"))
assert phy_cmds, "No phy .o.cmd files found!"
no_le = [
    os.path.basename(c)
    for c in phy_cmds
    if "-D_BYTE_ORDER_LITTLE_ENDIAN_" not in open(c, errors="ignore").readline()
]
assert not no_le, f"ABI endianness gate FAILED: missing -D_BYTE_ORDER_LITTLE_ENDIAN_ in {no_le}"
print(f"[GATE OK] All {len(phy_cmds)} phy/*.o compiled with -D_BYTE_ORDER_LITTLE_ENDIAN_!")

# 4. Verify mac_hwapi_init_emac uses LE UniMAC CMD bitmask (0x008000d8), not BE (0x2b000100)
_, addr, sz = sym_info["mac_hwapi_init_emac"]
dis = subprocess.check_output([
    cross + "objdump", "-d",
    f"--start-address=0x{addr}",
    f"--stop-address=0x{int(addr, 16) + int(sz, 16):x}",
    vmlinux,
], text=True)
assert re.search(r"#216\s+[@;]\s+0xd8", dis) and re.search(r"#128\s+[@;]\s+0x80", dis) and "lsl #24" in dis, \
    "UniMAC CMD bitmask is NOT little-endian!"
assert "0x2b00" not in dis, "UniMAC CMD bitmask has big-endian 0x2b00!"
print("[GATE OK] mac_hwapi_init_emac UniMAC CMD bitmask verified little-endian (0x008000d8)!")

# 5. Core symbol & Image string checks
for sym in ["stext", "phy_drv_fh_ext3", "w25n02kv_ecc_get_status", "unimac_probe", "mac_drv_unimac"]:
    print(f"  sym {sym}: {hex(all_syms.get(sym, 0))}")
    assert sym in all_syms, f"Missing {sym}"
assert all_syms["stext"] == 0xc0108000, f"Unexpected stext: {hex(all_syms['stext'])}"

img = open(img_path, "rb").read()
for s in [b"4.19.235 SMP preempt mod_unload ARMv7 p2v8", b"W25N02KV", b"FH_EXT3"]:
    assert s in img, f"Missing string {s!r} in Image!"
    print(f"  [OK] found string {s!r}")
PY

if [ -n "${STOCK_MODULES_DIR:-}" ]; then
    python3 "$ROOT_DIR/scripts/verify-stock-modules.py" \
        "$STOCK_MODULES_DIR" \
        "$KERNEL_DIR/vmlinux" \
        "$CROSS_COMPILE" \
        "$BPM_ABI"
fi

gzip -9 -c arch/arm/boot/Image > "$ROOT_DIR/out/kernel_open.gz"
ls -lh "$ROOT_DIR/out/kernel_open.gz"
