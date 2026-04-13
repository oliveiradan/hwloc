/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright © 2012-2026 Inria.  All rights reserved.
 * See COPYING in top-level directory.
 *
 * Flatten AMD SMI GPU processor handles in socket iteration order (matches
 * amdsmi_get_socket_handles + amdsmi_get_processor_handles traversal).
 */

#ifndef HWLOC_PRIVATE_AMDSMI_GPU_ENUMERATE_H
#define HWLOC_PRIVATE_AMDSMI_GPU_ENUMERATE_H

#include <amd_smi/amdsmi.h>

int hwloc__amdsmi_collect_gpu_handles(amdsmi_processor_handle **out_procs, unsigned *out_nb);

int hwloc__amdsmi_handle_for_index(unsigned idx, amdsmi_processor_handle *out);

#endif /* HWLOC_PRIVATE_AMDSMI_GPU_ENUMERATE_H */
