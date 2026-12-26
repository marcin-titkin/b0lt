#include "dac-swapchain.hpp"
#include "icd-selector.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

using namespace b0lt::gpu;

int main() {
  // 1. Verify ICD selection for Mali-G615 (Dimensity 8300-Ultra: /dev/mali0 rw, no HW BCn)
  const auto mali = select_gpu_driver_profile({false, true, false, false});
  assert(mali.vendor == GpuVendor::ArmMali);
  assert(mali.icd == IcdDriver::PanVkKbase);
  assert(mali.kernel_node == "/dev/mali0");
  assert(mali.enable_bcn_offline_transcode);

  // 2. Verify ICD selection for Adreno (/dev/kgsl-3d0 rw) -> Turnip + binsem workaround
  const auto adreno = select_gpu_driver_profile({true, false, false, true});
  assert(adreno.vendor == GpuVendor::QualcommAdreno);
  assert(adreno.icd == IcdDriver::MesaTurnip);
  assert(adreno.prefer_dxvk_binsem);
  assert(!adreno.enable_bcn_offline_transcode);

  // 3. Verify DAC triple-buffered DirectRender + HWC release + frame-time 1%-low telemetry
  DacSwapchain dac(1280, 720, 3, DacMode::DirectRender, true);
  for (int i = 0; i < 100; ++i) {
    const int32_t slot = dac.acquire_next_image();
    assert(slot >= 0);
    const double ms = (i == 99) ? 16.0 : 3.2; // 99 frames at 3.2 ms, 1 spike at 16.0 ms
    const auto p = dac.queue_present(static_cast<uint32_t>(slot), 42, ms);
    assert(p.ok && !p.used_trojan_blit && !p.used_fence_poll_guard);
    dac.on_hwc_release(static_cast<uint32_t>(slot));
  }
  const auto timing = dac.timing_summary();
  assert(timing.sample_count == 100);
  assert(std::fabs(timing.p99_frame_ms - 16.0) < 0.01);
  assert(std::fabs(timing.one_percent_low_fps - 62.5) < 0.1);

  // 4. Verify TrojanBlit fallback + broken-HWC fence-poll guard
  DacSwapchain compat_dac(1280, 720, 2, DacMode::TrojanBlit, false);
  const int32_t s0 = compat_dac.acquire_next_image();
  const auto p0 = compat_dac.queue_present(static_cast<uint32_t>(s0), 7, 4.0);
  assert(p0.ok && p0.used_trojan_blit && p0.used_fence_poll_guard);

  std::cout << "[PASS] dac-gpu.test (ICD Mali/Adreno + DAC DirectRender/TrojanBlit + 1%-low)\n";
  return 0;
}
