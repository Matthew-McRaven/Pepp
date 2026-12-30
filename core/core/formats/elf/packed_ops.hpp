/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include "core/formats/elf/packed_access_strings.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/formats/elf/packed_types.hpp"
#include "core/formats/layout_item.hpp"
#include "core/math/geom/interval.hpp"
#include <algorithm>
#include <expected>
#include <iosfwd>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include "core/math/bitmanip/log2.hpp"

namespace pepp::bts {

template <ElfBits B, ElfEndian E> void ensure_section_header_table(PackedGrowableElfFile<B, E> &elf);

// Assumes .shstrtab already exists
template <ElfBits B, ElfEndian E>
u16 add_named_section(PackedGrowableElfFile<B, E> &, std::string_view name, SectionTypes type, u16 link = 0);
template <ElfBits B, ElfEndian E>
u16 add_named_symtab(PackedGrowableElfFile<B, E> &, std::string_view name, u16 symtab_idx);
template <ElfBits B, ElfEndian E>
u16 add_named_dynsymtab(PackedGrowableElfFile<B, E> &, std::string_view name, u16 symtab_idx);
template <ElfBits B, ElfEndian E>
u16 add_named_dynamic(PackedGrowableElfFile<B, E> &, std::string_view name, u16 strtab);
template <ElfBits B, ElfEndian E>
u16 add_named_rel(PackedGrowableElfFile<B, E> &, std::string_view name, u16 symtab_idx, u16 section_idx);
template <ElfBits B, ElfEndian E>
u16 add_named_rela(PackedGrowableElfFile<B, E> &, std::string_view name, u16 symtab_idx, u16 section_idx);

// A section's name from the section header string table. Empty if section is missing or sh_name is out of range.
template <ElfBits B, ElfEndian E> std::string_view section_name(const PackedElf<B, E> &, u32 index);
// Index of the first section named `name`, or 0 if there is none.
template <ElfBits B, ElfEndian E> u16 find_named_section(const PackedElf<B, E> &, std::string_view name);

// All of section `index`'s bytes. Empty for index 0 or if section's bytes are non-contiguous in memory.
template <ElfBits B, ElfEndian E> bits::span<const u8> section_bytes(const PackedElf<B, E> &, u16 index);
// Like section_bytes(index), for the first section with the name. The result is empty if there is none.
template <ElfBits B, ElfEndian E> bits::span<const u8> section_bytes(const PackedElf<B, E> &, std::string_view name);
// Return a subspan of the sections bytes, or nullopt if the (offset, length) would overflow the span of if the
// section_bytes(index) returns nullopt.
template <ElfBits B, ElfEndian E>
std::optional<bits::span<const u8>> section_bytes(const PackedElf<B, E> &, u16 index, u64 offset, u64 length);

// Index of the first SHF_ALLOC section whose memory holds `address`, or 0 if there is none. NOBITS sections count.
// For ET_REL files, this is essentially meaningless, since sections in relocatable files tend to start at 0.
template <ElfBits B, ElfEndian E> u16 section_at_address(const PackedElf<B, E> &, u64 address);
// Returns true if segment holds section. SHF_ALLOC sections compare memory addresses, others compare file offsets.
template <ElfBits B, ElfEndian E>
bool section_in_segment(const PackedElfShdr<B, E> &section, const PackedElfPhdr<B, E> &segment);
// Flatten all PT_LOAD segments into a contiguous byte array. Gaps between segments are 0-filled.
template <ElfBits B, ElfEndian E>
std::expected<std::vector<u8>, std::string> flatten_segments(const PackedInputElfFile<B, E> &elf, size_t max_size);

template <ElfBits B, ElfEndian E> u32 symbol_count(const PackedElfShdr<B, E> &shdr) {
  if (shdr.sh_entsize == 0 || shdr.sh_size == 0) return 0;
  const u32 size = shdr.sh_size, entsize = shdr.sh_entsize;
  return size / entsize;
}

// Helper to update memory addresses for contiguous sections in a segment automatically.
struct SegmentLayoutConstraint {
  u64 alignment = 0;            // Memory alignment for the segment, must be power-of-two.
  u16 from_sec = 0, to_sec = 0; // File offsets / size will be calculated for these contiguous sections.
  // If true, assign the affected sections' addresses from base_address upwards, and each section's
  // sh_addr may only be assigned once. Sections will be padded to their own sh_addralign, and the first section will be
  // aligned to max(sh_addralign, alignment).
  //
  // If false, the sections already carry properly computed addresses, and p_vaddr is taken from the first section.
  // Later sections will be placed according to their offset from the first section's address. Sections placed this way
  // must have asceding, non-overlapping addresses, otherwise the segment is invalid.
  bool update_sec_addrs = true;
  u64 base_address = 0;
  // If not 0, the first segment maps the file's headers in at least this many bytes. Requires !update_sec_addrs.
  u64 sizeof_headers = 0;
};

struct LoadSegment {
  SegmentFlags flags = SegmentFlags::PF_NONE;
  SegmentLayoutConstraint constraint;
};

// group_load_segments will combine adjacent sections within this distance into a single PT_LOAD, assuming the flags are
// compatible. Chosen to be 1/2 a typical page size (4KiB).
inline constexpr u64 DEFAULT_MAX_PTLOAD_GAP = 2048;
// Returns a PT_LOAD for each run of allocated sections (by sh_ndx) with matching flags. A decreasing sh_addr, a gap
// larger than max_gap, or file data after a NOBITS section ends a run. If sections share a page, they share a segment
// with the union of their flags, since Linux sets permissions by page. The page size must be a power of two.
template <ElfBits B, ElfEndian E>
std::vector<LoadSegment> group_load_segments(const PackedElf<B, E> &elf, u16 from, u16 to, u64 max_page_size = 1,
                                             u64 max_gap = DEFAULT_MAX_PTLOAD_GAP);
// Set the sh_size of each section to its data's size. NOBITS sections and sections with null data are unmodified.
template <ElfBits B, ElfEndian E> void update_section_sizes(PackedElf<B, E> &);

// Assign a file offset to the header tables, and to each section before creating segments. sh_size must already be
// correct. The [i]th constraint is for the [ith] segment. If nullptr, no constraints will be created, and sh_addr will
// not be assigned. Returns the size of the file.
template <ElfBits B, ElfEndian E>
u64 assign_file_offsets(PackedElf<B, E> &, const std::vector<SegmentLayoutConstraint> * = nullptr);

// Returns an iovec-like vector of LayoutItems for the headers and for each section's data. There should never be
// overlapping [offset, offset+data.size()] entries in a layout, otherwise you have concocted a cursed ELF file with
// illegal offsets and sizes. This function does not check for those cases.
template <ElfBits B, ElfEndian E> std::vector<LayoutItem> layout_items(PackedElf<B, E> &);

// Combine update_section_sizes, assign_file_offsets, and layout_items.
template <ElfBits B, ElfEndian E>
std::vector<LayoutItem> calculate_layout(PackedElf<B, E> &, const std::vector<SegmentLayoutConstraint> * = nullptr);

// Compute the maximum offset+data.size() in a layout.
u64 size_for_layout(const std::vector<pepp::bts::LayoutItem> &layout) noexcept;

void write(std::span<u8> out, const std::vector<LayoutItem> &layout);
// As above, but streamed in offset order with gaps zero-filled.
void write(std::ostream &out, std::vector<LayoutItem> layout);
// As above, but perform write via a memory-mapped file rather than standard IO.
// Returns the memory-mapped object, which will be closed automatically when destroyed.
std::shared_ptr<pepp::bts::MappedFile> write_mmap(const std::string &path, const std::vector<LayoutItem> &layout);

template <ElfBits B, ElfEndian E> void ensure_section_header_table(PackedGrowableElfFile<B, E> &elf) {
  if (!elf.section_headers.empty()) return;
  elf.add_section(create_null_header<B, E>());
  auto idx = elf.add_section(create_shstrtab_header<B, E>(1));

  elf.header.e_shstrndx = 1;
  PackedStringWriter<B, E> writer(elf, elf.header.e_shstrndx);
  static const char hdr[] = ".shstrtab";
  writer.add_string(bits::span<const char>(hdr));
}

template <ElfBits B, ElfEndian E>
u16 add_named_section(PackedGrowableElfFile<B, E> &elf, std::string_view name, SectionTypes type, u16 link) {
  PackedElfShdr<B, E> shdr;
  PackedStringWriter<B, E> writer(elf, elf.header.e_shstrndx);
  shdr.sh_type = bits::to_underlying(type);
  shdr.sh_name = writer.add_string(name);
  shdr.sh_link = link;
  return elf.add_section(std::move(shdr));
}

namespace detail {
// Add a symbol table of type SHT_SYMTAB or SHT_DYNSYM. Eagerly add the null symbol to the table, ensuring the strtab
// has a null string available.
template <ElfBits B, ElfEndian E>
u16 add_symbol_table(PackedGrowableElfFile<B, E> &elf, std::string_view name, u16 strtab_idx, SectionTypes type) {
  PackedElfShdr<B, E> shdr;
  PackedStringWriter<B, E> writer(elf, elf.header.e_shstrndx);
  shdr.sh_type = bits::to_underlying(type);
  shdr.sh_name = writer.add_string(name);
  shdr.sh_link = strtab_idx;
  shdr.sh_info = 1;
  shdr.sh_entsize = sizeof(PackedElfSymbol<B, E>);
  shdr.sh_size = sizeof(PackedElfSymbol<B, E>);
  const auto index = static_cast<u16>(elf.add_section(std::move(shdr)));
  PackedStringWriter<B, E>(elf, strtab_idx).add_string(std::string_view{});
  elf.section_data[index]->append(create_null_symbol<B, E>());
  return index;
}
} // namespace detail

template <ElfBits B, ElfEndian E>
u16 add_named_symtab(PackedGrowableElfFile<B, E> &elf, std::string_view name, u16 strtab_idx) {
  return detail::add_symbol_table(elf, name, strtab_idx, SectionTypes::SHT_SYMTAB);
}
template <ElfBits B, ElfEndian E>
u16 add_named_dynsymtab(PackedGrowableElfFile<B, E> &elf, std::string_view name, u16 strtab_idx) {
  return detail::add_symbol_table(elf, name, strtab_idx, SectionTypes::SHT_DYNSYM);
}
template <ElfBits B, ElfEndian E>
u16 add_named_dynamic(PackedGrowableElfFile<B, E> &elf, std::string_view name, u16 strtab_idx) {
  PackedElfShdr<B, E> shdr;
  PackedStringWriter<B, E> writer(elf, elf.header.e_shstrndx);
  shdr.sh_type = bits::to_underlying(SectionTypes::SHT_DYNAMIC);
  shdr.sh_name = writer.add_string(name);
  shdr.sh_link = strtab_idx;
  return elf.add_section(std::move(shdr));
}
template <ElfBits B, ElfEndian E> u16 add_gnu_version(PackedGrowableElfFile<B, E> &elf, u16 symtab_idx) {
  PackedElfShdr<B, E> shdr;
  PackedStringWriter<B, E> writer(elf, elf.header.e_shstrndx);
  shdr.sh_type = bits::to_underlying(SectionTypes::SHT_GNU_versym);
  shdr.sh_name = writer.add_string(".gnu.version");
  shdr.sh_link = symtab_idx;
  shdr.sh_flags |= bits::to_underlying(SectionFlags::SHF_ALLOC);
  shdr.sh_addralign = 2;
  return elf.add_section(std::move(shdr));
}
template <ElfBits B, ElfEndian E> u16 add_gnu_version_r(PackedGrowableElfFile<B, E> &elf, u16 dynstr) {
  PackedElfShdr<B, E> shdr;
  PackedStringWriter<B, E> writer(elf, elf.header.e_shstrndx);
  shdr.sh_type = bits::to_underlying(SectionTypes::SHT_GNU_verneed);
  shdr.sh_name = writer.add_string(".gnu.version_r");
  shdr.sh_link = dynstr;
  shdr.sh_flags |= bits::to_underlying(SectionFlags::SHF_ALLOC);
  shdr.sh_addralign = sizeof(Word<B, E>);
  return elf.add_section(std::move(shdr));
}
template <ElfBits B, ElfEndian E> u16 add_gnu_version_d(PackedGrowableElfFile<B, E> &elf, u16 dynstr) {
  PackedElfShdr<B, E> shdr;
  PackedStringWriter<B, E> writer(elf, elf.header.e_shstrndx);
  shdr.sh_type = bits::to_underlying(SectionTypes::SHT_GNU_verdef);
  shdr.sh_name = writer.add_string(".gnu.version_d");
  shdr.sh_link = dynstr;
  shdr.sh_flags |= bits::to_underlying(SectionFlags::SHF_ALLOC);
  shdr.sh_addralign = sizeof(Word<B, E>);
  return elf.add_section(std::move(shdr));
}

template <ElfBits B, ElfEndian E>
u16 add_named_rel(PackedGrowableElfFile<B, E> &elf, std::string_view name, u16 symtab_idx, u16 section_idx) {
  PackedElfShdr<B, E> shdr;
  PackedStringWriter<B, E> writer(elf, elf.header.e_shstrndx);
  shdr.sh_type = bits::to_underlying(SectionTypes::SHT_REL);
  shdr.sh_name = writer.add_string(name);
  shdr.sh_link = symtab_idx;
  shdr.sh_info = section_idx;
  return elf.add_section(std::move(shdr));
}

template <ElfBits B, ElfEndian E>
u16 add_named_rela(PackedGrowableElfFile<B, E> &elf, std::string_view name, u16 symtab_idx, u16 section_idx) {
  PackedElfShdr<B, E> shdr;
  PackedStringWriter<B, E> writer(elf, elf.header.e_shstrndx);
  shdr.sh_type = bits::to_underlying(SectionTypes::SHT_RELA);
  shdr.sh_name = writer.add_string(name);
  shdr.sh_link = symtab_idx;
  shdr.sh_info = section_idx;
  return elf.add_section(std::move(shdr));
}

template <ElfBits B, ElfEndian E> std::string_view section_name(const PackedElf<B, E> &elf, u32 index) {
  const u16 strndx = elf.header.e_shstrndx;
  if (strndx == 0 || strndx >= elf.section_headers.size() || index >= elf.section_headers.size()) return {};
  const auto span = PackedStringReader<B, E>(elf.section_headers[strndx], elf.section_data[strndx])
                        .get_string_span(elf.section_headers[index].sh_name);
  return {span.data(), span.size()};
}

template <ElfBits B, ElfEndian E> u16 find_named_section(const PackedElf<B, E> &elf, std::string_view name) {
  for (u16 it = 1; it < elf.section_headers.size(); ++it)
    if (section_name(elf, it) == name) return it;
  return 0;
}

template <ElfBits B, ElfEndian E>
std::vector<LoadSegment> group_load_segments(const PackedElf<B, E> &elf, u16 from, u16 to, u64 max_page_size,
                                             u64 max_gap) {
  using namespace bits;
  std::vector<LoadSegment> ret;
  // The segment being grown, if any.
  struct Run {
    u64 end;
    bool has_nobits;
  };
  std::optional<Run> run;
  for (u16 index = from; index < to; ++index) {
    const auto &shdr = elf.section_headers[index];
    const word<B> sh_flags = shdr.sh_flags;
    if ((sh_flags & bits::to_underlying(SectionFlags::SHF_ALLOC)) == 0) {
      run.reset();
      continue;
    }
    // Mark all allocated segments are readable
    u32 pf = bits::to_underlying(SegmentFlags::PF_R);
    if (sh_flags & bits::to_underlying(SectionFlags::SHF_WRITE)) pf |= bits::to_underlying(SegmentFlags::PF_W);
    if (sh_flags & bits::to_underlying(SectionFlags::SHF_EXECINSTR)) pf |= bits::to_underlying(SegmentFlags::PF_X);
    const auto flags = static_cast<SegmentFlags>(pf);
    const bool nobits = shdr.sh_type == bits::to_underlying(SectionTypes::SHT_NOBITS);
    // A growable file's sh_size is only set at layout, except for NOBITS.
    const auto &data = elf.section_data[index];
    const u64 extent = nobits || !data ? static_cast<u64>(shdr.sh_size) : data->size();
    const u64 address = shdr.sh_addr;
    const u64 align = std::max<u64>(shdr.sh_addralign, 1);
    const bool occupies_memory = extent > 0;
    // File data after a NOBITS would sit past p_filesz. A trailing NOBITS is fine.
    const bool blocked = run && run->has_nobits && !nobits && occupies_memory;
    const u64 start = run ? bits::align_up(run->end, align) : 0;
    const bool shares_page = run && address / max_page_size == (run->end - 1) / max_page_size;
    const bool adjacent = run && ret.back().flags == flags && address - start <= max_gap;
    if (run && !blocked && address >= start && (shares_page || adjacent)) {
      if (occupies_memory) ret.back().flags |= flags;
      auto &constraint = ret.back().constraint;
      constraint.to_sec = index;
      constraint.alignment = std::max(constraint.alignment, align);
      run->end = address + extent;
      run->has_nobits |= nobits;
    } else if (occupies_memory) {
      SegmentLayoutConstraint constraint;
      constraint.alignment = std::max(align, max_page_size);
      constraint.from_sec = constraint.to_sec = index;
      constraint.update_sec_addrs = false; // The sections already carry their addresses.
      ret.push_back({flags, constraint});
      run = Run{address + extent, nobits};
    } else run.reset();
  }
  return ret;
}

template <ElfBits B, ElfEndian E> bits::span<const u8> section_bytes(const PackedElf<B, E> &elf, u16 index) {
  if (index == 0 || index >= elf.section_data.size()) return {};
  const auto &data = elf.section_data[index];
  return data->get(0, data->size());
}

template <ElfBits B, ElfEndian E>
bits::span<const u8> section_bytes(const PackedElf<B, E> &elf, std::string_view name) {
  return section_bytes(elf, find_named_section(elf, name));
}

template <ElfBits B, ElfEndian E>
std::optional<bits::span<const u8>> section_bytes(const PackedElf<B, E> &elf, u16 index, u64 offset, u64 length) {
  // Do not call the non-optional overload. Not all AStorage are gaurenteed to be contiguous over the entire section.
  // By extracting only the subspan of interest via get(), there is a higher likelihood that all storage types can
  // support this operation.
  if (index == 0 || index >= elf.section_data.size()) return std::nullopt;
  else if (const AStorage &data = *elf.section_data[index]; offset > data.size() || length > data.size() - offset)
    return std::nullopt;
  else if (length == 0) return bits::span<const u8>{};
  // get() is empty when the range spans storage which is not contiguous.
  else if (const auto ret = data.get(offset, length); ret.size() != length) return std::nullopt;
  else return ret;
}

template <ElfBits B, ElfEndian E> u16 section_at_address(const PackedElf<B, E> &elf, u64 address) {
  for (u16 it = 1; it < elf.section_headers.size(); ++it) {
    const auto &header = elf.section_headers[it];
    const u64 flags = header.sh_flags, low = header.sh_addr, size = header.sh_size;
    if (flags & bits::to_underlying(SectionFlags::SHF_ALLOC) && low <= address && address - low < size) return it;
  }
  return 0;
}

template <ElfBits B, ElfEndian E>
bool section_in_segment(const PackedElfShdr<B, E> &section, const PackedElfPhdr<B, E> &segment) {
  using namespace bits;
  using Interval = pepp::core::Interval<u64>;
  // Create a closed interval that is empty when size==0.
  const auto range = [](u64 start, u64 size) { return size == 0 ? Interval() : Interval(start, start + size - 1); };
  const auto holds = [size = u64(section.sh_size), &range](u64 outer_start, u64 outer_size, u64 start) {
    const auto outer = range(outer_start, outer_size);
    // Section is non-empty, must be contained entirely within segment.
    if (size != 0) return pepp::core::contains(outer, range(start, size));
    // Section is emoty, segment is non-empty. Segment must contain the section's only address.
    else if (outer.valid()) return pepp::core::contains(outer, start);
    // both segment and section are empty. Must share exact address.
    else return start == outer_start;
  };
  // If ALLOC, true only if section entirely inside segment based on memory addresses.
  if (u64(section.sh_flags) & (u64)SectionFlags::SHF_ALLOC)
    return holds(segment.p_vaddr, segment.p_memsz, section.sh_addr);
  // NOBITS that is not ALLOC can't be in a segment, because it would have no memsize or filesize
  else if ((u32)section.sh_type == (u32)SectionTypes::SHT_NOBITS) return false;
  // The segment is load, but the section is not ALLOC, so it is meaningless.
  else if ((u32)segment.p_type == (u32)SegmentType::PT_LOAD) return false;
  // Otherwise check if the section is entirely inside segment based on file offsets.
  else return holds(segment.p_offset, segment.p_filesz, section.sh_offset);
}

template <ElfBits B, ElfEndian E>
std::expected<std::vector<u8>, std::string> flatten_segments(const PackedInputElfFile<B, E> &elf, size_t max_size) {
  const auto loadable = [](const auto &phdr) { return u32(phdr.p_type) == bits::to_underlying(SegmentType::PT_LOAD); };
  size_t size = 0;
  // First loop to determine size, to avoid re-allocating vector multiple times
  for (const auto &phdr : elf.program_headers) {
    if (!loadable(phdr)) continue;
    const u64 address = phdr.p_vaddr, file_size = phdr.p_filesz, memory_size = phdr.p_memsz;
    // Compare without adding, so that a segment at the top of a 64-bit address space cannot wrap.
    if (memory_size > max_size || address > max_size - memory_size)
      return std::unexpected("a PT_LOAD segment ends past max_size");
    else if (file_size > memory_size) return std::unexpected("a PT_LOAD segment's p_filesz exceeds its p_memsz");
    size = std::max<size_t>(size, address + memory_size);
  }
  // While 0-init is slow(er), it gaurentees that gaps between segments are 0-padded.
  // TODO: explicitly identify gaps, and only zero-fill those.
  std::vector<u8> ret(size, 0);
  for (u16 index = 0; index < elf.program_headers.size(); ++index) {
    const auto &phdr = elf.program_headers[index];
    if (!loadable(phdr) || u64(phdr.p_filesz) == 0) continue;
    const auto data = elf.segment_data(index);
    const auto bytes = data ? data->get(0, u64(phdr.p_filesz)) : bits::span<const u8>{};
    if (bytes.size() != u64(phdr.p_filesz))
      return std::unexpected("a PT_LOAD segment's bytes are past the end of the file");
    std::ranges::copy(bytes, ret.begin() + u64(phdr.p_vaddr));
  }
  return ret;
}

template <ElfBits B, ElfEndian E> void update_section_sizes(PackedElf<B, E> &elf) {
  for (size_t i = 1; i < elf.section_headers.size(); ++i) {
    auto &shdr = elf.section_headers[i];
    // Per TIS ELF 1.2 sh_size is a filesize. For NOBITS, it is the memory size.
    // Our storage reports file size, so special-case NOBITS.
    if (elf.section_data[i] && shdr.sh_type != bits::to_underlying(SectionTypes::SHT_NOBITS))
      shdr.sh_size = elf.section_data[i]->size();
  }
}

template <ElfBits B, ElfEndian E>
u64 assign_file_offsets(PackedElf<B, E> &elf, const std::vector<SegmentLayoutConstraint> *constraints) {
  // Sentinel value if a section does not belong to any segment constraint
  static constexpr u16 NO_OWNER = 0xFFFF;
  using PackedElf = PackedElf<B, E>;
  // Returns the number of bytes a section occupies in the file.
  const auto file_size = [&elf](size_t index) -> u64 {
    const auto &shdr = elf.section_headers[index];
    return shdr.sh_type == bits::to_underlying(SectionTypes::SHT_NOBITS) ? 0 : u64(shdr.sh_size);
  };

  // The ith constraint is for the ith segment, so they must be the same size.
  if (constraints && constraints->size() > elf.program_headers.size())
    throw std::logic_error("calculate_layout: more segment constraints than segments");

  // If a segment maps the headers, the section header table ends the file.
  const u64 sizeof_headers = constraints && !constraints->empty() ? constraints->front().sizeof_headers : 0;
  u64 rolling_offset = sizeof(typename PackedElf::Ehdr);
  const auto append_section_headers = [&] {
    if (elf.section_headers.empty()) return;
    elf.header.e_shoff = rolling_offset;
    rolling_offset += elf.header.e_shentsize * elf.header.e_shnum;
  };
  if (sizeof_headers == 0) append_section_headers();
  if (!elf.program_headers.empty()) {
    elf.header.e_phoff = rolling_offset;
    rolling_offset += elf.header.e_phentsize * elf.header.e_phnum;
  }
  if (sizeof_headers != 0 && rolling_offset > sizeof_headers)
    throw std::logic_error("not enough room for program headers");

  // Record which constraint (an index) first place a section so that no section can be placed twice.
  std::vector<u16> owner(elf.section_headers.size(), NO_OWNER);
  // Extra alignment a segment imposes on the section it begins at, over that section's own sh_addralign.
  std::vector<u64> over_align(elf.section_headers.size(), 0);

  // Compute over-alignment on sections imposed by segments, and group sections by their owning constraint.
  for (u16 it = 0; constraints && it < constraints->size(); ++it) {
    const auto &constraint = (*constraints)[it];
    // The caller manually edited this segment's header, so leave it alone.
    if (constraint.from_sec == 0) [[unlikely]]
      continue;
    else if (constraint.to_sec >= elf.section_headers.size()) [[unlikely]]
      throw std::logic_error("calculate_layout: segment constraint references nonexistent section");
    else if (constraint.to_sec < constraint.from_sec) [[unlikely]]
      throw std::logic_error("calculate_layout: segment constraint covers no sections");

    // Segments require that sections start at sh_offset % page_size == p_vaddr % page_size
    // Aligning the file offset to max(segment.p_align, section.sh_addralign) should satisfy this requirement.
    if (constraint.update_sec_addrs)
      over_align[constraint.from_sec] = std::max<u64>(constraint.alignment, over_align[constraint.from_sec]);
    // A NOBITS section advances a segment's addresses without advancing its file offsets, so a NOBITS in the middle of
    // a segment will not work as expected.
    bool seen_nobits = false;
    // Count how many sections have already been claimed by an earlier segment.
    size_t already_claimed = 0;
    for (u16 jt = constraint.from_sec; jt <= constraint.to_sec; ++jt) {
      if (seen_nobits && file_size(jt) != 0)
        throw std::logic_error("calculate_layout: a segment has file data after a NOBITS section");
      else if (elf.section_headers[jt].sh_addralign > constraint.alignment)
        throw std::logic_error("calculate_layout: a segment is less aligned than one of its sections");

      if (owner[jt] == NO_OWNER) owner[jt] = it;
      else already_claimed++;
      seen_nobits |= elf.section_headers[jt].sh_type == bits::to_underlying(SectionTypes::SHT_NOBITS);
    }
    // If non-0, this segment overlaps with a previous one. If all segments are claimed, this segment is a no-op for
    // placement. Partial overlap is complicated to compute addresses for, and as of 2026-09-06, unimplemented.
    // TODO: handle partial overlap cases without throwing, if possible.
    if (already_claimed != 0 && already_claimed != size_t(constraint.to_sec - constraint.from_sec + 1))
      throw std::logic_error("calculate_layout: segments partially overlap");
  }

  // Finalize header fields for program header table, excluding memory addresses.
  // Memory addresses will be assigned while evaluating section constraints.
  for (size_t i = 0; i < elf.section_headers.size(); ++i) {
    auto &shdr = elf.section_headers[i];
    // Per TIS ELF 1.2, every field of the null section entry is zero and it occupies no file space.
    if (i == 0) {
      shdr.sh_offset = shdr.sh_size = 0;
      continue;
    }
    // For pre-computed addresses, we need to perform additional work to ensure that the first section fulfills the
    // segments alignment requirement.
    else if (const auto claim = owner[i]; claim != NO_OWNER && !(*constraints)[claim].update_sec_addrs) {
      const auto &constraint = (*constraints)[claim];
      // Pre-compute addresses should match their requested alignment.
      if (const u64 own = std::max<u64>(shdr.sh_addralign, 1); shdr.sh_addr % own != 0)
        throw std::logic_error("calculate_layout: a section's address does not respect its sh_addralign");
      // Compute target offset to fulfill sh_offset % page_size == p_vaddr % page_size.
      if (i == constraint.from_sec) {
        rolling_offset = std::max(rolling_offset, constraint.sizeof_headers);
        const u64 align = std::max<u64>(constraint.alignment, 1);
        u64 congruent = bits::align_down(rolling_offset, align) + (shdr.sh_addr % align);
        if (congruent < rolling_offset) congruent += align;
        rolling_offset = congruent;
      }
      // Advance our offset by the difference in section addresses to match the caller's address assignment.
      else {
        const auto &anchor = elf.section_headers[constraint.from_sec];
        const u64 target = anchor.sh_offset + (shdr.sh_addr - anchor.sh_addr);
        if (shdr.sh_addr < anchor.sh_addr) throw std::logic_error("calculate_layout: section addresses must increase");
        else if (target < rolling_offset) throw std::logic_error("calculate_layout: a segment's sections overlap");
        else rolling_offset = target;
      }
    }
    // This function is responsible for computing the address of the section; ensure we abide by its alignment.
    else if (const u64 align = std::max<u64>(shdr.sh_addralign, over_align[i]); align > 1)
      rolling_offset = bits::align_up(rolling_offset, align);

    shdr.sh_offset = rolling_offset;
    rolling_offset += file_size(i);
  }

  // Apply segment layout constraints if provided
  for (u16 it = 0; constraints && it < constraints->size(); ++it) {
    const auto &constraint = (*constraints)[it];
    if (constraint.from_sec == 0) continue; // The caller manually edited this segment's header, so leave it alone.

    auto &phdr = elf.program_headers[it];
    const u64 first_offset = elf.section_headers[constraint.from_sec].sh_offset;
    phdr.p_offset = constraint.sizeof_headers != 0 ? 0 : first_offset;
    // Do not use sh_size directly, because it reports memory size for NOBITS.
    phdr.p_filesz =
        elf.section_headers[constraint.to_sec].sh_offset + file_size(constraint.to_sec) - u64(phdr.p_offset);
    phdr.p_align = constraint.alignment;

    if (constraint.update_sec_addrs) {
      u64 base_address = bits::align_up(constraint.base_address, constraint.alignment);
      for (u16 jt = constraint.from_sec; jt <= constraint.to_sec; ++jt) {
        // Wholly covered by an earlier segment, which already placed every one of these sections.
        // TODO: will no longer be true when we allow partial overlap.
        if (owner[jt] != it) break;
        auto &shdr = elf.section_headers[jt];
        // Ensure that each section's address retains its requested alignment.
        if (shdr.sh_addralign > 1) base_address = bits::align_up(base_address, shdr.sh_addralign);
        shdr.sh_addr = base_address;
        base_address += shdr.sh_size;
      }
    }
    // Read the address back from the first section to avoid errors around pre-computed addresses, nested segments.
    const u64 first_address = elf.section_headers[constraint.from_sec].sh_addr;
    const u64 bytes_before_first = first_offset - phdr.p_offset;
    if (first_address < bytes_before_first) throw std::logic_error("not enough room for program headers");
    phdr.p_vaddr = phdr.p_paddr = first_address - bytes_before_first;

    // Compute last address of final section.
    const u64 end_to = elf.section_headers[constraint.to_sec].sh_addr + elf.section_headers[constraint.to_sec].sh_size;
    phdr.p_memsz = end_to - phdr.p_vaddr;
  }

  if (sizeof_headers != 0) {
    rolling_offset = bits::align_up(rolling_offset, sizeof(word<B>));
    append_section_headers();
  }
  return rolling_offset;
}

template <ElfBits B, ElfEndian E> std::vector<LayoutItem> layout_items(PackedElf<B, E> &elf) {
  using PackedElf = PackedElf<B, E>;
  // 3 is a magic constant including ehdr, shdr, and phdr
  std::vector<LayoutItem> ret;
  auto &shdrs = elf.section_headers;
  ret.reserve(shdrs.size() + 3);
  ret.emplace_back(LayoutItem{0, std::span<u8>(reinterpret_cast<u8 *>(&elf.header), sizeof(typename PackedElf::Ehdr))});
  if (!shdrs.empty())
    ret.emplace_back(LayoutItem{elf.header.e_shoff, std::span<u8>(reinterpret_cast<u8 *>(shdrs.data()),
                                                                  sizeof(typename PackedElf::Shdr) * shdrs.size())});
  if (!elf.program_headers.empty())
    ret.emplace_back(
        LayoutItem{elf.header.e_phoff, std::span<u8>(reinterpret_cast<u8 *>(elf.program_headers.data()),
                                                     sizeof(typename PackedElf::Phdr) * elf.program_headers.size())});
  for (size_t i = 1; i < shdrs.size(); ++i)
    if (elf.section_data[i]) elf.section_data[i]->calculate_layout(ret, shdrs[i].sh_offset);
  return ret;
}

template <ElfBits B, ElfEndian E>
std::vector<LayoutItem> calculate_layout(PackedElf<B, E> &elf,
                                         const std::vector<SegmentLayoutConstraint> *constraints) {
  update_section_sizes(elf);
  assign_file_offsets(elf, constraints);
  return layout_items(elf);
}

} // namespace pepp::bts
