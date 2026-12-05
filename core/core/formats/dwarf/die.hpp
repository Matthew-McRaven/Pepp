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
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "core/formats/byte_cursor.hpp"
#include "core/formats/dwarf/abbrev.hpp"
#include "core/formats/dwarf/enums.hpp"
#include "core/formats/dwarf/forms.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/formats/elf/packed_types.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/span.hpp"
namespace pepp::bts {

// A decoded debugging information entry. Strings and blocks point into .debug_info.
struct DebugInfoEntry {
  // Offset to the start of this entry in .debug_info, which is the abbreviation code.
  size_t offset = 0;
  // Number of ancestors (Section 2.3). 0 if the root.
  u32 depth = 0;
  Tags tag;
  bool has_children = false;
  std::vector<std::pair<AttributeNames, FormValue>> attributes;
  // Returns null if the entry has no attribute name.
  const FormValue *find(AttributeNames name) const;
};

template <ElfEndian E> class DebugInfoEntryIterator;

// Base decoder for a single unit. That unit's header supplies the abbreviations and address
// size.
template <ElfEndian E> class DebugInfoEntryReader {
  friend class DebugInfoEntryIterator<E>;
  // Constructs end iterator.
  DebugInfoEntryReader() = default;

public:
  // entries contains all of the bytes of the unit  in .debug_info. abbreviations must outlive the reader.
  DebugInfoEntryReader(size_t offset, bits::span<const u8> entries, const std::vector<Abbreviation> &abbreviations,
                       u8 address_size) noexcept
      : _offset(offset), _entries(entries), _abbreviations(&abbreviations), _address_size(address_size) {}

  // Offset in .debug_info of the first byte after the unit.
  size_t end_offset() const noexcept { return _offset + _entries.size(); }
  // Decode the unit's root entry. Per Section 7.5, a unit header is followed by one unit entry and its children.
  std::expected<DebugInfoEntry, std::string> root() const;
  // Iterate over the unit's entries in prefix order, decoding each on increment.
  DebugInfoEntryIterator<E> begin() const { return DebugInfoEntryIterator<E>(*this); }
  std::default_sentinel_t end() const noexcept { return {}; }

private:
  // Decode the entry whose abbreviation code is at c. Returns an error if no abbreviation declares the code or a value
  // is malformed.
  std::expected<DebugInfoEntry, std::string> read(ByteCursor &c, u32 depth) const;
  size_t _offset = 0;
  bits::span<const u8> _entries;
  const std::vector<Abbreviation> *_abbreviations = nullptr;
  u8 _address_size = 0;
};

// A forward iterator over one unit's entries in prefix order. After yielding an error, the iterator reaches the end.
// References to entries are valid only until the next increment.
template <ElfEndian E> class DebugInfoEntryIterator {
public:
  using iterator_concept = std::forward_iterator_tag;
  // operator* returns a class data member, which breaks legacy forward iterators.
  using iterator_category = std::input_iterator_tag;
  using difference_type = std::ptrdiff_t;
  using value_type = std::expected<DebugInfoEntry, std::string>;
  using pointer = const value_type *;
  using reference = const value_type &;

  // The end iterator.
  DebugInfoEntryIterator() = default;
  explicit DebugInfoEntryIterator(const DebugInfoEntryReader<E> &reader) : _reader(reader), _cursor(reader._entries) {
    advance();
  }
  reference operator*() const noexcept { return *_entry; }
  pointer operator->() const noexcept { return &*_entry; }
  DebugInfoEntryIterator &operator++();
  DebugInfoEntryIterator operator++(int);
  bool operator==(std::default_sentinel_t) const noexcept { return !_entry; }
  // A default-constructed iterator equals every exhausted iterator.
  bool operator==(const DebugInfoEntryIterator &other) const noexcept {
    return _entry.has_value() == other._entry.has_value() && (!_entry || _cursor.offset == other._cursor.offset);
  }

private:
  void advance();
  DebugInfoEntryReader<E> _reader;
  ByteCursor _cursor;
  // Depth of the entry after _entry, before null entries close chains.
  u32 _depth = 0;
  std::optional<value_type> _entry;
};

// Write one unit's entries into .debug_info. The subclass for each unit type (e.g., CompileUnitWriter) writes the
// header.
template <ElfEndian E> class DebugInfoEntryWriter {
public:
  DebugInfoEntryWriter(AStorage &out, u8 address_size) noexcept : _out(out), _address_size(address_size) {}

  // Begin an entry with its abbreviation code. Per Section 7.5.2, its attribute values follow in the abbreviation's
  // order.
  void entry(u64 code);
  // Append a null entry, which ends the current chain of siblings (Section 2.3).
  void end_children();
  // Append one attribute value. Returns its offset in `out`, so that a caller can relocate it.
  size_t value(AttributeForms form, const FormValue &value);
  // Append a DW_FORM_addr value, which is address_size bytes (Section 7.5.5). Returns its offset in `out`.
  size_t address(u64 address);
  // Append a DW_FORM_exprloc with an DW_OP_addr value (Section 2.5.1.1). Returns the operand's offset
  // in out, so that a caller can relocate it.
  size_t address_location(u64 value);

protected:
  AStorage &_out;
  u8 _address_size;
};

template <ElfEndian E> void DebugInfoEntryWriter<E>::entry(u64 code) {
  if (code == 0) throw std::logic_error("DebugInfoEntryWriter: use end_children() for a null entry");
  _out.append_uleb(code);
}

template <ElfEndian E> void DebugInfoEntryWriter<E>::end_children() { _out.append_uleb(0); }

template <ElfEndian E> size_t DebugInfoEntryWriter<E>::value(AttributeForms form, const FormValue &value) {
  const auto ret = _out.size();
  write_form<E>(_out, form, value);
  return ret;
}

template <ElfEndian E> size_t DebugInfoEntryWriter<E>::address(u64 address) {
  const auto ret = _out.size();
  detail::write_address<E>(_out, _address_size, address);
  return ret;
}

template <ElfEndian E> size_t DebugInfoEntryWriter<E>::address_location(u64 value) {
  _out.append_uleb(1 + _address_size);
  _out.append(bits::to_underlying(Operations::DW_OP_addr));
  return address(value);
}

template <ElfEndian E>
std::expected<DebugInfoEntry, std::string> DebugInfoEntryReader<E>::read(ByteCursor &c, u32 depth) const {
  const auto offset = c.offset;
  const u64 code = c.uleb();
  const auto abbreviation = std::ranges::find(*_abbreviations, code, &Abbreviation::code);
  if (!c.ok()) return std::unexpected(c.error);
  else if (abbreviation == _abbreviations->end()) return std::unexpected("no abbreviation declares the entry's code");
  DebugInfoEntry ret{.offset = _offset + offset,
                     .depth = depth,
                     .tag = abbreviation->tag,
                     .has_children = abbreviation->children == ChildrenDetermination::DW_CHILDREN_yes};
  for (const auto &[name, form] : abbreviation->attributes) {
    // read_form does not know the unit's address_size, so decode DW_FORM_addr here (Section 7.5.5).
    if (form == AttributeForms::DW_FORM_addr)
      ret.attributes.emplace_back(name, FormValue{.number = detail::read_address<E>(c, _address_size)});
    else ret.attributes.emplace_back(name, read_form<E>(c, form));
  }
  if (!c.ok()) return std::unexpected(c.error);
  return ret;
}

template <ElfEndian E> std::expected<DebugInfoEntry, std::string> DebugInfoEntryReader<E>::root() const {
  ByteCursor c{_entries};
  return read(c, 0);
}

template <ElfEndian E> void DebugInfoEntryIterator<E>::advance() {
  // Per Section 2.3, a null entry ends a chain of siblings, so the entry after it is a sibling of the chain's owner.
  for (ByteCursor peek = _cursor; _cursor.remaining() > 0 && peek.uleb() == 0 && peek.ok(); peek = _cursor) {
    if (_depth == 0) {
      _entry = std::unexpected("null entry outside of any children");
      return;
    }
    _cursor = peek;
    --_depth;
  }
  if (_cursor.remaining() == 0) {
    if (_depth == 0) _entry.reset();
    else _entry = std::unexpected("unit ends before the null entry closing its children");
  } else if (_depth == 0 && _cursor.offset != 0) {
    // Section 7.5 allows one unit entry per unit.
    _entry = std::unexpected("unit has more than one root entry");
  } else {
    _entry = _reader.read(_cursor, _depth);
    if (*_entry && (*_entry)->has_children) ++_depth;
  }
}

template <ElfEndian E> auto DebugInfoEntryIterator<E>::operator++() -> DebugInfoEntryIterator & {
  if (_entry->has_value()) advance();
  else _entry.reset();
  return *this;
}

template <ElfEndian E> auto DebugInfoEntryIterator<E>::operator++(int) -> DebugInfoEntryIterator {
  auto ret = *this;
  ++*this;
  return ret;
}

} // namespace pepp::bts
