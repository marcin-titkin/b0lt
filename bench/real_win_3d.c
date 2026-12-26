#include <stdint.h>

int _fltused = 1; // Required by Windows MSVC ABI when linking freestanding FP code without CRT

// Real Windows 64-bit PE32+ (.exe) 3D Sphere Shader / Raytracer (SSE2 float32 + integer).
// Renders a 256x256 RGB24 frame into out_rgb (shared framebuffer -> MUST keep TSO!)
// while keeping per-pixel ray/normal/lighting math in stack locals (relaxed by b0lt!).
uint64_t WinRender3D(uint8_t* out_rgb, uint64_t width, uint64_t height) {
  uint64_t checksum = 0;
  uint64_t idx = 0;
  volatile float inv_w = 1.0f / 128.0f;
  volatile float light_x = 0.57735f;
  volatile float light_y = 0.57735f;
  volatile float light_z = 0.57735f;

  for (uint64_t py = 0; py < height; ++py) {
    for (uint64_t px = 0; px < width; ++px) {
      volatile float nx = ((float)(int64_t)px - 128.0f) * inv_w;
      volatile float ny = (128.0f - (float)(int64_t)py) * inv_w;
      volatile float r2 = nx * nx + ny * ny;

      uint64_t r = 20, g = 30, b = 55; // Deep sky background
      if (r2 < 0.72f) {
        // Approximate hemisphere z = sqrt(0.72 - r2) via 2 Newton-Raphson steps (pure SSE2)
        volatile float d = 0.72f - r2;
        volatile float z = 0.5f + 0.5f * d;
        z = 0.5f * (z + d / z);
        z = 0.5f * (z + d / z);

        volatile float ndotl = nx * light_x + ny * light_y + z * light_z;
        if (ndotl < 0.08f) {
          ndotl = 0.08f;
        }
        int64_t shade = (int64_t)(ndotl * 255.0f);
        if (shade > 255) shade = 255;
        r = (uint64_t)shade;
        g = (uint64_t)(shade >> 1) + 40;
        b = (uint64_t)(shade >> 2) + 80;
        if (g > 255) g = 255;
        if (b > 255) b = 255;
      }

      out_rgb[idx + 0] = (uint8_t)r;
      out_rgb[idx + 1] = (uint8_t)g;
      out_rgb[idx + 2] = (uint8_t)b;
      checksum += r + g + b;
      idx += 3;
    }
  }
  return checksum;
}
