#include <jni.h>
#include <stdint.h>
#include "../../bench/aarch64-runtime.hpp"

// Windows MSVC x64 -> ARM64 AOT translated entrypoints from real_win_3d.exe
extern "C" {
uint64_t win_render_3d_full_tso(uint64_t a0, uint64_t a1, uint64_t width, uint8_t* rgb, uint64_t height);
uint64_t win_render_3d_safe_relaxed_tso(uint64_t a0, uint64_t a1, uint64_t width, uint8_t* rgb, uint64_t height);

struct ANativeWindow;
struct ARect { int32_t left, top, right, bottom; };
struct ANativeWindow_Buffer {
  int32_t width;
  int32_t height;
  int32_t stride;
  int32_t format;
  void* bits;
  uint32_t reserved[6];
};

ANativeWindow* ANativeWindow_fromSurface(JNIEnv* env, jobject surface);
void ANativeWindow_release(ANativeWindow* window);
int32_t ANativeWindow_setBuffersGeometry(ANativeWindow* window, int32_t width, int32_t height, int32_t format);
int32_t ANativeWindow_lock(ANativeWindow* window, ANativeWindow_Buffer* outBuffer, ARect* inOutDirtyBounds);
int32_t ANativeWindow_unlockAndPost(ANativeWindow* window);
}

namespace {

constexpr int32_t kW = 256;
constexpr int32_t kH = 256;
constexpr int32_t kWindowFormatRgba8888 = 1;
alignas(64) uint8_t g_rgb_fb[kW * kH * 3];

inline int64_t sys_openat_flags(const char* path, int64_t flags) {
  register int64_t x0 asm("x0") = -100; // AT_FDCWD
  register const char* x1 asm("x1") = path;
  register int64_t x2 asm("x2") = flags;
  register int64_t x3 asm("x3") = 0;
  register int64_t x8 asm("x8") = 56;   // __NR_openat
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x8) : "memory");
  return x0;
}

inline void* sys_mmap(uint64_t len, int64_t prot, int64_t flags) {
  register int64_t x0 asm("x0") = 0;
  register uint64_t x1 asm("x1") = len;
  register int64_t x2 asm("x2") = prot;
  register int64_t x3 asm("x3") = flags;
  register int64_t x4 asm("x4") = -1;
  register int64_t x5 asm("x5") = 0;
  register int64_t x8 asm("x8") = 222;  // __NR_mmap
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5), "r"(x8) : "memory");
  return reinterpret_cast<void*>(x0);
}

inline int64_t sys_mprotect(void* addr, uint64_t len, int64_t prot) {
  register void* x0 asm("x0") = addr;
  register uint64_t x1 asm("x1") = len;
  register int64_t x2 asm("x2") = prot;
  register int64_t x8 asm("x8") = 226;  // __NR_mprotect
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
  return reinterpret_cast<int64_t>(x0);
}

inline int64_t sys_munmap(void* addr, uint64_t len) {
  register void* x0 asm("x0") = addr;
  register uint64_t x1 asm("x1") = len;
  register int64_t x8 asm("x8") = 215;  // __NR_munmap
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x8) : "memory");
  return reinterpret_cast<int64_t>(x0);
}

struct StrBuf {
  char data[1024];
  int len = 0;

  void append(const char* s) {
    while (*s && len < 1020) data[len++] = *s++;
    data[len] = '\0';
  }
  void append_u64(uint64_t v) {
    char tmp[24];
    int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v > 0) { tmp[n++] = static_cast<char>('0' + (v % 10)); v /= 10; }
    while (n > 0 && len < 1020) data[len++] = tmp[--n];
    data[len] = '\0';
  }
  void append_i64(int64_t v) {
    if (v < 0) { append("-"); append_u64(static_cast<uint64_t>(-v)); }
    else append_u64(static_cast<uint64_t>(v));
  }
};

// Verify W^X mmap(RW) -> icache flush -> mprotect(R-X) -> execute inside untrusted_app
int64_t probe_wx_exec(uint64_t& out_ret) {
  constexpr uint64_t kPage = 16384;
  void* mem = sys_mmap(kPage, 3 /*PROT_READ|PROT_WRITE*/, 0x22 /*MAP_PRIVATE|MAP_ANONYMOUS*/);
  const int64_t raw = reinterpret_cast<int64_t>(mem);
  if (raw < 0 && raw > -4096) return raw;

  uint32_t* code = static_cast<uint32_t*>(mem);
  code[0] = 0xD29602E0u; // movz x0, #0xB017
  code[1] = 0xD65F03C0u; // ret

  asm volatile("dc cvau, %0" :: "r"(mem) : "memory");
  asm volatile("dsb ish" ::: "memory");
  asm volatile("ic ivau, %0" :: "r"(mem) : "memory");
  asm volatile("dsb ish; isb" ::: "memory");

  const int64_t mp = sys_mprotect(mem, kPage, 5 /*PROT_READ|PROT_EXEC*/);
  if (mp < 0) {
    sys_munmap(mem, kPage);
    return mp;
  }

  using Fn = uint64_t (*)();
  Fn fn = reinterpret_cast<Fn>(mem);
  out_ret = fn();
  sys_munmap(mem, kPage);
  return 0;
}

} // namespace

extern "C" JNIEXPORT jstring JNICALL
Java_dev_b0lt_app_B0ltNative_probeUntrustedApp(JNIEnv* env, jclass) {
  using namespace b0lt::rt;
  StrBuf out;

  // 1. SELinux context
  out.append("SELinux: ");
  char ctx[128] = {};
  int64_t fd = sys_openat_flags("/proc/self/attr/current", 0 /*O_RDONLY*/);
  if (fd >= 0) {
    int64_t n = sys_read(static_cast<int>(fd), ctx, sizeof(ctx) - 1);
    sys_close(static_cast<int>(fd));
    if (n > 0) {
      while (n > 0 && (ctx[n - 1] == '\0' || ctx[n - 1] == '\n')) --n;
      ctx[n] = '\0';
      out.append(ctx);
    } else {
      out.append("unreadable");
    }
  } else {
    out.append("open err ");
    out.append_i64(fd);
  }
  out.append("\n");

  // 2. W^X dynamic code execution in untrusted_app
  uint64_t wx_val = 0;
  const int64_t wx_rc = probe_wx_exec(wx_val);
  out.append("W^X mmap(RW)->mprotect(R-X): ");
  if (wx_rc == 0 && wx_val == 0xB017u) {
    out.append("PASS (ret=0xB017)");
  } else {
    out.append("BLOCKED (rc=");
    out.append_i64(wx_rc);
    out.append(")");
  }
  out.append("\n");

  // 3. Direct /dev/mali0 O_RDWR probe (PanVK-kbase viability in untrusted_app)
  const int64_t mali_fd = sys_openat_flags("/dev/mali0", 2 /*O_RDWR*/);
  out.append("/dev/mali0 O_RDWR: ");
  if (mali_fd >= 0) {
    sys_close(static_cast<int>(mali_fd));
    out.append("PASS (PanVK-kbase viable)");
  } else {
    out.append("DENIED (rc=");
    out.append_i64(mali_fd);
    out.append(")");
  }
  out.append("\n");

  // 4. big.LITTLE affinity in untrusted_app
  const BigLittleTopology topo = detect_big_little_topology();
  const int64_t aff_rc = pin_to_cpu(topo.big_cpu);
  out.append("Big core pin (cpu");
  out.append_u64(topo.big_cpu);
  out.append(" @ ");
  out.append_u64(topo.big_khz / 1000ull);
  out.append(" MHz): ");
  if (aff_rc == 0) out.append("PASS");
  else { out.append("ERR "); out.append_i64(aff_rc); }
  out.append("\n");

  // 5. Quick 100-frame benchmark of real_win_3d.exe inside untrusted_app
  constexpr uint64_t kFrames = 100;
  (void)win_render_3d_full_tso(0, 0, kW, g_rgb_fb, kH);
  uint64_t t0 = now_ns();
  uint64_t c_full = 0;
  for (uint64_t i = 0; i < kFrames; ++i) c_full = win_render_3d_full_tso(0, 0, kW, g_rgb_fb, kH);
  const uint64_t dt_full = now_ns() - t0;

  (void)win_render_3d_safe_relaxed_tso(0, 0, kW, g_rgb_fb, kH);
  t0 = now_ns();
  uint64_t c_safe = 0;
  for (uint64_t i = 0; i < kFrames; ++i) c_safe = win_render_3d_safe_relaxed_tso(0, 0, kW, g_rgb_fb, kH);
  const uint64_t dt_safe = now_ns() - t0;

  const uint64_t fps_full = (kFrames * 1000000000ull) / (dt_full > 0 ? dt_full : 1);
  const uint64_t fps_safe = (kFrames * 1000000000ull) / (dt_safe > 0 ? dt_safe : 1);
  const uint64_t sp_x100 = (dt_full * 100ull) / (dt_safe > 0 ? dt_safe : 1);

  out.append("3D .exe (100f): TSO=");
  out.append_u64(fps_full);
  out.append(" FPS | Elided=");
  out.append_u64(fps_safe);
  out.append(" FPS (");
  out.append_u64(sp_x100 / 100);
  out.append(".");
  out.append_u64(sp_x100 % 100);
  out.append("x) | chk=");
  out.append(c_full == c_safe ? "EXACT" : "MISMATCH");

  return env->NewStringUTF(out.data);
}

extern "C" JNIEXPORT jlong JNICALL
Java_dev_b0lt_app_B0ltNative_renderFrame(JNIEnv* env, jclass, jobject surface, jint useElision, jint frameIdx) {
  if (!surface) return -1;
  ANativeWindow* win = ANativeWindow_fromSurface(env, surface);
  if (!win) return -2;

  const uint64_t t0 = b0lt::rt::now_ns();
  if (useElision) {
    (void)win_render_3d_safe_relaxed_tso(0, 0, kW, g_rgb_fb, kH);
  } else {
    (void)win_render_3d_full_tso(0, 0, kW, g_rgb_fb, kH);
  }

  ANativeWindow_setBuffersGeometry(win, kW, kH, kWindowFormatRgba8888);
  ANativeWindow_Buffer buf = {};
  if (ANativeWindow_lock(win, &buf, nullptr) == 0 && buf.bits) {
    uint32_t* dst = static_cast<uint32_t*>(buf.bits);
    const int32_t bar_x = (frameIdx * 4) % kW;
    for (int32_t y = 0; y < kH && y < buf.height; ++y) {
      uint32_t* row = dst + y * buf.stride;
      const uint8_t* src = g_rgb_fb + y * kW * 3;
      const bool is_bar = (y >= kH - 6);
      for (int32_t x = 0; x < kW && x < buf.width; ++x) {
        uint8_t r = src[x * 3 + 0];
        uint8_t g = src[x * 3 + 1];
        uint8_t b = src[x * 3 + 2];
        if (is_bar && ((x - bar_x + kW) % kW) < 40) {
          r = useElision ? 40 : 255;
          g = useElision ? 240 : 180;
          b = 80;
        }
        row[x] = 0xFF000000u | (static_cast<uint32_t>(b) << 16) |
                 (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(r);
      }
    }
    ANativeWindow_unlockAndPost(win);
  }
  ANativeWindow_release(win);

  const uint64_t dt_us = (b0lt::rt::now_ns() - t0) / 1000ull;
  return static_cast<jlong>(dt_us);
}
