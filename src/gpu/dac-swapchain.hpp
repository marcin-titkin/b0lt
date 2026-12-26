#pragma once

#include <cstdint>
#include <vector>

namespace b0lt::gpu {

enum class DacMode : uint8_t {
  DirectRender = 0, // Zero-copy: DXVK renders directly into AHardwareBuffer -> SurfaceFlinger HWC
  TrojanBlit = 1    // Compatibility fallback: device-local render + 1 GPU blit into AHB with SYNC_FD
};

enum class BufferState : uint8_t {
  Available = 0,
  AcquiredByApp = 1,
  QueuedInHwc = 2
};

struct AhbSlot {
  uint32_t index = 0;
  uint64_t ahb_handle_id = 0;
  int32_t acquire_fence_fd = -1;
  BufferState state = BufferState::Available;
};

struct PresentResult {
  bool ok = false;
  bool used_fence_poll_guard = false;
  bool used_trojan_blit = false;
  uint32_t presented_slot = 0;
};

struct FrameTimingSummary {
  uint32_t sample_count = 0;
  double avg_frame_ms = 0.0;
  double p99_frame_ms = 0.0; // 1%-low frame time (99th percentile latency)
  double one_percent_low_fps = 0.0;
};

// Direct Android Compositing (DAC) swapchain state machine and frame-time telemetry.
class DacSwapchain {
 public:
  DacSwapchain(uint32_t width, uint32_t height, uint32_t image_count,
               DacMode mode = DacMode::DirectRender, bool hwc_respects_fences = true);

  uint32_t width() const { return width_; }
  uint32_t height() const { return height_; }
  DacMode mode() const { return mode_; }
  void set_mode(DacMode mode) { mode_ = mode; }

  // Emulates vkAcquireNextImageKHR: returns slot index or -1 if none available.
  int32_t acquire_next_image();

  // Emulates vkQueuePresentKHR -> ASurfaceTransaction_setBuffer (HWC overlay).
  PresentResult queue_present(uint32_t slot_index, int32_t acquire_fence_fd, double frame_ms);

  // Called when SurfaceFlinger HWC releases the previous front buffer.
  void on_hwc_release(uint32_t slot_index);

  // Computes average frame time and 1%-low FPS from recorded VK_GOOGLE_display_timing samples.
  FrameTimingSummary timing_summary() const;

 private:
  uint32_t width_;
  uint32_t height_;
  DacMode mode_;
  bool hwc_respects_fences_;
  std::vector<AhbSlot> slots_;
  std::vector<double> frame_times_ms_;
  uint32_t next_acquire_cursor_ = 0;
};

} // namespace b0lt::gpu
