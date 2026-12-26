# b0lt

**Rootless Android 16 research sandbox** for x86-64 Windows → ARM64 binary translation and userspace Vulkan GPU execution on unrooted MediaTek/Mali devices.

`b0lt` investigates two primary bottlenecks in running Windows x86-64 workloads natively on modern Android (API 36, 16 KB page alignment, strict W^X, SELinux `untrusted_app`):
1. **CPU (Memory Ordering Overhead):** Conservative static **Safe TSO Elision** (`SafeTsoElisionPass`) integrated into upstream [`FEXCore`](artifacts/fex-safe-tso-elision.patch) to eliminate redundant ARM64 memory barriers on provably non-escaping stack frames (`RBP`-relative SSE2/FP vector accesses).
2. **GPU (Userspace Vulkan 1.4 on Mali without Root):** In-process loading of 16 KB-aligned **Mesa `PanVK-kbase`** (`libvulkan_panfrost.so`) directly from a standard `untrusted_app` APK (`dev.b0lt.app`) over `/dev/mali0` CSF.

---

## Target Environment

| Component | Specification |
| --- | --- |
| **Device** | Xiaomi 14T (`2406APNFAG`, unrooted, stock bootloader/SELinux enforcing) |
| **Execution Context** | `u:r:untrusted_app:s0:c137,c257,c512,c768` (standard Android APK, no `INTERNET` permission) |
| **SoC / CPU** | MediaTek Dimensity 8300-Ultra (`mt6897`) — 4× Cortex-A510 + 3× Cortex-A715 @ 3.20 GHz + 1× Cortex-A715 @ 3.35 GHz (ARMv9, `FEAT_LRCPC2`, `LSE`, `LSE2`, `SVE2`) |
| **GPU** | ARM Mali-G615 MC6 (Valhall, `gpu_id=0xB8A31030`, CSF ABI v1.21) |
| **OS / Kernel** | Android 16 (API 36), Linux 6.1 GKI, 16 KB ELF alignment |

---

## 1. Upstream `FEXCore` `SafeTsoElisionPass` Results

ARMv8.4/v9 `FEAT_LRCPC2` (`LDAPR`/`STLR`) accelerates scalar GPR TSO accesses, but **SSE2/FP vector loads and stores** (`S`/`D`/`Q`) via frame-pointer-relative stack slots (`[RBP - off]`) force upstream `FEXCore` to emit full `dmb ish` / `dmb ishld` barriers on every loop iteration, stalling the Cortex-A715 out-of-order pipeline. `SafeTsoElisionPass` statically proves stack-local non-escape (including instruction-level `RBP` liveness and CFG clobber invalidation) and elides only provably local barriers while preserving all barriers on shared memory.

### Real Hardware Benchmark (`win_particle_physics`, `cpu4` Cortex-A715 @ 3.20 GHz)

Emitted with upstream `FEXCore::CPU::Arm64JITCore` (`SupportsRCPC`, `SupportsTSOImm9`, `SupportsAtomics`), pinned to `cpu4`, 200 ms DVFS warmup, 10 interleaved rounds (`200,000` physics steps = `1.6M` particle updates/round):

| Metric | Baseline `FEXCore` TSO | `FEXCore` + `SafeTsoElisionPass` | Delta / Speedup |
| --- | ---: | ---: | ---: |
| Emitted ARM64 JIT size | 1,216 B | 1,072 B | `-144 B` (`-11.8%`) |
| TSO barriers / ordered ops | 72 | 34 | `-38` (`-52.8%`) |
| Avg runtime (10 interleaved rounds) | 54.15 ms | 4.96 ms | **`10.91×` speedup** (`10.80×–11.04×`) |
| Effective throughput | 369.32 FPS | 4,030.60 FPS | **`10.91×`** |
| Bitwise correctness (500 steps) | `crc=4248177595` | `crc=4248177595` | **BIT-EXACT PASS** |

### Soundness & Verification Audit

- **PE32+ Compiler Flag Audit (`bench/big_win_game_engine.c`, `clang --target=x86_64-pc-windows-msvc`):**
  - Default `-O2` (without `/Oy-`): `+0.0%` elided on top of FEX's built-in `RSP` elision, `escapes=1` conservatively preserved.
  - `-O2 -fno-omit-frame-pointer` (`/Oy-` / SEH frame pointer): `+47.1%` additional TSO ops elided (`escapes=0`).
- **Upstream `FEXCore` Negative & Soundness Unit Tests (`fex_safe_tso_verify`):** **4/4 PASS**
  - `TestStackAndRdataElision` (5/6 elided), `TestStackEscapeConservatism` (0/2), `TestRegisterEscapeConservatism` (0/1), and `TestRbpAsGeneralPurposeReg` (GPR `RBP` elides `0/2`; mid-block `RBP` clobber elides `1/2`, preserving post-clobber TSO).
- **Host C++20 Test Suite (`ctest`):** **8/8 PASS**.

---

## 2. Rootless `PanVK-kbase` (Vulkan 1.4.370) in `dev.b0lt.app`

Inside a standard Android 16 `untrusted_app` (no root, no `adrenotools`, no network permissions):

- **`/dev/mali0` CSF v1.21 Kernel Handshake (raw AArch64 `svc #0` `ioctl`):**
  - `KBASE_IOCTL_VERSION_CHECK_CSF`: `rc=0`, `errno=0 (OK)`, `ver=1.21`
  - `KBASE_IOCTL_SET_FLAGS(0)`: `rc=0`, `errno=0 (OK)`
  - `KBASE_IOCTL_GET_GPUPROPS`: `rc=723 bytes`, `errno=0 (OK)`, `83` properties (`prod=0xB8A3`, `gpu_id=0xB8A31030`)
- **In-Process `PanVK-kbase` Vulkan 1.4 Execution (`libvulkan_panfrost.so`, Mesa 27.0.0-devel):**
  - Bundled uncompressed (`-0`, `zipalign -P 16`) in `lib/arm64-v8a/` and loaded via `dlopen` → `vk_icdGetInstanceProcAddr` by `android/jni/panvk-vulkan-bridge.cpp`.
  - Hardware GPU command submission + host-visible readback verified on **Mali-G615 MC6**: `api=1.4.370`, `fill=1024/1024 (0xB017CAFE)`, `submit=485 µs`.
- **In-App End-to-End Pipeline (`dev.b0lt.app`):**
  - Strict `W^X` (`mmap(RW)` → `mprotect(R-X)`): `PASS (ret=0xB017)`
  - `real_win_3d.exe` (100 frames, `cpu4` with 100 ms DVFS warmup): `TSO=772 FPS` → `Elided=1391 FPS` (**`1.80×`**), `chk=EXACT`, presented via zero-copy `ANativeWindow` DAC.
- **Standalone Driver Validation (`PanProbe v1.4.0` on the same device):** **49/49 PASS** (`0 fail`, `0 skip`), **DXVK `hard 56/56`**.

---

## Repository Structure

```text
b0lt/
├── android/          # Rootless Android 16 APK (dev.b0lt.app), JNI W^X/DAC/mali0 probe, PanVK Vulkan 1.4 bridge
├── artifacts/        # Upstream FEXCore patch (SafeTsoElisionPass.{h,cpp}, .patch), task contracts, test-report.md, screenshots
├── bench/            # Standalone ARM64 JIT benchmark runner, trampoline, and synthetic Windows PE32+ workloads
├── scripts/          # ADB device profiling utilities
└── src/              # Standalone b0lt C++20 AOT prototype (PE parser, x86-64 decoder, micro-IR, TSO elision, ARM64 emitter, disk cache, shadow page tracker, DAC)
```

---

## Building Host Tests

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

---

## Scope & Disclaimer

This repository is an **experimental systems research sandbox** built for studying binary translation memory-model optimizations and rootless userspace GPU drivers on Android. It contains **no proprietary drivers, firmware, cryptographic keys, or commercial game assets**; third-party binaries such as `libvulkan_panfrost.so` or `libFEXCore.a` are intentionally excluded from version control.

## License

Licensed under the [MIT License](LICENSE).
