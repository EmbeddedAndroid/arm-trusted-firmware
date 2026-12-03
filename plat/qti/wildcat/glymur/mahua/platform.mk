#
# Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.
#
# SPDX-License-Identifier: BSD-3-Clause
#

# Makefile for Mahua: a Glymur with two of its three Oryon clusters, booted
# by the same boot firmware, built from the Glymur sources.

GLYMUR_CLUSTER_COUNT			:=	2

include plat/qti/wildcat/glymur/glymur.mk
