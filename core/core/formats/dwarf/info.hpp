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
#include <algorithm>
#include <cstddef>
#include <expected>
#include <iterator>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "../../integers.h"
#include "core/formats/byte_cursor.hpp"
#include "core/formats/dwarf/enums.hpp"
#include "core/formats/dwarf/forms.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/formats/elf/packed_types.hpp"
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

// One attribute specification of an abbreviation, per Section 7.5.4.
// Serialized as a LEB128 pair, so this struct does not appear in the specification.
struct AttributeSpecification {
  AttributeNames name;
  AttributeForms form;
  bool operator==(const AttributeSpecification &) const = default;
};

// One abbreviation declaration, per Section 7.5.3.
// Serialized as a LEB128 pair, so this struct does not appear in the specification.
struct Abbreviation {
  u64 code;
  Tags tag;
  ChildrenDetermination children;
  std::vector<AttributeSpecification> attributes;
  bool operator==(const Abbreviation &) const = default;
};

// Appends an abbreviations table, ending in a 0 code, and returns its offset in `out`.
// DW_FORM_implicit_const is not supported, since its specification carries a third part.
// Per: Section 7.5.3 and 4.
size_t write_abbreviations(AStorage &out, bits::span<const Abbreviation> abbreviations);
// Decode the abbreviations table at offset in .debug_abbrev. Like write_abbreviations, rejects DW_FORM_implicit_const.
std::expected<std::vector<Abbreviation>, std::string> parse_abbreviations(bits::span<const u8> abbrev, size_t offset);

// Streams one compilation unit into .debug_info: the header on construction, entries as they are written, and
// unit_length when finished. Nothing else may be appended to `out` until finish() returns.
template <ElfEndian E> class CompileUnitWriter {
public:
  CompileUnitWriter(AStorage &out, u8 address_size, u32 debug_abbrev_offset);

  // Section 7.5.1.1 item 2.
  static constexpr u16 version() noexcept { return 5; }
  // Section 7.5.2 an entry is its abbreviation code, then its attribute values in the abbreviation's order.
  void entry(u64 code);
  // Append a single null
  void end_children();
  // Appends one attribute value. Returns its offset in `out`, so that a caller can relocate it.
  size_t value(AttributeForms form, const FormValue &value);
  // Appends a DW_FORM_addr value, which is address_size bytes (Section 7.5.5). Returns its offset in `out`.
  size_t address(u64 address);
  // Offset in `out` of the header's debug_abbrev_offset, so that a caller can relocate it.
  size_t abbrev_offset_field() const noexcept;
  // Patches unit_length. Returns the offset of the unit within `out`.
  size_t finish();

private:
  AStorage &_out;
  u8 _address_size;
  size_t _unit;
};

// A decoded compilation unit entry (Section 3.1.1). Strings point into .debug_info.
struct CompileUnitEntry {
  Tags tag;
  std::vector<std::pair<AttributeNames, FormValue>> attributes;
  // Returns null if the abbreviation does not declare name.
  const FormValue *find(AttributeNames name) const {
    for (const auto &[key, value] : attributes)
      if (key == name) return &value;
    return nullptr;
  }
};

// A forward range over the compilation unit entries of .debug_info, without their children. Each abbreviation table is
// decoded once.
// TODO: replace string errors with an error code, as ArchiveError does.
template <ElfEndian E> class CompileUnitReader {
public:
  using value_type = std::expected<CompileUnitEntry, std::string>;
  // abbrev must be all of .debug_abbrev, since each unit header holds an offset into it.
  CompileUnitReader(bits::span<const u8> info, bits::span<const u8> abbrev) noexcept : _info(info), _abbrev(abbrev) {}

  // After yielding an error, the iterator advances to end().
  class const_iterator {
  public:
    using iterator_category = std::forward_iterator_tag;
    using difference_type = std::ptrdiff_t;
    using value_type = CompileUnitReader::value_type;
    using pointer = const value_type *;
    using reference = const value_type &;

    // The end iterator.
    const_iterator() = default;
    reference operator*() const noexcept;
    pointer operator->() const noexcept;
    const_iterator &operator++();
    const_iterator operator++(int);
    bool operator==(const const_iterator &other) const noexcept;

  private:
    friend class CompileUnitReader;
    const_iterator(const CompileUnitReader *owner, size_t offset);
    void load(size_t offset);
    const CompileUnitReader *_owner = nullptr;
    size_t _offset = 0, _next = 0;
    std::optional<value_type> _entry;
  };
  const_iterator begin() const { return const_iterator(this, 0); }
  const_iterator end() const noexcept { return const_iterator(); }
  const_iterator cbegin() const { return begin(); }
  const_iterator cend() const noexcept { return end(); }

private:
  // Decode the entry of the unit at offset. On success, set next to the offset of the following unit.
  value_type entry_at(size_t offset, size_t &next) const;
  std::expected<const std::vector<Abbreviation> *, std::string> abbreviations(u32 offset) const;
  bits::span<const u8> _info, _abbrev;
  // Keyed by offset in .debug_abbrev.
  mutable std::map<u32, std::vector<Abbreviation>> _tables;
};

template <ElfEndian E>
CompileUnitWriter<E>::CompileUnitWriter(AStorage &out, u8 address_size, u32 debug_abbrev_offset)
    : _out(out), _address_size(address_size) {
  PackedCompileUnitHeader<E> packed{};
  packed.version = version();
  packed.unit_type = bits::to_underlying(UnitTypes::DW_UT_compile);
  packed.address_size = address_size;
  packed.debug_abbrev_offset = debug_abbrev_offset;
  // unit_length depends on the entries still to come, so finish() patches it.
  _unit = _out.append(packed);
}

template <ElfEndian E> void CompileUnitWriter<E>::entry(u64 code) {
  if (code == 0) throw std::logic_error("CompileUnitWriter: use end_children() for a null entry");
  _out.append_uleb(code);
}

template <ElfEndian E> void CompileUnitWriter<E>::end_children() { _out.append_uleb(0); }

template <ElfEndian E> size_t CompileUnitWriter<E>::value(AttributeForms form, const FormValue &value) {
  const auto ret = _out.size();
  write_form<E>(_out, form, value);
  return ret;
}

template <ElfEndian E> size_t CompileUnitWriter<E>::address(u64 address) {
  const auto ret = _out.size();
  detail::write_address<E>(_out, _address_size, address);
  return ret;
}

template <ElfEndian E> size_t CompileUnitWriter<E>::abbrev_offset_field() const noexcept {
  return _unit + offsetof(PackedCompileUnitHeader<E>, debug_abbrev_offset);
}

template <ElfEndian E> size_t CompileUnitWriter<E>::finish() {
  // Section 7.5.1.1 item 1: the length does not include the length field itself.
  constexpr auto length_end = offsetof(PackedCompileUnitHeader<E>, version);
  _out.set(_unit + offsetof(PackedCompileUnitHeader<E>, unit_length),
           U32<E>(static_cast<u32>(_out.size() - _unit - length_end)));
  return _unit;
}

template <ElfEndian E>
auto CompileUnitReader<E>::const_iterator::operator*() const noexcept -> reference {
  return *_entry;
}

template <ElfEndian E>
auto CompileUnitReader<E>::const_iterator::operator->() const noexcept -> pointer {
  return &*_entry;
}

template <ElfEndian E> auto CompileUnitReader<E>::const_iterator::operator++() -> const_iterator & {
  if (_entry->has_value()) load(_next);
  else _entry.reset();
  return *this;
}

template <ElfEndian E> auto CompileUnitReader<E>::const_iterator::operator++(int) -> const_iterator {
  auto ret = *this;
  ++*this;
  return ret;
}

template <ElfEndian E>
bool CompileUnitReader<E>::const_iterator::operator==(const const_iterator &other) const noexcept {
  return _entry.has_value() == other._entry.has_value() && (!_entry || _offset == other._offset);
}

template <ElfEndian E>
CompileUnitReader<E>::const_iterator::const_iterator(const CompileUnitReader *owner, size_t offset) : _owner(owner) {
  load(offset);
}

template <ElfEndian E> void CompileUnitReader<E>::const_iterator::load(size_t offset) {
  _offset = offset;
  if (offset < _owner->_info.size()) _entry = _owner->entry_at(offset, _next);
  else _entry.reset();
}

namespace detail {
// Decode the PackedCompileUnitHeader at a given offset, ensuring that it does not exceed the bounds of info.
template <ElfEndian E>
std::expected<PackedCompileUnitHeader<E>, std::string> parse_compile_unit_header(bits::span<const u8> info,
                                                                                 size_t offset) {
  if (offset > info.size()) return std::unexpected("unit offset is past the end of .debug_info");
  ByteCursor c{info.subspan(offset)};
  const auto ret = c.fixed<PackedCompileUnitHeader<E>>();
  if (!c.ok()) return std::unexpected("section too small for a unit header");
  const auto size = detail::unit_size(ret.unit_length, c.data.size());
  if (!size) return std::unexpected(size.error());
  else if (*size < sizeof(ret)) return std::unexpected("unit_length is shorter than the unit header");
  if (const u16 version = ret.version; version != 5)
    return std::unexpected("unsupported unit version " + std::to_string(version));
  if (ret.unit_type != bits::to_underlying(UnitTypes::DW_UT_compile)) return std::unexpected("unsupported unit type");
  return ret;
}
} // namespace detail

template <ElfEndian E>
auto CompileUnitReader<E>::entry_at(size_t offset, size_t &next) const -> value_type {
  using Packed = PackedCompileUnitHeader<E>;
  const auto header = detail::parse_compile_unit_header<E>(_info, offset);
  if (!header) return std::unexpected(header.error());
  const auto table = abbreviations(header->debug_abbrev_offset);
  if (!table) return std::unexpected(table.error());

  // parse_compile_unit_header checked that the unit fits in info and holds its header.
  const size_t size = offsetof(Packed, version) + u32(header->unit_length);
  next = offset + size;
  ByteCursor c{_info.subspan(offset + sizeof(Packed), size - sizeof(Packed))};
  const u64 code = c.uleb();
  const auto abbreviation = std::ranges::find(**table, code, &Abbreviation::code);
  if (abbreviation == (*table)->end()) return std::unexpected("no abbreviation declares the entry's code");
  CompileUnitEntry ret{.tag = abbreviation->tag};
  for (const auto &[name, form] : abbreviation->attributes) {
    // read_form cannot decode DW_FORM_addr because it does not know the unit's address_size.
    if (form == AttributeForms::DW_FORM_addr)
      ret.attributes.emplace_back(name, FormValue{.number = detail::read_address<E>(c, header->address_size)});
    else ret.attributes.emplace_back(name, read_form<E>(c, form));
  }
  if (!c.ok()) return std::unexpected(c.error);
  return ret;
}

template <ElfEndian E>
std::expected<const std::vector<Abbreviation> *, std::string> CompileUnitReader<E>::abbreviations(u32 offset) const {
  if (const auto it = _tables.find(offset); it != _tables.end()) return &it->second;
  auto table = parse_abbreviations(_abbrev, offset);
  if (!table) return std::unexpected(table.error());
  return &_tables.emplace(offset, std::move(*table)).first->second;
}

} // namespace pepp::bts
