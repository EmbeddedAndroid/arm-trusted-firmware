Glymur and Mahua
================

Trusted Firmware-A (TF-A) platform port for Glymur: three clusters of six
Qualcomm Oryon cores, with a GIC-700. Mahua is a Glymur with the first two of
those clusters (twelve cores), booted by the same boot firmware, and is built
from the same sources with ``PLAT=mahua``; everything below applies to both.
``PLAT=glymur`` builds TF-A BL2 and BL31 that boot on their own: BL31 uses the
Wildcat family code that does not depend on a BL31QTILIB (core position, reset
and panic handlers, power domain tree, interrupt properties, the Oryon CPU
operations) and the native power and SiP back-ends of the common QTI code.

Boot flow
---------

TF-A BL2 goes into the ``tz`` partitions and the FIP payload into the ``uefi``
partitions::

        PBL (ROM) -> XBL -> TF-A BL2 -> TF-A BL31 -> BL33 -> Linux kernel
                                            |
                                             --> OP-TEE as BL32

- XBL authenticates and loads TF-A BL2 from the ``tz_a/b`` partition into
  system IMEM (0x14693000, inside the 80 KB window XBL accepts there) and the
  FIP payload from ``uefi_a/b`` into DRAM at 0xa7000000.
- BL2 parses the FIP and loads BL31 (0xd7200000) and BL32 (0xd7400000,
  32 MB) into the TZ part of the DDR carve-out the boot firmware keeps from
  the OS, and BL33 at 0xa7800000.

Status
------

- CPUCP runs from the boot firmware and powers the cores. At cold boot BL31
  first completes the handshake CPUCP waits for before it boots the power
  domain processors (PDPs) of the clusters, and waits for the boot cluster's
  PDP to finish booting; if any of that does not happen, CPU_ON fails for
  every core. BL31 starts a secondary core with an SCMI POWER_STATE_SET for
  its domain, (cluster << 8) | core, on the secure CPUCP channel, and the core
  waits in BL31 until its cluster's PDP reports the core set up; a CPU_ON that
  starts the next core of the same cluster waits for that too, and fails if it
  does not happen (CPU_ON calls that start a core are serialised; concurrent
  ones have not been tested). The clusters other than the boot one are powered
  down when BL31 starts: the first core of each programs its cluster's
  NCC_RVBAR with the warm boot entry point. CPU_ON of a core that is fused off
  on the part (SMEM platform information) returns INVALID_PARAMETERS.
- CPU_OFF has the cluster's NCC power the core down (C4: ok2EnterC4 and
  ok2EnterC3 set for the core in NCC_PWR_CFG1) once it is in its last WFI,
  with only the wake-up SGI left enabled in its redistributor. CPU_ON of
  that core sends the SGI, which powers it up again, and BL31 then takes it
  through its warm boot.
- BL31 clears the NCC core and cluster low-power enables XBL leaves set, so
  cores only power down at CPU_OFF and clusters do not enter their low-power
  modes.
- The idle states of the Glymur device tree (CPU C4, cluster CL5 and the
  system state, all retention) are entered with a WFI; no deeper hardware
  state is programmed. Their State ID fields are translated to local power
  states ordered system, RSC, cluster, core, so that PSCI's OS-initiated
  coordination accepts the cluster and system states once every core of
  the domain is idle.
- BL31 sets the edge-triggered SPIs in the APSS interrupt type unit, which
  resets to level for all.
- BL31 maps GPII 0 to 5 of QUPv3 0, 1 and 2 (the channels of the OS GPI DMA
  controllers) in each QUP's VMIDMT to the OS VMIDs; the boot firmware maps
  only the other subsystems' GPIIs, and an unmatched GPII emits a stream id
  the OS SMMU does not know.
- SYSTEM_RESET and SYSTEM_OFF go through PS_HOLD and the PMK8850 PON over
  the PMIC arbiter v8.
- BL31 services the secure APSS watchdog, which XBL leaves running.
- XBL puts secure watchdog, thermal and PMIC RESIN resets on the debug path,
  where the AOSS halts the SoC for the system debug image, which ends in RAM
  dump mode. BL31 makes them plain resets; build with ``QTI_RAMDUMP=1`` to
  keep the RAM dumps.
- The apps PDC, the SMMUs, LPASS and the GPU are not set up by BL31.
- TF-A programs no XPU: whether the boot chain protects the carve-outs that
  hold BL31 and BL32 is not verified. The QTI SiP MEM_ASSIGN call is
  accepted without effect, as on the other platforms without an access
  control back-end.

How to build
------------

With ``SPD=spmd SPMD_SPM_AT_SEL2=0``, BL31 runs the SPMD with OP-TEE as the
S-EL1 SPMC; the SPMC core manifest (``TOS_FW_CONFIG``) is loaded at
``BL31_LIMIT``, in the gap below BL32. This build is compiled (DEBUG=0 and
DEBUG=1) but not yet booted on this tree.

Steps to build TF-A BL2 and the FIP payload::

        $ make CROSS_COMPILE=aarch64-none-elf- PLAT=glymur SPD=opteed \
            BL32=<path-to-optee-bin> BL33=<path-to-os-bootloader-bin> fip all

        $ ./tools/qti/generate_fip_elf.sh build/glymur/release/fip.bin \
            0xa7000000

For Mahua, use ``PLAT=mahua`` and ``build/mahua/release/fip.bin``.

The bl2.elf generated here has to be signed for the ``tz`` partition with QTI
signing involved. The fip.elf is signed with
`qtestsign <https://github.com/msm8916-mainline/qtestsign>`__, which only
adds the OEM test signature accepted by devices with secure boot disabled.

--------------

*Copyright (c) 2026, Qualcomm Technologies, Inc. and/or its subsidiaries.*
