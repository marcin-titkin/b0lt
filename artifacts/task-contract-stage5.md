# Task Contract — Etap 5: Warstwa GPU Zero-Copy (DAC) i Multi-GPU ICD Selector

## 1. Cel zadania
Zaimplementować moduł graficzny `b0lt` (`src/gpu/`):
1. **Multi-GPU ICD Selector (`src/gpu/icd-selector.{hpp,cpp}`):** automatyczny dobór otwartego sterownika Vulkan ICD bez roota na podstawie węzłów jądra (`/dev/mali0` → `PanVK-kbase`, `/dev/kgsl-3d0` → `Mesa Turnip` z profilem `binsem`, Xclipse → `RADV-Xclipse`/OEM + BCn transcode).
2. **Direct Android Compositing — DAC Swapchain (`src/gpu/dac-swapchain.{hpp,cpp}`):** maszyna stanów puli buforów `AHardwareBuffer` (triple-buffering), obsługa trybów `DirectRender` (HWC Overlay) i `TrojanBlit` (fallback dla wadliwego gralloc/HWC), `fence-poll guard` oraz licznik opóźnień `VK_GOOGLE_display_timing` (średnia + 1%-low).
3. **Weryfikacja sprzętowa na telefonie:** potwierdzenie w natywnej binarce ARM64 otwarcia `/dev/mali0` (`O_RDWR`) bez roota na **Dimensity 8300-Ultra (Mali-G615)**.

## 2. Kryteria akceptacji
- `ctest` **7/7 PASS** (nowy `dac_gpu_test` weryfikuje dobór ICD dla Adreno/Mali/Xclipse, tryby DAC, przełączanie na `TrojanBlit`, fence-poll guard i metryki 1%-low).
- Natywny test na telefonie potwierdza dostęp do `/dev/mali0` bez roota.
- Pliki < 250 linii, 0 warningów, czysty `git diff --check`.
