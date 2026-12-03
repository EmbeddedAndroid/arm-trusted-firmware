Kaanapali (SM8850) MTP
======================

Trusted Firmware-A (TF-A) platform port for the SM8850 (Kaanapali) MTP: two
clusters of Qualcomm Oryon cores (six cores and two), with a GIC-700.
``PLAT=kaanapali_mtp`` builds TF-A BL2 and BL31 that boot on their own:
BL31 uses the Wildcat family code that does not depend on a BL31QTILIB
(core position, reset and panic handlers, power domain tree, interrupt
properties, the Oryon CPU operations), the core power code it shares with
Glymur, and the native power and SiP back-ends of the common QTI code.

Boot flow
---------

TF-A BL2 goes into the ``tz`` partitions and the FIP payload into the ``uefi``
partitions::

        PBL (ROM) -> XBL -> TF-A BL2 -> TF-A BL31 -> BL33 -> Linux kernel
                                            |
                                             --> OP-TEE as BL32

- XBL authenticates and loads TF-A BL2 from the ``tz_a/b`` partition into
  system IMEM (0x1468e000, inside the 60 KB window XBL accepts there) and the
  FIP payload from ``uefi_a/b`` into DRAM at 0xc6800000.
- BL2 parses the FIP and loads BL31 (0xd8200000) and BL32 (0xd8800000,
  32 MB) into the TZ part of the DDR carve-out the boot firmware keeps from
  the OS (0xd8000000 + 0x7da0000), which the OS device tree must reserve,
  and BL33 at 0xc7000000.
- The console is the debug UART at 0xa9c000.

Status
------

- CPUCP runs from the boot firmware and powers the cores. BL31 starts a
  secondary core with an SCMI POWER_STATE_SET for its domain,
  (cluster << 8) | core, on the secure CPUCP channel in CPUCP IMEM
  (0x1d83c400). Cluster 1 is powered down when BL31 starts: its first core
  programs the cluster's NCC_RVBAR with the warm boot entry point. CPU_ON of
  a core that is fused off on the part (SMEM platform information) returns
  INVALID_PARAMETERS.
- CPU_OFF has the cluster's NCC power the core down (C4) once it is in its
  last WFI, with only the wake-up SGI left enabled in its redistributor.
  CPU_ON of that core sends the SGI, which powers it up again.
- The idle states of the device tree (CPU C4, cluster CL5 and the system
  state, all retention) are entered with a WFI; no deeper hardware state is
  programmed.
- BL31 sets the edge-triggered SPIs in the APSS interrupt type unit, which
  resets to level for all.
- SYSTEM_RESET and SYSTEM_OFF go through PS_HOLD and the PMK8850 PON over
  the PMIC arbiter v8.
- BL31 services the secure APSS watchdog, which XBL leaves running.
- The cores report FEAT_MTE2, but the boot firmware sets up no allocation tag
  storage; BL31 leaves FEAT_MTE2 disabled and the OS must boot with
  ``arm64.nomte``.
- BL31 opens the LLCC LPI region to the LPASS Q6 at the LPASS LPI AON MPU,
  and the SMEM partitions the ADSP shares with other hosts to the apps
  non-secure access domain at the LLCC MPU, at cold boot. The rest of the
  LPASS state is left as XBL sets it.
- The apps PDC, the SMMUs and the GPU are not set up by BL31.
- TF-A programs no XPU: whether the boot chain protects the carve-outs that
  hold BL31 and BL32 is not verified.

How to build
------------

Steps to build TF-A BL2 and the FIP payload::

        $ make CROSS_COMPILE=aarch64-none-elf- PLAT=kaanapali_mtp SPD=opteed \
            BL32=<path-to-optee-bin> BL33=<path-to-os-bootloader-bin> fip all

        $ ./tools/qti/generate_fip_elf.sh \
            build/kaanapali_mtp/release/fip.bin 0xc6800000

The bl2.elf generated here has to be signed for the ``tz`` partition with QTI
signing involved. The fip.elf is signed with
`qtestsign <https://github.com/msm8916-mainline/qtestsign>`__, which only
adds the OEM test signature accepted by devices with secure boot disabled.

--------------

*Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.*
