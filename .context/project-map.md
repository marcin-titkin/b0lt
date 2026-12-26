# Project Map — b0lt

- `artifacts/` — kontrakt zadania (`task-contract.md`), brief (`product-brief.md`), decyzje (`decision-record.md`), raporty testowe (`test-report.md`).
- `.context/` — skompilowany kontekst projektu dla agentów.
- `scripts/adb-probe.sh` — bezrootowy audyt sprzętowy telefonu Android (SoC, GKI, PAGESIZE, CPU ISA, big.LITTLE, GPU).
- `src/ir/` — (Etap 1) lekkie IR i graf CFG.
- `src/tso/` — (Etap 1) konserwatywny analizator ucieczki stosu i pass Safe TSO Elision.
- `src/emit/` — (Etap 1) emitter AArch64 (tryby `full_tso`, `unsafe_no_tso`, `safe_relaxed_tso`).
- `bench/` — (Etap 1) benchmarki i stress-testy wielowątkowe ARM64.
