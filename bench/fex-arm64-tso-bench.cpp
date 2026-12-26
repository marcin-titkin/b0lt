// Real Xiaomi 14T cpu4 (Cortex-A715 @ 3.20 GHz) benchmark executing
// actual upstream FEXCore Arm64JITCore machine code (TSO vs SafeTsoElisionPass).
#include "aarch64-runtime.hpp"

#include <stdint.h>

using namespace b0lt::rt;

namespace {

struct Particle {
  float x, y, z, vx, vy, vz, mass, drag;
};

extern "C" {
extern const uint8_t fex_jit_tso_blob[];
extern const uint8_t fex_jit_elided_blob[];
extern const uint8_t fex_rdata_blob[];
extern const uint64_t fex_rdata_size;

uint32_t invoke_fex_particle_jit(
    const void* jit_entry,
    void* state_frame,
    void* guest_sp,
    void* ras_ptr,
    void* shared_out,
    uint64_t n_steps,
    float dt);
}

inline void* sys_mmap_fixed(uint64_t addr, uint64_t len, uint64_t prot, uint64_t flags) {
  register uint64_t x0 asm("x0") = addr;
  register uint64_t x1 asm("x1") = len;
  register uint64_t x2 asm("x2") = prot;
  register uint64_t x3 asm("x3") = flags;
  register uint64_t x4 asm("x4") = static_cast<uint64_t>(-1);
  register uint64_t x5 asm("x5") = 0;
  register uint64_t x8 asm("x8") = 222; // __NR_mmap
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5), "r"(x8) : "memory");
  return reinterpret_cast<void*>(x0);
}

inline void print_fixed2(uint64_t hundredths) {
  print_u64(hundredths / 100);
  print_str(".");
  uint64_t rem = hundredths % 100;
  if (rem < 10) print_str("0");
  print_u64(rem);
}

alignas(64) uint8_t g_state_frame[8192];
alignas(64) uint8_t g_guest_stack[16384];
alignas(64) uint64_t g_ras[4];
alignas(64) Particle g_out_tso[8];
alignas(64) Particle g_out_elided[8];

uint32_t run_once(const uint8_t* blob, Particle* out, int steps) {
  uint64_t* sp = reinterpret_cast<uint64_t*>(g_guest_stack + sizeof(g_guest_stack) - 128);
  sp[0] = 0xDEAD0000ULL;
  g_ras[0] = 0xDEAD0000ULL;
  g_ras[1] = 0;
  return invoke_fex_particle_jit(
      blob + 4, g_state_frame, sp, g_ras, out, static_cast<uint64_t>(steps), 0.016f);
}

} // namespace

extern "C" void _start() {
  print_str("=== b0lt Stage 10: Real Upstream FEXCore Arm64JITCore Benchmark (Xiaomi 14T) ===\n");

  // 1. Pin to big core cpu4 (Cortex-A715 @ 3.20 GHz)
  const int pin_rc = pin_to_cpu(4);
  print_str("Pin cpu4 (Cortex-A715): rc=");
  print_u64(pin_rc == 0 ? 0 : 1);
  print_str("\n");

  // 2. Map PE32+ .rdata at canonical ImageBase 0x140000000 (+0x2000)
  // PROT_READ|PROT_WRITE = 3, MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED = 0x32
  void* base = sys_mmap_fixed(0x140000000ULL, 0x10000ULL, 3, 0x32);
  if (reinterpret_cast<uint64_t>(base) != 0x140000000ULL) {
    print_str("FAIL: mmap(0x140000000) failed\n");
    sys_exit_group(1);
  }
  uint8_t* dst = reinterpret_cast<uint8_t*>(0x140002000ULL);
  for (uint64_t i = 0; i < fex_rdata_size; ++i) {
    dst[i] = fex_rdata_blob[i];
  }

  // 3. Bit-exact correctness verification (TSO vs SafeTsoElision)
  const uint32_t crc_tso = run_once(fex_jit_tso_blob, g_out_tso, 500);
  const uint32_t crc_elided = run_once(fex_jit_elided_blob, g_out_elided, 500);
  bool mem_exact = (crc_tso == crc_elided);
  const uint8_t* p1 = reinterpret_cast<const uint8_t*>(g_out_tso);
  const uint8_t* p2 = reinterpret_cast<const uint8_t*>(g_out_elided);
  for (uint64_t i = 0; i < sizeof(g_out_tso); ++i) {
    if (p1[i] != p2[i]) mem_exact = false;
  }
  print_str("Correctness (500 steps): crc_tso=");
  print_u64(crc_tso);
  print_str(" crc_elided=");
  print_u64(crc_elided);
  print_str(mem_exact ? " [BIT-EXACT PASS]\n" : " [MISMATCH FAIL]\n");
  if (!mem_exact) {
    sys_exit_group(2);
  }

  // 4. DVFS warmup (~200 ms on cpu4 so Cortex-A715 boosts to 3.20 GHz)
  const uint64_t warm_start = now_ns();
  uint32_t sink = 0;
  while (now_ns() - warm_start < 200000000ULL) {
    sink ^= run_once(fex_jit_tso_blob, g_out_tso, 5000);
  }

  // 5. Interleaved A/B benchmark: 10 rounds, alternating order (TSO/Elided, Elided/TSO)
  constexpr int kRounds = 10;
  constexpr int kCallsPerRound = 20;
  constexpr int kStepsPerCall = 10000; // 200,000 physics steps = 1.6M particle updates / round
  uint64_t total_tso_ns = 0;
  uint64_t total_elided_ns = 0;

  for (int r = 0; r < kRounds; ++r) {
    uint64_t tso_ns = 0;
    uint64_t elided_ns = 0;
    if ((r & 1) == 0) {
      uint64_t t0 = now_ns();
      for (int c = 0; c < kCallsPerRound; ++c) sink ^= run_once(fex_jit_tso_blob, g_out_tso, kStepsPerCall);
      tso_ns = now_ns() - t0;

      uint64_t t1 = now_ns();
      for (int c = 0; c < kCallsPerRound; ++c) sink ^= run_once(fex_jit_elided_blob, g_out_elided, kStepsPerCall);
      elided_ns = now_ns() - t1;
    } else {
      uint64_t t1 = now_ns();
      for (int c = 0; c < kCallsPerRound; ++c) sink ^= run_once(fex_jit_elided_blob, g_out_elided, kStepsPerCall);
      elided_ns = now_ns() - t1;

      uint64_t t0 = now_ns();
      for (int c = 0; c < kCallsPerRound; ++c) sink ^= run_once(fex_jit_tso_blob, g_out_tso, kStepsPerCall);
      tso_ns = now_ns() - t0;
    }
    total_tso_ns += tso_ns;
    total_elided_ns += elided_ns;

    print_str("Round ");
    print_u64(static_cast<uint64_t>(r + 1));
    print_str(": TSO=");
    print_fixed2(tso_ns / 10000ULL);
    print_str(" ms | Elided=");
    print_fixed2(elided_ns / 10000ULL);
    print_str(" ms | speedup=");
    print_fixed2((tso_ns * 100ULL) / (elided_ns ? elided_ns : 1));
    print_str("x\n");
  }

  const uint64_t avg_tso_us = total_tso_ns / (kRounds * 1000ULL);
  const uint64_t avg_elided_us = total_elided_ns / (kRounds * 1000ULL);
  const uint64_t speedup_x100 = (total_tso_ns * 100ULL) / (total_elided_ns ? total_elided_ns : 1);
  // Effective FPS if 1 frame = 10,000 steps (1 call = 80,000 particle updates)
  const uint64_t fps_tso_x100 = (1000000000ULL * kCallsPerRound * kRounds * 100ULL) / (total_tso_ns ? total_tso_ns : 1);
  const uint64_t fps_elided_x100 = (1000000000ULL * kCallsPerRound * kRounds * 100ULL) / (total_elided_ns ? total_elided_ns : 1);

  print_str("--- SUMMARY (10 interleaved rounds on cpu4, sink=");
  print_u64(sink);
  print_str(") ---\n");
  print_str("Avg round: TSO=");
  print_fixed2(avg_tso_us / 10ULL);
  print_str(" ms | SafeTsoElision=");
  print_fixed2(avg_elided_us / 10ULL);
  print_str(" ms | Speedup=");
  print_fixed2(speedup_x100);
  print_str("x\n");
  print_str("Throughput: TSO=");
  print_fixed2(fps_tso_x100);
  print_str(" FPS | SafeTsoElision=");
  print_fixed2(fps_elided_x100);
  print_str(" FPS\n");

  sys_exit_group(0);
}
