#include "dac-swapchain.hpp"

#include <algorithm>
#include <numeric>

namespace b0lt::gpu {

DacSwapchain::DacSwapchain(uint32_t width, uint32_t height, uint32_t image_count,
                           DacMode mode, bool hwc_respects_fences)
    : width_(width),
      height_(height),
      mode_(mode),
      hwc_respects_fences_(hwc_respects_fences) {
  const uint32_t count = (image_count < 2) ? 2 : image_count;
  slots_.resize(count);
  for (uint32_t i = 0; i < count; ++i) {
    slots_[i].index = i;
    slots_[i].ahb_handle_id = 0xA4B00000ull + i;
    slots_[i].state = BufferState::Available;
  }
}

int32_t DacSwapchain::acquire_next_image() {
  const uint32_t n = static_cast<uint32_t>(slots_.size());
  for (uint32_t attempt = 0; attempt < n; ++attempt) {
    const uint32_t idx = (next_acquire_cursor_ + attempt) % n;
    if (slots_[idx].state == BufferState::Available) {
      slots_[idx].state = BufferState::AcquiredByApp;
      next_acquire_cursor_ = (idx + 1) % n;
      return static_cast<int32_t>(idx);
    }
  }
  return -1;
}

PresentResult DacSwapchain::queue_present(uint32_t slot_index, int32_t acquire_fence_fd,
                                          double frame_ms) {
  PresentResult res{};
  if (slot_index >= slots_.size() || slots_[slot_index].state != BufferState::AcquiredByApp) {
    return res;
  }

  auto& slot = slots_[slot_index];
  slot.acquire_fence_fd = acquire_fence_fd;
  slot.state = BufferState::QueuedInHwc;

  // If HWC does not honor acquireFd (e.g. broken vendor HWC), engage sync fence poll guard.
  res.used_fence_poll_guard = (!hwc_respects_fences_ && acquire_fence_fd >= 0);
  res.used_trojan_blit = (mode_ == DacMode::TrojanBlit);
  res.presented_slot = slot_index;
  res.ok = true;

  if (frame_ms > 0.0) {
    frame_times_ms_.push_back(frame_ms);
  }
  return res;
}

void DacSwapchain::on_hwc_release(uint32_t slot_index) {
  if (slot_index < slots_.size() && slots_[slot_index].state == BufferState::QueuedInHwc) {
    slots_[slot_index].state = BufferState::Available;
    slots_[slot_index].acquire_fence_fd = -1;
  }
}

FrameTimingSummary DacSwapchain::timing_summary() const {
  FrameTimingSummary s{};
  if (frame_times_ms_.empty()) return s;

  s.sample_count = static_cast<uint32_t>(frame_times_ms_.size());
  const double sum = std::accumulate(frame_times_ms_.begin(), frame_times_ms_.end(), 0.0);
  s.avg_frame_ms = sum / static_cast<double>(s.sample_count);

  std::vector<double> sorted = frame_times_ms_;
  std::sort(sorted.begin(), sorted.end());
  const size_t p99_idx = std::min(sorted.size() - 1, (sorted.size() * 99) / 100);
  s.p99_frame_ms = sorted[p99_idx];
  s.one_percent_low_fps = (s.p99_frame_ms > 0.0) ? (1000.0 / s.p99_frame_ms) : 0.0;
  return s;
}

} // namespace b0lt::gpu
