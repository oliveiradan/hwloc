/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright © 2012-2026 Inria.  All rights reserved.
 * Copyright (c) 2020, Advanced Micro Devices, Inc. All rights reserved.
 * Written by Advanced Micro Devices,
 * See COPYING in top-level directory.
 */

#include "private/autogen/config.h"
#include "hwloc.h"
#include "hwloc/helper.h"
#ifdef HWLOC_LINUX_SYS
#include "hwloc/linux.h"
#endif

#include "private/amdsmi-gpu-enumerate.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <amd_smi/amdsmi.h>

HWLOC_DECLSPEC int
hwloc_rsmi_get_device_cpuset(hwloc_topology_t topology __hwloc_attribute_unused,
                             uint32_t dv_ind, hwloc_cpuset_t set)
{
  amdsmi_processor_handle proc;
  amdsmi_status_t ret;
  uint64_t bdfid = 0;
  unsigned domain, device, bus;

  if (!hwloc_topology_is_thissystem(topology)) {
    errno = EINVAL;
    return -1;
  }

  if (hwloc__amdsmi_handle_for_index((unsigned) dv_ind, &proc) < 0) {
    errno = EINVAL;
    return -1;
  }

  ret = amdsmi_get_gpu_bdf_id(proc, &bdfid);
  if (AMDSMI_STATUS_SUCCESS != ret) {
    errno = EINVAL;
    return -1;
  }

  domain = (unsigned) ((bdfid >> 32) & 0xffffffff);
  bus = (unsigned) (((bdfid & 0xffff) >> 8) & 0xff);
  device = (unsigned) (((bdfid & 0xff) >> 3) & 0x1f);

  return hwloc_get_pci_busid_cpuset(topology, set,
                                    domain, bus, device, 0);
}

HWLOC_DECLSPEC hwloc_obj_t
hwloc_rsmi_get_device_osdev_by_index(hwloc_topology_t topology, uint32_t dv_ind)
{
  hwloc_obj_t osdev = NULL;
  while ((osdev = hwloc_get_next_osdev(topology, osdev)) != NULL) {
    if ((osdev->attr->osdev.types & (HWLOC_OBJ_OSDEV_GPU | HWLOC_OBJ_OSDEV_COPROC))
        && osdev->name
        && !strncmp("rsmi", osdev->name, 4)
        && atoi(osdev->name + 4) == (int) dv_ind)
      return osdev;
  }
  return NULL;
}

HWLOC_DECLSPEC hwloc_obj_t
hwloc_rsmi_get_device_osdev(hwloc_topology_t topology, uint32_t dv_ind)
{
  hwloc_obj_t osdev;
  amdsmi_processor_handle proc;
  amdsmi_status_t ret;
  uint64_t bdfid = 0;
  unsigned domain, device, bus, func;
  char uuid[AMDSMI_GPU_UUID_SIZE];
  unsigned int uuid_len;

  if (!hwloc_topology_is_thissystem(topology)) {
    errno = EINVAL;
    return NULL;
  }

  if (hwloc__amdsmi_handle_for_index((unsigned) dv_ind, &proc) < 0) {
    errno = EINVAL;
    return NULL;
  }

  ret = amdsmi_get_gpu_bdf_id(proc, &bdfid);
  if (AMDSMI_STATUS_SUCCESS != ret) {
    errno = EINVAL;
    return NULL;
  }

  domain = (unsigned) ((bdfid >> 32) & 0xffffffff);
  bus = (unsigned) (((bdfid & 0xffff) >> 8) & 0xff);
  device = (unsigned) (((bdfid & 0xff) >> 3) & 0x1f);
  func = (unsigned) (bdfid & 0x7);

  uuid[0] = '\0';
  uuid_len = AMDSMI_GPU_UUID_SIZE;
  ret = amdsmi_get_gpu_device_uuid(proc, &uuid_len, uuid);
  if (AMDSMI_STATUS_SUCCESS != ret)
    uuid[0] = '\0';

  osdev = NULL;
  while ((osdev = hwloc_get_next_osdev(topology, osdev)) != NULL) {
    hwloc_obj_t pcidev = osdev->parent;
    const char *info;

    if (strncmp(osdev->name, "rsmi", 4))
      continue;

    if (pcidev
        && pcidev->type == HWLOC_OBJ_PCI_DEVICE
        && pcidev->attr->pcidev.domain == domain
        && pcidev->attr->pcidev.bus == bus
        && pcidev->attr->pcidev.dev == device
        && pcidev->attr->pcidev.func == func)
      return osdev;

    info = hwloc_obj_get_info_by_name(osdev, "AMDUUID");
    if (info && uuid[0] && !strcmp(info, uuid))
      return osdev;
  }

  return NULL;
}
