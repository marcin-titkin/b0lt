# Architecture Decision Record (ADR) — b0lt

## ADR-001: Wybór eksperymentalnej ścieżki AOT + Safe TSO Elision nad ARM64EC + DAC
- **Data:** 2026-12-26
- **Status:** Zaakceptowane (do weryfikacji bramką Go/No-Go w Etapie 1)
- **Kontekst:** Analiza architektur 2024–2026 wykazała dwa czołowe kierunki eksperymentalne: (1) Dwustopniowy Rekompilator AOT + statyczna relaksacja TSO nad ARM64EC + DAC oraz (2) Wirtualizacja EL2 + parawirtualizowany sterownik WDDM → KGSL/DRM Native Context.
- **Decyzja:** Wybieramy ścieżkę **AOT + Safe TSO Elision nad ARM64EC + DAC**.
- **Uzasadnienie:**
  - Działa bez roota na 100% urządzeń Android (Snapdragon, Mali, Exynos), bez blokady firmware Qualcomm Gunyah.
  - Maksymalna wydajność na telefonie (brak narzutu 3–6 GB RAM i 24–64 GB dysku na pełny obraz Windows 11, najniższe opóźnienie ~3,2 ms przez DAC).
  - Pozwala na szybką, iteracyjną weryfikację tezy R&D w Etapie 1 przed integracją całego stosu.
- **Konsekwencje:** Nie obsługuje anti-cheatów ring-0 (Vanguard, EA AntiCheat, FACEIT); wymaga konserwatywnej analizy statycznej, aby nie wprowadzać wyścigów danych.

## ADR-002: C++20 jako język rdzenia R&D b0lt
- **Data:** 2026-12-26
- **Status:** Zaakceptowane
- **Kontekst:** Wybór między Rust a C++20 dla analizatora x86-64 CFG, passu Safe TSO Elision i generatora kodu AArch64.
- **Decyzja:** **C++20** (CMake, Clang/GCC lokalnie + Android NDK 27+ z wyrównaniem 16 KB dla ARM64).
- **Uzasadnienie:** Bezpośrednia kompatybilność ABI i kodu źródłowego z ekosystemem FEX-Emu (C++20) oraz natywnymi bibliotekami Android NDK / Vulkan DAC w Etapie 2.
