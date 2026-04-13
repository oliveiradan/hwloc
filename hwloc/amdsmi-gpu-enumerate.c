/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright © 2012-2026 Inria.  All rights reserved.
 * See COPYING in top-level directory.
 */

#include "private/autogen/config.h"
#include "private/amdsmi-gpu-enumerate.h"

#include <stdlib.h>
#include <amd_smi/amdsmi.h>

int
hwloc__amdsmi_collect_gpu_handles(amdsmi_processor_handle **out_procs, unsigned *out_nb)
{
  amdsmi_status_t ret;
  uint32_t socket_count = 0;
  amdsmi_socket_handle *sockets = NULL;
  unsigned total = 0;
  unsigned s;
  amdsmi_processor_handle *procs = NULL;
  unsigned o;

  *out_procs = NULL;
  *out_nb = 0;

  ret = amdsmi_get_socket_handles(&socket_count, NULL);
  if (ret != AMDSMI_STATUS_SUCCESS || !socket_count)
    return -1;

  sockets = malloc(sizeof(*sockets) * socket_count);
  if (!sockets)
    return -1;
  ret = amdsmi_get_socket_handles(&socket_count, sockets);
  if (ret != AMDSMI_STATUS_SUCCESS) {
    free(sockets);
    return -1;
  }

  for (s = 0; s < socket_count; s++) {
    uint32_t pc = 0;
    ret = amdsmi_get_processor_handles(sockets[s], &pc, NULL);
    if (ret != AMDSMI_STATUS_SUCCESS) {
      free(sockets);
      return -1;
    }
    total += (unsigned) pc;
  }

  if (!total) {
    free(sockets);
    return 0;
  }

  procs = malloc(sizeof(*procs) * total);
  if (!procs) {
    free(sockets);
    return -1;
  }

  o = 0;
  for (s = 0; s < socket_count; s++) {
    uint32_t pc = 0;
    ret = amdsmi_get_processor_handles(sockets[s], &pc, NULL);
    if (ret != AMDSMI_STATUS_SUCCESS) {
      free(sockets);
      free(procs);
      return -1;
    }
    if (!pc)
      continue;
    ret = amdsmi_get_processor_handles(sockets[s], &pc, procs + o);
    if (ret != AMDSMI_STATUS_SUCCESS) {
      free(sockets);
      free(procs);
      return -1;
    }
    o += (unsigned) pc;
  }
  free(sockets);

  *out_procs = procs;
  *out_nb = o;
  return 0;
}

int
hwloc__amdsmi_handle_for_index(unsigned idx, amdsmi_processor_handle *out)
{
  amdsmi_status_t ret;
  uint32_t socket_count = 0;
  amdsmi_socket_handle *sockets = NULL;
  unsigned base = 0;
  uint32_t s;

  ret = amdsmi_get_socket_handles(&socket_count, NULL);
  if (ret != AMDSMI_STATUS_SUCCESS || !socket_count)
    return -1;

  sockets = malloc(sizeof(*sockets) * socket_count);
  if (!sockets)
    return -1;
  ret = amdsmi_get_socket_handles(&socket_count, sockets);
  if (ret != AMDSMI_STATUS_SUCCESS) {
    free(sockets);
    return -1;
  }

  for (s = 0; s < socket_count; s++) {
    uint32_t pc = 0;
    ret = amdsmi_get_processor_handles(sockets[s], &pc, NULL);
    if (ret != AMDSMI_STATUS_SUCCESS) {
      free(sockets);
      return -1;
    }
    if (idx < base + (unsigned) pc) {
      amdsmi_processor_handle *buf = malloc(sizeof(*buf) * pc);
      if (!buf) {
        free(sockets);
        return -1;
      }
      ret = amdsmi_get_processor_handles(sockets[s], &pc, buf);
      free(sockets);
      if (ret != AMDSMI_STATUS_SUCCESS) {
        free(buf);
        return -1;
      }
      *out = buf[idx - base];
      free(buf);
      return 0;
    }
    base += (unsigned) pc;
  }

  free(sockets);
  return -1;
}
