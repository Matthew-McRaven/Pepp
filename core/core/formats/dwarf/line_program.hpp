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
#include "core/formats/dwarf/line_info.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/formats/elf/packed_types.hpp"
namespace pepp::bts {

// The line number state machine's registers, which are also the columns of a row in the line number matrix.
// Per: Section 6.2.2, Table 6.3.
struct DebugLineState {
  u64 address = 0;
  // Index of an operation within a VLIW instruction. Always 0 for non-VLIW architectures.
  u64 op_index = 0;
  u64 file = 1;
  // Lines are numbered from 1. 0 means the instruction cannot be attributed to a source line.
  u64 line = 1;
  // Columns are numbered from 1. 0 means the statement begins at the left edge of the line.
  u64 column = 0;
  bool is_stmt = false;
  bool basic_block = false;
  // This row's address is the first byte after a sequence. Its other fields are not meaningful.
  bool end_sequence = false;
  bool prologue_end = false;
  bool epilogue_begin = false;
  u64 isa = 0;
  u64 discriminator = 0;

  DebugLineState() = default;
  // Default-init values are already correct except for default_is_stmt(), see Table 6.4.
  explicit DebugLineState(const LineProgramHeader &header) noexcept : is_stmt(header.default_is_stmt) {}

  friend void swap(DebugLineState &lhs, DebugLineState &rhs) noexcept {
    using std::swap;
    swap(lhs.address, rhs.address);
    swap(lhs.op_index, rhs.op_index);
    swap(lhs.file, rhs.file);
    swap(lhs.line, rhs.line);
    swap(lhs.column, rhs.column);
    swap(lhs.is_stmt, rhs.is_stmt);
    swap(lhs.basic_block, rhs.basic_block);
    swap(lhs.end_sequence, rhs.end_sequence);
    swap(lhs.prologue_end, rhs.prologue_end);
    swap(lhs.epilogue_begin, rhs.epilogue_begin);
    swap(lhs.isa, rhs.isa);
    swap(lhs.discriminator, rhs.discriminator);
  }
};

// The location in the section and value of an DW_LNE_set_address operand
struct AddressOperand {
  size_t offset;
  u64 address;
};

// Construct a single line program into `out` in a streaming fashion. The header is written on construction and opcodes
// are emitted as row() is called. Out may have no concurrent writers until finish() is called.
// maximum_operations_per_instruction must be 1, so op_index is always 0.
template <ElfEndian E> class LineProgramWriter {
public:
  LineProgramWriter(AStorage &out, const LineProgramHeader &header);

  // Appends a row for the instructions occupying [address, address + length).
  // Section 6.2.5 only lets addresses increase within a sequence, so a lower address first ends the open sequence.
  // A row starting beyond the current sequence's end also ends the previous sequence to avoid attributing address-space
  // gaps to the prior row.
  void row(u64 address, u64 length, u64 file, u64 line);
  // Ends the open sequence, if any, at the end of its highest row.
  void end_sequence();
  // Ends any open sequence and patches unit_length. Returns the offset of the unit within `out`.
  size_t finish();
  // Every DW_LNE_set_address operand written so far, so a relocatable file can relocate them.
  const std::vector<AddressOperand> &address_operands() const noexcept { return _address_operands; }

private:
  void standard(StandardOpcodes opcode);
  // Writes everything before an extended opcode's operands, which the caller appends next.
  void extended(ExtendedOpcodes opcode, u64 operands_size);
  void set_address(u64 address);
  void advance_to(u64 address);
  std::optional<u8> special_opcode(i64 line_advance, u64 operation_advance) const noexcept;

  AStorage &_out;
  DebugLineState _initial, _state;
  u8 _address_size, _minimum_instruction_length;
  i8 _line_base;
  u8 _line_range, _opcode_base;
  // Section 6.2.5.2: DW_LNS_const_add_pc advances the address as special opcode 255 does.
  u64 _const_add_pc_advance;
  size_t _unit;
  bool _open = false;
  u64 _sequence_end = 0;
  std::vector<AddressOperand> _address_operands;
};

// Extract the line numbers for a single program. The iterator executes the programs opcodes (Section 6.2.5).
// The LineProgramUnit must outlive this reader and its iterators.
// TODO: replace string errors with an error code, as ArchiveError does.
template <ElfEndian E> class LineProgramReader {
public:
  using value_type = std::expected<DebugLineState, std::string>;
  explicit LineProgramReader(const LineProgramUnit &unit) noexcept : _unit(&unit) {}

  // After yielding an error, the iterator advances to end().
  class const_iterator {
  public:
    using iterator_category = std::forward_iterator_tag;
    using difference_type = std::ptrdiff_t;
    using value_type = LineProgramReader::value_type;
    using pointer = const value_type *;
    using reference = const value_type &;

    // The end iterator.
    const_iterator() = default;
    reference operator*() const noexcept;
    pointer operator->() const noexcept;
    const_iterator &operator++();
    const_iterator operator++(int);
    bool operator==(const const_iterator &other) const noexcept;
    // If nullopt, this sequence has no DW_LNE_set_address. Otherwise, the offset within the program of the operand that
    // is used to find relocations within a relocatable file.
    std::optional<size_t> address_operand() const noexcept { return _row_operand; }

  private:
    friend class LineProgramReader;
    explicit const_iterator(const LineProgramUnit *unit);
    // Execute opcodes until: a row is appened, the program ends, or an opcode fails.
    void step();

    const LineProgramUnit *_unit = nullptr;
    ByteCursor _c;
    DebugLineState _state;
    // Offset of the open sequence's DW_LNE_set_address operand.
    std::optional<size_t> _operand;
    // Kept apart from _operand, which DW_LNE_end_sequence clears after appending its row.
    std::optional<size_t> _row_operand;
    std::optional<value_type> _row;
  };
  const_iterator begin() const { return const_iterator(_unit); }
  const_iterator end() const noexcept { return const_iterator(); }
  const_iterator cbegin() const { return begin(); }
  const_iterator cend() const noexcept { return end(); }

private:
  const LineProgramUnit *_unit;
};

// The address ranges of one line number program, each ending at the address of the next row in its sequence. The
// reader skips DW_LNE_end_sequence rows, which are sentinels ending the previous row (Section 6.2.5.3 item 1).
template <ElfEndian E> class LineProgramRangeReader {
  using Rows = LineProgramReader<E>;

public:
  using value_type = typename Rows::value_type;
  explicit LineProgramRangeReader(const LineProgramUnit &unit) noexcept : _rows(unit) {}

  // After yielding an error, the iterator advances to end(). It yields an error for a sequence without
  // DW_LNE_end_sequence.
  class const_iterator {
  public:
    using iterator_category = std::forward_iterator_tag;
    using difference_type = std::ptrdiff_t;
    using value_type = LineProgramRangeReader::value_type;
    using pointer = const value_type *;
    using reference = const value_type &;

    // The end iterator.
    const_iterator() = default;
    reference operator*() const noexcept;
    pointer operator->() const noexcept { return &**this; }
    const_iterator &operator++();
    const_iterator operator++(int);
    bool operator==(const const_iterator &other) const noexcept { return _cur == other._cur; }
    // Returns the address just past the current row, which must not be an error.
    u64 end_address() const noexcept { return (*_next)->address; }
    std::optional<size_t> address_operand() const noexcept { return _cur.address_operand(); }

  private:
    friend class LineProgramRangeReader;
    explicit const_iterator(typename Rows::const_iterator row) : _cur(skip_sequence_ends(row)), _next(_cur) {
      if (_next != typename Rows::const_iterator()) ++_next;
    }

    // Returns row, or the first row after it that is not a DW_LNE_end_sequence.
    static typename Rows::const_iterator skip_sequence_ends(typename Rows::const_iterator row);
    // The row whose address starts the current range.
    typename Rows::const_iterator _cur;
    // The row whose address ends the current range. It may be a DW_LNE_end_sequence row, an error, or the end iterator.
    typename Rows::const_iterator _next;
  };
  const_iterator begin() const { return const_iterator(_rows.begin()); }
  const_iterator end() const noexcept { return const_iterator(); }
  const_iterator cbegin() const { return begin(); }
  const_iterator cend() const noexcept { return end(); }

private:
  Rows _rows;
};

// Extract a line number program from a named section of an ELF file.
template <ElfBits B, ElfEndian E> class ElfLineSection {
public:
  // name selects a line program section other than .debug_line.
  explicit ElfLineSection(const PackedElf<B, E> &elf, const char *name = ".debug_line");

  LineProgramUnitReader<E> units() const noexcept;
  // Returns SHN_ABS if no relocation targets the DW_LNE_set_address operand at address_operand in unit's program.
  u16 section_of(const LineProgramUnit &unit, std::optional<size_t> address_operand) const;

private:
  u16 _index;
  bits::span<const u8> _data, _line_str;
  std::map<u64, u16> _relocated;
};

/*
 * Implementations
 */

template <ElfEndian E>
LineProgramWriter<E>::LineProgramWriter(AStorage &out, const LineProgramHeader &header)
    : _out(out), _initial(header), _state(header), _address_size(header.address_size),
      _minimum_instruction_length(header.minimum_instruction_length), _line_base(header.line_base),
      _line_range(header.line_range), _opcode_base(header.opcode_base()) {
  if (header.maximum_operations_per_instruction != 1)
    throw std::logic_error("LineProgramWriter: maximum_operations_per_instruction must be 1");
  else if (_minimum_instruction_length == 0)
    throw std::logic_error("LineProgramWriter: minimum_instruction_length must be nonzero");
  else if (_line_range == 0) throw std::logic_error("LineProgramWriter: line_range must be nonzero");
  // Lets every row end in a special opcode once standard opcodes have moved the line and address close enough.
  else if (_line_base > 0 || _line_base + _line_range - 1 < 0 || _opcode_base + _line_range - 1 > 255)
    throw std::logic_error("LineProgramWriter: a special opcode must exist for every in-range line increment");
  _const_add_pc_advance = (255 - _opcode_base) / _line_range;
  // unit_length depends on the opcodes still to come, so finish() patches it.
  _unit = write_line_program_header<E>(out, header, 0);
}

template <ElfEndian E> void LineProgramWriter<E>::row(u64 address, u64 length, u64 file, u64 line) {
  using enum StandardOpcodes;
  if (_open && (address < _state.address || address > _sequence_end)) end_sequence();
  if (!_open) {
    set_address(address);
    _open = true, _sequence_end = address;
  } else if ((address - _state.address) % _minimum_instruction_length != 0) set_address(address);
  _sequence_end = std::max(_sequence_end, address + length);

  if (file != _state.file) {
    standard(DW_LNS_set_file);
    _out.append_uleb(file);
    _state.file = file;
  }

  // Section 6.2.5.1: one special opcode advances the address and line, then appends a row.
  u64 operation_advance = (address - _state.address) / _minimum_instruction_length;
  i64 line_advance = static_cast<i64>(line - _state.line);
  // Section 6.2.5.1: line increments outside [line_base, line_base + line_range - 1] need a standard opcode.
  if (line_advance < _line_base || line_advance > _line_base + _line_range - 1) {
    standard(DW_LNS_advance_line);
    _out.append_sleb(line_advance);
    line_advance = 0;
  }
  // Move the address with standard opcodes until the rest fits in a special opcode.
  if (!special_opcode(line_advance, operation_advance)) {
    if (operation_advance >= _const_add_pc_advance &&
        special_opcode(line_advance, operation_advance - _const_add_pc_advance)) {
      standard(DW_LNS_const_add_pc);
      operation_advance -= _const_add_pc_advance;
    } else {
      standard(DW_LNS_advance_pc);
      _out.append_uleb(operation_advance);
      operation_advance = 0;
    }
  }
  // The constructor guarantees a special opcode exists once operation_advance is 0.
  _out.append(*special_opcode(line_advance, operation_advance));
  _state.address = address, _state.line = line;
}

template <ElfEndian E> void LineProgramWriter<E>::end_sequence() {
  if (!_open) return;
  // Section 6.2.5.3: the end_sequence row's address is the byte after the sequence's last instruction.
  advance_to(_sequence_end);
  extended(ExtendedOpcodes::DW_LNE_end_sequence, 0);
  // Section 6.2.5.3: DW_LNE_end_sequence resets the registers to their initial values.
  _state = _initial, _open = false;
}

template <ElfEndian E> size_t LineProgramWriter<E>::finish() {
  end_sequence();
  // Patch the unit_length field to include the size of the program/body
  _out.set(_unit + offsetof(PackedLineProgramHeader<E>, unit_length),
           U32<E>(static_cast<u32>(_out.size() - _unit - line_unit_length_end)));
  return _unit;
}

template <ElfEndian E>
std::optional<u8> LineProgramWriter<E>::special_opcode(i64 line_advance, u64 operation_advance) const noexcept {
  // Section 6.2.5.1: opcode = (line increment - line_base) + (line_range * operation advance) + opcode_base, and a
  // standard opcode is needed instead when the line increment is out of range or the opcode is greater than 255.
  if (line_advance < _line_base || line_advance > _line_base + _line_range - 1 || operation_advance > 255) return {};
  const u64 opcode = static_cast<u64>(line_advance - _line_base) + _line_range * operation_advance + _opcode_base;
  if (opcode > 255) return {};
  return static_cast<u8>(opcode);
}

template <ElfEndian E> void LineProgramWriter<E>::standard(StandardOpcodes opcode) {
  _out.append(bits::to_underlying(opcode));
}

template <ElfEndian E> void LineProgramWriter<E>::extended(ExtendedOpcodes opcode, u64 operands_size) {
  // Section 6.2.3: a zero byte, then a ULEB128 count of the bytes in the instruction itself (the opcode and its
  // operands), then the opcode.
  _out.append(u8{0});
  _out.append_uleb(sizeof(opcode) + operands_size);
  _out.append(bits::to_underlying(opcode));
}

template <ElfEndian E> void LineProgramWriter<E>::set_address(u64 address) {
  extended(ExtendedOpcodes::DW_LNE_set_address, _address_size);
  _address_operands.push_back({.offset = _out.size(), .address = address});
  detail::write_address<E>(_out, _address_size, address);
  _state.address = address;
}

template <ElfEndian E> void LineProgramWriter<E>::advance_to(u64 address) {
  const u64 delta = address - _state.address;
  if (delta == 0) return;
  // DW_LNS_advance_pc argument is multiplied by minimum_instruction_length, so other deltas need an absolute address.
  if (delta % _minimum_instruction_length != 0) return set_address(address);
  standard(StandardOpcodes::DW_LNS_advance_pc);
  _out.append_uleb(delta / _minimum_instruction_length);
  _state.address = address;
}

template <ElfEndian E>
LineProgramReader<E>::const_iterator::const_iterator(const LineProgramUnit *unit)
    : _unit(unit), _c(unit->program), _state(unit->header) {
  if (unit->header.maximum_operations_per_instruction == 0)
    _row = std::unexpected("maximum_operations_per_instruction must be nonzero");
  else step();
}

template <ElfEndian E> auto LineProgramReader<E>::const_iterator::operator*() const noexcept -> reference {
  return *_row;
}

template <ElfEndian E> auto LineProgramReader<E>::const_iterator::operator->() const noexcept -> pointer {
  return &*_row;
}

template <ElfEndian E> auto LineProgramReader<E>::const_iterator::operator++() -> const_iterator & {
  if (_row->has_value()) step();
  else _row.reset();
  return *this;
}

template <ElfEndian E> auto LineProgramReader<E>::const_iterator::operator++(int) -> const_iterator {
  auto ret = *this;
  ++*this;
  return ret;
}

// Each row consumes at least one opcode, so the cursor's offset identifies the row.
template <ElfEndian E>
bool LineProgramReader<E>::const_iterator::operator==(const const_iterator &other) const noexcept {
  if (_row.has_value() != other._row.has_value()) return false;
  return !_row || (_unit == other._unit && _c.offset == other._c.offset);
}

template <ElfEndian E> void LineProgramReader<E>::const_iterator::step() {
  using enum StandardOpcodes;
  using enum ExtendedOpcodes;
  const auto &header = _unit->header;
  const u8 opcode_base = header.opcode_base();
  // Section 6.2.5.1: how special opcodes, DW_LNS_advance_pc, and DW_LNS_const_add_pc move the operation pointer.
  const auto advance = [&](u64 operation_advance) {
    const u64 operations = _state.op_index + operation_advance;
    _state.address += header.minimum_instruction_length * (operations / header.maximum_operations_per_instruction);
    _state.op_index = operations % header.maximum_operations_per_instruction;
  };
  // Sections 6.2.5.1 and 6.2.5.2 (DW_LNS_copy): these registers reset after a row is appended.
  const auto append_row = [&] {
    _row = _state, _row_operand = _operand;
    _state.discriminator = 0;
    _state.basic_block = _state.prologue_end = _state.epilogue_begin = false;
  };

  while (_c.ok() && _c.remaining() > 0) {
    const u8 opcode = _c.fixed<u8>();
    if (opcode >= opcode_base) {
      // Section 6.2.5.1.
      const u8 adjusted = opcode - opcode_base;
      advance(adjusted / header.line_range);
      _state.line += static_cast<i64>(header.line_base) + adjusted % header.line_range;
      return append_row();
    } else if (opcode == 0) {
      // Section 6.2.3: a ULEB128 length covers the extended opcode and its operands. Unknown opcodes are skipped.
      ByteCursor body{_c.bytes(_c.uleb())};
      if (!_c.ok()) break;
      const auto extended = ExtendedOpcodes(body.fixed<u8>());
      if (!body.ok()) {
        _row = std::unexpected("extended opcode has no opcode byte");
        return;
      }
      bool appended = false;
      switch (extended) {
      // Section 6.2.5.3.
      case DW_LNE_end_sequence:
        _state.end_sequence = true;
        _row = _state, _row_operand = _operand;
        _state = DebugLineState(header), _operand.reset();
        appended = true;
        break;
      case DW_LNE_set_address:
        _operand = static_cast<size_t>(body.data.data() + body.offset - _unit->program.data());
        _state.address = detail::read_address<E>(body, header.address_size);
        _state.op_index = 0;
        break;
      case DW_LNE_set_discriminator: _state.discriminator = body.uleb(); break;
      default: continue;
      }
      // A known opcode's operands must fill the length exactly, or its operand sizes disagree with the producer's.
      if (!body.ok()) _row = std::unexpected(body.error);
      else if (body.remaining() != 0) _row = std::unexpected("extended opcode is longer than its operands");
      if (appended || !body.ok() || body.remaining() != 0) return;
    } else {
      // Section 6.2.5.2.
      switch (StandardOpcodes(opcode)) {
      case DW_LNS_copy: return append_row();
      case DW_LNS_advance_pc: advance(_c.uleb()); break;
      case DW_LNS_advance_line: _state.line += _c.sleb(); break;
      case DW_LNS_set_file: _state.file = _c.uleb(); break;
      case DW_LNS_set_column: _state.column = _c.uleb(); break;
      case DW_LNS_negate_stmt: _state.is_stmt = !_state.is_stmt; break;
      case DW_LNS_set_basic_block: _state.basic_block = true; break;
      case DW_LNS_const_add_pc: advance((255 - opcode_base) / header.line_range); break;
      case DW_LNS_fixed_advance_pc:
        _state.address += _c.fixed<U16<E>>();
        _state.op_index = 0;
        break;
      case DW_LNS_set_prologue_end: _state.prologue_end = true; break;
      case DW_LNS_set_epilogue_begin: _state.epilogue_begin = true; break;
      case DW_LNS_set_isa: _state.isa = _c.uleb(); break;
      default:
        // Section 6.2.4 item 12: unknown standard opcodes are skipped using their LEB128 operand counts.
        for (u8 it = 0; it < header.standard_opcode_lengths[opcode - 1]; ++it) _c.uleb();
        break;
      }
    }
  }
  if (!_c.ok()) _row = std::unexpected(std::string(_c.error));
  else _row.reset();
}

template <ElfEndian E> auto LineProgramRangeReader<E>::const_iterator::operator*() const noexcept -> reference {
  static const value_type missing_end = std::unexpected("line program sequence does not end with DW_LNE_end_sequence");
  if (!_cur->has_value()) return *_cur;
  else if (_next == typename Rows::const_iterator()) return missing_end;
  return _next->has_value() ? *_cur : *_next;
}

template <ElfEndian E> auto LineProgramRangeReader<E>::const_iterator::operator++() -> const_iterator & {
  if (!(*this)->has_value()) {
    _cur = _next = {};
    return *this;
  }
  _cur = skip_sequence_ends(_next), _next = _cur;
  // Incrementing the end iterator is undefined.
  if (_next != typename Rows::const_iterator()) ++_next;
  return *this;
}

template <ElfEndian E> auto LineProgramRangeReader<E>::const_iterator::operator++(int) -> const_iterator {
  auto ret = *this;
  ++*this;
  return ret;
}

template <ElfEndian E>
auto LineProgramRangeReader<E>::const_iterator::skip_sequence_ends(typename Rows::const_iterator row) ->
    typename Rows::const_iterator {
  const typename Rows::const_iterator end{};
  while (row != end && row->has_value() && (*row)->end_sequence) ++row;
  return row;
}

template <ElfBits B, ElfEndian E>
ElfLineSection<B, E>::ElfLineSection(const PackedElf<B, E> &elf, const char *name)
    : _index(find_named_section(elf, name)), _data(section_bytes(elf, _index)),
      _line_str(section_bytes(elf, find_named_section(elf, ".debug_line_str"))),
      _relocated(relocation_symbol_sections(elf, _index)) {}
template <ElfBits B, ElfEndian E> LineProgramUnitReader<E> ElfLineSection<B, E>::units() const noexcept {
  return {_data, _line_str};
}
template <ElfBits B, ElfEndian E>
u16 ElfLineSection<B, E>::section_of(const LineProgramUnit &unit, std::optional<size_t> address_operand) const {
  if (address_operand) {
    const auto program_start = static_cast<u64>(unit.program.data() - _data.data());
    if (const auto it = _relocated.find(program_start + *address_operand); it != _relocated.cend()) return it->second;
  }
  return bits::to_underlying(SectionIndices::SHN_ABS);
}

} // namespace pepp::bts
