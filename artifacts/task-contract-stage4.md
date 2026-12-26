# Task Contract — Etap 4: Shadow-Page Protection Tracker (4 KB-on-16 KB)

## 1. Cel zadania
Zaimplementować lekki zarządcę uprawnień `ShadowPageTracker` (`src/mem/shadow-page-tracker.{hpp,cpp}`), rozwiązujący konflikt stron 4 KB (Windows/PE) na jądrach Android 15/16+ (16 KB):
- Śledzenie dokładnych uprawnień 4 podstron 4 KB (`Read`, `Write`, `Exec`, `Guard`, `HasAotCode`) w obrębie każdej fizycznej strony 16 KB hosta.
- **Niezmiennik W^X:** `compute_host_prot` nigdy nie degraduje strony 16 KB do permanentnego `RWX`.
- Obsługa pułapek (`handle_fault`) z rozróżnieniem:
  - zapisu do sąsiedniej podstrony `.data` (`EmulateOrSingleStepWrite`),
  - zapisu do podstrony `.text`/AOT (`SmcDetectedInvalidateAot` sprzężone z `AotDiskCache::invalidate_on_smc`),
  - jednorazowej strony strażniczej Windows (`GuardPageTrap` → zdjęcie flagi `Guard`),
  - naruszenia ochrony `.rdata` / nieprzydzielonej pamięci (`AccessViolation`).

## 2. Kryteria akceptacji
- `ctest` **6/6 PASS** (nowy `shadow_page_tracker_test` weryfikuje wszystkie scenariusze i niezmiennik W^X).
- Pliki < 250 linii, 0 warningów `-Wall -Wextra -Wpedantic`, czysty `git diff --check`.
