#include <stdint.h>

int _fltused = 1;

// Read-only lookup tables in .rdata (typical game engine constants)
static const float kSinLut[16] = {
  0.0000f, 0.3827f, 0.7071f, 0.9239f, 1.0000f, 0.9239f, 0.7071f, 0.3827f,
  0.0000f, -0.3827f, -0.7071f, -0.9239f, -1.0000f, -0.9239f, -0.7071f, -0.3827f
};

static const uint32_t kCrcLut[16] = {
  0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
  0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
  0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
  0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu
};

typedef struct {
  float m[16];
} Mat4;

typedef struct {
  float x, y, z, vx, vy, vz, mass, drag;
} Particle;

// 1. Matrix 4x4 SSE2 transform with stack-local scratch matrix + .rdata constants
__attribute__((noinline))
float win_mat4_skinning(const float* in_verts, float* out_verts, int count, int angle_idx) {
  Mat4 local_m;
  float s = kSinLut[angle_idx & 15];
  float c = kSinLut[(angle_idx + 4) & 15];
  for (int i = 0; i < 16; ++i) local_m.m[i] = 0.0f;
  local_m.m[0] = c;  local_m.m[1] = -s;
  local_m.m[4] = s;  local_m.m[5] = c;
  local_m.m[10] = 1.0f; local_m.m[15] = 1.0f;

  float acc = 0.0f;
  for (int i = 0; i < count; ++i) {
    float x = in_verts[i * 4 + 0];
    float y = in_verts[i * 4 + 1];
    float z = in_verts[i * 4 + 2];
    float nx = x * local_m.m[0] + y * local_m.m[1] + z * local_m.m[2];
    float ny = x * local_m.m[4] + y * local_m.m[5] + z * local_m.m[6];
    float nz = x * local_m.m[8] + y * local_m.m[9] + z * local_m.m[10];
    out_verts[i * 4 + 0] = nx;
    out_verts[i * 4 + 1] = ny;
    out_verts[i * 4 + 2] = nz;
    acc += nx + ny + nz;
  }
  return acc;
}

// 2. Particle physics step with heavy stack-local struct traffic
__attribute__((noinline))
uint32_t win_particle_physics(Particle* shared_out, int n, float dt) {
  Particle local_buf[8];
  uint32_t crc = 0xFFFFFFFFu;
  for (int i = 0; i < 8; ++i) {
    local_buf[i].x = (float)i * 0.5f;
    local_buf[i].y = (float)i * 1.25f;
    local_buf[i].z = 1.0f;
    local_buf[i].vx = kSinLut[i & 15];
    local_buf[i].vy = kSinLut[(i + 4) & 15];
    local_buf[i].vz = -0.1f;
    local_buf[i].mass = 1.0f + (float)i * 0.1f;
    local_buf[i].drag = 0.99f;
  }
  for (int step = 0; step < n; ++step) {
    for (int i = 0; i < 8; ++i) {
      local_buf[i].vx *= local_buf[i].drag;
      local_buf[i].vy = (local_buf[i].vy - 9.81f * dt) * local_buf[i].drag;
      local_buf[i].x += local_buf[i].vx * dt;
      local_buf[i].y += local_buf[i].vy * dt;
      uint32_t idx = ((uint32_t)(int)local_buf[i].x ^ crc) & 15u;
      crc = (crc >> 4) ^ kCrcLut[idx];
    }
  }
  for (int i = 0; i < 8; ++i) {
    shared_out[i] = local_buf[i];
  }
  return crc;
}

// 3. Deliberate stack-pointer escape into shared queue (MUST preserve TSO!)
__attribute__((noinline))
uint64_t win_escaped_job_submit(volatile uint64_t** shared_slot, uint64_t seed) {
  volatile uint64_t local_job[4];
  local_job[0] = seed;
  local_job[1] = seed ^ 0x55AAu;
  *shared_slot = &local_job[0]; // ESCAPE!
  return local_job[0] + local_job[1];
}

// Entrypoint linking all subsystems so lld-link keeps all functions in .text
uint64_t win_engine_entry(float* in_v, float* out_v, Particle* parts, volatile uint64_t** slot) {
  float a = win_mat4_skinning(in_v, out_v, 16, 3);
  uint32_t b = win_particle_physics(parts, 4, 0.016f);
  uint64_t c = win_escaped_job_submit(slot, (uint64_t)b);
  return c + (uint64_t)(int)a;
}
