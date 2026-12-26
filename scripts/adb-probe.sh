#!/usr/bin/env bash
set -euo pipefail

ADB="${ADB:-/home/marcin/Android/Sdk/platform-tools/adb}"

if ! "$ADB" get-state >/dev/null 2>&1; then
  echo "Brak podpietego urzadzenia ADB. Podlacz telefon z wlaczonym debugowaniem USB i uruchom ponownie."
  "$ADB" devices -l || true
  exit 1
fi

"$ADB" shell '
echo "=== DEVICE & ANDROID ==="
echo "Model: $(getprop ro.product.model)"
echo "Platform: $(getprop ro.board.platform)"
echo "Chipname: $(getprop ro.hardware.chipname)"
echo "Android: $(getprop ro.build.version.release) (API $(getprop ro.build.version.sdk))"
echo ""
echo "=== KERNEL & PAGE SIZE ==="
uname -a
echo "PAGESIZE: $(getconf PAGESIZE)"
echo ""
echo "=== CPU ISA FEATURES ==="
grep -m1 Features /proc/cpuinfo || true
echo ""
echo "=== CPU TOPOLOGY (big.LITTLE max_freq kHz) ==="
for c in /sys/devices/system/cpu/cpu[0-9]*/cpufreq/cpuinfo_max_freq; do
  [ -r "$c" ] && echo "$(basename "$(dirname "$(dirname "$c")")"): $(cat "$c")"
done
echo ""
echo "=== GPU & KERNEL NODES ==="
ls -l /dev/kgsl-3d0 /dev/mali0 /dev/ntsync /dev/kvm /dev/gunyah 2>/dev/null || echo "Brak widocznych wezlow (sprawdz uprawnienia)"
dumpsys SurfaceFlinger 2>/dev/null | grep -E "GLES:|Vulkan" | head -n 5 || true
'
