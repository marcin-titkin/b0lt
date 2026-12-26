#include "aarch64-runtime.hpp"
#include <stdint.h>

using namespace b0lt::rt;

namespace {

inline void* sys_mmap_rw(uint64_t len) {
  register uint64_t x0 asm("x0") = 0;       // addr = NULL
  register uint64_t x1 asm("x1") = len;
  register uint64_t x2 asm("x2") = 3;       // PROT_READ | PROT_WRITE
  register uint64_t x3 asm("x3") = 0x22;    // MAP_PRIVATE | MAP_ANONYMOUS
  register int64_t  x4 asm("x4") = -1;      // fd = -1
  register uint64_t x5 asm("x5") = 0;       // offset = 0
  register int64_t  x8 asm("x8") = 222;     // __NR_mmap
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5), "r"(x8) : "memory");
  return reinterpret_cast<void*>(x0);
}

inline int64_t sys_mprotect_rx(void* addr, uint64_t len) {
  register uint64_t x0 asm("x0") = reinterpret_cast<uint64_t>(addr);
  register uint64_t x1 asm("x1") = len;
  register uint64_t x2 asm("x2") = 5;       // PROT_READ | PROT_EXEC (strict W^X!)
  register int64_t  x8 asm("x8") = 226;     // __NR_mprotect
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
  return static_cast<int64_t>(x0);
}

inline void flush_icache(void* start, uint64_t len) {
  const uintptr_t begin = reinterpret_cast<uintptr_t>(start) & ~63ull;
  const uintptr_t end = reinterpret_cast<uintptr_t>(start) + len;
  for (uintptr_t p = begin; p < end; p += 64) {
    asm volatile("dc cvau, %0" :: "r"(p) : "memory");
  }
  asm volatile("dsb ish" ::: "memory");
  for (uintptr_t p = begin; p < end; p += 64) {
    asm volatile("ic ivau, %0" :: "r"(p) : "memory");
  }
  asm volatile("dsb ish\nisb" ::: "memory");
}

alignas(64) uint64_t g_shared_out[4] = {0};

} // namespace

extern "C" void _start() {
  const BigLittleTopology topo = detect_big_little_topology();
  pin_to_cpu(topo.big_cpu);

  const char* bin_path = "/data/local/tmp/real_win_sim.bin";
  const int64_t fd = sys_openat_ro(bin_path);
  if (fd < 0) {
    print_str("ERROR: cannot open /data/local/tmp/real_win_sim.bin\n");
    sys_exit_group(1);
  }

  // 1. Allocate 16KB page (RW) via mmap
  constexpr uint64_t kMapSize = 16384;
  void* code_buf = sys_mmap_rw(kMapSize);
  const int64_t nbytes = sys_read(static_cast<int>(fd), static_cast<char*>(code_buf), kMapSize);
  sys_close(static_cast<int>(fd));
  if (nbytes <= 0) {
    print_str("ERROR: failed to read machine code\n");
    sys_exit_group(2);
  }

  // 2. Flush D-cache/I-cache and enforce strict W^X (RW -> RX) via mprotect!
  flush_icache(code_buf, static_cast<uint64_t>(nbytes));
  if (sys_mprotect_rx(code_buf, kMapSize) != 0) {
    print_str("ERROR: mprotect(PROT_READ|PROT_EXEC) failed\n");
    sys_exit_group(3);
  }

  // 3. Jump directly into raw ARM64 machine code emitted by b0lt (ZERO external assembler!)
  using JitFn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t*);
  auto fn = reinterpret_cast<JitFn>(code_buf);

  constexpr uint64_t kIters = 50000000ull;
  (void)fn(0, 0, 2000000ull, g_shared_out); // warmup
  const uint64_t t0 = now_ns();
  const uint64_t ret = fn(0, 0, kIters, g_shared_out);
  const uint64_t dt = now_ns() - t0;

  print_str("=== b0lt-exec: Direct W^X mmap Execution (ZERO external assembler!) ===\n");
  print_str("  Loaded raw ARM64 code: ");
  print_u64(static_cast<uint64_t>(nbytes));
  print_str(" bytes -> mprotect(R-X) -> cpu");
  print_u64(topo.big_cpu);
  print_str("\n  50M iters time: ");
  print_u64(dt / 1000000ull);
  print_str(".");
  print_u64((dt / 100000ull) % 10ull);
  print_str(" ms | return=");
  print_u64(ret);
  print_str(" | *shared_out=");
  print_u64(g_shared_out[0]);
  print_str("\n=== DIRECT BINARY EXECUTION VERIFIED ===\n");
  sys_exit_group(0);
}
