/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch.h>
#include <arch_helpers.h>
#include <drivers/qti/sec_core/sec_core.h>
#include <lib/mmio.h>

#include <platform_def.h>

/*
 * The Oryon clusters take the reset address of their cores from NCC_RVBAR
 * in each cluster's NCC_ARCH block (PLAT_NCC_ARCH_BASE, one block every
 * PLAT_NCC_CLUSTER_STRIDE), not from the Kryo RVBARADDR registers.
 */
#define NCC_RVBAR			0x328U

static void ncc_set_rvbar(unsigned int cluster, uintptr_t entrypoint)
{
	mmio_write_64(PLAT_NCC_ARCH_BASE + (cluster * PLAT_NCC_CLUSTER_STRIDE) +
		      NCC_RVBAR, entrypoint);
}

#ifdef PLAT_NCC_RVBAR_OWN_CLUSTER
/*
 * The NCC of a cluster that is powered down does not take the write: the
 * access resets the SoC. The cold boot programs the boot cluster, and every
 * other cluster is programmed by its own cores on their warm boot
 * (qti_cpu_power_on_finish()).
 */
static uintptr_t warm_entrypoint;

void qti_sec_core_remap_own_cluster(void)
{
	ncc_set_rvbar((unsigned int)MPIDR_AFFLVL2_VAL(read_mpidr_el1()),
		      warm_entrypoint);
	dsbsy();
}

void qti_sec_core_remap(uintptr_t entrypoint)
{
	warm_entrypoint = entrypoint;
	qti_sec_core_remap_own_cluster();
}
#else
void qti_sec_core_remap(uintptr_t entrypoint)
{
	unsigned int cluster;

	for (cluster = 0U; cluster < PLAT_CLUSTER_COUNT; cluster++) {
		ncc_set_rvbar(cluster, entrypoint);
	}
	dsbsy();
}
#endif

void qti_sec_core_init(void)
{
}
