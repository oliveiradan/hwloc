/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright © 2012-2026 Inria.  All rights reserved.
 * Copyright (c) 2020, Advanced Micro Devices, Inc. All rights reserved.
 * Written by Advanced Micro Devices,
 * See COPYING in top-level directory.
 */

#include "private/autogen/config.h"
#include "hwloc.h"
#include "hwloc/plugins.h"

/* private headers allowed for convenience because this plugin is built within hwloc */
#include "private/misc.h"
#include "private/debug.h"
#include "private/amdsmi-gpu-enumerate.h"

#include <amd_smi/amdsmi.h>

static int
hwloc__rsmi_add_xgmi_bandwidth(hwloc_topology_t topology,
                               unsigned nbobjs, hwloc_obj_t *objs, hwloc_uint64_t *bws)
{
  void *handle;
  int err;

  handle = hwloc_backend_distances_add_create(topology, "XGMIBandwidth",
                                              HWLOC_DISTANCES_KIND_FROM_OS | HWLOC_DISTANCES_KIND_VALUE_BANDWIDTH,
                                              0);
  if (!handle)
    goto out;

  err = hwloc_backend_distances_add_values(topology, handle, nbobjs, objs, bws, 0);
  if (err < 0)
    goto out;
  /* arrays are now attached to the handle */
  objs = NULL;
  bws = NULL;

  err = hwloc_backend_distances_add_commit(topology, handle, 0 /* don't group GPUs */);
  if (err < 0)
    goto out;

  return 0;

 out:
  free(objs);
  free(bws);
  return -1;
}

static int
hwloc__rsmi_add_xgmi_hops(hwloc_topology_t topology,
                          unsigned nbobjs, hwloc_obj_t *objs, hwloc_uint64_t *hops)
{
  void *handle;
  int err;

  handle = hwloc_backend_distances_add_create(topology, "XGMIHops",
                                              HWLOC_DISTANCES_KIND_FROM_OS | HWLOC_DISTANCES_KIND_VALUE_HOPS,
                                              0);
  if (!handle)
    goto out;

  err = hwloc_backend_distances_add_values(topology, handle, nbobjs, objs, hops, 0);
  if (err < 0)
    goto out;
  /* arrays are now attached to the handle */
  objs = NULL;
  hops = NULL;

  err = hwloc_backend_distances_add_commit(topology, handle, 0 /* don't group GPUs */);
  if (err < 0)
    goto out;

  return 0;

 out:
  free(objs);
  free(hops);
  return -1;
}

static int get_device_name(amdsmi_processor_handle proc, char *device_name, unsigned int size)
{
  amdsmi_asic_info_t asic = { 0 };
  amdsmi_status_t st = amdsmi_get_gpu_asic_info(proc, &asic);

  if (st != AMDSMI_STATUS_SUCCESS) {
    if (HWLOC_SHOW_ERRORS(HWLOC_SHOWMSG_RSMI)) {
      const char *status_string = NULL;
      (void) amdsmi_status_code_to_string(st, &status_string);
      fprintf(stderr, "hwloc/amdsmi: Failed to get ASIC info: %s\n",
              status_string ? status_string : "unknown");
    }
    return -1;
  }
  strncpy(device_name, asic.market_name, size);
  device_name[size - 1] = '\0';
  return 0;
}

static int get_device_pci_info(amdsmi_processor_handle proc, uint64_t *bdfid)
{
  amdsmi_status_t st = amdsmi_get_gpu_bdf_id(proc, bdfid);

  if (st != AMDSMI_STATUS_SUCCESS) {
    if (HWLOC_SHOW_ERRORS(HWLOC_SHOWMSG_RSMI)) {
      const char *status_string = NULL;
      (void) amdsmi_status_code_to_string(st, &status_string);
      fprintf(stderr, "hwloc/amdsmi: Failed to get PCI BDF id: %s\n",
              status_string ? status_string : "unknown");
    }
    return -1;
  }
  return 0;
}

static int get_device_partition_id(amdsmi_processor_handle proc, uint32_t *partid)
{
  amdsmi_kfd_info_t kfd = { 0 };
  amdsmi_status_t st = amdsmi_get_gpu_kfd_info(proc, &kfd);

  if (st == AMDSMI_STATUS_SUCCESS && kfd.current_partition_id != 0xffffffffu) {
    *partid = kfd.current_partition_id;
    return 0;
  }

  {
    uint64_t bdfid = 0;
    if (amdsmi_get_gpu_bdf_id(proc, &bdfid) != AMDSMI_STATUS_SUCCESS)
      return -1;
    *partid = (uint32_t) ((bdfid >> 28) & 0xfu);
    return 0;
  }
}

static int get_device_pci_linkspeed(amdsmi_processor_handle proc, float *linkspeed)
{
  amdsmi_pcie_bandwidth_t bandwidth;
  uint64_t lanespeed_raw; /* T/s */
  uint64_t lanespeed;     /* (bits/s) */
  uint32_t lanes;
  amdsmi_status_t st = amdsmi_get_gpu_pci_bandwidth(proc, &bandwidth);

  if (st != AMDSMI_STATUS_SUCCESS) {
    return -1;
  }
  lanespeed_raw = bandwidth.transfer_rate.frequency[bandwidth.transfer_rate.current]; /* T/s */
  lanespeed = lanespeed_raw <= 5000000000 ? (lanespeed_raw * 8) / 10 : (lanespeed_raw * 128) / 130; /* bits/s */
  lanes = bandwidth.lanes[bandwidth.transfer_rate.current];
  *linkspeed = (float) ((lanespeed * lanes) / 8000000000.); /* GB/s */
  return 0;
}

static int get_device_unique_id_string(amdsmi_processor_handle proc, char *buffer, size_t size)
{
  unsigned uuid_len = (unsigned) size;
  amdsmi_status_t st;

  if (uuid_len > AMDSMI_GPU_UUID_SIZE)
    uuid_len = AMDSMI_GPU_UUID_SIZE;
  st = amdsmi_get_gpu_device_uuid(proc, &uuid_len, buffer);
  if (st != AMDSMI_STATUS_SUCCESS) {
    return -1;
  }
  buffer[size - 1] = '\0';
  return 0;
}

static int get_device_serial_number(amdsmi_processor_handle proc, char *serial, unsigned int size)
{
  amdsmi_board_info_t board = { 0 };
  amdsmi_status_t st = amdsmi_get_gpu_board_info(proc, &board);

  if (st != AMDSMI_STATUS_SUCCESS) {
    return -1;
  }
  strncpy(serial, board.product_serial, size);
  serial[size - 1] = '\0';
  return 0;
}

static int get_device_xgmi_hive_id(amdsmi_processor_handle proc, char *buffer)
{
  amdsmi_xgmi_info_t info = { 0 };
  amdsmi_status_t st = amdsmi_get_xgmi_info(proc, &info);

  if (st != AMDSMI_STATUS_SUCCESS) {
    if (HWLOC_SHOW_ERRORS(HWLOC_SHOWMSG_RSMI)) {
      const char *status_string = NULL;
      (void) amdsmi_status_code_to_string(st, &status_string);
      fprintf(stderr, "hwloc/amdsmi: Failed to get XGMI hive id: %s\n",
              status_string ? status_string : "unknown");
    }
    return -1;
  }
  sprintf(buffer, "%llx", (unsigned long long) info.xgmi_hive_id);
  return 0;
}

static int get_device_io_link_type(amdsmi_processor_handle proc_src, amdsmi_processor_handle proc_dst,
                                   amdsmi_link_type_t *type, uint64_t *hops)
{
  amdsmi_status_t st = amdsmi_topo_get_link_type(proc_src, proc_dst, hops, type);

  if (st != AMDSMI_STATUS_SUCCESS) {
    if (HWLOC_SHOW_ERRORS(HWLOC_SHOWMSG_RSMI)) {
      const char *status_string = NULL;
      (void) amdsmi_status_code_to_string(st, &status_string);
      fprintf(stderr, "hwloc/amdsmi: Failed to get link type: %s\n",
              status_string ? status_string : "unknown");
    }
    return -1;
  }
  return 0;
}

static int
hwloc_rsmi_discover(struct hwloc_backend *backend, struct hwloc_disc_status *dstatus)
{
  /*
   * This backend uses the underlying OS.
   * However we don't enforce topology->is_thissystem so that
   * we may still force use this backend when debugging with !thissystem.
   */

  struct hwloc_topology *topology = backend->topology;
  enum hwloc_type_filter_e filter;
  hwloc_obj_t *osdevs = NULL, *osdevs2 = NULL;
  hwloc_uint64_t *xgmi_bws = NULL, *xgmi_hops = NULL;
  uint64_t memory;
  int got_xgmi_bws = 0;
  amdsmi_version_t version;
  amdsmi_status_t ret;
  unsigned nb, i, j, added = 0;
  amdsmi_processor_handle *procs = NULL;

  assert(dstatus->phase == HWLOC_DISC_PHASE_IO);

  hwloc_topology_get_type_filter(topology, HWLOC_OBJ_OS_DEVICE, &filter);
  if (filter == HWLOC_TYPE_FILTER_KEEP_NONE)
    return 0;

  ret = amdsmi_init(AMDSMI_INIT_AMD_GPUS);
  if (AMDSMI_STATUS_SUCCESS != ret) {
    if (HWLOC_SHOW_ERRORS(HWLOC_SHOWMSG_RSMI)) {
      const char *status_string = NULL;
      (void) amdsmi_status_code_to_string(ret, &status_string);
      fprintf(stderr, "hwloc/amdsmi: Failed to initialize with amdsmi_init(): %s\n",
              status_string ? status_string : "unknown");
    }
    return 0;
  }

  (void) amdsmi_get_lib_version(&version);

  if (hwloc__amdsmi_collect_gpu_handles(&procs, &nb) < 0 || !nb) {
    if (HWLOC_SHOW_ERRORS(HWLOC_SHOWMSG_RSMI)) {
      fprintf(stderr, "hwloc/amdsmi: Failed to enumerate GPU processor handles\n");
    }
    goto out_shutdown;
  }

  osdevs = malloc(nb * sizeof(*osdevs));
  xgmi_bws = calloc(nb * nb, sizeof(*xgmi_bws));
  osdevs2 = malloc(nb * sizeof(*osdevs2));
  xgmi_hops = calloc(nb * nb, sizeof(*xgmi_hops));
  if (!osdevs || !xgmi_bws || !osdevs2 || !xgmi_hops)
    goto out_shutdown;

  for (i = 0; i < nb; i++) {
    uint64_t bdfid = 0;
    hwloc_obj_t osdev, parent;
    char buffer[AMDSMI_MAX_STRING_LENGTH];
    char *xgmi_peers, *xgmi_peers_ptr;
    amdsmi_processor_handle proc = procs[i];

    osdev = hwloc_alloc_setup_object(topology, HWLOC_OBJ_OS_DEVICE, HWLOC_UNKNOWN_INDEX);
    snprintf(buffer, sizeof(buffer), "rsmi%u", i);
    osdev->name = strdup(buffer);
    osdev->subtype = strdup("RSMI");
    osdev->depth = HWLOC_TYPE_DEPTH_UNKNOWN;
    osdev->attr->osdev.types = HWLOC_OBJ_OSDEV_GPU | HWLOC_OBJ_OSDEV_COPROC;

    hwloc_obj_add_info(osdev, "GPUVendor", "AMD");

    buffer[0] = '\0';
    if (get_device_name(proc, buffer, sizeof(buffer)) == -1)
      buffer[0] = '\0';
    hwloc_obj_add_info(osdev, "GPUModel", buffer);

    buffer[0] = '\0';
    if ((get_device_serial_number(proc, buffer, sizeof(buffer)) == 0) && buffer[0])
      hwloc_obj_add_info(osdev, "AMDSerial", buffer);

    buffer[0] = '\0';
    if (get_device_unique_id_string(proc, buffer, sizeof(buffer)) == 0)
      hwloc_obj_add_info(osdev, "AMDUUID", buffer);

    buffer[0] = '\0';
    if (get_device_xgmi_hive_id(proc, buffer) == 0)
      hwloc_obj_add_info(osdev, "XGMIHiveID", buffer);

    ret = amdsmi_get_gpu_memory_total(proc, AMDSMI_MEM_TYPE_VRAM, &memory);
    if (ret == AMDSMI_STATUS_SUCCESS) {
      char tmp[64];
      snprintf(tmp, sizeof(tmp), "%lluKiB", (unsigned long long) memory / 1024);
      hwloc_obj_add_info(osdev, "RSMIVRAMSize", tmp);
    }
    ret = amdsmi_get_gpu_memory_total(proc, AMDSMI_MEM_TYPE_VIS_VRAM, &memory);
    if (ret == AMDSMI_STATUS_SUCCESS) {
      char tmp[64];
      snprintf(tmp, sizeof(tmp), "%lluKiB", (unsigned long long) memory / 1024);
      hwloc_obj_add_info(osdev, "RSMIVisibleVRAMSize", tmp);
    }
    ret = amdsmi_get_gpu_memory_total(proc, AMDSMI_MEM_TYPE_GTT, &memory);
    if (ret == AMDSMI_STATUS_SUCCESS) {
      char tmp[64];
      snprintf(tmp, sizeof(tmp), "%lluKiB", (unsigned long long) memory / 1024);
      hwloc_obj_add_info(osdev, "RSMIGTTSize", tmp);
    }

    xgmi_peers = malloc(nb * 15 + 1); /* "rsmi" + unsigned int + space = 15 chars max, + ending \0 */
    if (xgmi_peers) {
      xgmi_peers[0] = '\0';
      xgmi_peers_ptr = xgmi_peers;
      for (j = 0; j < nb; j++) {
        amdsmi_link_type_t type;
        uint64_t hops;
        if (i == j)
          continue;
        if ((get_device_io_link_type(proc, procs[j], &type, &hops) == 0)
            && (type == AMDSMI_LINK_TYPE_XGMI)) {
          uint64_t minb = 0, maxb = 0;
          xgmi_peers_ptr += sprintf(xgmi_peers_ptr, "rsmi%u ", j);
          xgmi_bws[i * nb + j] = 100000; /* MB/s fallback */
          if (hops == 1u
              && amdsmi_get_minmax_bandwidth_between_processors(proc, procs[j], &minb, &maxb) == AMDSMI_STATUS_SUCCESS
              && maxb > 0)
            xgmi_bws[i * nb + j] = (hwloc_uint64_t) maxb;
          xgmi_hops[i * nb + j] = hops;
          got_xgmi_bws = 1;
        }
      }
      if (xgmi_peers[0] != '\0')
        hwloc_obj_add_info(osdev, "XGMIPeers", xgmi_peers);
      free(xgmi_peers);
    }

    parent = NULL;
    if (get_device_pci_info(proc, &bdfid) == 0) {
      unsigned domain, device, bus, func;
      domain = (unsigned) ((bdfid >> 32) & 0xffffffff);
      bus = (unsigned) (((bdfid & 0xffff) >> 8) & 0xff);
      device = (unsigned) (((bdfid & 0xff) >> 3) & 0x1f);
      func = (unsigned) (bdfid & 0x7);
      parent = hwloc_pci_get_parent_by_busid(topology, domain, bus, device, func);
      if ((!parent || parent->type != HWLOC_OBJ_PCI_DEVICE) && func > 0) {
        /* Partitioned MI devices may return the partition ID in a fake BDF func,
         * hence we would fail to find a pcidev parent.
         * Try with func=0 instead.
         */
        uint32_t partid = 0;
        if (get_device_partition_id(proc, &partid) < 0) {
          static int warned = 0;
          if ((!warned && HWLOC_SHOW_ERRORS(HWLOC_SHOWMSG_CRITICAL)) || HWLOC_SHOW_ERRORS(HWLOC_SHOWMSG_RSMI)) {
            fprintf(stderr, "hwloc/amdsmi: Failed to retrieve partition ID, device locality will likely be wrong\n");
            warned = 1;
          }
        } else {
          if (func == partid)
            parent = hwloc_pci_get_parent_by_busid(topology, domain, bus, device, 0);
        }
      }
      if (parent && parent->type == HWLOC_OBJ_PCI_DEVICE)
        get_device_pci_linkspeed(proc, &parent->attr->pcidev.linkspeed);
      if (!parent)
        parent = hwloc_get_root_obj(topology);
    }

    hwloc_insert_object_by_parent(topology, parent, osdev);
    osdevs[i] = osdevs2[i] = osdev;
    added++;
  }

  if (hwloc_topology_get_flags(topology) & HWLOC_TOPOLOGY_FLAG_NO_DISTANCES)
    got_xgmi_bws = 0;

  if (got_xgmi_bws) {
    /* add very high artificial values on the diagonal since local is faster than remote.
     * XGMI links are ~100GB/s, so use 1TB/s for local, it somehow matches the HBM.
     */
    for (i = 0; i < nb; i++)
      xgmi_bws[i * nb + i] = 1000000;

    hwloc__rsmi_add_xgmi_bandwidth(topology, nb, osdevs, xgmi_bws);

    hwloc__rsmi_add_xgmi_hops(topology, nb, osdevs2, xgmi_hops);

    /* don't free arrays, they were given to the distance internals */
    osdevs = NULL;
    xgmi_bws = NULL;
    osdevs2 = NULL;
    xgmi_hops = NULL;
  }

 out_shutdown:
  (void) version; /* version available for future refcount / shutdown policy */
  (void) amdsmi_shut_down();

  free(procs);
  free(osdevs);
  free(xgmi_bws);
  free(osdevs2);
  free(xgmi_hops);

  if (added)
    hwloc_modify_infos(hwloc_topology_get_infos(topology), HWLOC_MODIFY_INFOS_OP_ADD, "Backend", "AMDSMI");
  return 0;
}

static struct hwloc_backend *
hwloc_rsmi_component_instantiate(struct hwloc_topology *topology,
                                 struct hwloc_disc_component *component,
                                 unsigned excluded_phases __hwloc_attribute_unused,
                                 const void *_data1 __hwloc_attribute_unused,
                                 const void *_data2 __hwloc_attribute_unused,
                                 const void *_data3 __hwloc_attribute_unused)
{
  struct hwloc_backend *backend;

  backend = hwloc_backend_alloc(topology, component, 0);
  if (!backend)
    return NULL;
  backend->discover = hwloc_rsmi_discover;
  return backend;
}

static struct hwloc_disc_component hwloc_rsmi_disc_component = {
  "rsmi",
  HWLOC_DISC_PHASE_IO,
  HWLOC_DISC_PHASE_GLOBAL,
  hwloc_rsmi_component_instantiate,
  10, /* after pci */
  1,
  NULL
};

static int
hwloc_rsmi_component_init(unsigned long flags)
{
  if (flags)
    return -1;
  if (hwloc_plugin_check_namespace("rsmi", "hwloc_backend_alloc") < 0)
    return -1;
  return 0;
}

#ifdef HWLOC_INSIDE_PLUGIN
HWLOC_DECLSPEC extern const struct hwloc_component hwloc_rsmi_component;
#endif

const struct hwloc_component hwloc_rsmi_component = {
  HWLOC_COMPONENT_ABI,
  hwloc_rsmi_component_init, NULL,
  HWLOC_COMPONENT_TYPE_DISC,
  0,
  &hwloc_rsmi_disc_component
};
