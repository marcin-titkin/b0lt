# Task Contract — Stage 11: Rootless PanVK-kbase Vulkan 1.4 Execution Inside `dev.b0lt.app`

## Goal
Load `libvulkan_panfrost.so` (Mesa 27.0.0-devel PanVK-kbase) directly inside our 16 KB-aligned offline Android APK (`dev.b0lt.app`, `untrusted_app` SELinux context, zero network permissions), initialize Vulkan 1.4 on **ARM Mali-G615 MC6**, submit a real hardware GPU command buffer (`vkCmdFillBuffer` with `0xB017CAFE`) through `/dev/mali0` CSF, and verify CPU readback of GPU-written memory.

## Modified Areas
- `android/jni/libdl-stub.c` (link-time stub for `libdl.so`)
- `android/jni/panvk-vulkan-bridge.{hpp,cpp}` (standalone Vulkan 1.4 ICD loader + hardware GPU command submission & readback)
- `android/jni/b0lt-jni.cpp` (call `probe_panvk_vulkan()` in `probeUntrustedApp` + add 100 ms DVFS warmup before 100-frame 3D `.exe` benchmark)
- `android/build-apk.sh` (compile/link `panvk-vulkan-bridge.cpp` + `libdl.so`, bundle 16 KB-aligned `libvulkan_panfrost.so` if present)
- `artifacts/test-report.md`

## Out of Scope
- Committing the 31 MB binary `libvulkan_panfrost.so` into git
- Adding network permissions or external dependencies

## Acceptance Criteria
1. APK builds offline with `zipalign -c -P 16` PASS and `apksigner verify` PASS.
2. On Xiaomi 14T (`untrusted_app`, Android 16), `dev.b0lt.app` loads `libvulkan_panfrost.so`, reports `Mali-G615 MC6` and `Vulkan 1.4.370`.
3. Real hardware GPU command submission (`vkCmdFillBuffer(0xB017CAFE)` → `vkQueueSubmit` → `vkQueueWaitIdle` → `vkMapMemory`) verifies 1024/1024 dwords (`PASS`).
4. Existing W^X `mmap`, `/dev/mali0` `ioctl` probe, and live 3D DAC `SurfaceView` remain functional.
