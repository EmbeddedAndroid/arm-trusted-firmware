/*
 * Copyright (c) 2018, ARM Limited and Contributors. All rights reserved.
 * Copyright (c) 2018-2020, The Linux Foundation. All rights reserved.
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef QTI_PLAT_H
#define QTI_PLAT_H

#include <stdbool.h>
#include <stdint.h>

#include <common/bl_common.h>
#include <drivers/arm/gicv3.h>
#include <lib/cassert.h>
#include <lib/el3_runtime/cpu_data.h>
#include <lib/psci/psci.h>
#include <lib/xlat_tables/xlat_tables_v2.h>

int qti_mmap_add_dynamic_region(uintptr_t base_pa, size_t size,
				unsigned int attr);
int qti_mmap_remove_dynamic_region(uintptr_t base_va, size_t size);
void qti_setup_page_tables(uintptr_t total_base, size_t total_size,
			   uintptr_t code_start, uintptr_t code_limit,
			   uintptr_t rodata_start, uintptr_t rodata_limit,
			   uintptr_t coherent_ram_start,
			   uintptr_t coherent_ram_limit);
int qti_io_setup(void);

/*
 * GPU registers set up for the OS GPU driver (SiP GPU_INIT_REGS): @mask is
 * the set of features requested. Returns 0 on success.
 */
bool plat_qti_gpu_init_regs_supported(void);
int plat_qti_gpu_init_regs(uint32_t mask);

/*
 * GPU SMMU aperture (SiP CP_SMMU_APERTURE): each of the four @pairs holds
 * two (context bank, aperture slot) byte pairs; 0xff entries are unused.
 * Returns 0 on success.
 */
bool plat_qti_gpu_smmu_aperture_supported(void);
int plat_qti_gpu_smmu_aperture(const uint32_t pairs[4]);
struct image_info *qti_get_image_info(unsigned int image_id);

void plat_qti_gic_driver_init(void);
void plat_qti_gic_init(void);
void plat_qti_gic_cpuif_enable(void);
void plat_qti_gic_cpuif_disable(void);
void plat_qti_gic_pcpu_init(void);
const interrupt_prop_t *plat_qti_get_interrupt_props(unsigned int *num_props);

void plat_cpuss_config(void);
void configure_irq_type(uintptr_t clr_edge_base, uintptr_t set_level_base,
			const uint32_t *cfg_arr, unsigned int num_words);
void configure_irq_array(uintptr_t base, const uint32_t *cfg_arr,
			 unsigned int num_words);

unsigned int plat_qti_core_pos_by_mpidr(u_register_t mpidr);
unsigned int plat_qti_my_cluster_pos(void);

void gic_set_spi_routing(unsigned int id, unsigned int irm, u_register_t mpidr);

void qti_pmic_prepare_reset(void);
void qti_pmic_prepare_shutdown(void);

int plat_qti_pwr_domain_on(u_register_t mpidr, int core_pos);
void plat_qti_pwr_domain_on_finish(int core_pos, const uint8_t *states);
void plat_qti_pwr_domain_off(const uint8_t *states);
#ifndef PLAT_QTI_CPU_PARK
#define PLAT_QTI_CPU_PARK	0
#endif
#if PLAT_QTI_CPU_PARK
void __dead2 plat_qti_cpu_park(const psci_power_state_t *target_state);
#endif
/*
 * Run around the WFI of every retention state, at any power level, outside
 * the window in which non-secure interrupts are routed to EL3, with the core
 * level state. Empty where the WFI standby is the only core retention state.
 */
void plat_qti_cpu_retention_enter(plat_local_state_t cpu_state);
void plat_qti_cpu_retention_exit(plat_local_state_t cpu_state);
void plat_qti_pwr_domain_suspend(const uint8_t *states);
void plat_qti_pwr_domain_suspend_finish(const uint8_t *states);
int  plat_qti_pwr_psci_init(uintptr_t warmboot_entry);

void plat_qti_bl31_setup_post(void);
/* Secure LPASS setup the ADSP needs, at cold boot after the SMEM driver */
void plat_qti_lpass_init(void);
/* Secure QUPv3 setup for the serial engines Linux drives, at cold boot */
void plat_qti_qup_init(void);
void plat_qti_invoke_unhandled_isr(uint32_t id, void *handle);

/*
 * Composite PSCI power-state encoding helpers, shared by the common PSCI layer
 * and the per-platform PM backends that define plat_qti_pm_idle_states(). The
 * users of these macros must include <lib/psci/psci.h> for the PSTATE_* shifts.
 */
#define QTI_LOCAL_PSTATE_WIDTH		4

/* Make composite power state parameter till level 0 */
#define qti_make_pwrstate_lvl0(lvl0_state, type) \
		(((lvl0_state) << PSTATE_ID_SHIFT) | ((type) << PSTATE_TYPE_SHIFT))

/* Make composite power state parameter till level 1 */
#define qti_make_pwrstate_lvl1(lvl1_state, lvl0_state, type) \
		(((lvl1_state) << QTI_LOCAL_PSTATE_WIDTH) | \
		qti_make_pwrstate_lvl0(lvl0_state, type))

/* Make composite power state parameter till level 2 */
#define qti_make_pwrstate_lvl2(lvl2_state, lvl1_state, lvl0_state, type) \
		(((lvl2_state) << (QTI_LOCAL_PSTATE_WIDTH * 2)) | \
		qti_make_pwrstate_lvl1(lvl1_state, lvl0_state, type))

/* Make composite power state parameter till level 3 */
#define qti_make_pwrstate_lvl3(lvl3_state, lvl2_state, lvl1_state, lvl0_state, type) \
		(((lvl3_state) << (QTI_LOCAL_PSTATE_WIDTH * 3)) | \
		qti_make_pwrstate_lvl2(lvl2_state, lvl1_state, lvl0_state, type))

/*
 * Backend-provided, 0-terminated array of the composite idle power states this
 * platform supports (deepest state last, immediately before the terminator).
 * Defined by the platform PM backend: e.g. hoya_pm.c advertises WFI-based CPU
 * standby only, while qtiseclib_pm.c advertises the firmware power-down ladder.
 */
const unsigned int *plat_qti_pm_idle_states(void);

/*
 * The field of one power level in the State ID of an idle power state, and
 * the local power state of each field value that is not a PSCI local state
 * itself: device tree State IDs that name hardware modes.
 */
typedef struct qti_pstate_map {
	uint8_t id;
	plat_local_state_t state;
} qti_pstate_map_t;

typedef struct qti_pstate_field {
	uint8_t shift;
	uint8_t width;
	const qti_pstate_map_t *map;
	size_t num_map;
} qti_pstate_field_t;

/*
 * Backend-provided State ID layout of the idle power states, one field per
 * power level from 0 to PLAT_MAX_PWR_LVL, or NULL when each level is a local
 * power state of QTI_LOCAL_PSTATE_WIDTH bits from bit 0 up. The last level of
 * an OS-initiated request is always in bits [27:24].
 */
const qti_pstate_field_t *plat_qti_pstate_fields(void);

typedef struct chip_id_info {
	uint16_t jtag_id;
	uint16_t chipinfo_id;
} chip_id_info_t;

#endif /* QTI_PLAT_H */
