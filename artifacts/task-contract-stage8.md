# Task Contract — Stage 8: Minimal Android APK (DAC SurfaceView + untrusted_app SELinux Verification)

- **Cel:** Zbudować minimalną, w 100% offline'ową aplikację Android (`dev.b0lt.app`, APK) bez NDK/Gradle, uruchamiającą przetłumaczony przez `b0lt-aot` kod 3D z `real_win_3d.exe` bezpośrednio na ekranie Xiaomi 14T (Android 16) przez `ANativeWindow` (DAC) oraz weryfikującą ograniczenia `untrusted_app` (SELinux: W^X `mprotect(R-X)`, `/dev/mali0`, `sched_setaffinity`, 16 KB ELF alignment).
- **Zmieniane / tworzone obszary:**
  - `android/` — `AndroidManifest.xml`, `src/dev/b0lt/app/MainActivity.java`, `src/dev/b0lt/app/B0ltNative.java`, `jni/b0lt-jni.cpp`, `jni/libandroid-stub.c`, `build-apk.sh`.
  - `artifacts/test-report.md` — wyniki uruchomienia jako `untrusted_app` na Xiaomi 14T + zrzut ekranu (`artifacts/b0lt_apk_screen.png`).
- **Poza zakresem:** Pełny Wine/DXVK, Gradle, pobieranie z internetu, modyfikacje systemu Android.
- **Kryteria akceptacji:**
  1. `libb0lt_jni.so` ma `p_align == 0x4000` (16 KB) i `zipalign -P 16` przechodzi weryfikację.
  2. APK instaluje się przez `adb install -r` na Androidzie 16 (Xiaomi 14T) i uruchamia jako `u:r:untrusted_app:s0`.
  3. Na ekranie renderuje się na żywo scena 3D z `real_win_3d.exe` przez `ANativeWindow_lock/unlockAndPost` (DAC) z HUD-em pokazującym FPS (TSO vs Elided) oraz wyniki sondy `untrusted_app` (W^X, `/dev/mali0`, `cpu4` affinity).
  4. Zrzut ekranu z telefonu (`adb exec-out screencap -p`) i logi `logcat` potwierdzają działanie bez crashy.
- **Ograniczenia offline/privacy:** 0 uprawnień sieciowych (`INTERNET` nieobecne w manifeście), 0 zewnętrznych zależności, 100% lokalny build.
- **Zakazane operacje:** `git push`, `rm -rf`, rootowanie urządzenia.
