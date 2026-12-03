/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stddef.h>
#include <stdint.h>

#include <drivers/qti/smmu/smmu.h>
#include <lib/utils_def.h>

/*
 * GPU SMMU aperture slot 0 (GC) points at context bank 0, as an offset in the
 * GPU register space, and the aperture control enables the slots. The CP
 * switches context bank 0 to a process's page tables through slot 0, which
 * the OS cannot program.
 */
#define GPU_SMMU_APERTURE_GC		0x03d60000U
#define GPU_SMMU_APERTURE_CTRL		0x03d60008U
#define GPU_SMMU_CB0_OFFSET		0x000c0000U
#define GPU_SMMU_APERTURE_CTRL_EN	0x00000002U

struct smmu_cfg_s qti_smmu_cfg[] = {};

const size_t qti_smmu_cfg_count = ARRAY_SIZE(qti_smmu_cfg);

const struct smmu_cfg_s qti_smmu_gpu_cfg[] = {
	{GPU_SMMU_APERTURE_GC, GPU_SMMU_CB0_OFFSET},
	{GPU_SMMU_APERTURE_CTRL, GPU_SMMU_APERTURE_CTRL_EN},
};

const size_t qti_smmu_gpu_cfg_count = ARRAY_SIZE(qti_smmu_gpu_cfg);
