#
# Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
#
# SPDX-License-Identifier: BSD-3-Clause
#
# CPUCP (CPU Control Processor) driver
#

$(eval $(call add_define,QTI_CPUCP_ENABLED))

CPUCP_DRV_PATH := drivers/qti/cpucp

PLAT_INCLUDES += \
	-Iinclude/drivers/qti/cpucp			\
	-Iinclude/drivers/qti/cpucp/$(CHIPSET)		\
	-Idrivers/arm/css/scmi

# CPUCP_START selects the start sequence: "none" where BL31 has no CPUCP
# start step, "hoya" for the hoya start with the chipset's cpucp_config.c,
# or the directory of a cpucp_start.c. It defaults to the chipset's own
# cpucp_start.c where there is one, else to "hoya".
ifneq ($(wildcard $(CPUCP_DRV_PATH)/$(CHIPSET)/cpucp_start.c),)
CPUCP_START ?= $(CHIPSET)
else
CPUCP_START ?= hoya
endif

ifeq ($(CPUCP_START),none)
CPUCP_START_SOURCES :=
else ifeq ($(CPUCP_START),hoya)
CPUCP_START_SOURCES := $(CPUCP_DRV_PATH)/$(CHIPSET)/cpucp_config.c	\
		       $(CPUCP_DRV_PATH)/hoya/cpucp_start.c
else
CPUCP_START_SOURCES := $(CPUCP_DRV_PATH)/$(CPUCP_START)/cpucp_start.c
endif

BL31_SOURCES += \
	$(CPUCP_DRV_PATH)/cpucp.c			\
	$(CPUCP_DRV_PATH)/$(CHIPSET)/cpu_config.c	\
	$(CPUCP_START_SOURCES)				\
	drivers/arm/css/scmi/scmi_common.c
