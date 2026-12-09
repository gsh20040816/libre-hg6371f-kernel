/*
 * Compile-time ABI contract against stock HG6371F 5.04L.04p1 (Linux 4.19.235)
 * binary modules (bcm_bpm, rdpa, rdpa_mw, bcm_enet, pktflow, pktrunner, wl).
 * Any struct size or member offset drift fails the kernel build immediately.
 */
#include <linux/stddef.h>
#include <linux/skbuff.h>
#include <linux/netdevice.h>
#include <linux/blog.h>
#include <linux/nbuff.h>
#include <net/net_namespace.h>
#include <net/sock.h>
#include <linux/gbpm.h>
#include <linux/pci.h>
#include <linux/sched.h>
#include <linux/bcm_log_mod.h>
#include <asm/thread_info.h>
#include <bcm_intr.h>

#define ABI_ASSERT_SIZE(type, expected) \
	_Static_assert(sizeof(type) == (expected), \
		"5.04L.04p1 ABI mismatch: sizeof(" #type ") != " #expected)

#define ABI_ASSERT_OFF(type, field, expected) \
	_Static_assert(offsetof(type, field) == (expected), \
		"5.04L.04p1 ABI mismatch: offsetof(" #type ", " #field ") != " #expected)

/* Stack / thread_info */
_Static_assert(THREAD_SIZE == 8192, "5.04L.04p1 ABI mismatch: THREAD_SIZE != 8192");

/* struct sk_buff (verified from stock __build_skb, skb_put, skb_push, skb_layout_test) */
ABI_ASSERT_SIZE(struct sk_buff, 376);
ABI_ASSERT_SIZE(struct sk_buff_fclones, 760);
ABI_ASSERT_OFF(struct sk_buff, dev, 0x08);
ABI_ASSERT_OFF(struct sk_buff, recycle_flags, 0x1c);
ABI_ASSERT_OFF(struct sk_buff, blog_p, 0x24);
ABI_ASSERT_OFF(struct sk_buff, data, 0x28);
ABI_ASSERT_OFF(struct sk_buff, len, 0x2c);
ABI_ASSERT_OFF(struct sk_buff, data_len, 0xcc);
ABI_ASSERT_OFF(struct sk_buff, cb, 0x110);
ABI_ASSERT_OFF(struct sk_buff, tail, 0x160);
ABI_ASSERT_OFF(struct sk_buff, end, 0x164);
ABI_ASSERT_OFF(struct sk_buff, head, 0x168);
ABI_ASSERT_OFF(struct sk_buff, truesize, 0x16c);
ABI_ASSERT_OFF(struct sk_buff, users, 0x170);

/* struct fkbuff / FkBuff_t (used by PHEAD_TO_PFKBUFF and bcm_bpm/rdpa/wl) */
ABI_ASSERT_SIZE(FkBuff_t, 64);
ABI_ASSERT_OFF(FkBuff_t, data, 0x08);
ABI_ASSERT_OFF(FkBuff_t, len_word, 0x0c);
ABI_ASSERT_OFF(FkBuff_t, recycle_hook, 0x18);
ABI_ASSERT_OFF(FkBuff_t, recycle_context, 0x1c);

/* struct task_struct (verified from stock __rcu_read_lock, kthread_stop, capable) */
ABI_ASSERT_OFF(struct task_struct, rcu_read_lock_nesting, 556);
ABI_ASSERT_OFF(struct task_struct, vfork_done, 860);
ABI_ASSERT_OFF(struct task_struct, set_child_tid, 864);
ABI_ASSERT_OFF(struct task_struct, cred, 1008);
ABI_ASSERT_OFF(struct task_struct, comm, 1012);

/* struct pci_dev / pci_bus / pci_driver (verified from stock wl_pci_probe, pci_read_config_word) */
ABI_ASSERT_OFF(struct pci_dev, bus, 0x08);
ABI_ASSERT_OFF(struct pci_dev, vendor, 0x20);
ABI_ASSERT_OFF(struct pci_dev, device, 0x22);
ABI_ASSERT_OFF(struct pci_dev, dev, 0x70);
ABI_ASSERT_OFF(struct pci_dev, irq, 0x194);
ABI_ASSERT_OFF(struct pci_dev, resource, 0x198);
ABI_ASSERT_OFF(struct pci_dev, priv_flags, 0x3bc);
ABI_ASSERT_OFF(struct pci_bus, domain_nr, 0x74);
ABI_ASSERT_SIZE(struct pci_driver, 0x88);

/* struct net_device & bcm_netdev_ext (verified from stock alloc_netdev_mqs & blog_dump) */
ABI_ASSERT_SIZE(struct bcm_netdev_ext, 128);
ABI_ASSERT_SIZE(struct net_device, 1280);
ABI_ASSERT_OFF(struct net_device, bcm_nd_ext, 0x128);
ABI_ASSERT_OFF(struct net_device, bcm_nd_ext.iff_flags, 0x128);
ABI_ASSERT_OFF(struct net_device, bcm_nd_ext.blog_stats, 0x140);
ABI_ASSERT_OFF(struct net_device, bcm_nd_ext.blog_stats_flags, 0x180);
ABI_ASSERT_OFF(struct net_device, bcm_nd_ext.path, 0x12c);
ABI_ASSERT_OFF(struct net_device, bcm_nd_ext.wlan_client_get_info, 0x184);
ABI_ASSERT_OFF(struct net_device, bcm_nd_ext.mac_limit, 0x188);
ABI_ASSERT_OFF(struct net_device, bcm_nd_ext.mac_limit.learning_count, 0x1a0);
ABI_ASSERT_OFF(struct net_device, bcm_nd_ext.bcm_netdev_cb_fn, 0x1a4);
ABI_ASSERT_OFF(struct net_device, netdev_ops, 0x1bc);

/* struct blog_t / Blog_t (verified from stock blog_dump.part.0 & blog_ct_dump) */
ABI_ASSERT_SIZE(Blog_t, 1152);
ABI_ASSERT_OFF(Blog_t, esp_over_udp_spi, 0x1c);
ABI_ASSERT_OFF(Blog_t, src_mac, 0x20);
ABI_ASSERT_OFF(Blog_t, eth_type, 0x42);
ABI_ASSERT_OFF(Blog_t, flags, 0x44);
ABI_ASSERT_OFF(Blog_t, flags2, 0x48);
ABI_ASSERT_OFF(Blog_t, mark, 0x4c);
ABI_ASSERT_OFF(Blog_t, priority, 0x50);
ABI_ASSERT_OFF(Blog_t, blogRule_p, 0x54);
ABI_ASSERT_OFF(Blog_t, feature, 0x58);
ABI_ASSERT_OFF(Blog_t, offsets, 0x5c);
ABI_ASSERT_OFF(Blog_t, preHook, 0x68);
ABI_ASSERT_OFF(Blog_t, postHook, 0x6c);
ABI_ASSERT_OFF(Blog_t, vtag, 0x70);
ABI_ASSERT_OFF(Blog_t, outer_vtag, 0x78);
ABI_ASSERT_OFF(Blog_t, ucast_vtag, 0x80);
ABI_ASSERT_OFF(Blog_t, tupleV6, 0x100);
ABI_ASSERT_OFF(Blog_t, del_tupleV6, 0x180);
ABI_ASSERT_OFF(Blog_t, tx, 0x200);
ABI_ASSERT_OFF(Blog_t, rx, 0x280);
ABI_ASSERT_OFF(Blog_t, rx_dev_p, 0x300);
ABI_ASSERT_OFF(Blog_t, tx_dev_p, 0x304);
ABI_ASSERT_OFF(Blog_t, nxe, 0x314);
ABI_ASSERT_OFF(Blog_t, ct_count, 0x33c);
ABI_ASSERT_OFF(Blog_t, rx_tunl_p, 0x340);
ABI_ASSERT_OFF(Blog_t, tx_tunl_p, 0x344);
ABI_ASSERT_OFF(Blog_t, tx_max_pktlen, 0x354);
ABI_ASSERT_OFF(Blog_t, tuple_offset, 0x357);
ABI_ASSERT_OFF(Blog_t, wlinfo, 0x35c);
ABI_ASSERT_OFF(Blog_t, grerx, 0x368);
ABI_ASSERT_OFF(Blog_t, gretx, 0x3a8);
ABI_ASSERT_OFF(Blog_t, esprx, 0x3f8);
ABI_ASSERT_OFF(Blog_t, delrx_tuple, 0x418);
ABI_ASSERT_OFF(Blog_t, deltx_tuple, 0x428);
ABI_ASSERT_OFF(Blog_t, rx_tuple, 0x438);
ABI_ASSERT_OFF(Blog_t, tx_tuple, 0x448);
ABI_ASSERT_OFF(Blog_t, br_dev_p, 0x458);
ABI_ASSERT_OFF(Blog_t, _abi_04p1_45c, 0x45c);
ABI_ASSERT_OFF(Blog_t, l2_keymap, 0x460);
ABI_ASSERT_OFF(Blog_t, shared_info_p, 0x470);
ABI_ASSERT_OFF(Blog_t, spdt_so_mark, 0x474);
ABI_ASSERT_OFF(Blog_t, client_type, 0x464);
ABI_ASSERT_OFF(Blog_t, client_id, 0x465);
ABI_ASSERT_OFF(Blog_t, group_bitmap_idx, 0x466);
ABI_ASSERT_OFF(Blog_t, group_type, 0x468);
ABI_ASSERT_OFF(Blog_t, group_dev_info_p, 0x46c);
ABI_ASSERT_OFF(Blog_t, shared_info_p, 0x470);

/* struct gbpm / gbpm_t (verified from stock gbpm_bind, gbpm_unbind, gbpm_register_hw_buffer_manager) */
ABI_ASSERT_OFF(gbpm_t, alloc_mult_buf, 0x00);
ABI_ASSERT_OFF(gbpm_t, attach_skb, 0x18);
ABI_ASSERT_OFF(gbpm_t, alloc_skb, 0x1c);
ABI_ASSERT_OFF(gbpm_t, alloc_buf_skb_attach, 0x20);
ABI_ASSERT_OFF(gbpm_t, alloc_mult_skb, 0x24);
ABI_ASSERT_OFF(gbpm_t, recycle_skb, 0x34);
ABI_ASSERT_OFF(gbpm_t, recycle_pNBuff, 0x38);
ABI_ASSERT_OFF(gbpm_t, get_total_bufs, 0x40);
#ifdef CONFIG_BCM_BPM_24HOOK
ABI_ASSERT_OFF(gbpm_t, resv_rx_buf, 0x4c);
ABI_ASSERT_OFF(gbpm_t, unresv_rx_buf, 0x50);
ABI_ASSERT_OFF(gbpm_t, is_buf_hw_recycle_capable, 0x54);
ABI_ASSERT_OFF(gbpm_t, recycle_hw_buf, 0x58);
ABI_ASSERT_OFF(gbpm_t, register_hw_pool_api, 0x5c);
ABI_ASSERT_OFF(gbpm_t, enet_status, 0x60);
ABI_ASSERT_OFF(gbpm_t, debug, 0x64);
ABI_ASSERT_OFF(gbpm_t, is_hw_buffer_mngr_registered, 0x68);
ABI_ASSERT_OFF(gbpm_t, hw_buffer_mngr, 0x6c);
#else
ABI_ASSERT_OFF(gbpm_t, is_buf_hw_recycle_capable, 0x4c);
ABI_ASSERT_OFF(gbpm_t, recycle_hw_buf, 0x50);
ABI_ASSERT_OFF(gbpm_t, register_hw_pool_api, 0x54);
ABI_ASSERT_OFF(gbpm_t, enet_status, 0x58);
ABI_ASSERT_OFF(gbpm_t, debug, 0x5c);
ABI_ASSERT_OFF(gbpm_t, is_hw_buffer_mngr_registered, 0x60);
ABI_ASSERT_OFF(gbpm_t, hw_buffer_mngr, 0x64);
#endif

/* enum bcmFunId_t (verified from stock bcmLog_init, bcm_br_fdb, bcm_enet.ko, bcm_bp3drv.ko, wlshared.ko, wl.ko) */
_Static_assert(BCM_FUN_ID_ENET_IS_WAN_PORT == 8, "bcmFunId ABI mismatch");
_Static_assert(BCM_FUN_ID_SPDSVC_TRANSMIT == 24, "bcmFunId ABI mismatch");
_Static_assert(BCM_FUN_ID_SPDSVC_RECEIVE == 25, "bcmFunId ABI mismatch");
_Static_assert(BCM_FUN_ID_ENET_IS_DEV_IN_SLAVE_PATH == 28, "bcmFunId ABI mismatch");
_Static_assert(BCM_FUN_ID_VLAN_LOOKUP_DP == 62, "bcmFunId ABI mismatch");
_Static_assert(BCM_FUN_ID_WLAN_QUERY_BRIDGEFDB == 63, "bcmFunId ABI mismatch");
_Static_assert(BCM_FUN_ID_WLAN_UPDATE_BRIDGEFDB == 64, "bcmFunId ABI mismatch");
_Static_assert(BCM_FUN_ID_WLAN_PKTC_DEL_BY_MAC == 65, "bcmFunId ABI mismatch");
_Static_assert(BCM_FUN_ID_SYNCE_ETH_LINK_CHANGE == 74, "bcmFunId ABI mismatch");
_Static_assert(BCM_FUN_ID_GPIO_REQUEST == 77, "bcmFunId ABI mismatch");
_Static_assert(BCM_FUN_ID_GPIO_DIR_OUT == 78, "bcmFunId ABI mismatch");
_Static_assert(BCM_FUN_ID_LICENSE_CHECK == 80, "bcmFunId ABI mismatch");

/* BcmHalMapInterrupt 3-arg ABI check (5.04L.04p1 stock bdmf.ko/rdpa.ko/wl.ko) */
_Static_assert(__builtin_types_compatible_p(typeof(&BcmHalMapInterrupt),
	unsigned int (*)(FN_HANDLER, void *, unsigned int)),
	"5.04L.04p1 ABI mismatch: BcmHalMapInterrupt must take 3 args (isr, param, irq)");

/* Blog_t internal sub-structs (verified from stock blog_set_bridge_tx_dev, blog_getTxMtu, pktflow.ko) */
ABI_ASSERT_SIZE(blog_virt_dev_info_t, 8);
ABI_ASSERT_OFF(blog_virt_dev_info_t, dev_p, 4);
ABI_ASSERT_OFF(Blog_t, virt_dev_info, 0x84);
ABI_ASSERT_OFF(Blog_t, fdb_npe_p, 0xbc);
ABI_ASSERT_OFF(Blog_t, tx.info.hdrs, 0x214);
ABI_ASSERT_OFF(Blog_t, rx.info.hdrs, 0x294);
ABI_ASSERT_OFF(group_dev_info_t, virt_dev_info_tbl_p, 0xa8);

/* FkBuff_t (verified from stock _fkb_init & skb_xlate_dp) */
ABI_ASSERT_SIZE(FkBuff_t, 64);
ABI_ASSERT_OFF(FkBuff_t, data, 0x08);
ABI_ASSERT_OFF(FkBuff_t, len_word, 0x0c);
ABI_ASSERT_OFF(FkBuff_t, mark, 0x10);
ABI_ASSERT_OFF(FkBuff_t, priority, 0x14);
ABI_ASSERT_OFF(FkBuff_t, recycle_hook, 0x18);
ABI_ASSERT_OFF(FkBuff_t, recycle_context, 0x1c);

/* net_device, struct net, struct sock (verified from stock bcm_enet.ko & netlink_kernel_release) */
ABI_ASSERT_OFF(struct net_device, mtu, 0x1e0);
ABI_ASSERT_OFF(struct net, rtnl, 0x94);
ABI_ASSERT_OFF(struct net, dev_base_head, 0xa0);
ABI_ASSERT_OFF(struct sock, sk_socket, 0x1c8);

/* Additional bcmFunId_t verified from bcmmcast.ko & pktrunner.ko */
_Static_assert(BCM_FUN_ID_ENET_REMAP_TX_QUEUE == 14, "bcmFunId ABI mismatch");
_Static_assert(BCM_FUN_ID_TCPSPDTEST_CONNECT == 30, "bcmFunId ABI mismatch");

/* BlogFcArgs_t (verified from stock _blog_finit, bcm_tcp_recv_args, bcm_enet.ko, wfd.ko, pktflow.ko) */
ABI_ASSERT_SIZE(BlogFcArgs_t, 28);
ABI_ASSERT_OFF(BlogFcArgs_t, h_proto, 0x00);
ABI_ASSERT_OFF(BlogFcArgs_t, key_match, 0x04);
ABI_ASSERT_OFF(BlogFcArgs_t, group_fwd_exception, 0x08);
ABI_ASSERT_OFF(BlogFcArgs_t, tx_flags, 0x0c);
ABI_ASSERT_OFF(BlogFcArgs_t, tx_l3_offset, 0x0d);
ABI_ASSERT_OFF(BlogFcArgs_t, tx_l4_offset, 0x0e);
ABI_ASSERT_OFF(BlogFcArgs_t, local_rx_dev_p, 0x10);
ABI_ASSERT_OFF(BlogFcArgs_t, fc_ctxt, 0x14);
ABI_ASSERT_OFF(BlogFcArgs_t, dev_xmit, 0x14);
ABI_ASSERT_OFF(BlogFcArgs_t, esptx_dst_p, 0x18);

/* Additional Blog_t local-in TCP fields (verified from stock bcm_tcp_blog_emit, blog_request, pktflow.ko) */
ABI_ASSERT_OFF(Blog_t, dst_entry, 0x4c);
ABI_ASSERT_OFF(Blog_t, local_rx_dev_p, 0x308);
ABI_ASSERT_OFF(Blog_t, dev_xmit_args, 0x30c);
ABI_ASSERT_OFF(Blog_t, dev_xmit, 0x310);
ABI_ASSERT_OFF(Blog_t, tx_l4_offset, 0x350);
ABI_ASSERT_OFF(Blog_t, tx_l3_offset, 0x351);

/* blog_ctx_t & enum ABI (verified from stock blog_put, _blog_finit, pktflow.ko) */
_Static_assert(blog_skip_reason_max == 29, "5.04L.04p1 ABI mismatch: blog_skip_reason_max != 29");
ABI_ASSERT_OFF(blog_ctx_t, config, 0xcc);
_Static_assert(BRIDGEFDB_KEY_SET == 16, "5.04L.04p1 ABI mismatch: BRIDGEFDB_KEY_SET != 16");
_Static_assert(BRIDGEFDB_KEY_GET == 17, "5.04L.04p1 ABI mismatch: BRIDGEFDB_KEY_GET != 17");
_Static_assert(BRIDGEFDB_TIME_SET == 18, "5.04L.04p1 ABI mismatch: BRIDGEFDB_TIME_SET != 18");
_Static_assert(DESTROY_BRIDGEFDB == 1, "5.04L.04p1 ABI mismatch: DESTROY_BRIDGEFDB != 1");
_Static_assert(CREATE_BRIDGEFDB == 18, "5.04L.04p1 ABI mismatch: CREATE_BRIDGEFDB != 18");
_Static_assert(QUERY_BRIDGEFDB == 1, "5.04L.04p1 ABI mismatch: QUERY_BRIDGEFDB != 1");
_Static_assert(__builtin_types_compatible_p(typeof(&blog_ct_put), void (*)(Blog_t *)),
	"5.04L.04p1 ABI mismatch: blog_ct_put must take 1 arg (Blog_t *)");

/* Additional bcm_enet.ko / igs.ko / endianness / OEM symbol guardrails */
#ifndef CONFIG_CPU_LITTLE_ENDIAN
#error "5.04L.04p1 ABI mismatch: CONFIG_CPU_LITTLE_ENDIAN must be enabled"
#endif
ABI_ASSERT_OFF(struct sk_buff, mark, 0x30);
ABI_ASSERT_OFF(struct net_device, state, 0x2c);
ABI_ASSERT_OFF(struct net_device, dev_addr, 0x26c);

/* OEM symbol type guardrails (prevent code-vs-data Oops like igsc_init_ipv6) */
extern void (*fh_igsc_mcast_snooping_event)(void *, void *, int);
extern int fh_netlink_send_to_wifimgr(int cmd, void *data, int len);
extern unsigned long getMemorySize(void);
_Static_assert(sizeof(fh_igsc_mcast_snooping_event) == 4,
	"fh_igsc_mcast_snooping_event must be a 4-byte writable function pointer variable");
_Static_assert(__builtin_types_compatible_p(typeof(fh_igsc_mcast_snooping_event),
	void (*)(void *, void *, int)),
	"fh_igsc_mcast_snooping_event type mismatch");
_Static_assert(__builtin_types_compatible_p(typeof(&fh_netlink_send_to_wifimgr),
	int (*)(int, void *, int)),
	"fh_netlink_send_to_wifimgr signature mismatch");
_Static_assert(__builtin_types_compatible_p(typeof(&getMemorySize),
	unsigned long (*)(void)),
	"getMemorySize signature mismatch");
