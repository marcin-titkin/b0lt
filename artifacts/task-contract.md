# Task Contract — Etap 0 i Etap 1 (PoC: Analizator & Safe TSO Elision)

## 1. Cel zadania
Zbudować i zweryfikować na twardych pomiarach (lokalnie + na fizycznym telefonie Android przez ADB) pierwszy działający prototyp (PoC) rdzenia **b0lt** w C++20:
- Modułowy parser/IR prostego podzbioru instrukcji x86-64 (operacje na stosie, rejestrach, tablicach, atomiki, skoki/pętle).
- **Pass Safe TSO Elision** (konserwatywna analiza ucieczki stosu + sekcje read-only + loop-boundary fencing).
- **Emitter AArch64** generujący 3 warianty wykonania tego samego kodu:
  1. `full_tso` (każdy load/store z semantyką TSO: `ldapr`/`stlr` lub `dmb ish`),
  2. `unsafe_no_tso` (zwykłe `ldr`/`str` bez barier — górna granica wydajności, ale podatna na wyścigi),
  3. `safe_relaxed_tso` (nasz pass — bariery zdjęte wyłącznie tam, gdzie udowodniono lokalność).
- Zestaw testów poprawności wielowątkowej (stress-test lock-free/producer-consumer) i benchmarków wydajności na telefonie Android (ARM64, 16 KB aligned).

## 2. Zmieniane obszary
- `/home/marcin/projekty/b0lt/CMakeLists.txt`
- `/home/marcin/projekty/b0lt/src/ir/` — reprezentacja IR i graf CFG (małe moduły <250 linii)
- `/home/marcin/projekty/b0lt/src/tso/` — analizator ucieczki stosu i pass `tso-elision-pass.cpp` + testy `*.test.cpp`
- `/home/marcin/projekty/b0lt/src/emit/` — generator kodu AArch64 (3 tryby TSO)
- `/home/marcin/projekty/b0lt/bench/` — mikrobenchmarki CPU (pętla fizyki/stosu + stress-test wielowątkowy)
- `/home/marcin/projekty/b0lt/scripts/adb-probe.sh` — profilowanie urządzenia Android

## 3. Poza zakresem (w Etapie 1)
- Pełna integracja z Wine ARM64EC, DXVK i warstwą Vulkan DAC (to Etap 2 po przejściu bramki Go/No-Go).
- Aplikacja Android UI (Kotlin/Compose).
- Pełny dekoder wszystkich 1500+ instrukcji x86-64/AVX-512 (w PoC skupiamy się na reprezentatywnym rdzeniu instrukcji pamięciowych, arytmetycznych, pętli i atomików, zanim podepniemy Zydis/FEX IR).

## 4. Kryteria akceptacji (Bramka Go/No-Go)
1. **Poprawność (0 błędów):** 100% testów jednostkowych analizatora ucieczki przechodzi; w wielowątkowym stress-teście (producent-konsument / Dekker / kolejka lock-free) `safe_relaxed_tso` osiąga **0 błędów spójności** (podczas gdy `unsafe_no_tso` może ujawnić błędy przestawiania).
2. **Skuteczność analizy:** Analizator statycznie usuwa **≥ 70%** barier TSO w typowych gorących pętlach ze zmiennymi na stosie i tablicami read-only.
3. **Wydajność na ARM64 (ADB):** Na fizycznym telefonie `safe_relaxed_tso` odzyskuje **≥ 60%** różnicy czasu wykonania między `full_tso` a `unsafe_no_tso`.
4. **Higiena kodu:** Wszystkie pliki <300 linii, zero warningów `-Wall -Wextra`, kompilacja C++20 na Linuxie (host) i ARM64 (Android NDK).

## 5. Ograniczenia offline / privacy
- Brak połączeń sieciowych w narzędziu i benchmarkach.
- Brak zewnętrznych zależności wymagających pobierania w runtime.
- Brak zapisywania danych osobowych lub sekretów z urządzenia ADB.

## 6. Zakazane operacje
- Brak modyfikacji poza `/home/marcin/projekty/b0lt`.
- Brak operacji wymagających roota na telefonie Android.
- Brak `git push`, `rm -rf`, modyfikacji `.env`.

## 7. Wymagane testy i warunek zakończenia
- Kolokowane testy jednostkowe (`*.test.cpp`) uruchamiane przez `ctest`.
- Raport z pomiarów na fizycznym telefonie zapisany w `artifacts/test-report.md`.
- Przejście procedury `quality-gate` (czysty `git diff`, 0 błędów kompilacji, 100% zielonych testów, secret scan).
