#pragma once

#include <stdint.h>

namespace b0lt::panvk {

struct PanvkProbeResult {
  bool dlopen_ok = false;
  bool icd_ok = false;
  bool instance_ok = false;
  bool device_ok = false;
  bool gpu_exec_ok = false;
  int32_t last_vk_result = 0;
  uint32_t api_major = 0;
  uint32_t api_minor = 0;
  uint32_t api_patch = 0;
  uint32_t vendor_id = 0;
  uint32_t device_id = 0;
  uint32_t verified_dwords = 0;
  uint32_t readback_sample = 0;
  uint64_t gpu_submit_us = 0;
  char device_name[128] = {};
  char error_step[64] = {};
};

PanvkProbeResult probe_panvk_hardware(uint64_t (*now_ns_fn)());

} // namespace b0lt::panvk
