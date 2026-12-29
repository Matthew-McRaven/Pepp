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
#include <initializer_list>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include "core/formats/byte_cursor.hpp"
#include "core/formats/dwarf/abbrev.hpp"
#include "core/formats/dwarf/enums.hpp"
#include "core/formats/dwarf/expression.hpp"
#include "core/formats/dwarf/forms.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/formats/elf/packed_types.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/span.hpp"
namespace pepp::bts {

struct DebugInfoAttribute {
  // Offset of the value in .debug_info.
  size_t offset = 0;
  AttributeNames name;
  AttributeForms form;
  FormValue value;
};

// A decoded debugging information entry. Strings and blocks point into .debug_info.
struct DebugInfoEntry {
  // Offset to the start of this entry in .debug_info, which is the abbreviation code.
  size_t offset = 0;
  // Number of ancestors (Section 2.3). 0 if the root.
  u32 depth = 0;
  u64 abbreviation_code = 0;
  Tags tag;
  bool has_children = false;
  std::vector<DebugInfoAttribute> attributes;
  // Returns null if the entry has no attribute name.
  const DebugInfoAttribute *find_attribute(AttributeNames name) const;
  // Like find_attribute(), but returns the attribute's value.
  const FormValue *find(AttributeNames name) const;
};

template <ElfEndian E> class DebugInfoEntryIterator;

// A decoder of one unit's entries.
template <ElfEndian E> class DebugInfoEntryReader {
  friend class DebugInfoEntryIterator<E>;
  // Needed by the end iterator.
  DebugInfoEntryReader() = default;

public:
  // entries starts at offset in .debug_info and ends with the unit. abbreviations must outlive the reader.
  DebugInfoEntryReader(size_t offset, bits::span<const u8> entries, const std::vector<Abbreviation> &abbreviations,
                       u8 address_size) noexcept
      : _offset(offset), _entries(entries), _abbreviations(&abbreviations), _address_size(address_size) {}

  // Offset in .debug_info of the first byte after the unit.
  size_t end_offset() const noexcept { return _offset + _entries.size(); }
  u8 address_size() const noexcept { return _address_size; }
  // Decode the unit's root entry (Section 7.5).
  std::expected<DebugInfoEntry, std::string> root() const;
  // Entries in prefix order, decoded on increment.
  DebugInfoEntryIterator<E> begin() const { return DebugInfoEntryIterator<E>(*this); }
  std::default_sentinel_t end() const noexcept { return {}; }

private:
  // Decode the entry whose start (abbreviation code) is under cursor. Returns for invalid abbreviation or if a value is
  // malformed.
  std::expected<DebugInfoEntry, std::string> read(ByteCursor &c, u32 depth) const;
  size_t _offset = 0;
  bits::span<const u8> _entries;
  const std::vector<Abbreviation> *_abbreviations = nullptr;
  u8 _address_size = 0;
};

// A forward iterator over one unit's entries in prefix order. An error ends the iteration. References to entries are
// valid until the next increment.
template <ElfEndian E> class DebugInfoEntryIterator {
public:
  using iterator_concept = std::forward_iterator_tag;
  // operator* returns a reference into the iterator, which legacy forward iterators forbid.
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
  // Depth of the next entry, before null entries close chains.
  u32 _depth = 0;
  std::optional<value_type> _entry;
};

// The writer of one entry into .debug_info. The constructor appends the abbreviation code, and the destructor closes
// the entry's children (Section 2.3). You likely want to subclass this to specialize it for your unit of interest.
template <ElfEndian E> class DebugInfoEntryWriter {
public:
  DebugInfoEntryWriter(AStorage &out, const Abbreviation &abbreviation, u8 address_size);
  ~DebugInfoEntryWriter();
  DebugInfoEntryWriter(const DebugInfoEntryWriter &) = delete;
  DebugInfoEntryWriter &operator=(const DebugInfoEntryWriter &) = delete;

  // Append the next attribute value. Returns the value's offset in storage for relocation.
  size_t value(const FormValue &value);
  // Append the next attribute as a DW_OP_addr (Section 2.5.1.1) and return offset for relocation.
  size_t address_location(u64 value);
  // Append the next attribute as an expression (Section 2.5), ignoring encodings. Returns the first operand's offset in
  // storage.
  size_t expression(std::initializer_list<ExpressionOperation> operations);
  // Begin a child, nested at the current location in the parent.
  DebugInfoEntryWriter child(const Abbreviation &abbreviation) { return {_out, abbreviation, _address_size}; }

private:
  // Throws when every attribute has already been written.
  AttributeForms next_form();
  AStorage &_out;
  const Abbreviation *_abbreviation;
  u8 _address_size;
  // Index into _abbreviation->attributes of the next value.
  size_t _next = 0;
};

template <ElfEndian E>
DebugInfoEntryWriter<E>::DebugInfoEntryWriter(AStorage &out, const Abbreviation &abbreviation, u8 address_size)
    : _out(out), _abbreviation(&abbreviation), _address_size(address_size) {
  if (abbreviation.code == 0) throw std::logic_error("DebugInfoEntryWriter: code 0 is reserved for null entries");
  _out.append_uleb(abbreviation.code);
}

template <ElfEndian E> DebugInfoEntryWriter<E>::~DebugInfoEntryWriter() {
  if (_abbreviation->children == ChildrenDetermination::DW_CHILDREN_yes) _out.append_uleb(0);
}

template <ElfEndian E> AttributeForms DebugInfoEntryWriter<E>::next_form() {
  if (_next == _abbreviation->attributes.size())
    throw std::logic_error("DebugInfoEntryWriter: more values than the abbreviation has attributes");
  return _abbreviation->attributes[_next++].form;
}

template <ElfEndian E> size_t DebugInfoEntryWriter<E>::value(const FormValue &value) {
  const auto form = next_form();
  const auto ret = _out.size();
  // write_form does not know address_size.
  if (form == AttributeForms::DW_FORM_addr) detail::write_address<E>(_out, _address_size, value.number);
  else write_form<E>(_out, form, value);
  return ret;
}

template <ElfEndian E> size_t DebugInfoEntryWriter<E>::address_location(u64 value) {
  return expression({{.op = Operations::DW_OP_addr, .operands = {value}}});
}

template <ElfEndian E>
size_t DebugInfoEntryWriter<E>::expression(std::initializer_list<ExpressionOperation> operations) {
  if (next_form() != AttributeForms::DW_FORM_exprloc)
    throw std::logic_error("DebugInfoEntryWriter: the attribute's form is not DW_FORM_exprloc");
  BlockStorage block;
  for (const auto &operation : operations) {
    const auto encodings = detail::operand_encodings(operation.op);
    if (!encodings) throw std::logic_error("DebugInfoEntryWriter: the operation's operands have no encoding");
    block.append(bits::to_underlying(operation.op));
    for (size_t it = 0; it < encodings->size(); ++it)
      detail::write_operand<E>(block, (*encodings)[it], _address_size, operation.operands[it]);
  }
  write_form<E>(_out, AttributeForms::DW_FORM_exprloc, {.block = block.get(0, block.size())});
  return _out.size() - block.size() + sizeof(Operations);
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
                     .abbreviation_code = code,
                     .tag = abbreviation->tag,
                     .has_children = abbreviation->children == ChildrenDetermination::DW_CHILDREN_yes};
  for (const auto &[name, form] : abbreviation->attributes) {
    auto &attribute = ret.attributes.emplace_back(_offset + c.offset, name, form);
    // read_form does not know address_size.
    if (form == AttributeForms::DW_FORM_addr) attribute.value.number = detail::read_address<E>(c, _address_size);
    else attribute.value = read_form<E>(c, form);
  }
  if (!c.ok()) return std::unexpected(c.error);
  return ret;
}

template <ElfEndian E> std::expected<DebugInfoEntry, std::string> DebugInfoEntryReader<E>::root() const {
  ByteCursor c{_entries};
  return read(c, 0);
}

template <ElfEndian E> void DebugInfoEntryIterator<E>::advance() {
  // Per Section 2.3, a null entry ends a chain of siblings.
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
    // Section 7.5 allows one root per unit.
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
