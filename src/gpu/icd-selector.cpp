#include "icd-selector.hpp"

namespace b0lt::gpu {

GpuDriverProfile select_gpu_driver_profile(const GpuProbeInput& probe) {
  GpuDriverProfile p{};

  if (probe.has_kgsl_rw) {
    p.vendor = GpuVendor::QualcommAdreno;
    p.icd = IcdDriver::MesaTurnip;
    p.icd_soname = "libvulkan_freedreno.so";
    p.kernel_node = "/dev/kgsl-3d0";
    p.enable_bcn_offline_transcode = false;
    p.prefer_dxvk_binsem = true; // Avoids ~20% timeline semaphore regression on Turnip
    return p;
  }

  if (probe.has_mali0_rw) {
    p.vendor = GpuVendor::ArmMali;
    p.icd = IcdDriver::PanVkKbase;
    p.icd_soname = "libvulkan_panvk.so";
    p.kernel_node = "/dev/mali0";
    p.enable_bcn_offline_transcode = !probe.hw_supports_bcn;
    p.prefer_dxvk_binsem = false;
    return p;
  }

  if (probe.is_xclipse) {
    p.vendor = GpuVendor::SamsungXclipse;
    p.icd = IcdDriver::SystemOem;
    p.icd_soname = "vulkan.samsung.so";
    p.kernel_node = "";
    p.enable_bcn_offline_transcode = !probe.hw_supports_bcn;
    p.prefer_dxvk_binsem = false;
    return p;
  }

  p.vendor = GpuVendor::Unknown;
  p.icd = IcdDriver::SystemOem;
  p.icd_soname = "libvulkan.so";
  p.enable_bcn_offline_transcode = !probe.hw_supports_bcn;
  return p;
}

} // namespace b0lt::gpu
