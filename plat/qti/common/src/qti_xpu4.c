/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdint.h>

#include <arch_helpers.h>
#include <lib/mmio.h>

#include <qti_xpu4.h>

/*
 * Enable resource group rg of the XPU4 at base over [start, end) for reads
 * and writes from the access domains in qads.
 */
void qti_xpu4_rg_open(uintptr_t base, unsigned int rg, uint64_t start,
		      uint64_t end, uint32_t qads)
{
	mmio_write_32(base + XPU4_RGCSAR0(rg), (uint32_t)start);
	mmio_write_32(base + XPU4_RGCSAR1(rg), (uint32_t)(start >> 32));
	mmio_write_32(base + XPU4_RGCEAR0(rg), (uint32_t)end);
	mmio_write_32(base + XPU4_RGCEAR1(rg), (uint32_t)(end >> 32));
	mmio_write_32(base + XPU4_RGRDR(rg), qads);
	mmio_write_32(base + XPU4_RGWRR(rg), qads);
	mmio_setbits_32(base + XPU4_RGCR1(rg), XPU4_RGCR1_RGE);
	dsbsy();
}
