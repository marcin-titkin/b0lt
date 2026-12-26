# Product Brief: b0lt

## 1. Wizja
**b0lt** to eksperymentalny, w 100% lokalny (offline-first, non-root) silnik optymalizacji i uruchamiania gier Windows (x86-64) na Androidzie ARM64.

Główna teza badawcza: po wyeliminowaniu narzutów systemu operacyjnego i grafiki (ARM64EC + natywny Bionic bez PRoot/ptrace + Zero-Copy DAC), **ostatnim dominującym wąskim gardłem FPS i 1%-low na smartfonach jest sama translacja CPU x86-64 — w szczególności programowa emulacja silnego modelu pamięci x86-TSO na słabym ARM64 oraz kompilacja JIT w locie**.

## 2. Eksperymentalna przewaga (Core Differentiator)
Zamiast wybierać między wolnym `Full TSO` (bariery `LDAPR`/`STLR`/`DMB` na każdym dostępie) a psującym gry `TSO=off`, **b0lt** wprowadza **dwustopniową pre-kompilację AOT z udowodnioną statycznie relaksacją TSO (Safe TSO Elision)**:
- Analiza ucieczki stosu (stack-local escape analysis), wykrywanie sekcji tylko-do-odczytu (`.rdata`) oraz *loop-boundary fencing* dowodzą statycznie, które dostępy pamięci są wyłącznie lokalne dla wątku.
- Dla udowodnionych dostępów lokalnych bariery TSO są bezpiecznie zdejmowane (zwykłe `LDR`/`STR`), a pełny TSO pozostaje na pamięci potencjalnie współdzielonej.
- Wynik trafia do trwałego cache AOT (kompatybilnego z ideą FOZ, limit ≤ 1–2 GB) z deterministycznym fallbackiem do JIT dla SMC/Denuvo.

## 3. Ograniczenia nienegocjowalne
- **Bez roota** (Android 15/16+, pełne wyrównanie 16 KB ELF).
- **100% offline-first i privacy-first** (zero telemetrii, zero sieci w runtime, zero zewnętrznych CDN).
- **Zero fałszywych pozytywów w analizie TSO:** jeśli analiza nie potrafi udowodnić lokalności dostępu, **musi** zachować pełną barierę TSO.
