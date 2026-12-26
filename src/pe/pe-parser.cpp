#include "pe-parser.hpp"

#include <cstring>
#include <fstream>

namespace b0lt::pe {

namespace {

constexpr uint16_t kDosMagic = 0x5A4Du;       // "MZ"
constexpr uint32_t kPeSignature = 0x00004550u; // "PE\0\0"
constexpr uint16_t kMachineAmd64 = 0x8664u;
constexpr uint16_t kOptMagicPe32Plus = 0x020Bu;

template <typename T>
bool read_le(const std::vector<uint8_t>& buf, size_t off, T& out) {
  if (off > buf.size() || sizeof(T) > buf.size() - off) {
    return false;
  }
  std::memcpy(&out, buf.data() + off, sizeof(T));
  return true;
}

} // namespace

const PeSection* PeImage::find_section_by_rva(uint32_t rva) const {
  for (const auto& s : sections) {
    if (s.contains_rva(rva)) return &s;
  }
  return nullptr;
}

const PeSection* PeImage::find_section_by_name(const std::string& name) const {
  for (const auto& s : sections) {
    if (s.name == name) return &s;
  }
  return nullptr;
}

bool PeImage::is_rva_readonly(uint32_t rva) const {
  const auto* s = find_section_by_rva(rva);
  return s != nullptr && s->is_readonly();
}

std::optional<uint32_t> PeImage::rva_to_file_offset(uint32_t rva) const {
  const auto* s = find_section_by_rva(rva);
  if (!s) return std::nullopt;
  const uint32_t delta = rva - s->virtual_address;
  if (delta >= s->raw_size) return std::nullopt;
  const uint32_t off = s->raw_offset + delta;
  if (off >= raw_bytes.size()) return std::nullopt;
  return off;
}

PeParseResult parse_pe64(const std::vector<uint8_t>& bytes) {
  PeParseResult res;
  uint16_t dos_magic = 0;
  uint32_t pe_off = 0;
  if (!read_le(bytes, 0, dos_magic) || dos_magic != kDosMagic) {
    res.error = "Invalid DOS magic (expected MZ)";
    return res;
  }
  if (!read_le(bytes, 0x3C, pe_off)) {
    res.error = "Truncated DOS header (missing e_lfanew)";
    return res;
  }

  uint32_t pe_sig = 0;
  if (!read_le(bytes, pe_off, pe_sig) || pe_sig != kPeSignature) {
    res.error = "Invalid PE signature";
    return res;
  }

  const size_t coff_off = static_cast<size_t>(pe_off) + 4;
  uint16_t machine = 0, num_sections = 0, opt_hdr_size = 0;
  if (!read_le(bytes, coff_off + 0, machine) ||
      !read_le(bytes, coff_off + 2, num_sections) ||
      !read_le(bytes, coff_off + 16, opt_hdr_size)) {
    res.error = "Truncated COFF header";
    return res;
  }
  if (machine != kMachineAmd64) {
    res.error = "Unsupported PE machine (expected AMD64 / 0x8664)";
    return res;
  }
  if (opt_hdr_size < 112) {
    res.error = "Optional header too small for PE32+";
    return res;
  }

  const size_t opt_off = coff_off + 20;
  uint16_t opt_magic = 0;
  if (!read_le(bytes, opt_off, opt_magic) || opt_magic != kOptMagicPe32Plus) {
    res.error = "Not a PE32+ (64-bit) image";
    return res;
  }

  if (!read_le(bytes, opt_off + 16, res.image.entry_point_rva) ||
      !read_le(bytes, opt_off + 24, res.image.image_base)) {
    res.error = "Truncated PE32+ optional header";
    return res;
  }

  const size_t sec_table_off = opt_off + opt_hdr_size;
  for (uint16_t i = 0; i < num_sections; ++i) {
    const size_t s_off = sec_table_off + static_cast<size_t>(i) * 40;
    if (s_off + 40 > bytes.size()) {
      res.error = "Truncated section header table";
      return res;
    }

    PeSection sec;
    char name_buf[9] = {};
    std::memcpy(name_buf, bytes.data() + s_off, 8);
    sec.name = std::string(name_buf);

    read_le(bytes, s_off + 8, sec.virtual_size);
    read_le(bytes, s_off + 12, sec.virtual_address);
    read_le(bytes, s_off + 16, sec.raw_size);
    read_le(bytes, s_off + 20, sec.raw_offset);
    read_le(bytes, s_off + 36, sec.characteristics);

    if (static_cast<size_t>(sec.raw_offset) + sec.raw_size > bytes.size()) {
      res.error = "Section raw data exceeds file bounds: " + sec.name;
      return res;
    }
    res.image.sections.push_back(sec);
  }

  res.image.raw_bytes = bytes;
  res.ok = true;
  return res;
}

PeParseResult load_pe64_file(const std::string& path) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) {
    return {false, "Cannot open PE file: " + path, {}};
  }
  const auto sz = in.tellg();
  if (sz <= 0 || sz > 64 * 1024 * 1024) {
    return {false, "Invalid PE file size", {}};
  }
  in.seekg(0, std::ios::beg);
  std::vector<uint8_t> buf(static_cast<size_t>(sz));
  if (!in.read(reinterpret_cast<char*>(buf.data()), sz)) {
    return {false, "Failed to read PE file", {}};
  }
  return parse_pe64(buf);
}

} // namespace b0lt::pe
