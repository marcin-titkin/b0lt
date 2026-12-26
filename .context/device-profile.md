# Target Device Profile — b0lt (Etap 0)

Zebrane przez `scripts/adb-probe.sh` (2026-12-26):

- **Model:** `2406APNFAG` (MediaTek `mt6897` — Dimensity 8300-Ultra)
- **OS:** Android 16 (API 36)
- **Kernel:** `6.1.157-android14-11` (GKI 6.1, aarch64)
  - `/dev/ntsync`: brak (GKI 6.1 → używamy `fsync` / `futex_waitv`)
- **Page Size:** `4096` (4 KB) — buildy NDK i tak utrzymujemy z wyrównaniem 16 KB (`-Wl,-z,max-page-size=16384`) pod przyszłą zgodność.
- **CPU Topologia (big.LITTLE 1+3+4):**
  - Efficiency (`cpu0–cpu3`): 2.20 GHz (Cortex-A510)
  - Performance (`cpu4–cpu6`): 3.20 GHz (Cortex-A715)
  - Prime (`cpu7`): 3.35 GHz (Cortex-A715)
- **Kluczowe rozszerzenia ISA (ARMv9):**
  - `atomics` (FEAT_LSE), `uscat` (FEAT_LSE2 — 16B granul atomowości)
  - `lrcpc` (FEAT_LRCPC), `ilrcpc` (FEAT_LRCPC2 — szybkie load-acquire PC)
  - `flagm`, `flagm2` (FEAT_FlagM/2 — sprzętowe wsparcie konwersji flag x86)
  - `sve`, `sve2`, `aes`, `pmull`, `sha1/2/3/512`, `frint`, `jscvt`, `bti`, `paca`
- **GPU:** `ARM Mali-G615 MC6` (Valhall)
  - `/dev/mali0`: `crw-rw-rw-` (**dostępny bezpośrednio bez roota!** → idealny pod **PanVK-kbase** w Etapie 2)
  - Sterownik OEM: OpenGL ES 3.2 `v1.r44p1` (wymaga PanVK-kbase lub transkodowania BCn dla gier D3D).
