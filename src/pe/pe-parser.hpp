#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace b0lt::pe {

// PE section characteristic flags (Microsoft PE/COFF spec).
constexpr uint32_t kSecCntCode   = 0x00000020u;
constexpr uint32_t kSecMemExec   = 0x20000000u;
constexpr uint32_t kSecMemRead   = 0x40000000u;
constexpr uint32_t kSecMemWrite  = 0x80000000u;

struct PeSection {
  std::string name;
  uint32_t virtual_size = 0;
  uint32_t virtual_address = 0; // RVA
  uint32_t raw_size = 0;
  uint32_t raw_offset = 0;
  uint32_t characteristics = 0;

  bool is_executable() const { return (characteristics & kSecMemExec) != 0; }
  bool is_writable() const { return (characteristics & kSecMemWrite) != 0; }
  bool is_readonly() const {
    return (characteristics & kSecMemRead) != 0 && !is_writable() && !is_executable();
  }
  bool contains_rva(uint32_t rva) const {
    const uint32_t span = (virtual_size > raw_size) ? virtual_size : raw_size;
    return rva >= virtual_address && rva < (virtual_address + span);
  }
};

struct PeImage {
  uint64_t image_base = 0;
  uint32_t entry_point_rva = 0;
  std::vector<PeSection> sections;
  std::vector<uint8_t> raw_bytes;

  const PeSection* find_section_by_rva(uint32_t rva) const;
  const PeSection* find_section_by_name(const std::string& name) const;
  bool is_rva_readonly(uint32_t rva) const;
  std::optional<uint32_t> rva_to_file_offset(uint32_t rva) const;
};

struct PeParseResult {
  bool ok = false;
  std::string error;
  PeImage image;
};

// Safely parses a PE32+ (AMD64 / x86-64) image from raw bytes with strict bounds checking.
PeParseResult parse_pe64(const std::vector<uint8_t>& bytes);

// Convenience helper to load a PE32+ file from disk.
PeParseResult load_pe64_file(const std::string& path);

} // namespace b0lt::pe
