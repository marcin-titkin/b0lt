#include "aarch64-runtime.hpp"
#include <stdint.h>

// Windows MSVC x64 ABI: arg0 (shared_out) = RCX -> x3, arg1 (iters) = RDX -> x2
extern "C" {
uint64_t real_win_sim_full_tso(uint64_t a0, uint64_t a1, uint64_t iters, uint64_t* shared_out);
uint64_t real_win_sim_safe_relaxed_tso(uint64_t a0, uint64_t a1, uint64_t iters, uint64_t* shared_out);
uint64_t real_win_sim_unsafe_no_tso(uint64_t a0, uint64_t a1, uint64_t iters, uint64_t* shared_out);
}

using namespace b0lt::rt;

namespace {

alignas(64) uint64_t g_shared_out[4] = {0};

uint64_t bench_one(const char* name,
                   uint64_t (*fn)(uint64_t, uint64_t, uint64_t, uint64_t*),
                   uint64_t iters,
                   uint64_t& out_res) {
  (void)fn(0, 0, 2000000ull, g_shared_out);
  uint64_t best = ~0ull;
  uint64_t r = 0;
  for (int i = 0; i < 5; ++i) {
    const uint64_t t0 = now_ns();
    r = fn(0, 0, iters, g_shared_out);
    const uint64_t dt = now_ns() - t0;
    if (dt < best) best = dt;
  }
  out_res = r;
  print_str("  ");
  print_str(name);
  print_str(": ");
  print_u64(best / 1000000ull);
  print_str(".");
  print_u64((best / 100000ull) % 10ull);
  print_str(" ms | return=");
  print_u64(r);
  print_str(" | *shared_out=");
  print_u64(g_shared_out[0]);
  print_str("\n");
  return best;
}

} // namespace

extern "C" void _start() {
  const BigLittleTopology topo = detect_big_little_topology();
  pin_to_cpu(topo.big_cpu);

  constexpr uint64_t kIters = 50000000ull;
  print_str("=== b0lt Real Windows .exe (Clang MSVC -> PE32+ -> ARM64) ===\n");
  print_str("  Running on Big core cpu");
  print_u64(topo.big_cpu);
  print_str(" (");
  print_u64(topo.big_khz / 1000ull);
  print_str(" MHz), 50M iterations:\n");

  uint64_t r_full = 0, r_safe = 0, r_unsafe = 0;
  const uint64_t t_full = bench_one("full_tso        ", real_win_sim_full_tso, kIters, r_full);
  const uint64_t t_safe = bench_one("safe_relaxed_tso", real_win_sim_safe_relaxed_tso, kIters, r_safe);
  const uint64_t t_unsafe = bench_one("unsafe_no_tso   ", real_win_sim_unsafe_no_tso, kIters, r_unsafe);

  if (r_full != r_safe || r_full != r_unsafe) {
    print_str("FAIL: Return value mismatch!\n");
    sys_exit_group(2);
  }
  if (t_full > t_unsafe && t_safe > 0) {
    const uint64_t gap = t_full - t_unsafe;
    const uint64_t rec = (t_full > t_safe) ? (t_full - t_safe) : 0;
    const uint64_t sp = (t_full * 100ull) / t_safe;
    print_str("  => Real .exe Speedup (safe vs full_tso): ");
    print_u64(sp / 100ull);
    print_str(".");
    print_u64(sp % 100ull);
    print_str("x | Gap recovered: ");
    print_u64((rec * 100ull) / gap);
    print_str("%\n");
  }
  print_str("=== REAL WINDOWS .EXE VERIFIED ON ARM64 ===\n");
  sys_exit_group(0);
}
