#include "cache/aot-disk-cache.hpp"
#include "decode/x86-64-decoder.hpp"
#include "emit/aarch64-emitter.hpp"
#include "emit/aarch64-mc-emitter.hpp"
#include "pe/pe-builder.hpp"
#include "pe/pe-parser.hpp"
#include "tso/tso-elision-pass.hpp"
#include "workloads.hpp"

#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace {

int write_sample_pe(const std::string& path) {
  // Real x86-64 game-physics hot loop with 4 stack locals, 2 .rdata RIP-relative loads,
  // and 1 shared output store [rdi+0].
  std::vector<uint8_t> code = {
      0x48, 0x83, 0xEC, 0x20,             // sub rsp, 32
      0xB8, 0x11, 0x00, 0x00, 0x00,       // mov eax, 17
      0x48, 0x89, 0x04, 0x24,             // mov [rsp+0], rax
      0x48, 0x89, 0x44, 0x24, 0x08,       // mov [rsp+8], rax
      0x48, 0x89, 0x44, 0x24, 0x10,       // mov [rsp+16], rax
      0x48, 0x89, 0x44, 0x24, 0x18,       // mov [rsp+24], rax
      0x31, 0xC9,                         // xor ecx, ecx
      // loop at offset 30 (RVA 0x101E):
      0x4C, 0x8B, 0x04, 0x24,             // mov r8, [rsp+0]
      0x4C, 0x8B, 0x4C, 0x24, 0x08,       // mov r9, [rsp+8]
      0x4C, 0x8B, 0x54, 0x24, 0x10,       // mov r10, [rsp+16]
      0x4C, 0x8B, 0x5C, 0x24, 0x18,       // mov r11, [rsp+24]
      // next RIP = 0x101E + 19 + 7 = 0x1038; .rdata[0] = 0x2000 -> disp = 0x0FC8
      0x48, 0x8B, 0x1D, 0xC8, 0x0F, 0x00, 0x00, // mov rbx, [rip + 0xFC8] (.rdata+0)
      0x49, 0x01, 0xDA,                   // add r10, rbx
      // next RIP = 0x1038 + 3 + 7 = 0x1042; .rdata[8] = 0x2008 -> disp = 0x0FC6
      0x48, 0x8B, 0x1D, 0xC6, 0x0F, 0x00, 0x00, // mov rbx, [rip + 0xFC6] (.rdata+8)
      0x49, 0x01, 0xDB,                   // add r11, rbx
      0x4D, 0x01, 0xD0,                   // add r8, r10
      0x4D, 0x01, 0xD9,                   // add r9, r11
      0x4D, 0x31, 0xCA,                   // xor r10, r9
      0x4C, 0x89, 0x04, 0x24,             // mov [rsp+0], r8
      0x4C, 0x89, 0x4C, 0x24, 0x08,       // mov [rsp+8], r9
      0x4C, 0x89, 0x54, 0x24, 0x10,       // mov [rsp+16], r10
      0x4C, 0x89, 0x5C, 0x24, 0x18,       // mov [rsp+24], r11
      0x4C, 0x89, 0x07,                   // mov [rdi+0], r8 (shared -> KEEP TSO!)
      0x48, 0x83, 0xC1, 0x01,             // add rcx, 1
      0x48, 0x39, 0xD1,                   // cmp rcx, rdx
      0x7C, 0xB1,                         // jl loop (30 - 109 = -79 = 0xB1)
      0x48, 0x8B, 0x04, 0x24,             // mov rax, [rsp+0]
      0x48, 0x83, 0xC4, 0x20,             // add rsp, 32
      0xC3,                               // ret
  };
  std::vector<uint8_t> rdata = {
      0x0D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // 13
      0x1D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // 29
  };

  const auto pe = b0lt::pe::build_minimal_pe64(code, rdata);
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) {
    std::cerr << "Error: cannot write " << path << "\n";
    return 1;
  }
  out.write(reinterpret_cast<const char*>(pe.data()), static_cast<std::streamsize>(pe.size()));
  std::cout << "Generated PE32+ x86-64 sample: " << path << " (" << pe.size() << " bytes)\n";
  return 0;
}

void emit_and_report(b0lt::ir::Function& fn, std::ofstream& asm_file) {
  const auto stats = b0lt::tso::run_safe_tso_elision(fn);
  std::cout << "Function: " << fn.name << "\n"
            << "  Total mem ops:          " << stats.total_mem_ops << "\n"
            << "  Relaxed (stack-local):  " << stats.relaxed_stack_local << "\n"
            << "  Relaxed (.rdata RO):    " << stats.relaxed_readonly << "\n"
            << "  Kept TSO (shared/esc):  " << stats.kept_shared_or_escaped << "\n"
            << "  Kept TSO (atomics):     " << stats.kept_atomic << "\n"
            << "  Safe TSO elision ratio: " << std::fixed << std::setprecision(1)
            << stats.elision_percent() << "%\n";

  if (asm_file.is_open()) {
    const auto r_full = b0lt::emit::emit_aarch64_function(
        fn, fn.name + "_full_tso", b0lt::emit::EmitMode::FullTso);
    const auto r_unsafe = b0lt::emit::emit_aarch64_function(
        fn, fn.name + "_unsafe_no_tso", b0lt::emit::EmitMode::UnsafeNoTso);
    const auto r_safe = b0lt::emit::emit_aarch64_function(
        fn, fn.name + "_safe_relaxed_tso", b0lt::emit::EmitMode::SafeRelaxedTso);
    asm_file << r_full.assembly << "\n" << r_unsafe.assembly << "\n" << r_safe.assembly << "\n";
  }
}

} // namespace

int main(int argc, char** argv) {
  std::string pe_path;
  std::string out_path;
  std::string bin_path;
  std::string cache_dir;
  std::string fn_name = "pe_lifted_kernel";

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--make-sample-pe" && i + 1 < argc) {
      return write_sample_pe(argv[++i]);
    } else if (arg == "--pe" && i + 1 < argc) {
      pe_path = argv[++i];
    } else if (arg == "--emit-asm" && i + 1 < argc) {
      out_path = argv[++i];
    } else if (arg == "--emit-bin" && i + 1 < argc) {
      bin_path = argv[++i];
    } else if (arg == "--cache-dir" && i + 1 < argc) {
      cache_dir = argv[++i];
    } else if (arg == "--name" && i + 1 < argc) {
      fn_name = argv[++i];
    }
  }

  std::ofstream asm_file;
  if (!out_path.empty()) {
    asm_file.open(out_path, std::ios::trunc);
    if (!asm_file) {
      std::cerr << "Error: cannot open output file " << out_path << "\n";
      return 1;
    }
    asm_file << "// Auto-generated by b0lt-aot (ARMv8.4-a + FEAT_LRCPC2 + FEAT_LSE)\n";
  }

  std::cout << "=== b0lt-aot: Safe TSO Elision Report ===\n";
  if (!pe_path.empty()) {
    const auto t0 = std::chrono::steady_clock::now();
    const auto parsed = b0lt::pe::load_pe64_file(pe_path);
    if (!parsed.ok) {
      std::cerr << "PE parse error: " << parsed.error << "\n";
      return 1;
    }

    const uint64_t pe_hash = b0lt::cache::hash_pe_bytes(parsed.image.raw_bytes);
    const uint32_t isa_mask = b0lt::cache::kIsaLrcpc2 | b0lt::cache::kIsaLse |
                              b0lt::cache::kIsaLse2 | b0lt::cache::kIsaFlagM2;

    if (!cache_dir.empty()) {
      b0lt::cache::AotDiskCache cache(cache_dir);
      if (const auto hit = cache.lookup(pe_hash, isa_mask); hit.has_value()) {
        if (asm_file.is_open()) {
          asm_file << hit->assembly_payload;
        }
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(
                            std::chrono::steady_clock::now() - t0)
                            .count();
        std::cout << "AOT Cache HIT (pe_hash=0x" << std::hex << pe_hash << std::dec
                  << ", relaxed=" << hit->relaxed_ops << ", kept_tso=" << hit->kept_tso_ops
                  << ") in " << us << " us\n";
        return 0;
      }
    }

    auto decoded = b0lt::decode::decode_pe64_function(parsed.image, fn_name);
    if (!decoded.ok) {
      std::cerr << "x86-64 decode error: " << decoded.error << "\n";
      return 1;
    }
    std::cout << "Loaded PE32+: " << pe_path << " (decoded " << decoded.decoded_x86_insts
              << " x86-64 insts, " << decoded.decoded_bytes << " bytes)\n";

    const auto stats = b0lt::tso::run_safe_tso_elision(decoded.function);
    std::cout << "Function: " << decoded.function.name << "\n"
              << "  Total mem ops:          " << stats.total_mem_ops << "\n"
              << "  Relaxed (stack-local):  " << stats.relaxed_stack_local << "\n"
              << "  Relaxed (.rdata RO):    " << stats.relaxed_readonly << "\n"
              << "  Kept TSO (shared/esc):  " << stats.kept_shared_or_escaped << "\n"
              << "  Kept TSO (atomics):     " << stats.kept_atomic << "\n"
              << "  Safe TSO elision ratio: " << std::fixed << std::setprecision(1)
              << stats.elision_percent() << "%\n";

    const auto r_full = b0lt::emit::emit_aarch64_function(
        decoded.function, decoded.function.name + "_full_tso", b0lt::emit::EmitMode::FullTso);
    const auto r_unsafe = b0lt::emit::emit_aarch64_function(
        decoded.function, decoded.function.name + "_unsafe_no_tso",
        b0lt::emit::EmitMode::UnsafeNoTso);
    const auto r_safe = b0lt::emit::emit_aarch64_function(
        decoded.function, decoded.function.name + "_safe_relaxed_tso",
        b0lt::emit::EmitMode::SafeRelaxedTso);
    const std::string combined =
        r_full.assembly + "\n" + r_unsafe.assembly + "\n" + r_safe.assembly + "\n";

    if (asm_file.is_open()) {
      asm_file << combined;
    }
    if (!bin_path.empty()) {
      const auto mc = b0lt::emit::emit_aarch64_machine_code(
          decoded.function, b0lt::emit::EmitMode::SafeRelaxedTso);
      if (!mc.ok) {
        std::cerr << "Binary emit error: " << mc.error << "\n";
        return 1;
      }
      const auto bytes = mc.to_bytes();
      std::ofstream bout(bin_path, std::ios::binary | std::ios::trunc);
      if (!bout) {
        std::cerr << "Error: cannot open binary output " << bin_path << "\n";
        return 1;
      }
      bout.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
      std::cout << "Emitted raw ARM64 machine code: " << bin_path << " (" << bytes.size()
                << " bytes, " << mc.words.size() << " opcodes, zero external assembler)\n";
    }
    if (!cache_dir.empty()) {
      b0lt::cache::AotDiskCache cache(cache_dir);
      cache.store({pe_hash, isa_mask, stats.total_relaxed(),
                   stats.kept_shared_or_escaped + stats.kept_atomic, combined});
      const auto us = std::chrono::duration_cast<std::chrono::microseconds>(
                          std::chrono::steady_clock::now() - t0)
                          .count();
      std::cout << "AOT Cache MISS -> compiled & stored (pe_hash=0x" << std::hex << pe_hash
                << std::dec << ") in " << us << " us\n";
    }
  } else {
    std::vector<b0lt::ir::Function> fns = {
        b0lt::workloads::make_game_physics_hot_loop(),
        b0lt::workloads::make_mt_producer_publish(),
        b0lt::workloads::make_mt_consumer_check(),
    };
    for (auto& fn : fns) {
      emit_and_report(fn, asm_file);
    }
  }

  if (!out_path.empty()) {
    std::cout << "Emitted AArch64 assembly to: " << out_path << "\n";
  }
  return 0;
}
