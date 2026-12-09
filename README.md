# Libre-HG6371F-Kernel

烽火 **HG6371F**（Broadcom BCM68252C / BCM6855 平台，ARMv7 Cortex-A7）的自编开源 Linux `4.19.235` 内核源码仓库（**GPLv2**），与主仓库 **`libre-hg6371f-ap`**（Alpine Linux 3.22.8 + 100% 开源 `bcmopen` 用户态 + Go 运维面板）配套使用。

> **⚠️ 重要声明**
>
> 1. **纯 GPLv2 源码，不含任何闭源二进制**：本仓库已清除上游树中的所有预编译 `.o` / `.a` / `.so` / `.ko` / `.bin` 文件，仅包含公开 GPLv2 内核与开源驱动源码。
> 2. **ABI 兼容目标**：本内核严格对齐 HG6371F 原厂 `5.04L.04p1`（`4.19.235 SMP preempt mod_unload ARMv7 p2v8`）的导出符号与核心数据结构布局，以便无缝挂载用户从自己设备提取的原厂博通无线/硬件加速 `.ko` 模块（`wl.ko`、`pktflow.ko`、`bcm_enet.ko`、`rdpa*.ko` 等），同时**彻底移除原厂 `rootfs` RSA 验签与运营商私有补丁**。
> 3. **请勿盲刷，先用你自己的 AI Agent 核验本机**：不同运营商（电信 / 移动 / 联通）与批次的 HG6371F 在 U-Boot 验签分支、分区大小、`.ko` 符号依赖上可能存在差异。刷写前务必冷备份全部分区，保留原厂槽作为退路，并仅在非活动槽通过一次性试跑（ONCE + 硬件看门狗自动回滚）验证。

---

## 源码来源（Upstream Provenance）

- **主干基线**：[RMerl/asuswrt-merlin.ng](https://github.com/RMerl/asuswrt-merlin.ng)（commit `7fd6f8ce7`，`release/src-rt-5.04behnd.4916/` 稀疏子树，Broadcom SDK `5.04L.04p3` GPLv2 公开源码）
- **4.19.235 / `5.04L.04p1` 头文件对照**：[iopsys/broadcom/bcmlinux](https://dev.iopsys.eu/broadcom/bcmlinux)（`bcm_5.04L.04p1` 分支）

---

## 针对 HG6371F 的主要改动

所有改动对比上游基线均可直接通过 `git diff c0f1559ea` 查阅：

1. **5.04L.04p1 精确 ABI 对齐 + 编译期/链接后双护栏**：
   - 精确还原 `BlogFcArgs_t`（28B）、`Blog_t`（1152B，含 `dst_entry` / `local_rx_dev_p` / FDB 直指针）、`sk_buff`（376B）、`net_device`（1280B）与 `bcm_netdev_ext`（128B：移除非原厂 `dev_xmit_args`，对齐 `wlan_client_get_info@0x184`、`mac_limit@0x188`、`bcm_netdev_cb_fn@0x1a4`）、`net_bridge_fdb_entry`（移除 5.04L.04p3 的 `fdbid`）、`br_bcm_mcast_bind`（3 参数）、`sched`、`BcmHalMapInterrupt`（3 参数）等核心 ABI；
   - 对齐 OEM 导出符号类型（`fh_igsc_mcast_snooping_event` 为可写 `.bss` 函数指针，避免 `igs.ko` 写入 `.text` 触发 Oops）；
   - 新增 `kernel/bcmkernel/src/bcm_abi_check.c`（**135+ 条编译期 `_Static_assert`**）与 `unimac_drv_impl1.c` 小端宏护栏，并在 `build.sh` 中执行链接后自动门禁：校验 `663/663` 个 `.ko` 依赖符号的存在性与代码/数据节类别（`configs/ko_required_vmlinux_sym_types.txt`）、全部 24 个 `phy/*.o` 的 `-D_BYTE_ORDER_LITTLE_ENDIAN_` 标志，以及 `mac_hwapi_init_emac` 的小端 UniMAC CMD 位掩码（`0x008000d8`）。
2. **板级硬件与外设补齐**：
   - 补齐 `bcmdrivers/opensource/phy/phy_drv_fh_ext3.c`：同时支持两批 2.5G PHY 换料——**Realtek RTL8221B**（`0x001cc84x`，如 2025/2026 批次）与 **Motorcomm 裕太 YT8821**（`0x4f51ea19`，如 2024-03 出厂批次，感谢恩山 `@sudu` 实机适配与验证），支持惰性识别、开机打印 PHY 型号与 SGMII 级联防抖逻辑；
   - 以纯 C 源码 `mac_drv_unimac.c` / `unimac_drv_impl1.c` 替代上游预编译 `.o`，并在 `build.sh` 中显式导出 `BRCM_ENDIAN_FLAGS=-l` 确保 UniMAC 位域按小端序编译；
   - 补齐 SPI NAND `W25N02KV` ECC 状态支持（`drivers/mtd/nand/spi/broadcom.c`）、`spi-mem.c` `oops_in_progress` 原子分配修复与 UBUS 清理修复。
3. **防变砖看门狗加固**：
   - 启用 `CONFIG_WATCHDOG_NOWAYOUT=y`，在 `bcm96xxx_wdt_shutdown()` 中禁止关机阶段停狗，并修复 `bcmbca_wd_start()` 中 `disable_irq_nosync()` 避免中断上下文死锁，配合用户态 `ap-rollback-guard` 形成双保险自动回滚。

---

## 实机稳定性验证

已在实机 HG6371F（Slot 1，全套 30 个原厂 `5.04L.04p1` `.ko` + Alpine 3.21）通过 9 维综合压测（累计有线流量 > 9 GB、2.5G 8 流双向 TCP、1.6 Gbps UDP 洪峰、195k PPS 小包冲击、IPv6 TCP、3 轮网桥 FDB 抖动 + FlowCache 刷表、IGMP/MLD 组播爆发、双核 CPU/内存/600 次 `wl` ioctl + SPI-NAND/UBIFS 并发读写），全程 **0 Oops / 0 BUG / 0 WARNING / 0 硬件丢包与 ECC 错误 / 0 内存与 SKB 泄漏**，FlowCache 硬件加速正常工作。

---

## 编译与打包

需要 `arm-linux-gnueabi-gcc`（建议 GCC 9/10，亦已兼容 GCC 11/15 binutils）及 `python3`、`bc`、`bison`、`flex`、`libssl-dev` 等标准 Linux 内核构建依赖：

### 重要：先确认本机原厂 `bcm_bpm.ko` 的 `gbpm_bind` ABI（22 钩子 vs 24 钩子）

不同批次的原厂 `bcm_bpm.ko` 存在两种 `gbpm_bind()` 钩子表布局：
- **22 钩子（默认 `BPM_ABI=22`）**：如 2026-05 电信批次，不含 `bpm_sw_resv_rx_buf` / `bpm_sw_unresv_rx_buf`；
- **24 钩子（`BPM_ABI=24`）**：如 2024-04 及部分 2026-09 批次，在 `get_max_dyn_bufs` 与 `is_buf_hw_recycle_capable` 之间多了 `bpm_sw_resv_rx_buf` / `bpm_sw_unresv_rx_buf`（若错用 22 钩子内核，开机收包时会在 `bpm_sw_unresv_rx_buf` 处 Panic）。

可一行检测本机原厂 `rootfs` 提取出的 `bcm_bpm.ko`，或直接传 `BPM_KO=` 让 `build.sh` 自动识别：

```sh
# 推荐：传入本机原厂 lib/modules/4.19.235 目录
# 自动识别 22/24 钩子并叠加全量 30 个原厂 .ko 校验（vermagic + 动态全量符号 + gbpm_bind 逐槽位顺序 + gbpm_g 偏移）
STOCK_MODULES_DIR=/path/to/stock/lib/modules/4.19.235 ./build.sh

# 或仅传入单个 bcm_bpm.ko 自动识别 22/24 钩子：
BPM_KO=/path/to/stock/lib/modules/4.19.235/extra/bcm_bpm.ko ./build.sh

# 或手动检查后显式指定：
nm /path/to/bcm_bpm.ko | grep bpm_sw_unresv_rx_buf
# 有输出 -> 24 钩子：
BPM_ABI=24 ./build.sh
# 无输出 -> 22 钩子（默认）：
BPM_ABI=22 ./build.sh

# 打包 FIT 镜像（使用主仓库 libre-hg6371f-ap 的 build-gzip-fit.py，逐字节保留原厂 U-Boot）：
python3 ../libre-hg6371f-ap/firmware/build-gzip-fit.py \
  /path/to/your/backups/bootfs2.bin \
  out/kernel_open.gz \
  out/bootfs_open.bin
```

---

## 许可协议

本仓库遵循 [GNU General Public License v2.0 (GPL-2.0)](LICENSE)。
