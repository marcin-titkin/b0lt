#pragma once

#include "pe-parser.hpp"

#include <cstdint>
#include <cstring>
#include <vector>

namespace b0lt::pe {

// Builds a minimal, spec-compliant PE32+ (AMD64) executable image in memory
// containing a .text section (RVA 0x1000) and an optional .rdata section (RVA 0x2000).
inline std::vector<uint8_t> build_minimal_pe64(const std::vector<uint8_t>& text_code,
                                               const std::vector<uint8_t>& rdata_bytes) {
  constexpr uint32_t kFileAlign = 0x200;
  constexpr uint32_t kTextRawOff = 0x200;
  const uint32_t text_raw_sz =
      static_cast<uint32_t>(((text_code.size() + kFileAlign - 1) / kFileAlign) * kFileAlign);
  const uint32_t rdata_raw_off = kTextRawOff + (text_raw_sz > 0 ? text_raw_sz : kFileAlign);
  const uint32_t rdata_raw_sz =
      static_cast<uint32_t>(((rdata_bytes.size() + kFileAlign - 1) / kFileAlign) * kFileAlign);
  const uint32_t total_sz = rdata_raw_off + (rdata_raw_sz > 0 ? rdata_raw_sz : kFileAlign);

  std::vector<uint8_t> buf(total_sz, 0);
  auto put16 = [&](size_t off, uint16_t v) { std::memcpy(buf.data() + off, &v, 2); };
  auto put32 = [&](size_t off, uint32_t v) { std::memcpy(buf.data() + off, &v, 4); };
  auto put64 = [&](size_t off, uint64_t v) { std::memcpy(buf.data() + off, &v, 8); };

  // DOS header
  put16(0, 0x5A4Du);      // "MZ"
  put32(0x3C, 0x80u);     // e_lfanew = 0x80

  // PE signature + COFF header
  put32(0x80, 0x00004550u); // "PE\0\0"
  put16(0x84, 0x8664u);     // Machine = AMD64
  put16(0x86, 2u);          // NumberOfSections = 2 (.text, .rdata)
  put16(0x94, 0x00F0u);     // SizeOfOptionalHeader = 240 (PE32+)
  put16(0x96, 0x0022u);     // EXECUTABLE_IMAGE | LARGE_ADDRESS_AWARE

  // PE32+ Optional Header at 0x98
  const size_t opt = 0x98;
  put16(opt + 0, 0x020Bu);          // Magic = PE32+
  put32(opt + 16, 0x1000u);         // AddressOfEntryPoint = .text RVA
  put64(opt + 24, 0x140000000ull);  // ImageBase
  put32(opt + 32, 0x1000u);         // SectionAlignment
  put32(opt + 36, kFileAlign);      // FileAlignment
  put32(opt + 56, 0x3000u);         // SizeOfImage
  put32(opt + 60, 0x200u);          // SizeOfHeaders
  put16(opt + 68, 3u);              // Subsystem = IMAGE_SUBSYSTEM_WINDOWS_CUI

  // Section table at 0x98 + 0xF0 = 0x188
  const size_t s0 = opt + 0xF0;
  std::memcpy(buf.data() + s0, ".text", 5);
  put32(s0 + 8, static_cast<uint32_t>(text_code.size()));
  put32(s0 + 12, 0x1000u);
  put32(s0 + 16, text_raw_sz > 0 ? text_raw_sz : kFileAlign);
  put32(s0 + 20, kTextRawOff);
  put32(s0 + 36, kSecCntCode | kSecMemExec | kSecMemRead);

  const size_t s1 = s0 + 40;
  std::memcpy(buf.data() + s1, ".rdata", 6);
  put32(s1 + 8, static_cast<uint32_t>(rdata_bytes.size()));
  put32(s1 + 12, 0x2000u);
  put32(s1 + 16, rdata_raw_sz > 0 ? rdata_raw_sz : kFileAlign);
  put32(s1 + 20, rdata_raw_off);
  put32(s1 + 36, kSecMemRead);

  if (!text_code.empty()) {
    std::memcpy(buf.data() + kTextRawOff, text_code.data(), text_code.size());
  }
  if (!rdata_bytes.empty()) {
    std::memcpy(buf.data() + rdata_raw_off, rdata_bytes.data(), rdata_bytes.size());
  }
  return buf;
}

} // namespace b0lt::pe
