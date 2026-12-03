/*
 * Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <hoya_qup.h>
#include <lanai_setup.h>
#include <qti_plat.h>

void plat_qti_cold_boot_setup(void)
{
	lanai_lpass_init();
	hoya_qup_init();
}
