cmake_minimum_required(VERSION 3.20)
project(b0lt LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -Wpedantic)

add_library(b0lt_core STATIC
  src/ir/cfg-builder.cpp
  src/pe/pe-parser.cpp
  src/decode/x86-64-decoder.cpp
  src/cache/aot-disk-cache.cpp
  src/mem/shadow-page-tracker.cpp
  src/gpu/icd-selector.cpp
  src/gpu/dac-swapchain.cpp
  src/tso/stack-escape-analyzer.cpp
  src/tso/tso-elision-pass.cpp
  src/emit/aarch64-emitter.cpp
  src/emit/aarch64-mc-emitter.cpp
)
target_include_directories(b0lt_core PUBLIC src)

add_executable(b0lt-aot src/main.cpp)
target_link_libraries(b0lt-aot PRIVATE b0lt_core)

enable_testing()

add_executable(pe_parser_test src/pe/pe-parser.test.cpp)
target_link_libraries(pe_parser_test PRIVATE b0lt_core)
add_test(NAME pe_parser_test COMMAND pe_parser_test)

add_executable(x86_64_decoder_test src/decode/x86-64-decoder.test.cpp)
target_link_libraries(x86_64_decoder_test PRIVATE b0lt_core)
add_test(NAME x86_64_decoder_test COMMAND x86_64_decoder_test)

add_executable(tso_elision_pass_test src/tso/tso-elision-pass.test.cpp)
target_link_libraries(tso_elision_pass_test PRIVATE b0lt_core)
add_test(NAME tso_elision_pass_test COMMAND tso_elision_pass_test)

add_executable(aarch64_emitter_test src/emit/aarch64-emitter.test.cpp)
target_link_libraries(aarch64_emitter_test PRIVATE b0lt_core)
add_test(NAME aarch64_emitter_test COMMAND aarch64_emitter_test)

add_executable(aot_disk_cache_test src/cache/aot-disk-cache.test.cpp)
target_link_libraries(aot_disk_cache_test PRIVATE b0lt_core)
add_test(NAME aot_disk_cache_test COMMAND aot_disk_cache_test)

add_executable(shadow_page_tracker_test src/mem/shadow-page-tracker.test.cpp)
target_link_libraries(shadow_page_tracker_test PRIVATE b0lt_core)
add_test(NAME shadow_page_tracker_test COMMAND shadow_page_tracker_test)

add_executable(dac_gpu_test src/gpu/dac-gpu.test.cpp)
target_link_libraries(dac_gpu_test PRIVATE b0lt_core)
add_test(NAME dac_gpu_test COMMAND dac_gpu_test)

add_executable(aarch64_mc_emitter_test src/emit/aarch64-mc-emitter.test.cpp)
target_link_libraries(aarch64_mc_emitter_test PRIVATE b0lt_core)
add_test(NAME aarch64_mc_emitter_test COMMAND aarch64_mc_emitter_test)
