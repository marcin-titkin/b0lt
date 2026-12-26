#pragma once

#include "../ir/micro-ir.hpp"
#include "../pe/pe-parser.hpp"

#include <cstdint>
#include <string>

namespace b0lt::decode {

struct DecodeResult {
  bool ok = false;
  std::string error;
  uint32_t decoded_x86_insts = 0;
  uint32_t decoded_bytes = 0;
  ir::Function function;
};

// Decodes real x86-64 machine code from a parsed PE32+ image starting at start_rva
// (defaults to image.entry_point_rva if 0) and lifts it into b0lt::ir::Function
// with automatic BasicBlock splitting and .rdata RIP-relative classification.
DecodeResult decode_pe64_function(const pe::PeImage& image,
                                  const std::string& fn_name,
                                  uint32_t start_rva = 0,
                                  uint32_t max_bytes = 4096);

} // namespace b0lt::decode
