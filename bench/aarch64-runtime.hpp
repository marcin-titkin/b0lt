#pragma once

#include <stdint.h>

namespace b0lt::rt {

struct Timespec {
  int64_t tv_sec;
  int64_t tv_nsec;
};

inline int64_t sys_write(int fd, const char* buf, uint64_t len) {
  register int64_t x0 asm("x0") = fd;
  register const char* x1 asm("x1") = buf;
  register uint64_t x2 asm("x2") = len;
  register int64_t x8 asm("x8") = 64; // __NR_write
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
  return x0;
}

[[noreturn]] inline void sys_exit_group(int code) {
  register int64_t x0 asm("x0") = code;
  register int64_t x8 asm("x8") = 94; // __NR_exit_group
  asm volatile("svc #0" : : "r"(x0), "r"(x8) : "memory");
  __builtin_unreachable();
}

[[noreturn]] inline void sys_exit_thread(int code) {
  register int64_t x0 asm("x0") = code;
  register int64_t x8 asm("x8") = 93; // __NR_exit
  asm volatile("svc #0" : : "r"(x0), "r"(x8) : "memory");
  __builtin_unreachable();
}

inline uint64_t now_ns() {
  Timespec ts{};
  register int64_t x0 asm("x0") = 1; // CLOCK_MONOTONIC
  register Timespec* x1 asm("x1") = &ts;
  register int64_t x8 asm("x8") = 113; // __NR_clock_gettime
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x8) : "memory");
  return static_cast<uint64_t>(ts.tv_sec) * 1000000000ull +
         static_cast<uint64_t>(ts.tv_nsec);
}

inline int64_t pin_to_cpu(uint32_t cpu_id) {
  uint64_t mask = 1ull << cpu_id;
  register int64_t x0 asm("x0") = 0; // current thread
  register uint64_t x1 asm("x1") = sizeof(mask);
  register uint64_t* x2 asm("x2") = &mask;
  register int64_t x8 asm("x8") = 122; // __NR_sched_setaffinity
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
  return x0;
}

inline int64_t sys_openat_ro(const char* path) {
  register int64_t x0 asm("x0") = -100; // AT_FDCWD
  register const char* x1 asm("x1") = path;
  register int64_t x2 asm("x2") = 0;    // O_RDONLY
  register int64_t x3 asm("x3") = 0;
  register int64_t x8 asm("x8") = 56;   // __NR_openat
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x8) : "memory");
  return x0;
}

inline int64_t sys_openat_rw(const char* path) {
  register int64_t x0 asm("x0") = -100; // AT_FDCWD
  register const char* x1 asm("x1") = path;
  register int64_t x2 asm("x2") = 2;    // O_RDWR
  register int64_t x3 asm("x3") = 0;
  register int64_t x8 asm("x8") = 56;   // __NR_openat
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x8) : "memory");
  return x0;
}

inline int64_t sys_read(int fd, char* buf, uint64_t len) {
  register int64_t x0 asm("x0") = fd;
  register char* x1 asm("x1") = buf;
  register uint64_t x2 asm("x2") = len;
  register int64_t x8 asm("x8") = 63;   // __NR_read
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
  return x0;
}

inline void sys_close(int fd) {
  register int64_t x0 asm("x0") = fd;
  register int64_t x8 asm("x8") = 57;   // __NR_close
  asm volatile("svc #0" : "+r"(x0) : "r"(x8) : "memory");
}

struct BigLittleTopology {
  uint32_t little_cpu = 0;
  uint64_t little_khz = ~0ull;
  uint32_t big_cpu = 4;
  uint64_t big_khz = 0;
  uint32_t prime_cpu = 7;
  uint64_t prime_khz = 0;
  uint32_t cpu_count = 0;
};

// Reads /sys/devices/system/cpu/cpuN/cpufreq/cpuinfo_max_freq to classify LITTLE / Big / Prime.
inline BigLittleTopology detect_big_little_topology() {
  BigLittleTopology topo{};
  uint64_t freqs[16] = {0};
  for (uint32_t c = 0; c < 16; ++c) {
    char path[64] = "/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq";
    if (c < 10) {
      path[27] = static_cast<char>('0' + c);
    } else {
      break;
    }
    const int64_t fd = sys_openat_ro(path);
    if (fd < 0) continue;
    char buf[32] = {};
    const int64_t n = sys_read(static_cast<int>(fd), buf, sizeof(buf) - 1);
    sys_close(static_cast<int>(fd));
    if (n <= 0) continue;
    uint64_t khz = 0;
    for (int64_t i = 0; i < n && buf[i] >= '0' && buf[i] <= '9'; ++i) {
      khz = khz * 10 + static_cast<uint64_t>(buf[i] - '0');
    }
    if (khz > 0) {
      freqs[c] = khz;
      topo.cpu_count = c + 1;
      if (khz < topo.little_khz) { topo.little_khz = khz; topo.little_cpu = c; }
      if (khz > topo.prime_khz)  { topo.prime_khz = khz;  topo.prime_cpu = c; }
    }
  }
  // Pick a Performance (Big) core with freq > little_khz and <= prime_khz (prefer < prime_khz)
  for (uint32_t c = 0; c < topo.cpu_count; ++c) {
    if (freqs[c] > topo.little_khz && freqs[c] < topo.prime_khz) {
      topo.big_cpu = c;
      topo.big_khz = freqs[c];
      break;
    }
  }
  if (topo.big_khz == 0) {
    topo.big_cpu = topo.prime_cpu;
    topo.big_khz = topo.prime_khz;
  }
  return topo;
}

inline void print_str(const char* s) {
  uint64_t len = 0;
  while (s[len] != '\0') ++len;
  sys_write(1, s, len);
}

inline void print_u64(uint64_t v) {
  char buf[24];
  int pos = 23;
  buf[pos] = '\0';
  if (v == 0) {
    buf[--pos] = '0';
  } else {
    while (v > 0) {
      buf[--pos] = static_cast<char>('0' + (v % 10));
      v /= 10;
    }
  }
  print_str(&buf[pos]);
}

// Spawns a Linux thread using clone(CLONE_VM|CLONE_FS|CLONE_FILES|CLONE_SIGHAND|CLONE_THREAD).
inline int64_t spawn_thread(void* stack_top_aligned16, void (*entry)(void*), void* arg) {
  constexpr uint64_t kCloneFlags = 0x10f00ull;
  int64_t ret = 0;
  asm volatile(
      "mov x19, %2\n"
      "mov x20, %3\n"
      "mov x0, %4\n"
      "mov x1, %1\n"
      "mov x2, #0\n"
      "mov x3, #0\n"
      "mov x4, #0\n"
      "mov x8, #220\n" // __NR_clone
      "svc #0\n"
      "cbnz x0, 1f\n"
      "mov x0, x20\n"
      "blr x19\n"
      "mov x0, #0\n"
      "mov x8, #93\n"  // __NR_exit
      "svc #0\n"
      "1:\n"
      "mov %0, x0\n"
      : "=r"(ret)
      : "r"(stack_top_aligned16), "r"(entry), "r"(arg), "r"(kCloneFlags)
      : "x0", "x1", "x2", "x3", "x4", "x8", "x19", "x20", "x30", "memory");
  return ret;
}

} // namespace b0lt::rt
