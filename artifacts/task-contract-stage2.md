# Task Contract — Etap 2: Prawdziwe binaria PE32+ (x86-64) → b0lt AOT + Safe TSO Elision

## 1. Cel zadania
Rozszerzyć `b0lt` z syntetycznego IR na **prawdziwe pliki wykonywalne Windows PE32+ (x86-64)**:
1. Parser PE32+ (`src/pe/pe-parser.{hpp,cpp}`) odczytujący sekcje (`.text`, `.rdata`, `.data`), punkt wejścia (EntryPoint RVA) i flagi sekcji (wykonywalna / tylko-do-odczytu / zapisywalna) z pełną walidacją granic bufora.
2. Dekoder kodu maszynowego x86-64 (`src/decode/x86-64-decoder.{hpp,cpp}`) dekodujący rzeczywiste bajty x86-64 z sekcji `.text` do `b0lt::ir::Function` z automatycznym podziałem na bloki bazowe (CFG) oraz automatycznym rozpoznawaniem odczytów RIP-relative do sekcji `.rdata` jako `LoadReadOnly64`.
3. Integracja w `b0lt-aot --pe <plik.exe> --emit-asm <out.S>`.
4. Skompilowanie prawdziwego pliku PE32+ z kodem maszynowym x86-64 (wygenerowanym przez `clang++`), przetranslowanie go przez `b0lt-aot` na AArch64 (`full_tso`, `safe_relaxed_tso`, `unsafe_no_tso`) i zweryfikowanie poprawności + wydajności na fizycznym telefonie **Dimensity 8300-Ultra** przez ADB.

## 2. Kryteria akceptacji
- 100% zielonych testów jednostkowych (`pe_parser_test`, `x86_64_decoder_test`, `tso_elision_pass_test`, `aarch64_emitter_test`).
- Poprawne zdekodowanie, analiza Safe TSO Elision i uruchomienie na fizycznym ARM64 funkcji wygenerowanej z prawdziwego PE32+ x86-64 z identyczną sumą kontrolną we wszystkich 3 trybach.
- Wszystkie pliki źródłowe < 300 linii, 0 warningów `-Wall -Wextra -Wpedantic`, 100% offline.
