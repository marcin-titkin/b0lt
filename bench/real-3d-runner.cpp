#include "aarch64-runtime.hpp"
#include <stdint.h>

// Windows MSVC x64 ABI: out_rgb=RCX(x3), width=RDX(x2), height=R8(x4)
extern "C" {
uint64_t win_render_3d_full_tso(uint64_t a0, uint64_t a1, uint64_t width, uint8_t* rgb, uint64_t height);
uint64_t win_render_3d_safe_relaxed_tso(uint64_t a0, uint64_t a1, uint64_t width, uint8_t* rgb, uint64_t height);
uint64_t win_render_3d_unsafe_no_tso(uint64_t a0, uint64_t a1, uint64_t width, uint8_t* rgb, uint64_t height);
}

using namespace b0lt::rt;

namespace {

constexpr uint64_t kW = 256;
constexpr uint64_t kH = 256;
alignas(64) uint8_t g_fb[kW * kH * 3];

inline int64_t sys_openat_create(const char* path) {
  register int64_t x0 asm("x0") = -100;           // AT_FDCWD
  register const char* x1 asm("x1") = path;
  register int64_t x2 asm("x2") = 0x241;          // O_WRONLY | O_CREAT | O_TRUNC
  register int64_t x3 asm("x3") = 0644;
  register int64_t x8 asm("x8") = 56;             // __NR_openat
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x8) : "memory");
  return x0;
}

uint64_t bench_3d(const char* label,
                  uint64_t (*fn)(uint64_t, uint64_t, uint64_t, uint8_t*, uint64_t),
                  uint64_t frames,
                  uint64_t& out_checksum) {
  (void)fn(0, 0, kW, g_fb, kH); // warmup
  const uint64_t t0 = now_ns();
  uint64_t sum = 0;
  for (uint64_t f = 0; f < frames; ++f) {
    sum = fn(0, 0, kW, g_fb, kH);
  }
  const uint64_t dt = now_ns() - t0;
  out_checksum = sum;
  const uint64_t fps_x10 = (frames * 10000000000ull) / (dt > 0 ? dt : 1);
  print_str("  ");
  print_str(label);
  print_str(": ");
  print_u64(dt / 1000000ull);
  print_str(" ms (");
  print_u64(fps_x10 / 10ull);
  print_str(".");
  print_u64(fps_x10 % 10ull);
  print_str(" FPS) | pixel_checksum=");
  print_u64(sum);
  print_str("\n");
  return dt;
}

} // namespace

extern "C" void _start() {
  const BigLittleTopology topo = detect_big_little_topology();
  pin_to_cpu(topo.big_cpu);

  constexpr uint64_t kFrames = 400;
  print_str("=== b0lt Real Windows 3D Raytracer .exe (SSE2 -> ARM64 NEON) ===\n");
  print_str("  256x256 RGB24 x 400 frames on Big core cpu");
  print_u64(topo.big_cpu);
  print_str(" (");
  print_u64(topo.big_khz / 1000ull);
  print_str(" MHz):\n");

  uint64_t c_full = 0, c_safe = 0, c_unsafe = 0;
  const uint64_t t_full = bench_3d("full_tso        ", win_render_3d_full_tso, kFrames, c_full);
  const uint64_t t_safe = bench_3d("safe_relaxed_tso", win_render_3d_safe_relaxed_tso, kFrames, c_safe);
  const uint64_t t_unsafe = bench_3d("unsafe_no_tso   ", win_render_3d_unsafe_no_tso, kFrames, c_unsafe);

  if (c_full != c_safe || c_full != c_unsafe) {
    print_str("FAIL: 3D framebuffer checksum mismatch!\n");
    sys_exit_group(2);
  }

  if (t_full > t_unsafe && t_safe > 0) {
    const uint64_t gap = t_full - t_unsafe;
    const uint64_t rec = (t_full > t_safe) ? (t_full - t_safe) : 0;
    const uint64_t sp = (t_full * 100ull) / t_safe;
    print_str("  => 3D Renderer Speedup (safe vs full_tso): ");
    print_u64(sp / 100ull);
    print_str(".");
    print_u64(sp % 100ull);
    print_str("x | Gap recovered: ");
    print_u64((rec * 100ull) / gap);
    print_str("%\n");
  }

  // Save rendered 3D frame to PPM on phone for visual inspection
  const int64_t fd = sys_openat_create("/data/local/tmp/b0lt_3d_phone.ppm");
  if (fd >= 0) {
    const char hdr[] = "P6\n256 256\n255\n";
    sys_write(static_cast<int>(fd), hdr, sizeof(hdr) - 1);
    sys_write(static_cast<int>(fd), reinterpret_cast<const char*>(g_fb), sizeof(g_fb));
    sys_close(static_cast<int>(fd));
    print_str("  Saved rendered 3D frame to /data/local/tmp/b0lt_3d_phone.ppm\n");
  }

  print_str("=== REAL WINDOWS 3D .EXE VERIFIED ON ARM64 ===\n");
  sys_exit_group(0);
}
