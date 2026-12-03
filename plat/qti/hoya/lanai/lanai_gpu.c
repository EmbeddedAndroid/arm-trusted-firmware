/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdint.h>

#include <common/debug.h>
#include <drivers/qti/cmd_db/cmd_db.h>
#include <lib/mmio.h>
#include <lib/utils_def.h>
#include <lib/xlat_tables/xlat_tables_v2.h>

#include <lanai_gpu.h>
#include <platform_def.h>
#include <qti_plat.h>

/* Adreno 750 CX registers (GFX 0x03d00000) */
#define GPU_CX_MISC_SW_FUSE_VALUE	0x03d9f000U
#define GMU_CBCAST_INTERFACE_EN		0x03d81000U
#define GMU_CBCAST_TSENSE_ID(n)		(0x03d81020U + 4U * (n))
#define GMU_CBCAST_GX_ID		0x03d81040U
#define GMU_CBCAST_MX_ID		0x03d81044U
#define GMU_CBCAST_CX_ID		0x03d81048U
#define GDPM_CX_LKG_CONFIG		0x03d87038U
#define GDPM_CX_LEAKAGE_COEFF(n)	(0x03d88120U + 4U * (n))
#define GDPM_CX_BASE_LEAKAGE		0x03d88130U
#define GDPM_CX_LEAKAGE_SHIFT_VALUES1	0x03d88134U
#define GDPM_CX_LEAKAGE_SHIFT_VALUES2	0x03d88138U

/* LPAC, ray tracing and fast blend */
#define SW_FUSE_FEATURES		0x7U

/* GPU leakage fuses (QFPROM_CORR) */
#define QFPROM_CORR_BASE		0x221c2000U
#define QFPROM_PTE_ROW0_MSB		(QFPROM_CORR_BASE + 0x9cU)
#define QFPROM_PTE_ROW2_MSB		(QFPROM_CORR_BASE + 0xacU)
#define IDDQ_MULTIPLIER(v)		((v) & 0x3U)
#define IDDQ_GFX_ACTIVE(v)		(((v) >> 1) & 0x3ffU)

static const uint32_t gdpm_leakage_coeff[] = {
	0x09222346U, 0x34f40000U, 0x00010003U, 0x01e30000U,
};

/* CBCAST id of an RPMh VRM: <id> and the VRM address (bits 15:8) */
static uint32_t vrm_id(const char *res, uint32_t id)
{
	return (id << 8) | ((cmd_db_query_addr(res) >> 8) & 0xffU);
}

/*
 * The Adreno 750 GPU CX registers only the secure world may write, set up
 * once at cold boot: they keep their values over GPU CX collapse with CX
 * retention on, so there is no runtime call for them. LPAC, ray tracing
 * and fast blend in the software feature fuses, the GFX, CX and MXC
 * voltage and the eight GPU temperature sensor notifications over CBCAST,
 * and the GDPM leakage model with the GPU leakage fuses.
 */
void lanai_gpu_cx_setup(void)
{
	uint32_t iddq, mul;
	unsigned int i;

	mmio_write_32(GPU_CX_MISC_SW_FUSE_VALUE, SW_FUSE_FEATURES);
	mmio_write_32(GMU_CBCAST_INTERFACE_EN, 1U);

	mmio_write_32(GMU_CBCAST_GX_ID, vrm_id("vrm.gfx", 2U));
	mmio_write_32(GMU_CBCAST_CX_ID, vrm_id("vrm.cx", 2U));
	mmio_write_32(GMU_CBCAST_MX_ID, vrm_id("vrm.mxc", 2U));
	for (i = 0U; i < 8U; i++) {
		mmio_write_32(GMU_CBCAST_TSENSE_ID(i), 0x521U + i);
	}

	for (i = 0U; i < ARRAY_SIZE(gdpm_leakage_coeff); i++) {
		mmio_write_32(GDPM_CX_LEAKAGE_COEFF(i), gdpm_leakage_coeff[i]);
	}
	mmio_write_32(GDPM_CX_LKG_CONFIG, 0x00203191U);
	mmio_write_32(GDPM_CX_LEAKAGE_SHIFT_VALUES1, 0x00442108U);
	mmio_write_32(GDPM_CX_LEAKAGE_SHIFT_VALUES2, 0x00042108U);

	if (qti_mmap_add_dynamic_region(QFPROM_CORR_BASE, 0x1000U,
					MT_DEVICE | MT_RO | MT_SECURE) != 0) {
		ERROR("GPU: cannot map QFPROM, no base leakage\n");
		return;
	}
	iddq = IDDQ_GFX_ACTIVE(mmio_read_32(QFPROM_PTE_ROW2_MSB));
	mul = IDDQ_MULTIPLIER(mmio_read_32(QFPROM_PTE_ROW0_MSB));
	mmio_write_32(GDPM_CX_BASE_LEAKAGE, iddq << mul);
	(void)mmap_remove_dynamic_region(QFPROM_CORR_BASE, 0x1000U);
}
