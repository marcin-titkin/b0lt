#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK_DIR="/home/marcin/Android/Sdk"
BT_DIR="${SDK_DIR}/build-tools/36.0.0"
ANDROID_JAR="${SDK_DIR}/platforms/android-37.0/android.jar"
JNI_INC="/usr/lib/jvm/java-17-openjdk-amd64/include"
OUT_DIR="${ROOT_DIR}/build/apk"

mkdir -p "${OUT_DIR}/obj" "${OUT_DIR}/classes" "${OUT_DIR}/dex" "${OUT_DIR}/stage/lib/arm64-v8a"

echo "[1/6] Generating ARM64 AOT assembly from real_win_3d.exe..."
"${ROOT_DIR}/build/b0lt-aot" \
  --pe "${ROOT_DIR}/build/real_win_3d.exe" \
  --emit-asm "${OUT_DIR}/real_win_3d_aot.s" \
  --name win_render_3d

echo "[2/6] Building link-time libandroid.so + libdl.so stubs..."
clang --target=aarch64-linux-gnu -fuse-ld=lld -ffreestanding -shared -fPIC -nostdlib \
  -Wl,-soname,libandroid.so \
  "${ROOT_DIR}/android/jni/libandroid-stub.c" \
  -o "${OUT_DIR}/obj/libandroid.so"

clang --target=aarch64-linux-gnu -fuse-ld=lld -ffreestanding -shared -fPIC -nostdlib \
  -Wl,-soname,libdl.so \
  "${ROOT_DIR}/android/jni/libdl-stub.c" \
  -o "${OUT_DIR}/obj/libdl.so"

echo "[3/6] Compiling libb0lt_jni.so (ARM64, 16 KB ELF page-aligned, freestanding)..."
clang --target=aarch64-linux-gnu -march=armv8.4-a+lse -fPIC -c \
  "${OUT_DIR}/real_win_3d_aot.s" -o "${OUT_DIR}/obj/real_win_3d_aot.o"

clang++ --target=aarch64-linux-gnu -march=armv8.4-a+lse -O2 -std=c++20 \
  -fPIC -ffreestanding -fno-exceptions -fno-rtti -c \
  -I"${ROOT_DIR}/android/jni" \
  -I"${JNI_INC}" -I"${JNI_INC}/linux" \
  "${ROOT_DIR}/android/jni/panvk-vulkan-bridge.cpp" -o "${OUT_DIR}/obj/panvk-vulkan-bridge.o"

clang++ --target=aarch64-linux-gnu -march=armv8.4-a+lse -O2 -std=c++20 \
  -fPIC -ffreestanding -fno-exceptions -fno-rtti -c \
  -I"${ROOT_DIR}/android/jni" \
  -I"${JNI_INC}" -I"${JNI_INC}/linux" \
  "${ROOT_DIR}/android/jni/b0lt-jni.cpp" -o "${OUT_DIR}/obj/b0lt-jni.o"

ld.lld -shared -z max-page-size=16384 -soname libb0lt_jni.so --build-id=sha1 \
  "${OUT_DIR}/obj/b0lt-jni.o" "${OUT_DIR}/obj/panvk-vulkan-bridge.o" "${OUT_DIR}/obj/real_win_3d_aot.o" \
  "${OUT_DIR}/obj/libandroid.so" "${OUT_DIR}/obj/libdl.so" \
  -o "${OUT_DIR}/stage/lib/arm64-v8a/libb0lt_jni.so"

readelf -l "${OUT_DIR}/stage/lib/arm64-v8a/libb0lt_jni.so" | grep LOAD
readelf -d "${OUT_DIR}/stage/lib/arm64-v8a/libb0lt_jni.so" | grep NEEDED

echo "[4/6] Compiling Java & Dexing..."
javac --release 11 -classpath "${ANDROID_JAR}" -d "${OUT_DIR}/classes" \
  "${ROOT_DIR}/android/src/dev/b0lt/app/B0ltNative.java" \
  "${ROOT_DIR}/android/src/dev/b0lt/app/MainActivity.java"

"${BT_DIR}/d8" --min-api 29 --lib "${ANDROID_JAR}" --output "${OUT_DIR}/dex" \
  "${OUT_DIR}/classes/dev/b0lt/app/B0ltNative.class" \
  "${OUT_DIR}/classes/dev/b0lt/app/MainActivity.class"

echo "[5/6] Packaging APK with aapt2 + uncompressed 16 KB-aligned .so..."
"${BT_DIR}/aapt2" link \
  -I "${ANDROID_JAR}" \
  --manifest "${ROOT_DIR}/android/AndroidManifest.xml" \
  -o "${OUT_DIR}/unsigned.apk"

cp "${OUT_DIR}/dex/classes.dex" "${OUT_DIR}/stage/classes.dex"
PANVK_SO="${PANVK_SO:-/tmp/panvk_test/libvulkan_panfrost.so}"
SO_FILES=(lib/arm64-v8a/libb0lt_jni.so)
if [[ -f "${PANVK_SO}" ]]; then
  cp "${PANVK_SO}" "${OUT_DIR}/stage/lib/arm64-v8a/libvulkan_panfrost.so"
  SO_FILES+=(lib/arm64-v8a/libvulkan_panfrost.so)
  echo "Bundling 16 KB-aligned rootless PanVK driver: ${PANVK_SO}"
fi
(cd "${OUT_DIR}/stage" && zip -q -0 "${OUT_DIR}/unsigned.apk" classes.dex "${SO_FILES[@]}")

"${BT_DIR}/zipalign" -P 16 -f 4 "${OUT_DIR}/unsigned.apk" "${OUT_DIR}/aligned.apk"
"${BT_DIR}/zipalign" -c -P 16 4 "${OUT_DIR}/aligned.apk"

echo "[6/6] Signing APK (local offline debug keystore)..."
KEYSTORE="${OUT_DIR}/b0lt-debug.jks"
if [[ ! -f "${KEYSTORE}" ]]; then
  keytool -genkeypair -v -keystore "${KEYSTORE}" -alias b0lt \
    -keyalg RSA -keysize 2048 -validity 10000 \
    -storepass android -keypass android \
    -dname "CN=b0lt,O=LocalDev,C=PL" >/dev/null 2>&1
fi

"${BT_DIR}/apksigner" sign --ks "${KEYSTORE}" --ks-pass pass:android --key-pass pass:android \
  --out "${OUT_DIR}/b0lt-3d-dac.apk" "${OUT_DIR}/aligned.apk"
"${BT_DIR}/apksigner" verify "${OUT_DIR}/b0lt-3d-dac.apk"

ls -lh "${OUT_DIR}/b0lt-3d-dac.apk"
echo "APK built successfully: ${OUT_DIR}/b0lt-3d-dac.apk"
