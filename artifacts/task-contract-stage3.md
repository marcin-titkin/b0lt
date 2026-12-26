# Task Contract — Etap 3: Trwały Cache AOT (FOZ-style + LRU + SMC) i Topologia big.LITTLE

## 1. Cel zadania
1. Wdrożyć trwały, binarny cache AOT na dysk (`src/cache/aot-disk-cache.{hpp,cpp}`) wzorowany na FEX DiskCache (FOZ):
   - Kluczowanie `(SHA/FNV-64(PE), isa_profile_mask)` — automatyczna inwalidacja przy zmianie binarium lub ISA.
   - Sztywny limit pojemności z automatycznym usuwaniem najstarszych wpisów (LRU eviction, domyślnie 1 GB).
   - Jawne API unieważniania wpisu przy wykryciu kodu samomodyfikującego (`invalidate_on_smc`).
2. Wpiąć cache AOT w `b0lt-aot --pe <file.exe> --cache-dir <dir>` z pomiarem Cold Run (MISS) vs Warm Run (HIT).
3. Dodać dynamiczny detektor topologii `big.LITTLE` w `bench/aarch64-runtime.hpp` (odczyt `cpuinfo_max_freq` z sysfs na Androidzie) i zmierzyć na fizycznym Dimensity 8300-Ultra wydajność `pe_game_loop` na klastrach **Efficiency (Cortex-A510)** vs **Performance (Cortex-A715)** vs **Prime (Cortex-A715 3.35 GHz)**.

## 2. Kryteria akceptacji
- `ctest` **5/5 PASS** (nowy `aot_disk_cache_test` weryfikuje HIT/MISS, inwalidację ISA, inwalidację SMC i LRU eviction).
- Pomiar Cold vs Warm Run w `b0lt-aot` potwierdza działający cache na dysku.
- Pomiar na fizycznym telefonie potwierdza automatyczną klasyfikację rdzeni `cpu0–3` (LITTLE), `cpu4–6` (Big), `cpu7` (Prime) oraz realną różnicę wydajności między klastrami.
- 0 warningów kompilacji, czysty `git diff --check`, 100% offline.
