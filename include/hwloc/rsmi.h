/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright © 2012-2026 Inria.  All rights reserved.
 * Copyright (c) 2020, Advanced Micro Devices, Inc. All rights reserved.
 * Written by Advanced Micro Devices,
 * See COPYING in top-level directory.
 */

/** \file
 * \brief Macros to help interaction between hwloc and the AMD System Management Interface (AMDSMI).
 *
 * Applications that use both hwloc and AMD SMI may include this file so as to get topology
 * information for AMD GPU devices. The hwloc discovery component is still named \c rsmi for
 * backward compatibility; OS devices use the \c rsmi&lt;index&gt; naming convention.
 *
 * See \c doc/rocm-smi-to-amd-smi-api.md for the ROCm SMI to AMD SMI API correspondence.
 */

#ifndef HWLOC_RSMI_H
#define HWLOC_RSMI_H

#include "hwloc.h"
#include "hwloc/autogen/config.h"
#include "hwloc/helper.h"
#ifdef HWLOC_LINUX_SYS
#include "hwloc/linux.h"
#endif

#include <amd_smi/amdsmi.h>

#ifdef __cplusplus
extern "C" {
#endif


/** \defgroup hwlocality_rsmi Interoperability with AMD SMI (RSMI-named hwloc component)
 *
 * This interface offers ways to retrieve topology information about
 * devices managed by AMD SMI. You must call \c amdsmi_init() before using these
 * helpers (and pair with \c amdsmi_shut_down() when finished), in addition to any
 * use inside hwloc after \c hwloc_topology_load().
 *
 * @{
 */

/** \brief Get the CPU set of logical processors that are physically
 * close to AMD GPU device whose index is \p dv_ind.
 *
 * Store in \p set the CPU-set describing the locality of the AMD GPU device
 * whose index is \p dv_ind. Device indices follow the same ordering as the
 * hwloc \c rsmi&lt;N&gt; OS devices (AMD SMI socket and processor enumeration order).
 *
 * I/O devices detection and the RSMI-named hwloc component are not needed in the
 * topology.
 *
 * The function only returns the locality of the device.
 * If more information about the device is needed, OS objects should
 * be used instead, see hwloc_rsmi_get_device_osdev()
 * and hwloc_rsmi_get_device_osdev_by_index().
 *
 * This function is currently only implemented in a meaningful way for
 * Linux; other systems will simply get the cpuset of the entire topology.
 *
 * \return 0 on success.
 * \return -1 on error, for instance if device information could not be found.
 */
HWLOC_DECLSPEC int hwloc_rsmi_get_device_cpuset(hwloc_topology_t topology, uint32_t dv_ind,
                                               hwloc_cpuset_t set);

/** \brief Get the hwloc OS device object corresponding to the
 * AMD GPU device whose index is \p dv_ind.
 *
 * \return The hwloc OS device object describing the AMD GPU device whose
 * index is \p dv_ind.
 * \return \c NULL if none could be found.
 *
 * The topology \p topology does not necessarily have to match the current
 * machine. For instance the topology may be an XML import of a remote host.
 * I/O devices detection and the RSMI-named component must be enabled in the
 * topology.
 *
 * \note The corresponding PCI device object can be obtained by looking
 * at the OS device parent object (unless PCI devices are filtered out).
 */
HWLOC_DECLSPEC hwloc_obj_t hwloc_rsmi_get_device_osdev_by_index(hwloc_topology_t topology,
                                                                uint32_t dv_ind);

/** \brief Get the hwloc OS device object corresponding to AMD GPU device,
 * whose index is \p dv_ind.
 *
 * \return The hwloc OS device object that describes the given
 * AMD GPU, whose index is \p dv_ind.
 * \return \c NULL if none could be found.
 *
 * Topology \p topology and device \p dv_ind must match the local machine.
 * I/O devices detection and the RSMI-named component must be enabled in the
 * topology. If not, the locality of the object may still be found using
 * hwloc_rsmi_get_device_cpuset().
 *
 * \note The corresponding hwloc PCI device may be found by looking
 * at the result parent pointer (unless PCI devices are filtered out).
 */
HWLOC_DECLSPEC hwloc_obj_t hwloc_rsmi_get_device_osdev(hwloc_topology_t topology, uint32_t dv_ind);

/** @} */


#ifdef __cplusplus
} /* extern "C" */
#endif


#endif /* HWLOC_RSMI_H */
