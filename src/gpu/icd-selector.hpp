#pragma once

#include <cstdint>
#include <string>

namespace b0lt::gpu {

enum class GpuVendor : uint8_t {
  Unknown = 0,
  QualcommAdreno = 1,
  ArmMali = 2,
  SamsungXclipse = 3
};

enum class IcdDriver : uint8_t {
  SystemOem = 0,
  MesaTurnip = 1,   // Adreno via /dev/kgsl-3d0
  PanVkKbase = 2,   // Mali v6-v14 via /dev/mali0
  RadvXclipse = 3   // Experimental Xclipse (RDNA)
};

struct GpuProbeInput {
  bool has_kgsl_rw = false;      // /dev/kgsl-3d0 accessible without root
  bool has_mali0_rw = false;     // /dev/mali0 accessible without root
  bool is_xclipse = false;       // Samsung Xclipse RDNA detected
  bool hw_supports_bcn = false;  // VK textureCompressionBC
};

struct GpuDriverProfile {
  GpuVendor vendor = GpuVendor::Unknown;
  IcdDriver icd = IcdDriver::SystemOem;
  std::string icd_soname;
  std::string kernel_node;
  bool enable_bcn_offline_transcode = false;
  bool prefer_dxvk_binsem = false; // Workaround for Turnip DXVK >2.4.1 timeline semaphore regression
};

// Selects the optimal rootless Vulkan ICD and DXVK/BCn compatibility flags for the host SoC.
GpuDriverProfile select_gpu_driver_profile(const GpuProbeInput& probe);

} // namespace b0lt::gpu
