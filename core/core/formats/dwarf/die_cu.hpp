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
#include <cstddef>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "core/formats/byte_cursor.hpp"
#include "core/formats/dwarf/abbrev.hpp"
#include "core/formats/dwarf/die.hpp"
#include "core/formats/dwarf/enums.hpp"
#include "core/formats/dwarf/forms.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/formats/elf/packed_types.hpp"
#include "core/formats/entry_range.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/span.hpp"
namespace pepp::bts {

#pragma pack(push, 1)
// Header of a full compilation unit, per Section 7.5.1.1 items 1-5.
template <ElfEndian E> struct PackedCompileUnitHeader {
  // Bytes following this field to the end of the unit.
  U32<E> unit_length;
  U16<E> version;
  u8 unit_type;
  u8 address_size;
  U32<E> debug_abbrev_offset;
};
#pragma pack(pop)
static_assert(sizeof(PackedCompileUnitHeader<ElfEndian::le>) == 12);

// A forward range over the root entries of the compilation units in .debug_info. The range decodes each abbreviation
// table once.
// TODO: replace string errors with an error code.
template <ElfEndian E> class CompileUnitReader : public VarEntryRange<CompileUnitReader<E>> {
public:
  using value_type = std::expected<DebugInfoEntry, std::string>;
  // abbrev must be all of .debug_abbrev, since each unit header holds an offset into it.
  CompileUnitReader(bits::span<const u8> info, bits::span<const u8> abbrev) noexcept : _info(info), _abbrev(abbrev) {}

  std::optional<value_type> entry_at(size_t offset, size_t &next) const;
  // Returns a decoder of the entries of the unit whose header is at offset. The decoder must not outlive *this.
  std::expected<DebugInfoEntryReader<E>, std::string> unit(size_t offset) const;

private:
  std::expected<const std::vector<Abbreviation> *, std::string> abbreviations(u32 offset) const;
  bits::span<const u8> _info, _abbrev;
  // Keyed by offset in .debug_abbrev. Unit decoders keep pointers to the values, so inserts must not move them.
  mutable std::map<u32, std::vector<Abbreviation>> _tables;
};

namespace detail {
// The header of a compilation unit being written. Patches unit_length on destruction.
template <ElfEndian E> class CompileUnitHeaderWriter {
public:
  // Section 7.5.1.1 item 2.
  static constexpr u16 version() noexcept { return 5; }

protected:
  CompileUnitHeaderWriter(AStorage &out, u8 address_size, u32 debug_abbrev_offset);
  ~CompileUnitHeaderWriter();
  CompileUnitHeaderWriter(const CompileUnitHeaderWriter &) = delete;
  CompileUnitHeaderWriter &operator=(const CompileUnitHeaderWriter &) = delete;

  AStorage &_storage;
  size_t _unit;
};
} // namespace detail

// A compilation unit being written into .debug_info, including its root entry (Section 7.5).
// Destroying it closes the root, and patches unit_length.
template <ElfEndian E>
class CompileUnitWriter : private detail::CompileUnitHeaderWriter<E>, public DebugInfoEntryWriter<E> {
public:
  CompileUnitWriter(AStorage &out, const Abbreviation &root, u8 address_size, u32 debug_abbrev_offset)
      : detail::CompileUnitHeaderWriter<E>(out, address_size, debug_abbrev_offset),
        DebugInfoEntryWriter<E>(out, root, address_size) {}

  using detail::CompileUnitHeaderWriter<E>::version;
  // Offset in storage to the header's debug_abbrev_offset to allow relocation by callers.
  size_t abbrev_offset_field() const noexcept {
    return this->_unit + offsetof(PackedCompileUnitHeader<E>, debug_abbrev_offset);
  }
  // Returns the offset of the unit's header underlying storage
  size_t offset() const noexcept { return this->_unit; }
};

template <ElfEndian E>
detail::CompileUnitHeaderWriter<E>::CompileUnitHeaderWriter(AStorage &out, u8 address_size, u32 debug_abbrev_offset)
    : _storage(out) {
  PackedCompileUnitHeader<E> packed{};
  packed.version = version();
  packed.unit_type = bits::to_underlying(UnitTypes::DW_UT_compile);
  packed.address_size = address_size;
  packed.debug_abbrev_offset = debug_abbrev_offset;
  // unit_length depends on unwritten entries so is patched by dtor.
  _unit = _storage.append(packed);
}

template <ElfEndian E> detail::CompileUnitHeaderWriter<E>::~CompileUnitHeaderWriter() {
  // Per Section 7.5.1.1 item 1, unit_length excludes its own field.
  constexpr auto length_end = offsetof(PackedCompileUnitHeader<E>, version);
  _storage.set(_unit + offsetof(PackedCompileUnitHeader<E>, unit_length),
               U32<E>(static_cast<u32>(_storage.size() - _unit - length_end)));
}

namespace detail {
// Decode the PackedCompileUnitHeader at offset in info. Returns the header and the unit's size.
template <ElfEndian E>
std::expected<std::pair<PackedCompileUnitHeader<E>, size_t>, std::string>
parse_compile_unit_header(bits::span<const u8> info, size_t offset) {
  using Packed = PackedCompileUnitHeader<E>;
  if (offset > info.size()) return std::unexpected("unit offset is past the end of .debug_info");
  ByteCursor c{info.subspan(offset)};
  if (const auto header = c.fixed<Packed>(); !c.ok()) return std::unexpected("section too small for a unit header");
  else if (const auto size = unit_size(header.unit_length, c.data.size()); !size) return std::unexpected(size.error());
  else if (*size < sizeof(Packed)) return std::unexpected("unit_length is shorter than the unit header");
  else if (const u16 version = header.version; version != CompileUnitHeaderWriter<E>::version())
    return std::unexpected("unsupported unit version " + std::to_string(version));
  else if (header.unit_type != bits::to_underlying(UnitTypes::DW_UT_compile))
    return std::unexpected("unsupported unit type");
  else return std::pair{header, *size};
}
} // namespace detail

template <ElfEndian E>
auto CompileUnitReader<E>::unit(size_t offset) const -> std::expected<DebugInfoEntryReader<E>, std::string> {
  const auto parsed = detail::parse_compile_unit_header<E>(_info, offset);
  if (!parsed) return std::unexpected(parsed.error());
  const auto &[header, size] = *parsed;
  const auto table = abbreviations(header.debug_abbrev_offset);
  if (!table) return std::unexpected(table.error());
  const auto first = offset + sizeof(header);
  return DebugInfoEntryReader<E>(first, _info.subspan(first, size - sizeof(header)), **table, header.address_size);
}

template <ElfEndian E>
auto CompileUnitReader<E>::entry_at(size_t offset, size_t &next) const -> std::optional<value_type> {
  if (offset >= _info.size()) return std::nullopt;
  const auto reader = unit(offset);
  if (!reader) return std::unexpected(reader.error());
  next = reader->end_offset();
  return reader->root();
}

template <ElfEndian E>
std::expected<const std::vector<Abbreviation> *, std::string> CompileUnitReader<E>::abbreviations(u32 offset) const {
  if (const auto it = _tables.find(offset); it != _tables.end()) return &it->second;
  auto table = parse_abbreviations(_abbrev, offset);
  if (!table) return std::unexpected(table.error());
  return &_tables.emplace(offset, std::move(*table)).first->second;
}

} // namespace pepp::bts
