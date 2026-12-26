# Conventions — b0lt

- **Język:** C++20 (`-std=c++20 -Wall -Wextra -Wpedantic`), zero wyjątków w gorącej ścieżce runtime.
- **Nazewnictwo plików:** kebab-case, jawne i opisowe (np. `stack-escape-analyzer.cpp`, `tso-elision-pass.cpp`). Zakaz ogólnych `utils.cpp` / `helpers.cpp`.
- **Rozmiar modułów:** < 250–300 linii na plik. Logika domenowa (analiza IR/TSO) ściśle oddzielona od I/O i platformy Android.
- **Testy:** Kolokowane obok logiki (`*.test.cpp`), uruchamiane przez CTest.
- **Android 16 KB:** Wszystkie cele linkowane dla Android ARM64 używają `-Wl,-z,max-page-size=16384`.
