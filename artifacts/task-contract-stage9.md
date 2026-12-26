# Task Contract — Stage 9: Upstream FEX-Emu Safe TSO Elision IR Pass

- **Cel:** Zbadać prawdziwy potok IR w upstreamowym `FEX-Emu/FEX` (`/home/marcin/projekty/FEX`), zaprojektować i wdrożyć konserwatywny IR Pass `SafeTsoElisionPass` (Stack Escape + Read-Only / Non-Escaped Memory Classification) obniżający `LoadMemTSO` / `StoreMemTSO` do zwykłych `LoadMem` / `StoreMem`, oraz zweryfikować go na kodzie FEXCore i prawdziwych binariach x86-64.
- **Zmieniane / tworzone obszary:**
  - `/home/marcin/projekty/FEX/FEXCore/Source/Interface/IR/Passes/` — nowy `SafeTsoElisionPass.cpp`, rejestracja w `PassManager.cpp` / `Passes.h` / `CMakeLists.txt`.
  - `/home/marcin/projekty/b0lt/artifacts/fex-safe-tso-elision.patch` — wyeksportowany czysty patch git z FEX.
  - `/home/marcin/projekty/b0lt/artifacts/test-report.md` — wyniki testów i pomiarów elizji TSO w FEXCore.
- **Poza zakresem:** `git push` do upstream FEX, wyłączanie TSO na współdzielonej/uciekającej pamięci, modyfikacje systemu.
- **Kryteria akceptacji:**
  1. `SafeTsoElisionPass` kompiluje się bez ostrzeżeń w `FEXCore` (lub z naszym weryfikowanym harness/testem jednostkowym FEX IR).
  2. Konserwatywnie zachowuje `LoadMemTSO`/`StoreMemTSO` przy escape'ie adresu stosu (`LEA`/`Add` do nie-stosowego rejestru, `StoreMem` zapisujący adres stosu, `Call`/nieznany sink) i dla operacji atomowych.
  3. Eliduje TSO dla bezpiecznych lokalnych dostępów stosowych (`RSP`-derived) i potwierdza poprawność na testach jednostkowych + metrykach elizji.
- **Zakazane operacje:** `git push`, `git reset --hard`, `rm -rf`.
