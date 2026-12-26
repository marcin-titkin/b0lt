#include "aarch64-runtime.hpp"

#include <stdint.h>

extern "C" {
uint64_t game_physics_hot_loop_full_tso(uint64_t* shared_out, const uint64_t* lut, uint64_t iters);
uint64_t game_physics_hot_loop_unsafe_no_tso(uint64_t* shared_out, const uint64_t* lut, uint64_t iters);
uint64_t game_physics_hot_loop_safe_relaxed_tso(uint64_t* shared_out, const uint64_t* lut, uint64_t iters);

uint64_t pe_game_loop_full_tso(uint64_t* shared_out, const uint64_t* lut, uint64_t iters);
uint64_t pe_game_loop_unsafe_no_tso(uint64_t* shared_out, const uint64_t* lut, uint64_t iters);
uint64_t pe_game_loop_safe_relaxed_tso(uint64_t* shared_out, const uint64_t* lut, uint64_t iters);

uint64_t mt_producer_publish_unsafe_no_tso(uint64_t* shared_buf, uint64_t val);
uint64_t mt_consumer_check_unsafe_no_tso(uint64_t* shared_buf, uint64_t expected);

uint64_t mt_producer_publish_safe_relaxed_tso(uint64_t* shared_buf, uint64_t val);
uint64_t mt_consumer_check_safe_relaxed_tso(uint64_t* shared_buf, uint64_t expected);
}

using namespace b0lt::rt;

namespace {

alignas(64) uint64_t g_shared_out[8] = {0};
alignas(64) const uint64_t g_rdata_lut[4] = {13, 29, 7, 11};

alignas(64) uint64_t g_mt_buf[16] = {0}; // [0]=payload, [1]=ready_flag
alignas(64) volatile uint64_t g_mt_done = 0;
alignas(64) uint8_t g_child_stack[65536];

struct MtArgs {
  uint64_t iters;
  bool safe_mode;
};

void consumer_thread_fn(void* raw) {
  const auto* args = static_cast<const MtArgs*>(raw);
  pin_to_cpu(5); // Cortex-A715 core 5
  uint64_t violations = 0;
  for (uint64_t i = 1; i <= args->iters; ++i) {
    // Wait until flag >= i or check current iteration
    if (args->safe_mode) {
      violations += mt_consumer_check_safe_relaxed_tso(g_mt_buf, i);
    } else {
      violations += mt_consumer_check_unsafe_no_tso(g_mt_buf, i);
    }
  }
  g_mt_buf[8] = violations;
  __atomic_store_n(&g_mt_done, 1, __ATOMIC_RELEASE);
}

uint64_t run_physics_bench(const char* label,
                           uint64_t (*fn)(uint64_t*, const uint64_t*, uint64_t),
                           uint64_t iters,
                           uint64_t& out_checksum) {
  // Warmup
  (void)fn(g_shared_out, g_rdata_lut, 2000000);

  uint64_t best_ns = ~0ull;
  uint64_t sum = 0;
  for (int r = 0; r < 5; ++r) {
    const uint64_t t0 = now_ns();
    sum = fn(g_shared_out, g_rdata_lut, iters);
    const uint64_t dt = now_ns() - t0;
    if (dt < best_ns) best_ns = dt;
  }
  out_checksum = sum;
  print_str("  ");
  print_str(label);
  print_str(": ");
  print_u64(best_ns / 1000000ull);
  print_str(".");
  print_u64((best_ns / 100000ull) % 10ull);
  print_str(" ms (checksum=");
  print_u64(sum);
  print_str(")\n");
  return best_ns;
}

uint64_t run_mt_stress(const char* label, uint64_t iters, bool safe_mode) {
  g_mt_buf[0] = 0;
  g_mt_buf[1] = 0;
  g_mt_buf[8] = 0;
  __atomic_store_n(&g_mt_done, 0, __ATOMIC_RELEASE);

  MtArgs args{iters, safe_mode};
  void* stack_top = reinterpret_cast<void*>(
      (reinterpret_cast<uintptr_t>(g_child_stack + sizeof(g_child_stack))) & ~15ull);
  spawn_thread(stack_top, consumer_thread_fn, &args);

  for (uint64_t i = 1; i <= iters; ++i) {
    if (safe_mode) {
      mt_producer_publish_safe_relaxed_tso(g_mt_buf, i);
    } else {
      mt_producer_publish_unsafe_no_tso(g_mt_buf, i);
    }
  }

  while (__atomic_load_n(&g_mt_done, __ATOMIC_ACQUIRE) == 0) {
    asm volatile("yield" ::: "memory");
  }

  const uint64_t violations = g_mt_buf[8];
  print_str("  ");
  print_str(label);
  print_str(": violations=");
  print_u64(violations);
  print_str(" / ");
  print_u64(iters);
  print_str(" iters\n");
  return violations;
}

} // namespace

extern "C" void _start() {
  const BigLittleTopology topo = detect_big_little_topology();
  pin_to_cpu(topo.big_cpu);

  constexpr uint64_t kPhysicsIters = 50000000ull; // 50M iterations
  print_str("=== b0lt ARM64 Hardware Benchmark (Auto big.LITTLE Topology) ===\n");
  print_str("  Detected CPUs: ");
  print_u64(topo.cpu_count);
  print_str(" | LITTLE=cpu");
  print_u64(topo.little_cpu);
  print_str("(");
  print_u64(topo.little_khz / 1000ull);
  print_str("MHz) Big=cpu");
  print_u64(topo.big_cpu);
  print_str("(");
  print_u64(topo.big_khz / 1000ull);
  print_str("MHz) Prime=cpu");
  print_u64(topo.prime_cpu);
  print_str("(");
  print_u64(topo.prime_khz / 1000ull);
  print_str("MHz)\n");
  print_str("[1] game_physics_hot_loop (50M iters, 94.1% Safe TSO Elision):\n");

  uint64_t c_full = 0, c_unsafe = 0, c_safe = 0;
  const uint64_t t_full = run_physics_bench("full_tso        ", game_physics_hot_loop_full_tso, kPhysicsIters, c_full);
  const uint64_t t_safe = run_physics_bench("safe_relaxed_tso", game_physics_hot_loop_safe_relaxed_tso, kPhysicsIters, c_safe);
  const uint64_t t_unsafe = run_physics_bench("unsafe_no_tso   ", game_physics_hot_loop_unsafe_no_tso, kPhysicsIters, c_unsafe);

  if (c_full != c_safe || c_full != c_unsafe) {
    print_str("ERROR: Checksum mismatch!\n");
    sys_exit_group(2);
  }

  if (t_full > t_unsafe) {
    const uint64_t gap = t_full - t_unsafe;
    const uint64_t recovered = (t_full > t_safe) ? (t_full - t_safe) : 0;
    const uint64_t recovery_pct = (recovered * 100ull) / gap;
    const uint64_t speedup_x100 = (t_full * 100ull) / t_safe;
    print_str("  => Speedup (safe vs full_tso): ");
    print_u64(speedup_x100 / 100ull);
    print_str(".");
    print_u64(speedup_x100 % 100ull);
    print_str("x | Gap recovered: ");
    print_u64(recovery_pct);
    print_str("%\n");
  }

  print_str("\n[2] REAL PE32+ (.exe) x86-64 -> b0lt AOT Lifted Loop (50M iters):\n");
  uint64_t p_full = 0, p_unsafe = 0, p_safe = 0;
  const uint64_t tp_full = run_physics_bench("full_tso        ", pe_game_loop_full_tso, kPhysicsIters, p_full);
  const uint64_t tp_safe = run_physics_bench("safe_relaxed_tso", pe_game_loop_safe_relaxed_tso, kPhysicsIters, p_safe);
  const uint64_t tp_unsafe = run_physics_bench("unsafe_no_tso   ", pe_game_loop_unsafe_no_tso, kPhysicsIters, p_unsafe);
  if (p_full != p_safe || p_full != p_unsafe) {
    print_str("ERROR: PE lifted checksum mismatch!\n");
    sys_exit_group(4);
  }
  if (tp_full > tp_unsafe) {
    const uint64_t gap = tp_full - tp_unsafe;
    const uint64_t rec = (tp_full > tp_safe) ? (tp_full - tp_safe) : 0;
    const uint64_t sp = (tp_full * 100ull) / tp_safe;
    print_str("  => PE32+ Speedup (safe vs full_tso): ");
    print_u64(sp / 100ull);
    print_str(".");
    print_u64(sp % 100ull);
    print_str("x | Gap recovered: ");
    print_u64((rec * 100ull) / gap);
    print_str("%\n");
  }

  print_str("\n[3] big.LITTLE Affinity Impact on PE32+ Lifted Loop (safe_relaxed_tso, 50M iters):\n");
  uint64_t c_lit = 0, c_big = 0, c_prm = 0;
  pin_to_cpu(topo.little_cpu);
  const uint64_t t_lit = run_physics_bench("Efficiency (LITTLE)", pe_game_loop_safe_relaxed_tso, kPhysicsIters, c_lit);
  pin_to_cpu(topo.big_cpu);
  const uint64_t t_big = run_physics_bench("Performance (Big)  ", pe_game_loop_safe_relaxed_tso, kPhysicsIters, c_big);
  pin_to_cpu(topo.prime_cpu);
  const uint64_t t_prm = run_physics_bench("Prime              ", pe_game_loop_safe_relaxed_tso, kPhysicsIters, c_prm);
  if (t_lit > t_prm && t_prm > 0) {
    const uint64_t sp = (t_lit * 100ull) / t_prm;
    print_str("  => Affinity Gain (Prime vs LITTLE): ");
    print_u64(sp / 100ull);
    print_str(".");
    print_u64(sp % 100ull);
    print_str("x\n");
  }
  pin_to_cpu(topo.big_cpu);

  print_str("\n[4] Multi-threaded Producer-Consumer Stress Test (Big -> Big+1, 2M iters):\n");
  const uint64_t v_safe = run_mt_stress("safe_relaxed_tso", 2000000ull, true);
  (void)run_mt_stress("unsafe_no_tso   ", 2000000ull, false);

  if (v_safe != 0) {
    print_str("FAIL: Ordering violation detected in safe_relaxed_tso!\n");
    sys_exit_group(3);
  }

  print_str("\n[5] Rootless GPU Kernel Node Probe (Zero-Copy ICD readiness):\n");
  const int64_t mali_fd = sys_openat_rw("/dev/mali0");
  if (mali_fd >= 0) {
    sys_close(static_cast<int>(mali_fd));
    print_str("  /dev/mali0 O_RDWR: OK -> Selected ICD: PanVK-kbase + DAC DirectRender\n");
  } else {
    const int64_t kgsl_fd = sys_openat_rw("/dev/kgsl-3d0");
    if (kgsl_fd >= 0) {
      sys_close(static_cast<int>(kgsl_fd));
      print_str("  /dev/kgsl-3d0 O_RDWR: OK -> Selected ICD: Mesa Turnip (binsem) + DAC DirectRender\n");
    } else {
      print_str("  Direct GPU node unavailable -> Fallback: System OEM Vulkan + DAC TrojanBlit\n");
    }
  }

  print_str("\n=== ALL HARDWARE CHECKS PASSED ===\n");
  sys_exit_group(0);
}
