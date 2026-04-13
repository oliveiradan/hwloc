# ROCm SMI (`rsmi_*`) to AMD SMI (`amdsmi_*`) API map

This note tracks how the hwloc **rsmi-named** discovery component and public
`hwloc/rsmi.h` helpers were migrated from the deprecated **ROCm SMI** library
(`rocm_smi64`, `rocm_smi/rocm_smi.h`) to **AMD SMI** (`libamd_smi`,
`amd_smi/amdsmi.h`).

A vendored copy of the public header is kept under
`contrib/amdsmi/include/amd_smi/amdsmi.h` so builds can compile against a known
API; the shared library is still expected from the system or ROCm install.

## Lifecycle and errors

| ROCm SMI | AMD SMI |
|----------|---------|
| `rsmi_init(0)` | `amdsmi_init((uint64_t)AMDSMI_INIT_AMD_GPUS)` |
| `rsmi_shut_down()` | `amdsmi_shut_down()` |
| `rsmi_version_get` | `amdsmi_get_lib_version` (`amdsmi_version_t`: `major`, `minor`, `release`, `build`) |
| `rsmi_status_string` | `amdsmi_status_code_to_string` |
| `RSMI_STATUS_SUCCESS` | `AMDSMI_STATUS_SUCCESS` |

## Device indexing

| ROCm SMI | AMD SMI |
|----------|---------|
| `rsmi_num_monitor_devices` + flat index | `amdsmi_get_socket_handles` then per-socket `amdsmi_get_processor_handles` (flattened in hwloc via `hwloc/amdsmi-gpu-enumerate.c`) |

## Per-GPU operations

| ROCm SMI | AMD SMI |
|----------|---------|
| `rsmi_dev_pci_id_get` | `amdsmi_get_gpu_bdf_id` (documented `uint64_t` BDF layout, partition in bits 31:28) |
| `rsmi_dev_name_get` | `amdsmi_get_gpu_asic_info` → `market_name` |
| `rsmi_dev_serial_number_get` | `amdsmi_get_gpu_board_info` → `product_serial` |
| `rsmi_dev_unique_id_get` (64-bit) | `amdsmi_get_gpu_device_uuid` (string, `AMDSMI_GPU_UUID_SIZE`) |
| `rsmi_dev_xgmi_hive_id_get` | `amdsmi_get_xgmi_info` → `xgmi_hive_id` |
| `rsmi_dev_pci_bandwidth_get` | `amdsmi_get_gpu_pci_bandwidth` (`amdsmi_pcie_bandwidth_t`) |
| `rsmi_dev_memory_total_get` + `RSMI_MEM_TYPE_*` | `amdsmi_get_gpu_memory_total` + `AMDSMI_MEM_TYPE_VRAM` / `VIS_VRAM` / `GTT` |
| `rsmi_dev_partition_id_get` | `amdsmi_get_gpu_kfd_info` → `current_partition_id`, else partition nibble from BDF id |
| `rsmi_topo_get_link_type` | `amdsmi_topo_get_link_type` (`amdsmi_link_type_t`, e.g. `AMDSMI_LINK_TYPE_XGMI`) |

## XGMI bandwidth (hwloc distances)

| ROCm SMI | AMD SMI |
|----------|---------|
| (not used; constant fallback) | `amdsmi_get_minmax_bandwidth_between_processors` when link is XGMI and `hops == 1` |

## Topology metadata (hwloc-specific)

| Item | Value |
|------|--------|
| Topology info `Backend` | `AMDSMI` (was `RSMI`) |
| OS device names | Still `rsmi%u` for index compatibility |
| OS device subtype | Still `RSMI` |
| PCI memory info keys | Unchanged strings (`RSMIVRAMSize`, etc.) for XML/tool compatibility |

## Build system

| Before | After |
|--------|--------|
| `-lrocm_smi64`, `rocm_smi/rocm_smi.h` | `-lamd_smi`, vendored + optional `-I` from ROCm for `amd_smi/amdsmi.h` |
| `HAVE_DECL_RSMI_DEV_PARTITION_ID_GET` | Removed; partition uses KFD info and BDF fallback |
