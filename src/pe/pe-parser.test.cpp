#include "pe-builder.hpp"
#include "pe-parser.hpp"

#include <cassert>
#include <iostream>

using namespace b0lt::pe;

int main() {
  std::vector<uint8_t> code = {0xB8, 0x2A, 0x00, 0x00, 0x00, 0xC3}; // mov eax, 42; ret
  std::vector<uint8_t> rdata = {0x0D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

  const auto raw = build_minimal_pe64(code, rdata);
  const auto res = parse_pe64(raw);
  assert(res.ok);
  assert(res.image.entry_point_rva == 0x1000u);
  assert(res.image.sections.size() == 2);
  assert(res.image.find_section_by_name(".text")->is_executable());
  assert(res.image.is_rva_readonly(0x2000u));
  assert(!res.image.is_rva_readonly(0x1000u));

  const auto off = res.image.rva_to_file_offset(0x1000u);
  assert(off.has_value() && res.image.raw_bytes[*off] == 0xB8);

  // Reject malformed buffer
  std::vector<uint8_t> bad = {0x00, 0x01, 0x02};
  assert(!parse_pe64(bad).ok);

  std::cout << "[PASS] pe-parser.test (valid PE32+ & bounds checks passed)\n";
  return 0;
}
