# Task Contract — Etap 7: Bezpośredni Emitter Kodu Maszynowego ARM64 + On-Device W^X `mmap` Loader

## 1. Cel zadania
Uniezależnić `b0lt` od zewnętrznego asemblera (`clang`/`as`) na ścieżce wykonania:
1. Zbudować bezpośredni emitter 32-bitowych opkodów maszynowych AArch64 (`src/emit/aarch64-mc-emitter.{hpp,cpp}`), generujący surowe bajty kodu maszynowego (ARMv8.4-a + `FEAT_LRCPC2` `ldapur`/`stlur` vs `ldr`/`str`) wprost z `b0lt::ir::Function` z 2-przebiegowym łataniem skoków (`B`, `B.cond`).
2. Dodać `--emit-bin <out.bin>` w `b0lt-aot` (zapis surowego kodu maszynowego dla `safe_relaxed_tso`).
3. Zbudować natywny loader ARM64 `bench/b0lt-exec.cpp` (16 KB ELF, bez roota, bez libc), który na fizycznym telefonie ładuje `.bin` z dysku przez `mmap(RW)` → czyści I-cache (`dc cvau`/`ic ivau`/`isb`) → wymusza **W^X** przez `mprotect(RX)` → wywołuje wyemitowany kod jako wskaźnik funkcji na rdzeniu Big (`cpu4`) i weryfikuje wynik bit-w-bit względem natywnego PC x86-64.

## 2. Kryteria akceptacji
- `ctest` **8/8 PASS** (nowy `aarch64_mc_emitter_test` weryfikuje kodowanie instrukcji i łatanie skoków).
- Uruchomienie `b0lt_exec /data/local/tmp/real_win_sim.bin` na Dimensity 8300-Ultra zwraca dokładny wynik `return=15608741761882735760` i `*shared_out=15572491760907735729` (0 zewnętrznego asemblera na kodzie gry!).
- 0 warningów kompilacji, czysty `git diff --check`.
