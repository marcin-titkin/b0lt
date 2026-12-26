#!/usr/bin/env bash
set -euo pipefail

ROOT="/home/marcin/projekty/b0lt"
BUILD="$ROOT/build"

# 1. Emit built-in IR kernels + generate real PE32+ .exe + lift PE32+ -> AArch64
"$BUILD/b0lt-aot" --emit-asm "$BUILD/generated_kernels.S"
"$BUILD/b0lt-aot" --make-sample-pe "$BUILD/sample_game.exe"
"$BUILD/b0lt-aot" --pe "$BUILD/sample_game.exe" --name pe_game_loop --emit-asm "$BUILD/pe_lifted.S"

# 2. Cross-compile freestanding 16KB-aligned ARM64 binary using Clang + LLD
clang++ --target=aarch64-linux-gnu -march=armv8.4-a+lse -O2 \
  -ffreestanding -fno-exceptions -fno-rtti -fno-stack-protector \
  -c "$BUILD/generated_kernels.S" -o "$BUILD/generated_kernels.o"

clang++ --target=aarch64-linux-gnu -march=armv8.4-a+lse -O2 \
  -ffreestanding -fno-exceptions -fno-rtti -fno-stack-protector \
  -c "$BUILD/pe_lifted.S" -o "$BUILD/pe_lifted.o"

clang++ --target=aarch64-linux-gnu -march=armv8.4-a+lse -O2 \
  -ffreestanding -fno-exceptions -fno-rtti -fno-stack-protector \
  -c "$ROOT/bench/bench-runner.cpp" -o "$BUILD/bench-runner.o"

ld.lld -static -z max-page-size=16384 \
  "$BUILD/bench-runner.o" "$BUILD/generated_kernels.o" "$BUILD/pe_lifted.o" \
  -o "$BUILD/b0lt_arm64_bench"

echo "Built 16KB-aligned ARM64 binary: $BUILD/b0lt_arm64_bench"
file "$BUILD/sample_game.exe" "$BUILD/b0lt_arm64_bench" || true
