/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdbool.h>
#include <stdint.h>

#include <common/debug.h>
#include <drivers/qti/chipinfo/chipinfo.h>
#include <drivers/qti/cmd_db/cmd_db.h>
#include <lib/mmio.h>
#include <lib/spinlock.h>
#include <lib/utils_def.h>
#include <lib/xlat_tables/xlat_tables_v2.h>

#include <platform_def.h>
#include <qti_plat.h>

/* Features the GPU driver asks for */
#define GPU_ALWAYS_EN			(1U << 0)
#define GPU_BCL_EN			(1U << 1)
#define GPU_CLX_EN			(1U << 2)
#define GPU_TSENSE_EN			(1U << 3)
#define GPU_TSENSE_SLOW			(1U << 4)

/* Adreno GPU CX registers (GFX 0x03d00000) */
#define GPU_CX_MISC_SW_FUSE_VALUE	0x03d9f000U
#define GPU_CX_MISC_SW_FUSE_SLICE_EN	0x03d9f008U
#define GPU_CX_MISC_SW_FUSE_FREQ_LIMIT	0x03d9f00cU
#define GPU_CX_MISC_SW_FUSE_FREQ_LIMIT_CNTL 0x03d9f010U
#define GMU_CBCAST_DATA_EN		0x03d80008U
#define GMU_CBCAST_INTERFACE_EN		0x03d81000U
#define GMU_CBCAST_GX_VRM_0_ID		0x03d81040U
#define GMU_CBCAST_MX_VRM_0_ID		0x03d81044U
#define GMU_CBCAST_CX_VRM_0_ID		0x03d81048U
#define GMU_CBCAST_GX_VRM_1_ID		0x03d81050U
#define GMU_CBCAST_BX_VRM_0_ID		0x03d81054U
#define GMU_CBCAST_BX_VRM_1_ID		0x03d81058U
#define GMU_CBCAST_MX_VRM_1_ID		0x03d81088U
#define GMU_CBCAST_TSENSE_ID(n)		(0x03d81200U + 4U * (n))

#define CBCAST_DATA_EN_TSENSE		(1U << 0)
#define CBCAST_DATA_EN_VOLTAGE		(1U << 1)

#define CBCAST_VRM_TYPE_LEVEL		3U
#define CBCAST_VRM_TYPE_VOLTAGE		2U

/*
 * The GPU temperature sensors are TSENS5 channels 0..10, with the
 * broadcast id 0x500 | controller << 4 | channel. CBCAST_TSENSE_ID 0 and
 * 1 take channels 9 and 10.
 */
static const uint16_t gpu_tsense_ids[] = {
	0x559U, 0x55aU, 0x550U, 0x551U, 0x552U, 0x553U,
	0x554U, 0x555U, 0x556U, 0x557U, 0x558U,
};

/* LPAC, ray tracing, fast blend and MALU */
#define SW_FUSE_FEATURES		0xfU
#define SW_FUSE_FEATURES_NO_MALU	0x7U
#define GPU_PF_NO_MALU			(1U << 4)
#define SW_FUSE_SLICES			0x7U
/*
 * Take the frequency limit from the hardware fuses while the software
 * limit is not above its reset value, which clamps the GPU clock to XO.
 */
#define SW_FUSE_FREQ_LIMIT_RESET	0x6U
#define SW_FUSE_FREQ_LIMIT_HW		0x1U

/* GPU droop/power monitors, one per rail */
#define GDPM_MX_CTL			0x03d85000U
#define GDPM_MX_SEQ			0x03d86000U
#define GDPM_CX_CTL			0x03d87000U
#define GDPM_CX_SEQ			0x03d88000U
#define GDPM_SEQ_OPCODES		64U

static const uint32_t gdpm_seq[GDPM_SEQ_OPCODES] = {
	0x00012060, 0x0000b060, 0x0000e080, 0x000120e1,
	0x0000b0e0, 0x0000e080, 0x000120e2, 0x00009011,
	0x0000e080, 0x00006090, 0x00009040, 0x0000e080,
	0x0000608f, 0x00009040, 0x0000e080, 0x0000608e,
	0x0000e000, 0x0000b140, 0x0000e080, 0x000120e2,
	0x0000900d, 0x0000e080, 0x0000608c, 0x00009040,
	0x0000e080, 0x0000608b, 0x00009040, 0x0000e080,
	0x0000608a, 0x0000e000, 0x0000b0c0, 0x0000e080,
	0x000060e2, 0x0000e000, 0x00012062, 0x00009009,
	0x0000e080, 0x00006088, 0x00009040, 0x0000e080,
	0x00006087, 0x00009040, 0x0000e080, 0x00006086,
	0x0000e000, 0x0000b040, 0x0000e080, 0x000060e2,
	0x0000e000, 0x00012062, 0x00009005, 0x0000e080,
	0x00006084, 0x00009040, 0x0000e080, 0x00006083,
	0x00009040, 0x0000e080, 0x00006082, 0x0000e001,
	0x00006062, 0x0000e001, 0x0000a000, 0x00000000,
};

/* GPU leakage (IDDQ) fuses */
#define QFPROM_GPU_IDDQ_BASE		0x221c2000U
#define QFPROM_GPU_IDDQ_SIZE		0x1000U
#define QFPROM_V2_IDDQ_GFX		0x221c20e8U
#define QFPROM_V2_IDDQ_MX		0x221c2108U
#define QFPROM_V1_IDDQ_GFX		0x221c20f4U
#define QFPROM_V1_IDDQ_MULT		0x221c20e4U
/* Maili (SM8950) keeps the GPU leakage in other fuse rows */
#define QFPROM_MAILI_IDDQ_BASE		0x221c0000U
#define QFPROM_MAILI_IDDQ_SIZE		0x1000U
#define QFPROM_MAILI_IDDQ_GFX		0x221c0ee4U
#define QFPROM_MAILI_IDDQ_MULT		0x221c0e94U
#define GDPM_DEFAULT_IDDQ_CX		0xe3U
#define GDPM_DEFAULT_IDDQ_MX		0x25U

/* TSENS controller 5, which only measures the GPU sensors */
#define TSENS5_CTRL			0x0c227004U
#define TSENS5_MEASURE_PERIOD		0x0c227008U
#define TSENS5_TS_CONTROL		0x0c2270e0U
#define TSENS_CTRL_EN			(1U << 0)
#define TSENS_CTRL_SW_RST		(1U << 1)
#define TSENS_MAIN_MEASURE_PERIOD	0xffU
/* About 1 ms between measurements; 0 measures continuously. */
#define TSENS_MEASURE_PERIOD_SLOW	0x8U
#define TSENS_TS_CONTROL_SLOW		0x100U

/*
 * GPU SMMU aperture (GPU CX): four slots the CP uses to reach GPU SMMU
 * context banks, each holding the bank's offset in the GPU address space.
 * The control enables the LPAC slot and turns the ECP snoop slot, enabled
 * at reset, off; the GC slot is always enabled.
 */
#define GPU_SMMU_APERTURE_CTL		0x03d60008U
#define GPU_SMMU_APERTURE_CTL_EN	0x2U
#define GPU_SMMU_CB_BASE		0x03dc0000U
#define GPU_SMMU_CB_SIZE		0x1000U
#define GPU_SMMU_APERTURE_CBS		3U
#define GPU_REG_OFFSET_MASK		0xfffffU

static const uintptr_t gpu_smmu_aperture[] = {
	0x03d60000U, 0x03d60004U, 0x03d6000cU, 0x03d60010U,
};

static spinlock_t gpu_lock;
static bool gpu_gdpm_done;

bool plat_qti_gpu_init_regs_supported(void)
{
	return true;
}

/*
 * Route the voltage notifications of an RPMh VRM over CBCAST: the id is
 * <type> and the VRM address (bits 15:8).
 */
static void gpu_cbcast_vrm(uintptr_t reg, const char *res, uint32_t type)
{
	uint32_t addr = cmd_db_query_addr(res);

	if (addr == 0U) {
		NOTICE("GPU: %s not in the command DB, not routed\n", res);
		return;
	}

	mmio_write_32(reg, (type << 8) | ((addr >> 8) & 0xffU));
}

static void gpu_gdpm_one(uintptr_t ctl, uintptr_t seq, uint32_t iddq)
{
	unsigned int i;

	mmio_write_32(seq + 0x40U, iddq);
	mmio_write_32(ctl + 0x30U, 0x210000U);
	mmio_write_32(ctl + 0x34U, 0U);
	mmio_write_32(ctl + 0x100U, 0x101U);
	mmio_write_32(ctl + 0x104U, 0U);
	mmio_write_32(ctl + 0x110U, 0xffU);
	for (i = 0U; i < 7U; i++) {
		mmio_write_32(ctl + 0x114U + 4U * i, 0U);
	}
	mmio_write_32(ctl + 0x200U, 0U);
	for (i = 0U; i < 8U; i++) {
		mmio_write_32(ctl + 0x204U + 4U * i, 0U);
	}
	mmio_write_32(ctl + 0x300U, 0U);
	mmio_write_32(seq, 4U);
	for (i = 0U; i < 15U; i++) {
		mmio_write_32(seq + 0x4U + 4U * i, 0U);
	}
	for (i = 0U; i < GDPM_SEQ_OPCODES; i++) {
		mmio_write_32(seq + 0x100U + 4U * i, gdpm_seq[i]);
	}
}

/*
 * On Maili only the CX droop monitor runs; the MX one only gets its leakage
 * value, as the stock firmware leaves it.
 */
static void gpu_gdpm_init_maili(void)
{
	uint32_t gfx = 0U, mx = 0U, mult = 0U, iddq_cx, iddq_mx;

	if (qti_mmap_add_dynamic_region(QFPROM_MAILI_IDDQ_BASE,
					QFPROM_MAILI_IDDQ_SIZE,
					MT_DEVICE | MT_RO | MT_SECURE) == 0) {
		gfx = (mmio_read_32(QFPROM_MAILI_IDDQ_GFX) >> 16) & 0x7ffU;
		mult = (mmio_read_32(QFPROM_MAILI_IDDQ_MULT) >> 17) & 0x7U;
		(void)qti_mmap_remove_dynamic_region(QFPROM_MAILI_IDDQ_BASE,
						     QFPROM_MAILI_IDDQ_SIZE);
	}
	if (qti_mmap_add_dynamic_region(QFPROM_GPU_IDDQ_BASE,
					QFPROM_GPU_IDDQ_SIZE,
					MT_DEVICE | MT_RO | MT_SECURE) == 0) {
		mx = mmio_read_32(QFPROM_V2_IDDQ_MX) & 0x3ffU;
		(void)qti_mmap_remove_dynamic_region(QFPROM_GPU_IDDQ_BASE,
						     QFPROM_GPU_IDDQ_SIZE);
	}

	iddq_cx = gfx << mult;
	iddq_mx = mx << mult;
	if (iddq_cx == 0U) {
		iddq_cx = GDPM_DEFAULT_IDDQ_CX;
	}
	if (iddq_mx == 0U) {
		iddq_mx = GDPM_DEFAULT_IDDQ_MX;
	}

	gpu_gdpm_one(GDPM_CX_CTL, GDPM_CX_SEQ, iddq_cx);
	mmio_write_32(GDPM_MX_SEQ + 0x40U, iddq_mx);
}

static void gpu_gdpm_init(void)
{
	uint32_t gfx, mx, mult, iddq_cx, iddq_mx;
	int ret;

	ret = qti_mmap_add_dynamic_region(QFPROM_GPU_IDDQ_BASE,
					  QFPROM_GPU_IDDQ_SIZE,
					  MT_DEVICE | MT_RO | MT_SECURE);
	if (ret != 0) {
		gfx = 0U;
		mx = 0U;
		mult = 0U;
	} else if (chipinfo_get_chip_version() >= CHIPINFO_VERSION(2U, 0U)) {
		uint32_t row = mmio_read_32(QFPROM_V2_IDDQ_GFX);

		gfx = (row >> 20) & 0x3ffU;
		mult = (row >> 8) & 0x3U;
		mx = mmio_read_32(QFPROM_V2_IDDQ_MX) & 0x3ffU;
	} else {
		gfx = (mmio_read_32(QFPROM_V1_IDDQ_GFX) >> 1) & 0x3ffU;
		mult = mmio_read_32(QFPROM_V1_IDDQ_MULT) & 0x3U;
		mx = 0U;
	}
	if (ret == 0) {
		(void)qti_mmap_remove_dynamic_region(QFPROM_GPU_IDDQ_BASE,
						     QFPROM_GPU_IDDQ_SIZE);
	}

	iddq_cx = gfx << mult;
	iddq_mx = mx << mult;
	if (iddq_cx == 0U) {
		iddq_cx = GDPM_DEFAULT_IDDQ_CX;
	}
	if (iddq_mx == 0U) {
		iddq_mx = GDPM_DEFAULT_IDDQ_MX;
	}

	gpu_gdpm_one(GDPM_CX_CTL, GDPM_CX_SEQ, iddq_cx);
	gpu_gdpm_one(GDPM_MX_CTL, GDPM_MX_SEQ, iddq_mx);
}

static void gpu_always_en(void)
{
	uint32_t pf = chipinfo_get_partial_features(CHIPINFO_PART_GPU);
	uint32_t features = SW_FUSE_FEATURES;

	if (((pf & GPU_PF_NO_MALU) != 0U) ||
	    (chipinfo_get_chip_family() == CHIPINFO_FAMILY_MAILI)) {
		features = SW_FUSE_FEATURES_NO_MALU;
	}

	mmio_write_32(GPU_CX_MISC_SW_FUSE_VALUE, features);
	/* All slices are off at reset: enable those the part has. */
	mmio_write_32(GPU_CX_MISC_SW_FUSE_SLICE_EN, ~pf & SW_FUSE_SLICES);
	if ((mmio_read_32(GPU_CX_MISC_SW_FUSE_FREQ_LIMIT_CNTL) == 0U) &&
	    (mmio_read_32(GPU_CX_MISC_SW_FUSE_FREQ_LIMIT) <=
	     SW_FUSE_FREQ_LIMIT_RESET)) {
		mmio_write_32(GPU_CX_MISC_SW_FUSE_FREQ_LIMIT_CNTL,
			      SW_FUSE_FREQ_LIMIT_HW);
	}

	mmio_write_32(GMU_CBCAST_INTERFACE_EN, 1U);
	gpu_cbcast_vrm(GMU_CBCAST_GX_VRM_0_ID, "vrm.gfx", CBCAST_VRM_TYPE_LEVEL);
	gpu_cbcast_vrm(GMU_CBCAST_GX_VRM_1_ID, "vrm.gfx", CBCAST_VRM_TYPE_VOLTAGE);
	gpu_cbcast_vrm(GMU_CBCAST_MX_VRM_0_ID, "vrm.mxg", CBCAST_VRM_TYPE_LEVEL);
	gpu_cbcast_vrm(GMU_CBCAST_MX_VRM_1_ID, "vrm.mxg", CBCAST_VRM_TYPE_VOLTAGE);
	gpu_cbcast_vrm(GMU_CBCAST_BX_VRM_0_ID, "vrm.gbx", CBCAST_VRM_TYPE_LEVEL);
	gpu_cbcast_vrm(GMU_CBCAST_BX_VRM_1_ID, "vrm.gbx", CBCAST_VRM_TYPE_VOLTAGE);
	gpu_cbcast_vrm(GMU_CBCAST_CX_VRM_0_ID, "vrm.cx", CBCAST_VRM_TYPE_VOLTAGE);
	mmio_setbits_32(GMU_CBCAST_DATA_EN, CBCAST_DATA_EN_VOLTAGE);

	if (!gpu_gdpm_done) {
		if (chipinfo_get_chip_family() == CHIPINFO_FAMILY_MAILI) {
			gpu_gdpm_init_maili();
		} else {
			gpu_gdpm_init();
		}
		gpu_gdpm_done = true;
	}
}

static void gpu_tsense_en(bool slow)
{
	for (unsigned int i = 0U; i < ARRAY_SIZE(gpu_tsense_ids); i++) {
		mmio_write_32(GMU_CBCAST_TSENSE_ID(i), gpu_tsense_ids[i]);
	}
	mmio_setbits_32(GMU_CBCAST_DATA_EN, CBCAST_DATA_EN_TSENSE);

	mmio_clrbits_32(TSENS5_CTRL, TSENS_CTRL_EN);
	mmio_setbits_32(TSENS5_CTRL, TSENS_CTRL_SW_RST);
	if (slow) {
		mmio_clrsetbits_32(TSENS5_MEASURE_PERIOD,
				   TSENS_MAIN_MEASURE_PERIOD,
				   TSENS_MEASURE_PERIOD_SLOW);
		mmio_write_32(TSENS5_TS_CONTROL, TSENS_TS_CONTROL_SLOW);
	} else {
		mmio_write_32(TSENS5_TS_CONTROL, 0U);
		mmio_clrbits_32(TSENS5_MEASURE_PERIOD,
				TSENS_MAIN_MEASURE_PERIOD);
	}
	mmio_clrbits_32(TSENS5_CTRL, TSENS_CTRL_SW_RST);
	mmio_setbits_32(TSENS5_CTRL, TSENS_CTRL_EN);
}

int plat_qti_gpu_init_regs(uint32_t mask)
{
	spin_lock(&gpu_lock);
	if ((mask & GPU_ALWAYS_EN) != 0U) {
		gpu_always_en();
	}
	if ((mask & GPU_TSENSE_EN) != 0U) {
		gpu_tsense_en((mask & GPU_TSENSE_SLOW) != 0U);
	}
	spin_unlock(&gpu_lock);

	if ((mask & (GPU_BCL_EN | GPU_CLX_EN)) != 0U) {
		NOTICE("GPU: BCL and CLX not set up (mask 0x%x)\n", mask);
	}

	return 0;
}

bool plat_qti_gpu_smmu_aperture_supported(void)
{
	return true;
}

static void gpu_smmu_aperture_set(uint32_t cb, uint32_t slot)
{
	if ((cb >= GPU_SMMU_APERTURE_CBS) ||
	    (slot >= ARRAY_SIZE(gpu_smmu_aperture))) {
		return;
	}

	mmio_write_32(gpu_smmu_aperture[slot],
		      (GPU_SMMU_CB_BASE + cb * GPU_SMMU_CB_SIZE) &
		      GPU_REG_OFFSET_MASK);
}

int plat_qti_gpu_smmu_aperture(const uint32_t pairs[4])
{
	spin_lock(&gpu_lock);
	for (unsigned int i = 0U; i < 4U; i++) {
		gpu_smmu_aperture_set(pairs[i] & 0xffU, (pairs[i] >> 8) & 0xffU);
		gpu_smmu_aperture_set((pairs[i] >> 16) & 0xffU, pairs[i] >> 24);
	}
	mmio_write_32(GPU_SMMU_APERTURE_CTL, GPU_SMMU_APERTURE_CTL_EN);
	spin_unlock(&gpu_lock);

	return 0;
}
