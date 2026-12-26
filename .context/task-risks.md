# Task Risks — b0lt (Etap 0 & 1)

1. **Fałszywa relaksacja TSO (najwyższe ryzyko):** Zdjęcie bariery z pamięci współdzielonej między wątkami powoduje niedeterministyczne wyścigi danych. *Mitygacja:* Konserwatywna analiza (domyślnie `Shared/Unknown = KEEP TSO`) + stress-testy wielowątkowe (Dekker / lock-free queue) na fizycznym ARM64.
2. **Brak Android NDK na hoście:** Wstępny check wykazał brak katalogu `/home/marcin/Android/Sdk/ndk`. *Mitygacja:* Etap 1 projektujemy przenośnie (testy analizatora i IR działają natywnie na x86-64 Linuxie), a do cross-kompilacji benchmarku na telefon zainstalujemy Android NDK 27+ (lub użyjemy `aarch64-linux-gnu` / statycznej binarki, jeśli dostępne).
3. **Brak podpiętego telefonu przez ADB:** Bez fizycznego ARM64 zmierzymy statystykę redukcji barier (%), ale nie realny narzut `LDAPR`/`STLR`/`DMB` na konkretnym rdzeniu (Cortex vs Oryon). *Mitygacja:* Skrypt `scripts/adb-probe.sh` gotowy do uruchomienia natychmiast po podpięciu telefonu.
