/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdbool.h>
#include <stdint.h>

#include <common/debug.h>
#include <lib/mmio.h>
#include <lib/utils_def.h>
#include <lib/xlat_tables/xlat_tables_v2.h>

#include <glymur_plat.h>
#include <platform_def.h>
#include <qti_plat.h>

/* Resets the AOSS halts the SoC on for the debug image instead. */
#define AOSS_CC_RESET_DEBUG_ENABLE	0x0c2f0000U
#define SECURE_WDOG_RESET_DEBUG_EN	BIT_32(6)
#define MSM_TSENSE_RESET_DEBUG_EN	BIT_32(5)
#define PMIC_RESIN_RESET_DEBUG_EN	BIT_32(4)

/*
 * APSS INTU SPI types: one bit per SPI from SPI 0. The INTU resets with every
 * SPI typed level (bit set), and the GIC sees an edge interrupt as a level
 * one until its bit is cleared. The table lists the edge-triggered SPIs.
 */
static const uint32_t intu_edge_spis[] = {
	0x029f8000, 0x00000000, 0xc2006320, 0x04000000,
	0x00000000, 0x00000000, 0x1c000a80, 0x04140000,
	0x203cc198, 0x00fc0000, 0x04000000, 0xf8000000,
	0x200007ff, 0xfc308010, 0x60001fc8, 0x00000000,
	0x00000000, 0x00000000, 0x0e000000, 0x00000000,
	0x0000700e, 0x08000001, 0x00000000, 0x00000006,
	0x00000000, 0x00000000, 0x1f800000, 0x00000000,
	0x00000000, 0xd4000000, 0x00000037,
};

static void intu_init(void)
{
	unsigned int i;

	for (i = 0U; i < ARRAY_SIZE(intu_edge_spis); i++) {
		mmio_clrbits_32(QTI_APSS_INTU_SPI_CONFIG(i), intu_edge_spis[i]);
	}
}

/*
 * QUPv3 VMIDMT: maps the internal stream ids of a QUP's masters to the VMID
 * the QUP puts into the SMMU stream id (QUP stream base | VMID). The boot
 * firmware maps the GPIIs of the other subsystems and leaves the ones the OS
 * owns (GPII 0 to 5 of QUP 0, 1 and 2, the channels of the OS GPI DMA
 * controllers) unmatched, so their transfers carry VMID 0, a stream the OS
 * SMMU does not know. Map those GPIIs to the OS VMIDs: the GPII (internal
 * id n) to the HLOS VMID and its GSI (0x20 + n) to the HLOS GSI VMID.
 */
#define QUP_VMIDMT_SIDR0		0x20U
#define QUP_VMIDMT_SMR(n)		(0x800U + 4U * (n))
#define QUP_VMIDMT_S2VR(n)		(0xc00U + 4U * (n))
#define QUP_VMIDMT_SMR_VALID		BIT_32(31)
#define QUP_VMIDMT_SMR_ID_MASK		0x3fU
#define QUP_VMIDMT_S2VR_NS_BYPASS	0x000d0000U
#define QUP_VMID_HLOS			3U
#define QUP_VMID_HLOS_GSI		0x16U
#define QUP_OS_GPII_COUNT		6U

static const uintptr_t qup_vmidmt_base[] = {
	0x00bc6000,	/* QUPv3 0 */
	0x00ac6000,	/* QUPv3 1 */
	0x008c6000,	/* QUPv3 2 */
};

static bool qup_vmidmt_matched(uintptr_t base, uint32_t num, uint32_t id)
{
	uint32_t n, smr;

	for (n = 0U; n < num; n++) {
		smr = mmio_read_32(base + QUP_VMIDMT_SMR(n));
		if (((smr & QUP_VMIDMT_SMR_VALID) != 0U) &&
		    (((smr ^ id) & ~(smr >> 16) & QUP_VMIDMT_SMR_ID_MASK) == 0U)) {
			return true;
		}
	}

	return false;
}

/* An id matched twice takes the bypass VMID again, so map it only once. */
static void qup_vmidmt_map(uintptr_t base, uint32_t *next, uint32_t num,
			   uint32_t id, uint32_t vmid)
{
	if (qup_vmidmt_matched(base, num, id)) {
		return;
	}

	while ((*next < num) &&
	       ((mmio_read_32(base + QUP_VMIDMT_SMR(*next)) &
		 QUP_VMIDMT_SMR_VALID) != 0U)) {
		(*next)++;
	}

	if (*next == num) {
		ERROR("QUP VMIDMT %lx: no free stream match group\n", base);
		panic();
	}

	mmio_write_32(base + QUP_VMIDMT_S2VR(*next),
		      QUP_VMIDMT_S2VR_NS_BYPASS | vmid);
	mmio_write_32(base + QUP_VMIDMT_SMR(*next), QUP_VMIDMT_SMR_VALID | id);
}

static void qup_os_gpii_init(void)
{
	unsigned int i;
	uint32_t n;

	for (i = 0U; i < ARRAY_SIZE(qup_vmidmt_base); i++) {
		uintptr_t base = qup_vmidmt_base[i];
		uint32_t num = mmio_read_32(base + QUP_VMIDMT_SIDR0) & 0xffU;
		uint32_t next = 0U;

		for (n = 0U; n < QUP_OS_GPII_COUNT; n++) {
			qup_vmidmt_map(base, &next, num, n, QUP_VMID_HLOS);
			qup_vmidmt_map(base, &next, num, 0x20U + n,
				       QUP_VMID_HLOS_GSI);
		}
	}
}

void plat_qti_bl31_setup_post(void)
{
	if (qti_mmap_add_dynamic_region(QTI_PDP_SHARED_BASE, QTI_PDP_SHARED_SIZE,
					MT_DEVICE | MT_RO | MT_NS) != 0) {
		ERROR("PDP: cannot map the boot cookies\n");
		panic();
	}

	glymur_cpucp_sysini_sync();
	glymur_ncc_lpm_off();
	intu_init();
	qup_os_gpii_init();

#if !QTI_RAMDUMP
	/*
	 * XBL leaves these resets on the debug path, which ends in RAM dump
	 * mode instead of a reboot.
	 */
	mmio_clrbits_32(AOSS_CC_RESET_DEBUG_ENABLE,
			SECURE_WDOG_RESET_DEBUG_EN | MSM_TSENSE_RESET_DEBUG_EN |
			PMIC_RESIN_RESET_DEBUG_EN);
#endif
}
