/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdbool.h>
#include <stdint.h>

#include <arch_helpers.h>
#include <common/debug.h>
#include <drivers/delay_timer.h>
#include <lib/mmio.h>
#include <lib/utils_def.h>

#include <qti_llcc_mpu.h>
#include <qti_plat.h>
#include <qti_xpu4.h>

/* GCC */
#define GCC_LPASS_CFG_NOC_SWAY_CBCR		0x00147000U
#define GCC_LPASS_AGGRE_NOC_BOOT_CBCR		0x00147030U
#define GCC_LPASS_Q6SS_BOOT_GPLL0_MUXR		0x00147110U
#define GCC_CONFIG_NOC_LPASS_BOOT_CBCR		0x00174074U

/* TCSR */
#define TCSR_LPASS_BOOT_IMEM_DISABLE		0x03a76000U

/* LPASS */
#define LPASS_AUDIO_CC_SLIMBUS_CORE_CBCR	0x073d1008U
#define LPASS_AUDIO_CC_SLIMBUS_CBCR		0x073d238cU
#define LPASS_AON_CC_PDC_H_CBCR			0x0751100cU
#define LPASS_AON_CC_AUDIO_HM_GDSCR		0x07511090U
#define LPASS_AON_CC_PDC_HM_RETENTION_VOTE	0x0751f100U
#define LPASS_AON_CC_PDC_HM_GDSCR		0x07520090U
#define LPASS_AON_CC_LPI_NOC_HS_CBCR		0x07521038U
#define LPASS_LPI_NOC_HS_CLK_ENABLE_LOW		0x07c34050U

/* LPASS LPI AON master port MPU (XPU4), on the LPASS path to DDR */
#define LPASS_LPIAON_MPU_BASE			0x08f22000U
#define XPU4_QAD_2				BIT_32(2)

/* LLCC LPI region in DDR, end exclusive */
#define LLCC_LPI_BASE				0xff800000ULL
#define LLCC_LPI_END				0x100000000ULL
#define LPIAON_MPU_LLCC_LPI_RG			1U

#define CBCR_CLK_ENABLE				BIT_32(0)
#define CBCR_CLK_OFF				BIT_32(31)
#define GDSCR_SW_COLLAPSE			BIT_32(0)
#define GDSCR_PWR_ON				BIT_32(31)
#define RETENTION_VOTE_HW_CONTROL_OVERRIDE	BIT_32(1)
#define MUXR_MUX_SEL				BIT_32(0)
#define LPI_NOC_HS_NANO_RCG_EN			BIT_32(0)

#define POLL_RETRIES				500U

static bool poll(uintptr_t reg, uint32_t mask, uint32_t val)
{
	uint32_t n;

	for (n = 0U; n < POLL_RETRIES; n++) {
		if ((mmio_read_32(reg) & mask) == val) {
			return true;
		}
		udelay(1U);
	}

	return false;
}

/* Turn a branch clock on; returns whether it was enabled before. */
static bool branch_on(uintptr_t cbcr)
{
	bool was_on = (mmio_read_32(cbcr) & CBCR_CLK_ENABLE) != 0U;

	mmio_setbits_32(cbcr, CBCR_CLK_ENABLE);
	if (!poll(cbcr, CBCR_CLK_OFF, 0U)) {
		WARN("LPASS: clock 0x%lx did not turn on\n", cbcr);
	}

	return was_on;
}

/* Power a GDSC up; returns whether it was collapsed before. */
static bool gdsc_up(uintptr_t gdscr)
{
	if ((mmio_read_32(gdscr) & GDSCR_PWR_ON) != 0U) {
		return false;
	}

	mmio_clrbits_32(gdscr, GDSCR_SW_COLLAPSE);
	if (!poll(gdscr, GDSCR_PWR_ON, GDSCR_PWR_ON)) {
		WARN("LPASS: GDSC 0x%lx did not power up\n", gdscr);
	}

	return true;
}

static void gdsc_collapse(uintptr_t gdscr)
{
	mmio_setbits_32(gdscr, GDSCR_SW_COLLAPSE);
	if (!poll(gdscr, GDSCR_PWR_ON, 0U)) {
		WARN("LPASS: GDSC 0x%lx did not collapse\n", gdscr);
	}
}

/*
 * Open the LLCC LPI region at the LPI AON MPU to apps, non-secure and QAD 2,
 * the domains SM8750 and SM8850 grant there. The MPU denies client accesses
 * outside its enabled resource groups, and nothing else on this boot chain
 * programs this one.
 */
static void lpass_lpiaon_mpu_init(void)
{
	const uintptr_t b = LPASS_LPIAON_MPU_BASE;
	const unsigned int rg = LPIAON_MPU_LLCC_LPI_RG;
	const uint32_t qads = XPU4_QAD_APPS | XPU4_QAD_NS | XPU4_QAD_2;

	if ((mmio_read_32(b + XPU4_RGCR1(rg)) & XPU4_RGCR1_RGE) != 0U) {
		WARN("LPASS: LPI AON MPU RG %u was set up: 0x%x%08x-0x%x%08x\n",
		     rg, mmio_read_32(b + XPU4_RGCSAR1(rg)),
		     mmio_read_32(b + XPU4_RGCSAR0(rg)),
		     mmio_read_32(b + XPU4_RGCEAR1(rg)),
		     mmio_read_32(b + XPU4_RGCEAR0(rg)));
		mmio_clrbits_32(b + XPU4_RGCR1(rg), XPU4_RGCR1_RGE);
		dsbsy();
	}

	mmio_write_32(b + XPU4_RGCSAR0(rg), (uint32_t)LLCC_LPI_BASE);
	mmio_write_32(b + XPU4_RGCEAR0(rg), (uint32_t)LLCC_LPI_END);
	mmio_write_32(b + XPU4_RGCSAR1(rg), (uint32_t)(LLCC_LPI_BASE >> 32));
	mmio_write_32(b + XPU4_RGCEAR1(rg), (uint32_t)(LLCC_LPI_END >> 32));
	mmio_write_32(b + XPU4_RGRDR(rg), qads);
	mmio_write_32(b + XPU4_RGWRR(rg), qads);
	mmio_setbits_32(b + XPU4_RGCR1(rg), XPU4_RGCR1_RGE);
	dsbsy();
}

/*
 * Secure LPASS setup for the ADSP, once at cold boot: with the LPASS audio
 * and PDC hardware modules powered, open the LLCC LPI region and the DSPs'
 * SMEM partitions at their MPUs, hand the PDC_HM GDSC back to its own
 * HW_CONTROL bit and release the LPASS boot IMEM. The boot path clocks stay
 * off and its mux on XO once the boot IMEM is gone, and the other bring-up
 * clocks and power domains go back to their XBL state, except
 * LPASS_CFG_NOC_SWAY, which stays on as on SM8850.
 */
void plat_qti_lpass_init(void)
{
	/* In enable order, as on SM8850 */
	static const uintptr_t branches[] = {
		LPASS_AUDIO_CC_SLIMBUS_CBCR,
		LPASS_AUDIO_CC_SLIMBUS_CORE_CBCR,
		LPASS_AON_CC_PDC_H_CBCR,
		LPASS_AON_CC_LPI_NOC_HS_CBCR,
	};
	bool was_on[ARRAY_SIZE(branches)];
	bool audio_up, pdc_up;
	unsigned int i;

	(void)branch_on(GCC_LPASS_CFG_NOC_SWAY_CBCR);
	audio_up = gdsc_up(LPASS_AON_CC_AUDIO_HM_GDSCR);
	pdc_up = gdsc_up(LPASS_AON_CC_PDC_HM_GDSCR);
	for (i = 0U; i < ARRAY_SIZE(branches); i++) {
		/* Left alone while the NoC nanoRCG gates the LPI NoC clock */
		if ((branches[i] == LPASS_AON_CC_LPI_NOC_HS_CBCR) &&
		    ((mmio_read_32(LPASS_LPI_NOC_HS_CLK_ENABLE_LOW) &
		      LPI_NOC_HS_NANO_RCG_EN) != 0U)) {
			was_on[i] = true;
			continue;
		}
		was_on[i] = branch_on(branches[i]);
	}

	lpass_lpiaon_mpu_init();
	/* The CDSP partitions as well: this is BL31's only DSP setup point */
	qti_llcc_mpu_open_dsp_smem();

	mmio_clrbits_32(LPASS_AON_CC_PDC_HM_RETENTION_VOTE,
			RETENTION_VOTE_HW_CONTROL_OVERRIDE);

	/*
	 * Write back any boot IMEM lines the boot stages left in this core's
	 * caches before the IMEM goes away.
	 */
	dcsw_op_all(DCCISW);
	mmio_write_32(TCSR_LPASS_BOOT_IMEM_DISABLE, 1U);
	dsbsy();

	mmio_clrbits_32(GCC_LPASS_AGGRE_NOC_BOOT_CBCR, CBCR_CLK_ENABLE);
	mmio_clrbits_32(GCC_LPASS_Q6SS_BOOT_GPLL0_MUXR, MUXR_MUX_SEL);
	mmio_clrbits_32(GCC_CONFIG_NOC_LPASS_BOOT_CBCR, CBCR_CLK_ENABLE);

	for (i = ARRAY_SIZE(branches); i > 0U; i--) {
		if (!was_on[i - 1U]) {
			mmio_clrbits_32(branches[i - 1U], CBCR_CLK_ENABLE);
		}
	}
	if (pdc_up) {
		gdsc_collapse(LPASS_AON_CC_PDC_HM_GDSCR);
	}
	if (audio_up) {
		gdsc_collapse(LPASS_AON_CC_AUDIO_HM_GDSCR);
	}
}
