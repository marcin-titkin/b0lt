#include "x86-64-decoder.hpp"
#include "../pe/pe-builder.hpp"
#include "../tso/tso-elision-pass.hpp"

#include <cassert>
#include <iostream>

using namespace b0lt::pe;
using namespace b0lt::decode;
using namespace b0lt::tso;

int main() {
  // Real x86-64 machine code for a game-style hot loop:
  //   sub rsp, 32                   ; 48 83 EC 20
  //   mov eax, 17                   ; B8 11 00 00 00
  //   mov [rsp+0], rax              ; 48 89 04 24
  //   mov [rsp+8], rax              ; 48 89 44 24 08
  //   xor ecx, ecx                  ; 31 C9
  // loop (offset 20):
  //   mov r8, [rsp+0]               ; 4C 8B 04 24
  //   mov r9, [rsp+8]               ; 4C 8B 44 24 08
  //   mov r10, [rip + disp_rdata]   ; 4C 8B 15 XX XX XX XX  (points to .rdata RVA 0x2000!)
  //   add r8, r10                   ; 4D 01 D0
  //   add r9, r8                    ; 4D 01 C1
  //   mov [rsp+0], r8               ; 4C 89 04 24
  //   mov [rsp+8], r9               ; 4C 89 44 24 08
  //   mov [rdi+0], r8               ; 4C 89 07              (shared output -> KEEP TSO!)
  //   add rcx, 1                    ; 48 83 C1 01
  //   cmp rcx, rdx                  ; 48 39 D1
  //   jl loop                       ; 7C D3
  //   mov rax, [rsp+0]              ; 48 8B 04 24
  //   add rsp, 32                   ; 48 83 C4 20
  //   ret                           ; C3
  // Next RIP after r10 load is 0x1000 + 20 + 4 + 5 + 7 = 0x1024; disp = 0x2000 - 0x1024 = 0x0FDC
  std::vector<uint8_t> code = {
      0x48, 0x83, 0xEC, 0x20,
      0xB8, 0x11, 0x00, 0x00, 0x00,
      0x48, 0x89, 0x04, 0x24,
      0x48, 0x89, 0x44, 0x24, 0x08,
      0x31, 0xC9,
      // loop at offset 20 (RVA 0x1014):
      0x4C, 0x8B, 0x04, 0x24,
      0x4C, 0x8B, 0x4C, 0x24, 0x08,
      0x4C, 0x8B, 0x15, 0xDC, 0x0F, 0x00, 0x00,
      0x4D, 0x01, 0xD0,
      0x4D, 0x01, 0xC1,
      0x4C, 0x89, 0x04, 0x24,
      0x4C, 0x89, 0x4C, 0x24, 0x08,
      0x4C, 0x89, 0x07,
      0x48, 0x83, 0xC1, 0x01,
      0x48, 0x39, 0xD1,
      0x7C, 0xD5, // rel8 = 20 - 63 = -43 = 0xD5
      0x48, 0x8B, 0x04, 0x24,
      0x48, 0x83, 0xC4, 0x20,
      0xC3,
  };
  std::vector<uint8_t> rdata = {0x0D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

  const auto pe_bytes = build_minimal_pe64(code, rdata);
  const auto parsed = parse_pe64(pe_bytes);
  assert(parsed.ok);

  auto dec = decode_pe64_function(parsed.image, "pe_lifted_loop");
  assert(dec.ok);
  assert(dec.function.stack_frame_bytes == 32);
  assert(dec.function.blocks.size() == 3);

  const auto stats = run_safe_tso_elision(dec.function);
  assert(dec.function.blocks[1].is_loop_header);
  assert(stats.total_mem_ops == 9);
  assert(stats.relaxed_stack_local == 7);
  assert(stats.relaxed_readonly == 1);
  assert(stats.kept_shared_or_escaped == 1);

  std::cout << "[PASS] x86-64-decoder.test (PE32+ -> x86-64 decode -> Safe TSO Elision: "
            << stats.elision_percent() << "% relaxed)\n";
  return 0;
}
