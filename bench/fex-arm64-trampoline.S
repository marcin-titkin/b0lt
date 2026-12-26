// Clean AArch64 trampoline to invoke real upstream FEXCore Arm64JITCore blocks.
// Signature:
//   extern "C" uint32_t invoke_fex_particle_jit(
//       const void* jit_entry,   // x0 = block_begin + 4
//       void*       state_frame, // x1 -> x28 (FEX STATE)
//       void*       guest_sp,    // x2 -> x8  (guest RSP, [guest_sp] == 0xDEAD0000)
//       void*       ras_ptr,     // x3 -> x25 (FEX RAS: {0xDEAD0000, &ret_addr})
//       void*       shared_out,  // x4 -> x7  (Win64 RCX)
//       uint64_t    n_steps,     // x5 -> x5  (Win64 RDX)
//       float       dt);         // s0 -> s18 (Win64 XMM2 = FEX SRAFPR[2])

.text
.align 4
.global invoke_fex_particle_jit
.type invoke_fex_particle_jit, %function
invoke_fex_particle_jit:
    stp x29, x30, [sp, #-160]!
    mov x29, sp
    stp x19, x20, [sp, #16]
    stp x21, x22, [sp, #32]
    stp x23, x24, [sp, #48]
    stp x25, x26, [sp, #64]
    stp x27, x28, [sp, #80]
    stp d8,  d9,  [sp, #96]
    stp d10, d11, [sp, #112]
    stp d12, d13, [sp, #128]
    stp d14, d15, [sp, #144]

    // Patch RAS[1] with our exact return label address
    adr x15, .Lfex_jit_ret
    str x15, [x3, #8]

    // Set up FEXCore x64::SRA + STATE + RAS registers
    mov x16, x0          // jit_entry
    mov x28, x1          // STATE = CpuStateFrame*
    mov x8,  x2          // guest RSP
    mov x25, x3          // FEX Return Address Stack
    mov x7,  x4          // Win64 RCX = shared_out
    // x5 already holds Win64 RDX = n_steps
    fmov s18, s0         // Win64 XMM2 = dt (FEX SRAFPR[2] = v18)
    mov x4,  #0          // RAX = 0
    mov x6,  #0          // RBX = 0
    mov x9,  #0          // RBP = 0

    br x16

.align 4
.Lfex_jit_ret:
    // FEX returns RAX in x4 -> move uint32_t CRC to w0
    mov w0, w4

    ldp d14, d15, [sp, #144]
    ldp d12, d13, [sp, #128]
    ldp d10, d11, [sp, #112]
    ldp d8,  d9,  [sp, #96]
    ldp x27, x28, [sp, #80]
    ldp x25, x26, [sp, #64]
    ldp x23, x24, [sp, #48]
    ldp x21, x22, [sp, #32]
    ldp x19, x20, [sp, #16]
    ldp x29, x30, [sp], #160
    ret
