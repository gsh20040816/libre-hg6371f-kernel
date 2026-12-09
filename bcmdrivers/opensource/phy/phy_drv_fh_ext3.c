/*
 * Open-source Broadcom PHY driver for external 2.5G PHYs bound to
 * DT phy-type = "FH_EXT3" (HSGMII/SGMII):
 *   - Realtek RTL8221B (OUI/model 0x001cc84, Clause 45 MDIO)
 *   - Motorcomm YT8821 (PHY ID 0x4f51ea19, Clause 22 MDIO + ext page 0x1E/0x1F;
 *     register definitions from mainline Linux drivers/net/phy/motorcomm.c,
 *     tested on 2024-03 HG6371F hardware by Enshan @sudu)
 *
 * SPDX-License-Identifier: GPL-2.0
 */

#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/export.h>
#include <linux/kernel.h>
#include "phy_drv.h"
#include "phy_drv_mii.h"

#define RTL8221B_OUI_MODEL                  0x001cc84

/* Motorcomm YT8821 2.5G PHY (mainline drivers/net/phy/motorcomm.c) */
#define YT8821_PHY_ID                       0x4f51ea19
#define YTPHY_PAGE_SELECT                   0x1E
#define YTPHY_PAGE_DATA                     0x1F
#define YTPHY_SPECIFIC_STATUS_REG           0x11
#define YTPHY_SSR_LINK                      (1U << 10)
#define YTPHY_SSR_DUPLEX                    (1U << 13)
#define YTPHY_SSR_SPEED_MASK                ((0x3U << 14) | (1U << 9))
#define YTPHY_SSR_SPEED_10M                 (0x0U << 14)
#define YTPHY_SSR_SPEED_100M                (0x1U << 14)
#define YTPHY_SSR_SPEED_1000M               (0x2U << 14)
#define YTPHY_SSR_SPEED_2500M               ((0x0U << 14) | (1U << 9))

#define YT_REG_SPACE_SELECT                 0xA000
#define YT_SPACE_UTP                        (0x0U << 1)
#define YT_SPACE_FIBER                      (0x1U << 1)
#define YT_CHIP_CONFIG                      0xA001
#define YT_CCR_MODE_SEL_MASK                0x0007U
#define YT_CCR_SW_RST                       (1U << 15)
#define YT8821_MODE_AUTO_BX2500_SGMII       0

#define YT8821_SDS_EXT_CSR_CTRL_REG         0x23
#define YT8821_SDS_EXT_CSR_VCO_LDO_EN       (1U << 15)
#define YT8821_SDS_EXT_CSR_VCO_BIAS_LPF_EN  (1U << 8)

#define YT_MII_BMCR_REG                     0x00
#define YT_BMCR_ANENABLE_BIT                0x1000
#define YT_BMCR_RESET_BIT                   0x8000

static bus_drv_t *fh_bus_drv;
static uint32_t fh_phy_mask;
static int fh_detected_rtl;
static int fh_detected_yt8821;
static unsigned int fh_sgmii_mismatch_cnt;

void fh_ext3_sgmii_mismatch_check(phy_dev_t *phy_dev, phy_dev_t *prev, int speed_changed)
{
    if (!phy_dev || !prev || !prev->phy_drv || !prev->phy_drv->name)
        return;

    if (speed_changed || phy_dev->link != 1 ||
        strncmp(prev->phy_drv->name, "SGMII", 5) != 0 || prev->link != 0)
    {
        fh_sgmii_mismatch_cnt = 0;
        return;
    }

    if (++fh_sgmii_mismatch_cnt < 3)
        return;

    fh_sgmii_mismatch_cnt = 0;
    printk(KERN_INFO "%s %d FH_EXT3 link=%d, speed=%d, duplex=%d\n",
           __func__, __LINE__, phy_dev->link, phy_dev->speed, phy_dev->duplex);
    printk(KERN_INFO "%s %d SGMII link=%d, speed=%d, duplex=%d\n",
           __func__, __LINE__, prev->link, prev->speed, prev->duplex);
    printk(KERN_INFO "%s %d phy reset!!!!!!\n", __func__, __LINE__);
    if (fh_detected_yt8821) {
        if (phy_dev->bus_drv && phy_dev->bus_drv->c22_write)
            phy_dev->bus_drv->c22_write(phy_dev->addr, YT_MII_BMCR_REG, YT_BMCR_RESET_BIT);
    } else if (phy_dev->bus_drv && phy_dev->bus_drv->c45_write) {
        phy_dev->bus_drv->c45_write(phy_dev->addr, 1, 0, 0x8000);
    }
}
EXPORT_SYMBOL(fh_ext3_sgmii_mismatch_check);

static int _fh_c45_read(phy_dev_t *phy_dev, uint16_t dev, uint16_t reg, uint16_t *val)
{
    if (!phy_dev->bus_drv || !phy_dev->bus_drv->c45_read)
        return -ENODEV;
    return phy_dev->bus_drv->c45_read(phy_dev->addr, dev, reg, val);
}

static int _fh_c45_write(phy_dev_t *phy_dev, uint16_t dev, uint16_t reg, uint16_t val)
{
    if (!phy_dev->bus_drv || !phy_dev->bus_drv->c45_write)
        return -ENODEV;
    return phy_dev->bus_drv->c45_write(phy_dev->addr, dev, reg, val);
}

static int _fh_c22_read(phy_dev_t *phy_dev, uint16_t reg, uint16_t *val)
{
    if (!phy_dev->bus_drv || !phy_dev->bus_drv->c22_read)
        return -ENODEV;
    return phy_dev->bus_drv->c22_read(phy_dev->addr, reg, val);
}

static int _fh_c22_write(phy_dev_t *phy_dev, uint16_t reg, uint16_t val)
{
    if (!phy_dev->bus_drv || !phy_dev->bus_drv->c22_write)
        return -ENODEV;
    return phy_dev->bus_drv->c22_write(phy_dev->addr, reg, val);
}

static int _fh_yt_ext_write(phy_dev_t *phy_dev, uint16_t reg, uint16_t val)
{
    int ret = _fh_c22_write(phy_dev, YTPHY_PAGE_SELECT, reg);
    if (ret)
        return ret;
    return _fh_c22_write(phy_dev, YTPHY_PAGE_DATA, val);
}

static int _fh_yt_ext_read(phy_dev_t *phy_dev, uint16_t reg, uint16_t *val)
{
    int ret = _fh_c22_write(phy_dev, YTPHY_PAGE_SELECT, reg);
    if (ret)
        return ret;
    return _fh_c22_read(phy_dev, YTPHY_PAGE_DATA, val);
}

static int _fh_read_phyid_raw(phy_dev_t *phy_dev, uint32_t *phyid)
{
    uint16_t id1 = 0, id2 = 0;

    if (!_fh_c45_read(phy_dev, 1, 2, &id1) && !_fh_c45_read(phy_dev, 1, 3, &id2)) {
        uint32_t id = ((uint32_t)id1 << 16) | id2;
        if (id != 0 && id != 0xffffffffU) {
            *phyid = id;
            return 0;
        }
    }
    if (!_fh_c22_read(phy_dev, 2, &id1) && !_fh_c22_read(phy_dev, 3, &id2)) {
        uint32_t id = ((uint32_t)id1 << 16) | id2;
        if (id != 0 && id != 0xffffffffU) {
            *phyid = id;
            return 0;
        }
    }
    return -ENODEV;
}

/*
 * Lazy PHY identification: called from per-device callbacks in case drv_init()
 * ran before dev_add() populated fh_phy_mask.
 */
static int _fh_phy_detect(phy_dev_t *phy_dev)
{
    uint32_t phyid = 0;

    if (fh_detected_rtl || fh_detected_yt8821)
        return 0;

    if (_fh_read_phyid_raw(phy_dev, &phyid)) {
        printk(KERN_ERR "FH_EXT3: failed to read 2.5G PHY ID at addr=0x%x\n",
               phy_dev->addr);
        return -ENODEV;
    }

    if ((phyid >> 4) == RTL8221B_OUI_MODEL) {
        fh_detected_rtl = 1;
        printk(KERN_INFO "FH_EXT3: 2.5G PHY = RTL8221B (id=0x%08x, addr=0x%x)\n",
               phyid, phy_dev->addr);
        return 0;
    }
    if (phyid == YT8821_PHY_ID) {
        fh_detected_yt8821 = 1;
        printk(KERN_INFO "FH_EXT3: 2.5G PHY = YT8821 (id=0x%08x, addr=0x%x)\n",
               phyid, phy_dev->addr);
        return 0;
    }

    printk(KERN_ERR "FH_EXT3: unsupported 2.5G PHY id=0x%08x at addr=0x%x\n",
           phyid, phy_dev->addr);
    return -ENODEV;
}

static int _fh_yt8821_init(phy_dev_t *phy_dev)
{
    uint16_t val = 0;
    int ret;

    printk(KERN_INFO "YT8821 _fh_yt8821_init addr=0x%x\n", phy_dev->addr);

    if (phy_dev->gpiod_phy_reset) {
        dt_gpio_set_value(phy_dev->gpiod_phy_reset, 1);
        msleep(100);
        dt_gpio_set_value(phy_dev->gpiod_phy_reset, 0);
        msleep(1000);
    }

    /* 1) SerDes (FIBER) space: disable AN and enable VCO LDO */
    ret = _fh_yt_ext_write(phy_dev, YT_REG_SPACE_SELECT, YT_SPACE_FIBER);
    if (ret)
        return ret;

    if (!_fh_c22_read(phy_dev, YT_MII_BMCR_REG, &val)) {
        val &= ~YT_BMCR_ANENABLE_BIT;
        _fh_c22_write(phy_dev, YT_MII_BMCR_REG, val);
    }

    if (!_fh_yt_ext_read(phy_dev, YT8821_SDS_EXT_CSR_CTRL_REG, &val)) {
        val |= YT8821_SDS_EXT_CSR_VCO_LDO_EN;
        val &= ~YT8821_SDS_EXT_CSR_VCO_BIAS_LPF_EN;
        ret = _fh_yt_ext_write(phy_dev, YT8821_SDS_EXT_CSR_CTRL_REG, val);
        if (ret)
            return ret;
    }

    /* 2) UTP space: CHIP_MODE = AUTO_BX2500_SGMII (2.5G/1G auto) */
    ret = _fh_yt_ext_write(phy_dev, YT_REG_SPACE_SELECT, YT_SPACE_UTP);
    if (ret)
        return ret;

    if (!_fh_yt_ext_read(phy_dev, YT_CHIP_CONFIG, &val)) {
        val &= ~YT_CCR_MODE_SEL_MASK;
        val |= (YT8821_MODE_AUTO_BX2500_SGMII & YT_CCR_MODE_SEL_MASK);
        ret = _fh_yt_ext_write(phy_dev, YT_CHIP_CONFIG, val);
        if (ret)
            return ret;
    }

    /* 3) Release software reset */
    if (!_fh_yt_ext_read(phy_dev, YT_CHIP_CONFIG, &val)) {
        val &= ~YT_CCR_SW_RST;
        _fh_yt_ext_write(phy_dev, YT_CHIP_CONFIG, val);
    }

    msleep(200);
    printk(KERN_INFO "YT8821 init done\n");
    return 0;
}

static int _fh_yt8821_read_status(phy_dev_t *phy_dev)
{
    uint16_t val = 0;
    uint32_t spd;
    int ret;

    _fh_yt_ext_write(phy_dev, YT_REG_SPACE_SELECT, YT_SPACE_UTP);

    ret = _fh_c22_read(phy_dev, YTPHY_SPECIFIC_STATUS_REG, &val);
    if (ret)
        goto down;

    if (!(val & YTPHY_SSR_LINK))
        goto down;

    spd = val & YTPHY_SSR_SPEED_MASK;
    if (spd == YTPHY_SSR_SPEED_2500M)
        phy_dev->speed = PHY_SPEED_2500;
    else if (spd == YTPHY_SSR_SPEED_1000M)
        phy_dev->speed = PHY_SPEED_1000;
    else if (spd == YTPHY_SSR_SPEED_100M)
        phy_dev->speed = PHY_SPEED_100;
    else if (spd == YTPHY_SSR_SPEED_10M)
        phy_dev->speed = PHY_SPEED_10;
    else
        goto down;

    phy_dev->link = 1;
    phy_dev->duplex = (val & YTPHY_SSR_DUPLEX) ? PHY_DUPLEX_FULL : PHY_DUPLEX_HALF;
    phy_dev->pause_rx = 0;
    phy_dev->pause_tx = 0;
    return 0;

down:
    phy_dev->link = 0;
    phy_dev->speed = PHY_SPEED_UNKNOWN;
    phy_dev->duplex = PHY_DUPLEX_UNKNOWN;
    phy_dev->pause_rx = 0;
    phy_dev->pause_tx = 0;
    return ret;
}

static int _fh_phy_dev_add(phy_dev_t *phy_dev)
{
    fh_bus_drv = phy_dev->bus_drv;
    fh_phy_mask |= (1U << phy_dev->addr);
    return 0;
}

static int _fh_phy_dev_del(phy_dev_t *phy_dev)
{
    fh_phy_mask &= ~(1U << phy_dev->addr);
    return 0;
}

static int _fh_phy_read(phy_dev_t *phy_dev, uint16_t reg, uint16_t *val)
{
    return -EOPNOTSUPP;
}

static int _fh_phy_write(phy_dev_t *phy_dev, uint16_t reg, uint16_t val)
{
    return -EOPNOTSUPP;
}

static int _fh_phy_power_get(phy_dev_t *phy_dev, int *enable)
{
    return mii_power_get(phy_dev, enable);
}

static int _fh_phy_power_set(phy_dev_t *phy_dev, int enable)
{
    printk(KERN_INFO "FH_PHY_POWER_SET enable=%d...\n", enable);
    return mii_power_set(phy_dev, enable);
}

static int _fh_phy_apd_get(phy_dev_t *phy_dev, int *enable)
{
    *enable = 1;
    return 0;
}

static int _fh_phy_apd_set(phy_dev_t *phy_dev, int enable)
{
    return 0;
}

static int _fh_phy_phyid_get(phy_dev_t *phy_dev, uint32_t *phyid)
{
    if (_fh_phy_detect(phy_dev))
        return -ENODEV;

    return _fh_read_phyid_raw(phy_dev, phyid);
}

static int _fh_phy_read_status(phy_dev_t *phy_dev)
{
    uint16_t val = 0;
    uint32_t spd;
    int ret;

    if (_fh_phy_detect(phy_dev))
        return -ENODEV;

    if (fh_detected_yt8821)
        return _fh_yt8821_read_status(phy_dev);

    ret = _fh_c45_read(phy_dev, 31, 0xa434, &val);
    if (ret)
        goto down;

    phy_dev->link = (val >> 2) & 1;
    if (!phy_dev->link)
        goto down;

    spd = ((val >> 7) & 4) | ((val >> 4) & 3);
    if (spd == 0)
        phy_dev->speed = PHY_SPEED_10;
    else if (spd == 1)
        phy_dev->speed = PHY_SPEED_100;
    else if (spd == 2)
        phy_dev->speed = PHY_SPEED_1000;
    else if ((spd & 5) == 5)
        phy_dev->speed = PHY_SPEED_2500;
    else
        goto down;

    ret = _fh_c45_read(phy_dev, 30, 0x7582, &val);
    if (ret)
        goto down;

    if (phy_dev->speed >= PHY_SPEED_1000 || (val & 4))
        phy_dev->duplex = PHY_DUPLEX_FULL;
    else
        phy_dev->duplex = PHY_DUPLEX_HALF;

    ret = _fh_c45_read(phy_dev, 7, 0x0010, &val);
    if (ret)
        goto down;

    phy_dev->pause_rx = (val >> 10) & 1;
    phy_dev->pause_tx = (val >> 10) & 1;
    return 0;

down:
    phy_dev->link = 0;
    phy_dev->speed = PHY_SPEED_UNKNOWN;
    phy_dev->duplex = PHY_DUPLEX_UNKNOWN;
    phy_dev->pause_rx = 0;
    phy_dev->pause_tx = 0;
    return ret;
}

static int _fh_phy_speed_set(phy_dev_t *phy_dev, phy_speed_t speed, phy_duplex_t duplex)
{
    if (_fh_phy_detect(phy_dev))
        return -ENODEV;

    return 0;
}

static int _fh_phy_init(phy_dev_t *phy_dev)
{
    uint16_t val = 0;
    int ret;

    if (_fh_phy_detect(phy_dev))
        return -ENODEV;

    if (fh_detected_yt8821)
        return _fh_yt8821_init(phy_dev);

    printk(KERN_INFO "RTL _fh_phy_init addr=0x%x\n", phy_dev->addr);

    dt_gpio_set_value(phy_dev->gpiod_phy_reset, 1);
    msleep(1000);
    dt_gpio_set_value(phy_dev->gpiod_phy_reset, 0);
    msleep(1000);

    ret = _fh_c45_write(phy_dev, 31, 0xa436, 0x801d);
    if (ret)
        return ret;
    ret = _fh_c45_read(phy_dev, 31, 0xa438, &val);
    if (ret)
        return ret;

    if ((val >> 15) == 0)
    {
        printk(KERN_INFO "RTL 8221-VB\n");

        ret = _fh_c45_read(phy_dev, 30, 0x75f3, &val);
        if (ret) return ret;
        val &= ~0x0001;
        ret = _fh_c45_write(phy_dev, 30, 0x75f3, val);
        if (ret) return ret;

        ret = _fh_c45_write(phy_dev, 30, 0x697a, 0x0000);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 30, 0x6a04, 0x0503);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 30, 0x6f10, 0xd455);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 30, 0x6f11, 0x8020);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 30, 0x7588, 0x0002);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 30, 0x7589, 0x71d0);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 30, 0x7587, 0x0003);
        if (ret) return ret;

        ret = _fh_c45_write(phy_dev, 7, 0x0000, 0x3200);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 7, 0x003c, 0x0000);
        if (ret) return ret;

        ret = _fh_c45_read(phy_dev, 31, 0xa442, &val);
        if (ret) return ret;
        val &= ~0x0004;
        ret = _fh_c45_write(phy_dev, 31, 0xa442, val);
        if (ret) return ret;

        ret = _fh_c45_write(phy_dev, 1, 0x0000, 0x8000);
        if (ret) return ret;
        msleep(1000);

        ret = _fh_c45_write(phy_dev, 31, 0xd032, 0x0027);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 31, 0xd040, 0x391f);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 31, 0xd044, 0x00f8);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 30, 0x6a11, 0xb199);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 30, 0x6a12, 0xb317);
        if (ret) return ret;
    }
    else
    {
        printk(KERN_INFO "RTL 8221-VD\n");

        ret = _fh_c45_read(phy_dev, 30, 0x75f3, &val);
        if (ret) return ret;
        val &= ~0x0001;
        ret = _fh_c45_write(phy_dev, 30, 0x75f3, val);
        if (ret) return ret;

        ret = _fh_c45_write(phy_dev, 30, 0x697a, 0x0000);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 30, 0x7588, 0x0002);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 30, 0x7589, 0x71d0);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 30, 0x7587, 0x0003);
        if (ret) return ret;

        ret = _fh_c45_write(phy_dev, 7, 0x0000, 0x3200);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 7, 0x003c, 0x0000);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 7, 0x003e, 0x0000);
        if (ret) return ret;

        ret = _fh_c45_read(phy_dev, 30, 0xa4e0, &val);
        if (ret) return ret;
        val &= ~0x8000;
        ret = _fh_c45_write(phy_dev, 30, 0xa4e0, val);
        if (ret) return ret;

        ret = _fh_c45_read(phy_dev, 31, 0xa442, &val);
        if (ret) return ret;
        val &= ~0x0004;
        ret = _fh_c45_write(phy_dev, 31, 0xa442, val);
        if (ret) return ret;

        ret = _fh_c45_write(phy_dev, 1, 0x0000, 0x8000);
        if (ret) return ret;
        msleep(1000);

        ret = _fh_c45_write(phy_dev, 31, 0xd032, 0x0027);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 31, 0xd040, 0x391f);
        if (ret) return ret;
        ret = _fh_c45_write(phy_dev, 31, 0xd044, 0x00f8);
        if (ret) return ret;
    }

    return _fh_phy_speed_set(phy_dev, PHY_SPEED_2500, PHY_DUPLEX_FULL);
}

static int _fh_phy_drv_init(phy_drv_t *phy_drv)
{
    uint32_t addr;
    uint16_t id1 = 0, id2 = 0;
    uint32_t phyid = 0;

    if (!fh_phy_mask || !fh_bus_drv || !fh_bus_drv->c45_read)
    {
        phy_drv->initialized = 1;
        return 0;
    }

    printk(KERN_INFO "FH Detecting PHYs...\n");
    for (addr = 0; addr < 32; addr++)
    {
        if (!(fh_phy_mask & (1U << addr)))
            continue;
        if (fh_bus_drv->c45_read(addr, 1, 2, &id1))
            continue;
        if (fh_bus_drv->c45_read(addr, 1, 3, &id2))
            continue;
        phyid = ((uint32_t)id1 << 16) | id2;
        if ((phyid >> 4) == RTL8221B_OUI_MODEL)
        {
            fh_detected_rtl = 1;
            printk(KERN_INFO "FH_EXT3: 2.5G PHY = RTL8221B (id=0x%08x, addr=0x%x)\n", phyid, addr);
            break;
        }
        if (phyid == YT8821_PHY_ID)
        {
            fh_detected_yt8821 = 1;
            printk(KERN_INFO "FH_EXT3: 2.5G PHY = YT8821 (id=0x%08x, addr=0x%x)\n", phyid, addr);
            break;
        }
        printk(KERN_WARNING "FH_EXT3: unknown 2.5G PHY id=0x%08x at addr=0x%x\n", phyid, addr);
    }

    phy_drv->initialized = 1;
    return 0;
}

phy_drv_t phy_drv_fh_ext3 = {
    .phy_type = PHY_TYPE_FH_EXT3,
    .name = "FH_EXT3",
    .read = _fh_phy_read,
    .write = _fh_phy_write,
    .power_get = _fh_phy_power_get,
    .power_set = _fh_phy_power_set,
    .apd_get = _fh_phy_apd_get,
    .apd_set = _fh_phy_apd_set,
    .read_status = _fh_phy_read_status,
    .speed_set = _fh_phy_speed_set,
    .phyid_get = _fh_phy_phyid_get,
    .init = _fh_phy_init,
    .dev_add = _fh_phy_dev_add,
    .dev_del = _fh_phy_dev_del,
    .drv_init = _fh_phy_drv_init,
};

/* 5.04L.04p1 PHY/MAC struct ABI assertions (verified against stock_Image) */
#include "mac_drv.h"
_Static_assert(offsetof(phy_dev_t, bus_drv) == 0x04, "phy_dev_t.bus_drv != 0x04");
_Static_assert(offsetof(phy_dev_t, mii_type) == 0x08, "phy_dev_t.mii_type != 0x08");
_Static_assert(offsetof(phy_dev_t, addr) == 0x14, "phy_dev_t.addr != 0x14");
_Static_assert(offsetof(phy_dev_t, link) == 0x1c, "phy_dev_t.link != 0x1c");
_Static_assert(offsetof(phy_dev_t, speed) == 0x24, "phy_dev_t.speed != 0x24");
_Static_assert(offsetof(phy_dev_t, duplex) == 0x28, "phy_dev_t.duplex != 0x28");
_Static_assert(offsetof(phy_dev_t, dt_handle) == 0x70, "phy_dev_t.dt_handle != 0x70");
_Static_assert(offsetof(phy_dev_t, gpiod_phy_reset) == 0x78, "phy_dev_t.gpiod_phy_reset != 0x78");
_Static_assert(offsetof(phy_drv_t, read_status) == 0x4c, "phy_drv_t.read_status != 0x4c");
_Static_assert(offsetof(phy_drv_t, caps_get) == 0x58, "phy_drv_t.caps_get != 0x58");
_Static_assert(offsetof(phy_drv_t, phyid_get) == 0x74, "phy_drv_t.phyid_get != 0x74");
_Static_assert(offsetof(phy_drv_t, init) == 0x78, "phy_drv_t.init != 0x78");
_Static_assert(offsetof(phy_drv_t, drv_init) == 0x8c, "phy_drv_t.drv_init != 0x8c");
_Static_assert(offsetof(phy_drv_t, tx_cfg_get) == 0xc4, "phy_drv_t.tx_cfg_get != 0xc4");
_Static_assert(offsetof(phy_drv_t, dt_priv) == 0xd0, "phy_drv_t.dt_priv != 0xd0");
_Static_assert(offsetof(phy_drv_t, leds_init) == 0xd4, "phy_drv_t.leds_init != 0xd4");
_Static_assert(offsetof(mac_drv_t, dt_priv) == 0x58, "mac_drv_t.dt_priv != 0x58");

_Static_assert(offsetof(phy_dev_t, cascade_prev) == 0x6c, "phy_dev_t.cascade_prev != 0x6c");
_Static_assert(sizeof(mac_stats_t) == 456, "sizeof(mac_stats_t) != 456");
_Static_assert(offsetof(mac_dev_t, stats) == 0x10, "mac_dev_t.stats != 0x10");
