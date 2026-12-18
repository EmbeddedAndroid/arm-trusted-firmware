Qualcomm Platforms
==================

.. toctree::
   :maxdepth: 1
   :caption: Contents

   chrome
   hawi
   lemans_evk
   monza
   msm8916
   rb3gen2
   uno_q

Build options
-------------

The platforms that use the common QTI BL31 setup accept:

 * ``QTI_RUNTIME_UART``: By default (``0``) the UART is only used for the boot
   process and critical crashes. If set to ``1`` it is also used for runtime
   messages. Only set it when the normal world leaves the UART to BL31: the
   console waits for the UART to finish the transfer in progress, which never
   happens if the normal world was interrupted in the middle of one.

--------------

*Copyright (c) 2025, Qualcomm Technologies, Inc. and/or its subsidiaries.*
