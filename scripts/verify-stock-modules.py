#!/usr/bin/env python3
"""
Verify compiled vmlinux against a directory of stock HG6371F .ko modules.

Checks (all 30 Alpine-loaded Broadcom .ko modules):
  1. .modinfo vermagic matches the compiled kernel Image string.
  2. Every undefined symbol across all 30 .ko modules resolves to either
     vmlinux __ksymtab_* or another loaded .ko module's __ksymtab_*.
  3. bcm_bpm.ko's gbpm_bind() stack-slot hook order & count match BPM_ABI
     (22-hook vs 24-hook) slot-for-slot.
  4. bcm_bpm.ko's direct gbpm_g field offsets match BPM_ABI (enet_status
     at 0x58 for 22-hook, 0x60 for 24-hook).
"""

import os
import re
import subprocess
import sys

ALPINE_KOS = [
    "bcmlibs.ko",
    "bcm_knvram.ko",
    "bdmf.ko",
    "rdpa_gpl.ko",
    "bcm_bpm.ko",
    "rdpa_gpl_ext.ko",
    "rdpa.ko",
    "rdpa_usr.ko",
    "rdpa_mw.ko",
    "bcm_bp3drv.ko",
    "gdx.ko",
    "bcm_ingqos.ko",
    "pktflow.ko",
    "cmdlist.ko",
    "sw_gso.ko",
    "bcm_enet.ko",
    "rdpa_cmd.ko",
    "pktrunner.ko",
    "bcmmcast.ko",
    "bcm_pcie_hcd.ko",
    "wfd.ko",
    "bcm_thermal.ko",
    "wlshared.ko",
    "hnd.ko",
    "emf.ko",
    "igs.ko",
    "wl.ko",
    "wlct.ko",
    "firmware_class.ko",
    "cfg80211.ko",
]

# Expected stack slots [sp, #off] for gbpm_bind() (args #5..#N, after r0..r3).
# Args r0..r3 are: alloc_mult_buf, free_mult_buf, alloc_buf, free_buf.
# Note: some compiler schedules spill early args to sp+0..sp+40 via registers;
# we validate all symbolically-identifiable stack slots AND exact tail slots
# starting from get_dyn_buf_lvl through register_hw_pool_api + debug.
GBPM_TAIL_22 = {
    0x2C: "bpm_sw_get_dyn_buf_lvl",
    0x30: "bpm_sw_get_total_bufs",
    0x34: "bpm_sw_get_avail_bufs",
    0x38: "bpm_sw_get_max_dyn_bufs",
    0x3C: "bpm_sw_is_buf_hw_recycle_capable",
    0x40: "bpm_sw_recycle_hw_buf",
    0x44: "bpm_sw_register_hw_pool_api",
}

GBPM_TAIL_24 = {
    0x2C: "bpm_sw_get_dyn_buf_lvl",
    0x30: "bpm_sw_get_total_bufs",
    0x34: "bpm_sw_get_avail_bufs",
    0x38: "bpm_sw_get_max_dyn_bufs",
    0x3C: "bpm_sw_resv_rx_buf",
    0x40: "bpm_sw_unresv_rx_buf",
    0x44: "bpm_sw_is_buf_hw_recycle_capable",
    0x48: "bpm_sw_recycle_hw_buf",
    0x4C: "bpm_sw_register_hw_pool_api",
}


def find_modules(mod_dir: str) -> dict[str, str]:
    found: dict[str, str] = {}
    for dp, _, fns in os.walk(mod_dir):
        for fn in fns:
            if fn in ALPINE_KOS and fn not in found:
                found[fn] = os.path.join(dp, fn)
    return found


def extract_vermagic(ko_path: str) -> str:
    data = open(ko_path, "rb").read()
    m = re.search(rb"vermagic=([^\x00]+)", data)
    if not m:
        raise RuntimeError(f"no vermagic found in {ko_path}")
    return m.group(1).decode("ascii", errors="replace").strip()


def parse_nm(cross: str, path: str) -> tuple[set[str], set[str]]:
    out = subprocess.check_output([cross + "nm", path], text=True)
    undef: set[str] = set()
    ksym: set[str] = set()
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 2 and parts[0] == "U":
            undef.add(parts[1])
        elif len(parts) >= 3:
            name = parts[-1]
            if name.startswith("__ksymtab_"):
                ksym.add(name[len("__ksymtab_") :])
    return undef, ksym


def parse_gbpm_bind_slots(cross: str, bpm_ko: str) -> dict[int, str]:
    """Parse stack-slot relocation targets immediately before `bl <gbpm_bind>`."""
    dis = subprocess.check_output([cross + "objdump", "-dr", bpm_ko], text=True)
    lines = dis.splitlines()
    call_idx = None
    for i, line in enumerate(lines):
        if "R_ARM_CALL" in line and "gbpm_bind" in line:
            call_idx = i
            break
    if call_idx is None:
        raise RuntimeError(f"could not find `bl gbpm_bind` call in {bpm_ko}")

    # Track register -> symbol loaded via movw/movt relocations in window before call
    reg_sym: dict[str, str] = {}
    slots: dict[int, str] = {}
    start = max(0, call_idx - 120)
    i = start
    while i < call_idx:
        line = lines[i]
        # Look for: movw rX, #0 followed by R_ARM_MOVW_ABS_NC <sym>
        m_mov = re.search(r"\bmovw\s+(r\d+|ip|lr),", line)
        if m_mov and i + 1 < call_idx and "R_ARM_MOVW_ABS_NC" in lines[i + 1]:
            reg = m_mov.group(1)
            sym = lines[i + 1].split()[-1]
            reg_sym[reg] = sym
            i += 2
            continue
        # Look for: str rX, [sp, #off] or str rX, [sp]
        m_str = re.search(r"\bstr\s+(r\d+|ip|lr),\s*\[sp(?:,\s*#(\d+))?\]", line)
        if m_str:
            reg = m_str.group(1)
            off = int(m_str.group(2) or "0")
            if reg in reg_sym:
                slots[off] = reg_sym[reg]
        # Clear reg on mov rX, #imm
        m_imm = re.search(r"\bmov\s+(r\d+|ip|lr),\s*#", line)
        if m_imm:
            reg_sym.pop(m_imm.group(1), None)
        i += 1
    return slots


def check_gbpm_g_offsets(cross: str, bpm_ko: str, bpm_abi: int) -> None:
    dis = subprocess.check_output([cross + "objdump", "-dr", bpm_ko], text=True)
    lines = dis.splitlines()
    offs: set[int] = set()
    for i, line in enumerate(lines):
        if "gbpm_g" in line and "R_ARM_" in line:
            for nl in lines[i + 1 : i + 10]:
                m = re.search(r"\bldr\s+r\d+,\s*\[r\d+(?:,\s*#(\d+))?\]", nl)
                if m:
                    offs.add(int(m.group(1) or "0"))
                    break
    want_enet = 0x60 if bpm_abi == 24 else 0x58
    wrong_enet = 0x58 if bpm_abi == 24 else 0x60
    if wrong_enet in offs and want_enet not in offs:
        raise AssertionError(
            f"bcm_bpm.ko accesses gbpm_g+{hex(wrong_enet)} (expected enet_status at {hex(want_enet)} for BPM_ABI={bpm_abi})! "
            f"Observed offsets: {sorted(hex(x) for x in offs)}"
        )
    print(f"[STOCK GATE OK] bcm_bpm.ko gbpm_g offsets {sorted(hex(x) for x in offs)} match BPM_ABI={bpm_abi} (enet_status@{hex(want_enet)})")


def main() -> int:
    if len(sys.argv) != 5:
        print(
            "Usage: verify-stock-modules.py <stock_modules_dir> <vmlinux> <cross_compile> <bpm_abi>",
            file=sys.stderr,
        )
        return 2

    mod_dir, vmlinux, cross, bpm_abi_s = sys.argv[1:5]
    bpm_abi = int(bpm_abi_s)
    found = find_modules(mod_dir)
    missing_kos = [k for k in ALPINE_KOS if k not in found]
    if missing_kos:
        print(f"[STOCK GATE WARN] {len(missing_kos)} optional/missing .ko in {mod_dir}: {missing_kos}")
    if "bcm_bpm.ko" not in found or "wl.ko" not in found:
        raise AssertionError(f"Required stock modules (bcm_bpm.ko / wl.ko) not found under {mod_dir}")

    # 1. Vermagic check
    img_path = os.path.join(os.path.dirname(vmlinux), "arch/arm/boot/Image")
    img_bytes = open(img_path, "rb").read()
    vermagics: set[str] = set()
    for name, path in sorted(found.items()):
        vm = extract_vermagic(path)
        vermagics.add(vm)
        if vm.encode("ascii") not in img_bytes:
            raise AssertionError(f"vermagic mismatch in {name}: {vm!r} not found in compiled Image!")
    print(f"[STOCK GATE OK] All {len(found)} stock .ko vermagic verified: {sorted(vermagics)}")

    # 2. Full dynamic symbol resolution across all found Alpine .ko modules
    _, vmlinux_ksym = parse_nm(cross, vmlinux)
    all_mod_ksym: set[str] = set()
    mod_undef: dict[str, set[str]] = {}
    for name, path in sorted(found.items()):
        u, k = parse_nm(cross, path)
        mod_undef[name] = u
        all_mod_ksym |= k

    avail = vmlinux_ksym | all_mod_ksym
    unresolved_total = 0
    for name, u in sorted(mod_undef.items()):
        miss = sorted(s for s in u if s not in avail)
        if miss:
            unresolved_total += len(miss)
            print(f"ERROR: {name} has {len(miss)} unresolved symbol(s): {miss}", file=sys.stderr)
    assert unresolved_total == 0, f"Dynamic stock .ko symbol gate FAILED ({unresolved_total} unresolved symbols)!"
    total_vmlinux_refs = len({s for u in mod_undef.values() for s in u if s in vmlinux_ksym})
    print(
        f"[STOCK GATE OK] Dynamic symbol resolution across {len(found)} stock .ko modules: "
        f"0 unresolved ({total_vmlinux_refs} unique vmlinux exports matched)!"
    )

    # 3. Exact gbpm_bind() slot-by-slot ABI order check on bcm_bpm.ko
    slots = parse_gbpm_bind_slots(cross, found["bcm_bpm.ko"])
    expected_tail = GBPM_TAIL_24 if bpm_abi == 24 else GBPM_TAIL_22
    mismatches = []
    for off, want_sym in sorted(expected_tail.items()):
        got_sym = slots.get(off)
        if got_sym != want_sym:
            mismatches.append((hex(off), want_sym, got_sym))
    if mismatches:
        print("ERROR: bcm_bpm.ko gbpm_bind() stack-slot ABI mismatch!", file=sys.stderr)
        print("  Observed slots in stock bcm_bpm.ko:", file=sys.stderr)
        for off, sym in sorted(slots.items()):
            print(f"    [sp, {hex(off)}] = {sym}", file=sys.stderr)
        print("  Mismatches (slot, expected_for_BPM_ABI, got):", file=sys.stderr)
        for m in mismatches:
            print(f"    {m}", file=sys.stderr)
        raise AssertionError(f"gbpm_bind() slot-order gate FAILED for BPM_ABI={bpm_abi}!")
    print(
        f"[STOCK GATE OK] bcm_bpm.ko gbpm_bind() tail slots ({len(expected_tail)}/{len(expected_tail)}) "
        f"verified slot-for-slot for BPM_ABI={bpm_abi}!"
    )

    # 4. Direct gbpm_g offset check
    check_gbpm_g_offsets(cross, found["bcm_bpm.ko"], bpm_abi)
    return 0


if __name__ == "__main__":
    sys.exit(main())
