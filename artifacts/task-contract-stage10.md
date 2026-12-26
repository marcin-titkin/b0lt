# Task Contract — Stage 10: FEXCore ARM64 JIT SafeTsoElision Verification & Real `cpu4` Benchmark

## Goal
Verify `SafeTsoElisionPass` soundness on general-purpose `RBP` usage (`TestRbpAsGeneralPurposeReg`), audit default `-O2` (no `/Oy-`) Windows PE32+ output, emit real upstream `FEXCore::CPU::Arm64JITCore` machine code (TSO baseline vs `SafeTsoElisionPass`), and benchmark wall-clock execution time on Xiaomi 14T `cpu4` (Cortex-A715 @ 3.20 GHz) with DVFS warmup and interleaved runs.

## Modified Areas
- `/home/marcin/projekty/FEX/FEXCore/Source/Interface/IR/Passes/SafeTsoElisionPass.cpp` (soundness fixes for `OP_POP` and mid-function `RBP` clobber)
- `/home/marcin/projekty/FEX/FEXCore/unittests/APITests/SafeTsoElisionTest.cpp` (`TestRbpAsGeneralPurposeReg`)
- `/home/marcin/projekty/b0lt/artifacts/SafeTsoElisionPass.{h,cpp}`, `artifacts/fex-safe-tso-elision.patch`, `artifacts/test-report.md`
- `/home/marcin/projekty/b0lt/bench/fex-arm64-tso-bench.cpp` (ARM64 `cpu4` benchmark runner executing real FEXCore-emitted ARM64 JIT blobs)

## Out of Scope
- Modifying `dev.b0lt.app` APK or PanVK integration
- Pushing to any remote repository

## Acceptance Criteria
1. `TestRbpAsGeneralPurposeReg` passes (0 elisions when `RBP` is GPR; mid-block `RBP` overwrite preserves TSO afterwards).
2. `fex_pe_tso_audit` reports honest numbers on default `-O2` (no `/Oy-`) and `-O2 -fno-omit-frame-pointer`.
3. Upstream `FEXCore` `Arm64JITCore` emits real ARM64 machine code for both `TSO` and `SafeTsoElision` variants (verified via `llvm-objdump` showing `ldapr`/`stlr` → `ldr`/`str`).
4. Xiaomi 14T `cpu4` benchmark runs with DVFS warmup + interleaved `TSO` vs `SafeTsoElision` passes, verifying bit-exact identical outputs and reporting real ms / FPS / speedup.
5. `ctest` in `b0lt` stays 100% green and `git diff --check` is clean.
