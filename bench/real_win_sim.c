#include <stdint.h>

// Real Windows 64-bit PE32+ (.exe) physics simulation compiled with Clang MSVC + lld-link.
// Uses volatile stack locals to model unoptimized / register-pressured x86-64 game code
// plus a shared output pointer (which MUST retain full x86-TSO ordering!).
uint64_t WinSimMain(uint64_t* shared_out, uint64_t iters) {
  volatile uint64_t pos_x = 17;
  volatile uint64_t pos_y = 31;
  volatile uint64_t vel_x = 3;
  volatile uint64_t vel_y = 5;

  for (uint64_t i = 0; i < iters; ++i) {
    uint64_t x = pos_x;
    uint64_t y = pos_y;
    uint64_t vx = vel_x + 13;
    uint64_t vy = vel_y + 29;
    x = x + vx;
    y = y + vy;
    vx = vx ^ y;
    pos_x = x;
    pos_y = y;
    vel_x = vx;
    vel_y = vy;
    *shared_out = x; // Shared memory write -> b0lt MUST keep TSO!
  }

  return pos_x + pos_y;
}
