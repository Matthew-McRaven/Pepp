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
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>
#include "core/ds/opaque_handle.hpp"
#include "core/formats/dwarf/abbrev.hpp"
#include "core/formats/dwarf/die_cu.hpp"
#include "core/formats/dwarf/enums.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/formats/elf/packed_types.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/span.hpp"
#include "core/math/geom/interval.hpp"
namespace pepp::bts {

using DebugInfoTreeID = OpaqueHandle<struct DebugInfoTreeTag, u32>;

// Takes DW_FORM_addr, or DW_FORM_exprloc to form one DW_OP_addr.
struct SectionedAddress {
  std::string symbol;
  // An offset in the symbol's section (e.g., where a block starts). Callers must set it before writing the unit.
  u64 offset = 0;
  // The ELF index of the symbol's section. Callers relocating the address must set it before writing the unit.
  u16 section = 0;
};
// Takes only DW_FORM_data4. Callers must replace it with a number before writing the unit.
struct SymbolSize {
  std::string symbol;
};

// A function's frame base (Section 3.3.5). Takes only DW_FORM_exprloc to form one DW_OP_call_frame_cfa (Section 2.5.1.3
// item 15).
struct FrameBase {
  std::string function;
};
// An object in a function's stack frame. Takes only DW_FORM_exprloc to form a DW_OP_fbreg (Section 2.5.1.2 item 1).
struct FrameObject {
  std::string function;
  // Numbered by the function's code generator.
  u32 index = 0;
  // The bytes from the frame base to the object's memory. Callers must set it before writing the unit.
  i64 offset = 0;
  // The object starts at the first multiple of this value in its memory.
  u32 alignment = 1;
};

// Offsets in the symbol's section (Section 2.17.3). Takes only DW_FORM_sec_offset.
struct RangeList {
  std::string symbol;
  std::vector<core::Interval<u64>> ranges;
  // The ELF index of the symbol's section. Callers must set it before writing the unit.
  u16 section = 0;
};

// Takes only DW_FORM_udata. Callers must replace this source table ID with a file number before writing the unit.
struct SourceFile {
  u32 id;
};
// Takes only DW_FORM_sec_offset.
struct SectionOffset {
  std::string section;
  u64 offset;
};

// The entries of one compilation unit before any has an offset.
class DebugInfoTree {
public:
  // A DebugInfoTreeID must identify an entry of the same tree.
  using Value = std::variant<u64, std::string, DebugInfoTreeID, SectionedAddress, SymbolSize, FrameBase, FrameObject,
                             RangeList, SourceFile, SectionOffset>;
  struct Attribute {
    AttributeSpecification specification;
    Value value;
  };
  struct Entry {
    Tags tag;
    // The default ID for the root.
    DebugInfoTreeID parent{};
    std::vector<Attribute> attributes;
    std::vector<DebugInfoTreeID> children;
  };

  DebugInfoTree() : _entries{{}, {.tag = Tags::DW_TAG_compile_unit}} {}
  DebugInfoTreeID root() const noexcept { return DebugInfoTreeID{1}; }
  DebugInfoTreeID append_child(DebugInfoTreeID parent, Tags tag);
  void append_attribute(DebugInfoTreeID entry, AttributeNames name, AttributeForms form, Value value);
  void append_flag(DebugInfoTreeID entry, AttributeNames name) {
    append_attribute(entry, name, AttributeForms::DW_FORM_flag_present, u64{1});
  }
  const Entry &operator[](DebugInfoTreeID id) const { return _entries.at(id.value); }
  bits::span<Entry> entries() noexcept { return bits::span<Entry>(_entries).subspan(1); }
  // One more than the largest ID.
  size_t size() const noexcept { return _entries.size(); }

private:
  // Index 0 is unused.
  std::vector<Entry> _entries;
};

// The distinct abbreviations of a tree's entries (Section 7.5.3).
class AbbreviationSet {
public:
  explicit AbbreviationSet(const DebugInfoTree &tree);
  bits::span<const Abbreviation> abbreviations() const noexcept { return _abbreviations; }
  const Abbreviation &operator[](DebugInfoTreeID entry) const {
    return _abbreviations[_abbreviation_indices.at(entry.value)];
  }

private:
  std::vector<Abbreviation> _abbreviations;
  // Indexed by DebugInfoTreeID.
  std::vector<size_t> _abbreviation_indices;
};

// The .debug_info offsets of a unit's fields to relocate. Each field already holds its addend.
struct UnitFields {
  size_t abbrev_offset_field = 0;
  // Each is address_size bytes wide.
  std::vector<std::pair<size_t, SectionedAddress>> addresses;
  // Each is 4 bytes wide.
  std::vector<std::pair<size_t, SectionOffset>> section_offsets;
};

namespace detail {
template <ElfEndian E> struct DebugInfoTreeWriter {
  void write(DebugInfoEntryWriter<E> &writer, DebugInfoTreeID id);
  void write_frame_object(DebugInfoEntryWriter<E> &writer, const FrameObject &object);
  void write_value(DebugInfoEntryWriter<E> &writer, const DebugInfoTree::Attribute &attribute);

  AStorage &info;
  const DebugInfoTree &tree;
  const AbbreviationSet &abbreviations;
  UnitFields &fields;
  // Each entry's offset in .debug_info, indexed by DebugInfoTreeID.
  std::vector<size_t> offsets;
  // Each DW_FORM_ref4 field's offset and target entry.
  std::vector<std::pair<size_t, DebugInfoTreeID>> references;
};
} // namespace detail

// Append a unit to .debug_info. Callers must write the abbreviations to .debug_abbrev at the given offset.
template <ElfEndian E>
UnitFields write_compile_unit(AStorage &info, const DebugInfoTree &tree, const AbbreviationSet &abbreviations,
                              u8 address_size, u32 abbrev_offset) {
  UnitFields ret;
  detail::DebugInfoTreeWriter<E> writer{info, tree, abbreviations, ret, std::vector<size_t>(tree.size()), {}};
  size_t unit_offset = 0;
  {
    CompileUnitWriter<E> unit(info, abbreviations[tree.root()], address_size, abbrev_offset);
    unit_offset = unit.offset();
    ret.abbrev_offset_field = unit.abbrev_offset_field();
    writer.offsets[tree.root().value] = unit_offset + sizeof(PackedCompileUnitHeader<E>);
    writer.write(unit, tree.root());
  }
  // A DW_FORM_ref4 counts from the first byte of the unit's header (Section 7.5.5).
  for (const auto &[field, target] : writer.references)
    info.set(field, U32<E>(static_cast<u32>(writer.offsets[target.value] - unit_offset)));
  return ret;
}

template <ElfEndian E> void detail::DebugInfoTreeWriter<E>::write(DebugInfoEntryWriter<E> &writer, DebugInfoTreeID id) {
  for (const auto &attribute : tree[id].attributes) write_value(writer, attribute);
  for (const auto child : tree[id].children) {
    offsets[child.value] = info.size();
    auto child_writer = writer.child(abbreviations[child]);
    write(child_writer, child);
  }
}

template <ElfEndian E>
void detail::DebugInfoTreeWriter<E>::write_frame_object(DebugInfoEntryWriter<E> &writer, const FrameObject &object) {
  using enum Operations;
  const i64 alignment = object.alignment;
  const ExpressionOperation fbreg{.op = DW_OP_fbreg, .operands = {static_cast<u64>(object.offset + alignment - 1)}};
  const ExpressionOperation mask{.op = DW_OP_consts, .operands = {static_cast<u64>(-alignment)}};
  // DW_OP_and (Section 2.5.1.4 item 2) rounds the address up.
  if (alignment == 1) writer.expression({fbreg});
  else writer.expression({fbreg, mask, {.op = DW_OP_and}});
}

template <ElfEndian E>
void detail::DebugInfoTreeWriter<E>::write_value(DebugInfoEntryWriter<E> &writer,
                                                 const DebugInfoTree::Attribute &attribute) {
  const auto &value = attribute.value;
  if (const auto *number = std::get_if<u64>(&value)) writer.value({.number = *number});
  else if (const auto *string = std::get_if<std::string>(&value)) writer.value({.string = *string});
  else if (const auto *target = std::get_if<DebugInfoTreeID>(&value))
    references.emplace_back(writer.value({}), *target);
  else if (std::holds_alternative<FrameBase>(value)) writer.expression({{.op = Operations::DW_OP_call_frame_cfa}});
  else if (const auto *object = std::get_if<FrameObject>(&value)) write_frame_object(writer, *object);
  else if (const auto *offset = std::get_if<SectionOffset>(&value))
    fields.section_offsets.emplace_back(writer.value({.number = offset->offset}), *offset);
  else if (const auto *address = std::get_if<SectionedAddress>(&value)) {
    const bool is_location = attribute.specification.form == AttributeForms::DW_FORM_exprloc;
    const auto field =
        is_location ? writer.address_location(address->offset) : writer.value({.number = address->offset});
    fields.addresses.emplace_back(field, *address);
  } else throw std::logic_error("write_compile_unit: the tree still holds a SymbolSize, RangeList or SourceFile");
}

} // namespace pepp::bts
