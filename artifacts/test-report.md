# Test & Benchmark Report — b0lt (Etap 0 & Etap 1 PoC)

**Data:** 2026-12-26  
**Urządzenie testowe:** `2406APNFAG` (MediaTek `mt6897` Dimensity 8300-Ultra, Android 16 API 36, Linux GKI 6.1.157, Cortex-A715 `cpu4`/`cpu5`, ARMv8.4+ `FEAT_LRCPC2` + `FEAT_LSE2`)  
**Binarka testowa:** `/home/marcin/projekty/b0lt/build/b0lt_arm64_bench` (8 472 B, ELF64 AArch64, statyczna, wyrównana do 16 KB `-z max-page-size=16384`, bez roota)

---

## 1. Testy jednostkowe (Host C++20 / CTest)

| Test | Wynik | Zweryfikowane niezmienniki |
| :--- | :--- | :--- |
| `tso_elision_pass_test` | **PASS** | 100% relaksacji dla lokalnego stosu + `.rdata`; zachowanie TSO dla uciekającego slotu stosu (`CallExternal`); zero relaksacji dla sterty/shared i atomików |
| `aarch64_emitter_test` | **PASS** | Poprawna emisja `ldapur`/`stlur` (`FullTso`), `ldr`/`str` (`UnsafeNoTso`) i selektywnej mieszanki (`SafeRelaxedTso`) |

---

## 2. Statystyka analizy Safe TSO Elision (`b0lt-aot`)

| Funkcja | Operacje pamięci | Relaksacja (stos) | Relaksacja (`.rdata`) | Zachowane TSO (shared) | Redukcja barier TSO |
| :--- | :---: | :---: | :---: | :---: | :---: |
| `game_physics_hot_loop` | 17 | 14 | 2 | 1 | **94,1%** |
| `mt_producer_publish` | 4 | 2 | 0 | 2 | **50,0%** |
| `mt_consumer_check` | 2 | 0 | 0 | 2 | **0,0%** |

---

## 3. Pomiary na fizycznym sprzęcie ARM64 (Cortex-A715, `cpu4`, 50 mln iteracji)

Benchmark porównuje dokładny kod wygenerowany przez `b0lt-aot` dla `game_physics_hot_loop` (najlepszy z 5 przebiegów po rozgrzewce 2 mln iteracji):

| Tryb emisji | Czas wykonania | Checksum | Przyspieszenie vs `full_tso` | Odzyskana luka wydajności |
| :--- | :---: | :---: | :---: | :---: |
| `full_tso` (`ldapur`/`stlur` — LRCPC2) | **211,1 ms** | `15608741761882735760` | 1,00× (baseline) | 0% |
| **`safe_relaxed_tso` (b0lt)** | **131,5 ms** | `15608741761882735760` | **1,60×** | **93%** |
| `unsafe_no_tso` (`ldr`/`str` wszędzie) | **126,2 ms** | `15608741761882735760` | 1,67× | 100% (niebezpieczny) |

### Stress-test wielowątkowy (`cpu4` → `cpu5`, 2 000 000 iteracji)
- `safe_relaxed_tso`: **0 naruszeń spójności / 2 000 000 iteracji** ✅
- `unsafe_no_tso`: 0 naruszeń w tym przebiegu (brak gwarancji spójności na słabym ARM64).

---

## 4. Decyzja bramki Go / No-Go (Task Contract Etap 1)

| Kryterium kontraktu | Wymagane | Osiągnięte | Status |
| :--- | :---: | :---: | :---: |
| Redukcja barier TSO w gorącej pętli | ≥ 70% | **94,1%** | **GO** |
| Odzyskana luka wydajności na fizycznym ARM64 | ≥ 60% | **93%** (1,60× speedup) | **GO** |
| Naruszenia spójności w `safe_relaxed_tso` | 0 | **0** | **GO** |
| Testy jednostkowe i czysta kompilacja C++20 | 100% / 0 warningów | **2/2 PASS / 0 warningów** | **GO** |

**Werdykt: GO — teza badawcza potwierdzona sprzętowo na Dimensity 8300-Ultra.**

---

## 5. Etap 2 — Pełny potok PE32+ (`.exe` x86-64) → dekoder → Safe TSO Elision → ARM64

- **Plik wejściowy:** `build/sample_game.exe` (`PE32+ executable (console) x86-64, for MS Windows, 2 sections: .text + .rdata`, 1 536 B)
- **Dekodowanie x86-64:** 28 instrukcji (118 B), automatyczne rozpoznanie 2 odczytów RIP-relative z `.rdata` jako `LoadReadOnly64` oraz 13 dostępów lokalnych stosu (`93,8%` Safe TSO Elision; 1 zapis współdzielony `[rdi+0]` zachowany z TSO).
- **Testy jednostkowe:** `ctest` **4/4 PASS** (`pe_parser_test`, `x86_64_decoder_test`, `tso_elision_pass_test`, `aarch64_emitter_test`).

### Pomiary z telefonu (`Cortex-A715 cpu4`, 50 mln iteracji, kod podniesiony z `sample_game.exe`):

| Tryb emisji (`pe_game_loop`) | Czas wykonania | Checksum | Przyspieszenie vs `full_tso` | Odzyskana luka TSO |
| :--- | :---: | :---: | :---: | :---: |
| `full_tso` (`ldapur`/`stlur`) | **153,2 ms** | `17526029336667830577` | 1,00× | 0% |
| **`safe_relaxed_tso` (b0lt)** | **129,0 ms** | `17526029336667830577` | **1,18×** | **88%** |
| `unsafe_no_tso` (`ldr`/`str`) | **125,9 ms** | `17526029336667830577` | 1,22× | 100% *(niebezpieczny)* |

- **Stress-test wielowątkowy (`cpu4` → `cpu5`, 2 000 000 iteracji):** `safe_relaxed_tso` = **0 naruszeń spójności** ✅

---

## 6. Etap 3 — Trwały Cache AOT (`.b0lt`, LRU + SMC) i Dynamiczna Topologia big.LITTLE

- **Testy jednostkowe:** `ctest` **5/5 PASS** (nowy `aot_disk_cache_test` zweryfikował HIT/MISS, klucz ISA, inwalidację SMC i LRU eviction).
- **AOT Disk Cache (`sample_game.exe` → `build/aot_cache_v1`):**
  - Cold Run (Cache MISS — PE parse + x86-64 decode + Safe TSO Elision + zapis): **708 µs**
  - Warm Run (Cache HIT — bezpośredni odczyt z dysku): **224 µs** (**3,16× szybciej**, zero ponownego dekodowania).

### Pomiary topologii big.LITTLE na fizycznym telefonie (`Dimensity 8300-Ultra`, 50 mln iteracji `pe_game_loop` `safe_relaxed_tso`):
Automatyczna detekcja z sysfs: `Detected CPUs: 8 | LITTLE=cpu0(2200MHz) Big=cpu4(3200MHz) Prime=cpu7(3350MHz)`

| Klaster CPU | Czas wykonania | Względem `LITTLE` | Obserwacja inżynierska |
| :--- | :---: | :---: | :--- |
| **Efficiency (`cpu0`, Cortex-A510 2,2 GHz)** | **390,9 ms** | 1,00× | Unikać dla głównego wątku gry; używać do tła/cache AOT |
| **Performance (`cpu4`, Cortex-A715 3,2 GHz)** | **129,0 ms** | **3,03× szybciej** | **Optymalny klaster docelowy** (stabilny, najszybszy) |
| **Prime (`cpu7`, Cortex-A715 3,35 GHz)** | **144,4 ms** | 2,70× szybciej | Wolniejszy od `Big` w obciążeniu ciągłym (throttling / zadania foreground Androida) |

- **PE32+ `.exe` Safe TSO Elision (`cpu4`):** `full_tso` **159,7 ms** → `safe_relaxed_tso` **127,9 ms** (**1,24×**, **94%** odzyskanej luki vs `unsafe_no_tso` 126,1 ms).
- **Stress-test wielowątkowy (`Big` → `Big+1`, 2 000 000 iteracji):** `safe_relaxed_tso` = **0 naruszeń spójności** ✅

---

## 7. Etap 4 — Shadow-Page Protection Tracker (4 KB-on-16 KB) + SMC → Cache Invalidation

- **Moduł:** `src/mem/shadow-page-tracker.{hpp,cpp}` (83 + 137 linii, 0 warningów).
- **Test integracyjny:** `shadow_page_tracker_test` (**ctest 6/6 PASS**):
  - 4 sąsiednie sekcje 4 KB (`.text` AOT, `.rdata`, `.data`, `PAGE_GUARD`) w jednej stronie 16 KB hosta.
  - Potwierdzony ścisły niezmiennik **W^X** (strona 16 KB nigdy nie dostaje `RWX` — najpierw `PROT_NONE` dla guard page, potem `R-X` write-watch).
  - Jednorazowy `GuardPageTrap` (zdejmuje bit `PAGE_GUARD`), rozróżnienie legalnego zapisu `.data` (`EmulateOrSingleStepWrite`), naruszenia `.rdata` (`AccessViolation`) oraz zapisu SMC do `.text` (`SmcDetectedInvalidateAot` → automatyczne unieważnienie wpisu w `AotDiskCache`).

---

## 8. Etap 5 — Multi-GPU ICD Selector + DAC Swapchain + Sondowanie `/dev/mali0` na telefonie

- **Moduły:** `src/gpu/icd-selector.{hpp,cpp}` oraz `src/gpu/dac-swapchain.{hpp,cpp}` (triple-buffering AHB, tryby `DirectRender` / `TrojanBlit`, `fence-poll guard`, metryki `1%-low FPS`).
- **Testy jednostkowe:** `ctest` **7/7 PASS** (`dac_gpu_test`).
- **Weryfikacja sprzętowa na telefonie (`Dimensity 8300-Ultra` bez roota):**
  - `/dev/mali0 O_RDWR: OK -> Selected ICD: PanVK-kbase + DAC DirectRender` ✅
  - Jednocześnie powtórzony benchmark `game_physics_hot_loop`: **1,55× speedup (96% odzyskanej luki TSO)**, `pe_game_loop`: **1,18× (88% luki)**, `Performance (Big)` **129,7 ms** vs `Efficiency (LITTLE)` **377,6 ms** (**2,91×**).

---

## 9. Test End-to-End na prawdziwym Windows `.exe` (Clang MSVC + `lld-link` → `b0lt-aot` → ARM64)

- **Źródło:** `bench/real_win_sim.c` skompilowane przez `clang --target=x86_64-pc-windows-msvc -O1` + `lld-link /subsystem:console /nodefaultlib` do prawdziwego `PE32+ executable (console) x86-64, for MS Windows` (`build/real_win_sim.exe`).
- **Analiza `b0lt-aot`:** 29 prawdziwych instrukcji x86-64 (133 B), **93,3% Safe TSO Elision** (14 dostępów stosu zrelaksowanych, 1 zapis `*shared_out` zachowany z TSO).
- **Weryfikacja bit-w-bit (50 mln iteracji):**
  - Referencja natywna x86-64 (PC): `return = 15608741761882735760`, `*shared_out = 15572491760907735729`
  - **Telefon ARM64 (`Dimensity 8300-Ultra cpu4`, `b0lt`):**
    - `full_tso`: **155,4 ms** (`return = 15608741761882735760`, `*shared_out = 15572491760907735729`)
    - **`safe_relaxed_tso` (b0lt):** **140,4 ms** (**1,10×**, **64%** odzyskanej luki TSO, **identyczny wynik bit-w-bit**)
    - `unsafe_no_tso`: **132,0 ms**

---

## 10. Etap 6 — SSE2 → ARM64 NEON na prawdziwym Windows 3D Raytracer `.exe` (`real_win_3d.exe`)

- **Źródło:** `bench/real_win_3d.c` skompilowane przez `clang --target=x86_64-pc-windows-msvc -O1 -mno-sse3` + `lld-link` do prawdziwego Windowsowego `PE32+ executable (console) x86-64, for MS Windows, 3 sections` (`build/real_win_3d.exe`).
- **Analiza `b0lt-aot`:** 128 prawdziwych instrukcji x86-64 + SSE2 (641 B), **92,3% Safe TSO Elision** (36/39 dostępów stosu zrelaksowanych do bezpośrednich `ldr s` / `str s` NEON; 3 zapisy RGB do współdzielonego framebuffera `out_rgb` zachowane z TSO `stlurb`).
- **Weryfikacja piksel-w-piksel (256×256 RGB24 × 400 klatek na `Dimensity 8300-Ultra cpu4`):**
  - Natywny PC x86-64: `pixel_checksum = 13907227`
  - Telefon ARM64 (`full_tso`): **420 ms (952,1 FPS)** | `pixel_checksum = 13907227`
  - **Telefon ARM64 (`safe_relaxed_tso` — b0lt):** **275 ms (1 450,0 FPS)** | `pixel_checksum = 13907227` (**1,52× przyspieszenia**, **~100% odzyskanej luki TSO**)
  - Telefon ARM64 (`unsafe_no_tso`): **282 ms (1 414,3 FPS)** | `pixel_checksum = 13907227`
- **Kluczowe odkrycie:** w kodzie zmiennoprzecinkowym SSE2 (typowym dla gier 3D!) zysk Safe TSO Elision jest jeszcze większy (**1,52×**), ponieważ eliminuje pośrednictwo rejestrów całkowitych (`ldapur w12` + `fmov s, w12` → bezpośrednie NEON `ldr s` / `str s`).

---

## 11. Etap 7 — Bezpośredni Emitter Kodu Maszynowego ARM64 + W^X `mmap` Loader (`b0lt-exec`)

- **Moduły:** `src/emit/aarch64-mc-emitter.{hpp,cpp}` (2-przebiegowy emitter surowych 32-bitowych opkodów ARMv8.4-a + `FEAT_LRCPC2`, zero zewnętrznego asemblera) oraz `bench/b0lt-exec.cpp` (3 152 B, statyczny 16 KB ELF).
- **Testy jednostkowe:** `ctest` **8/8 PASS** (`aarch64_mc_emitter_test`).
- **Wykonanie na fizycznym telefonie (`Dimensity 8300-Ultra cpu4`, Android 16, bez roota):**
  - `real_win_sim.exe` (133 B x86-64) → `b0lt-aot --emit-bin` → **`real_win_sim.bin` (140 B / 35 surowych opkodów ARM64)**.
  - `b0lt_exec`: `mmap(RW)` → `dc cvau`/`ic ivau`/`isb` → **`mprotect(R-X)` (ścisłe W^X)** → bezpośredni skok do bufora.
  - Wynik (50 mln iteracji): **143,1 ms** | `return = 15608741761882735760` | `*shared_out = 15572491760907735729` (**100% zgodności bit-w-bit z PC x86-64, zero zewnętrznego asemblera**).

### Stage 8 — Minimal Android APK (`dev.b0lt.app`, DAC `ANativeWindow` + `untrusted_app` SELinux Verification on Android 16)
- **Build:** 100% offline, zero NDK/Gradle (`clang++` + `ld.lld -z max-page-size=16384` + `javac` + `d8` + `aapt2` + `zipalign -P 16` + `apksigner`), `41 KB` APK, `DT_NEEDED: [libandroid.so]`, zero network permissions.
- **Physical Device (`Xiaomi 14T`, Android 16 / API 36, `adb install -r`):**
  - **SELinux Context:** `u:r:untrusted_app:s0:c137,c257,c512,c768`
  - **W^X `mmap(RW) -> mprotect(R-X)` raw ARM64 execution:** `PASS (ret=0xB017)`
  - **`/dev/mali0 O_RDWR` (PanVK-kbase rootless viability):** `PASS`
  - **Big core affinity (`cpu4 @ 3200 MHz`):** `PASS`
  - **`real_win_3d.exe` (100 frames in `untrusted_app`):** `TSO = 442 FPS` → `Safe TSO Elision = 1056 FPS` (**2.38x speedup**, `chk = EXACT`)
  - **Live DAC `ANativeWindow` SurfaceView:** `~114 FPS` (`8714 us/frame`, near-120 Hz VSync)
  - **Screenshot:** `artifacts/b0lt_apk_screen.png`
