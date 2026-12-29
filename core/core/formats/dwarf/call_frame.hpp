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
#include <array>
#include <cstddef>
#include <expected>
#include <optional>
#include <stdexcept>
#include <string>
#include "core/formats/byte_cursor.hpp"
#include "core/formats/dwarf/enums_frame.hpp"
#include "core/formats/dwarf/expression.hpp"
#include "core/formats/dwarf/forms.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/formats/elf/packed_types.hpp"
#include "core/formats/entry_range.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/enums.hpp"
#include "core/math/bitmanip/span.hpp"
namespace pepp::bts {

#pragma pack(push, 1)
// The fixed-size fields starting a CIE with an empty augmentation string (Section 6.4.1).
template <ElfEndian E> struct PackedCommonInformationEntry {
  // Bytes following this field to the end of the entry.
  U32<E> length;
  U32<E> CIE_id;
  u8 version;
  u8 augmentation;
  u8 address_size;
  u8 segment_selector_size;
};

// The fixed-size fields starting an FDE (Section 6.4.1).
template <ElfEndian E> struct PackedFrameDescriptionEntry {
  // Bytes following this field to the end of the entry.
  U32<E> length;
  U32<E> CIE_pointer;
};
#pragma pack(pop)
static_assert(sizeof(PackedCommonInformationEntry<ElfEndian::le>) == 12);
static_assert(sizeof(PackedFrameDescriptionEntry<ElfEndian::le>) == 8);

// One call frame instruction (Section 6.4.2).
struct CallFrameInstruction {
  CallFrameOpcodes opcode = CallFrameOpcodes::DW_CFA_nop;
  // As encoded, before any multiplication by the CIE's factors. Signed operands are sign-extended to 64 bits.
  std::array<u64, 2> operands{};
  // Empty unless the opcode takes a DWARF expression.
  bits::span<const u8> expression{};
};

// The unwinding rules shared by every FDE pointing to one CIE (Section 6.4.1).
struct CommonInformationEntry {
  u8 address_size = 0;
  u64 code_alignment_factor = 1;
  i64 data_alignment_factor = 1;
  u64 return_address_register = 0;
  bits::span<const u8> initial_instructions{};
};

// The unwinding rules for one contiguous range of code (Section 6.4.1).
struct FrameDescriptionEntry {
  // Offset of the CIE in .debug_frame.
  size_t cie_pointer = 0;
  u64 initial_location = 0;
  u64 address_range = 0;
  bits::span<const u8> instructions{};
};

// A CIE, or an FDE with its CIE, decoded from .debug_frame.
struct CallFrameEntry {
  // Offset in .debug_frame.
  size_t offset = 0;
  // Bytes following the length field.
  u32 length = 0;
  CommonInformationEntry cie;
  // nullopt for a CIE.
  std::optional<FrameDescriptionEntry> fde;

  // For an FDE, excludes the initial instructions of its CIE.
  bits::span<const u8> instructions() const { return fde ? fde->instructions : cie.initial_instructions; }
  // Returns 0 for a CIE.
  u64 initial_location() const { return fde ? fde->initial_location : 0; }
};

// Section 7.24.
inline constexpr u32 cie_id = 0xffffffff;
inline constexpr u8 cie_version = 4;

namespace detail {
inline constexpr u8 primary_opcode_mask = 0xc0, primary_operand_mask = 0x3f;

// How Table 7.29 encodes the operands of an instruction.
struct CallFrameOperandEncodings {
  std::array<OperandEncoding, 2> operands{};
  bool has_expression = false;
};
// Returns nullopt for an unknown opcode. An operand held in the opcode byte has the encoding none.
std::optional<CallFrameOperandEncodings> operand_encodings(CallFrameOpcodes opcode);
constexpr bool is_primary(CallFrameOpcodes opcode) { return bits::to_underlying(opcode) & primary_opcode_mask; }
// Returns the opcode encoding a factored delta in the fewest bytes (Section 6.4.2.1).
CallFrameOpcodes advance_loc_opcode(u64 delta);
// The bytes must start with the length field. Rejects a CIE with an augmentation string or segment selectors.
template <ElfEndian E>
std::expected<CommonInformationEntry, std::string> read_common_information_entry(bits::span<const u8> bytes);
} // namespace detail

template <ElfEndian E>
void write_call_frame_instruction(AStorage &out, const CallFrameInstruction &instruction, u8 address_size) {
  const auto &[opcode, operands, expression] = instruction;
  const auto encodings = detail::operand_encodings(opcode);
  if (!encodings) throw std::logic_error("write_call_frame_instruction: unsupported opcode");
  auto byte = bits::to_underlying(opcode);
  if (detail::is_primary(opcode)) {
    if (operands[0] > detail::primary_operand_mask)
      throw std::logic_error("write_call_frame_instruction: operand exceeds 6 bits");
    byte |= static_cast<u8>(operands[0]);
  }
  out.append(byte);
  for (size_t it = 0; it < operands.size(); ++it)
    detail::write_operand<E>(out, encodings->operands[it], address_size, operands[it]);
  if (encodings->has_expression) write_form<E>(out, AttributeForms::DW_FORM_exprloc, {.block = expression});
}

// If the opcode is unknown, sets an error on the cursor.
template <ElfEndian E> CallFrameInstruction read_call_frame_instruction(ByteCursor &c, u8 address_size) {
  const u8 byte = c.fixed<u8>();
  const bool is_primary = detail::is_primary(static_cast<CallFrameOpcodes>(byte));
  CallFrameInstruction ret{static_cast<CallFrameOpcodes>(is_primary ? byte & detail::primary_opcode_mask : byte)};
  const auto encodings = detail::operand_encodings(ret.opcode);
  if (!encodings) {
    c.fail("unsupported call frame instruction");
    return ret;
  }
  for (size_t it = 0; it < ret.operands.size(); ++it)
    ret.operands[it] = detail::read_operand<E>(c, encodings->operands[it], address_size);
  if (is_primary) ret.operands[0] = byte & detail::primary_operand_mask;
  if (encodings->has_expression) ret.expression = read_form<E>(c, AttributeForms::DW_FORM_exprloc).block;
  return ret;
}

// A forward range over the instructions of one CIE or FDE, including its padding (Section 6.4.2).
template <ElfEndian E> class CallFrameInstructionReader : public VarEntryRange<CallFrameInstructionReader<E>> {
public:
  using value_type = std::expected<CallFrameInstruction, std::string>;
  CallFrameInstructionReader(bits::span<const u8> instructions, u8 address_size) noexcept
      : _instructions(instructions), _address_size(address_size) {}

  std::optional<value_type> entry_at(size_t offset, size_t &next) const;

private:
  bits::span<const u8> _instructions;
  u8 _address_size;
};

// A forward range over the CIEs and FDEs in .debug_frame (Section 6.4.1).
template <ElfEndian E> class CallFrameReader : public VarEntryRange<CallFrameReader<E>> {
public:
  using value_type = std::expected<CallFrameEntry, std::string>;
  explicit CallFrameReader(bits::span<const u8> frame) noexcept : _frame(frame) {}

  std::optional<value_type> entry_at(size_t offset, size_t &next) const;

private:
  // Returns the CIE or FDE starting at offset, including its length field.
  std::expected<bits::span<const u8>, std::string> entry_bytes(size_t offset) const;
  bits::span<const u8> _frame;
};

// Returns the location of the current row after an instruction, given its location before (Section 6.4.2.1).
u64 next_location(const CallFrameInstruction &instruction, const CommonInformationEntry &cie, u64 location);

// A CIE or an FDE being written into .debug_frame (Section 6.4.1). Destroying it pads the entry and patches its length.
template <ElfEndian E> class CallFrameEntryWriter {
public:
  // Callers must pass the storage of the whole section.
  CallFrameEntryWriter(AStorage &out, const CommonInformationEntry &cie);
  // Callers must pass the CIE written at fde.cie_pointer.
  CallFrameEntryWriter(AStorage &out, const CommonInformationEntry &cie, const FrameDescriptionEntry &fde);
  ~CallFrameEntryWriter();
  CallFrameEntryWriter(const CallFrameEntryWriter &) = delete;
  CallFrameEntryWriter &operator=(const CallFrameEntryWriter &) = delete;

  // Offset of the entry in .debug_frame.
  size_t offset() const noexcept { return _entry; }
  // Offsets of an FDE's fields in .debug_frame, so that a caller can relocate them.
  size_t cie_pointer_field() const noexcept { return _entry + offsetof(PackedFrameDescriptionEntry<E>, CIE_pointer); }
  size_t initial_location_field() const noexcept { return _entry + sizeof(PackedFrameDescriptionEntry<E>); }

  void append(const CallFrameInstruction &instruction) {
    write_call_frame_instruction<E>(_out, instruction, _address_size);
  }
  // Begin a row the given number of bytes past the previous row (Section 6.4.2.1).
  void append_advance_loc(u64 delta);

private:
  AStorage &_out;
  size_t _entry;
  u8 _address_size;
  u64 _code_alignment_factor;
};

template <ElfEndian E>
CallFrameEntryWriter<E>::CallFrameEntryWriter(AStorage &out, const CommonInformationEntry &cie)
    : _out(out), _address_size(cie.address_size), _code_alignment_factor(cie.code_alignment_factor) {
  PackedCommonInformationEntry<E> packed{};
  packed.CIE_id = cie_id;
  packed.version = cie_version;
  packed.address_size = cie.address_size;
  _entry = _out.append(packed);
  _out.append_uleb(cie.code_alignment_factor);
  _out.append_sleb(cie.data_alignment_factor);
  _out.append_uleb(cie.return_address_register);
  _out.append(cie.initial_instructions);
}

template <ElfEndian E>
CallFrameEntryWriter<E>::CallFrameEntryWriter(AStorage &out, const CommonInformationEntry &cie,
                                              const FrameDescriptionEntry &fde)
    : _out(out), _address_size(cie.address_size), _code_alignment_factor(cie.code_alignment_factor) {
  PackedFrameDescriptionEntry<E> packed{};
  packed.CIE_pointer = static_cast<u32>(fde.cie_pointer);
  _entry = _out.append(packed);
  detail::write_address<E>(_out, _address_size, fde.initial_location);
  detail::write_address<E>(_out, _address_size, fde.address_range);
  _out.append(fde.instructions);
}

template <ElfEndian E> CallFrameEntryWriter<E>::~CallFrameEntryWriter() {
  // Section 6.4.1 pads an entry to a multiple of the address size.
  while ((_out.size() - _entry) % _address_size != 0) append({});
  // Per Section 6.4.1, the length excludes its own field.
  constexpr auto length_end = offsetof(PackedFrameDescriptionEntry<E>, CIE_pointer);
  _out.set(_entry + offsetof(PackedFrameDescriptionEntry<E>, length),
           U32<E>(static_cast<u32>(_out.size() - _entry - length_end)));
}

template <ElfEndian E> void CallFrameEntryWriter<E>::append_advance_loc(u64 delta) {
  if (delta % _code_alignment_factor != 0)
    throw std::logic_error("append_advance_loc: delta is not a multiple of code_alignment_factor");
  const u64 factored = delta / _code_alignment_factor;
  append({.opcode = detail::advance_loc_opcode(factored), .operands = {factored}});
}

template <ElfEndian E>
auto CallFrameInstructionReader<E>::entry_at(size_t offset, size_t &next) const -> std::optional<value_type> {
  if (offset >= _instructions.size()) return std::nullopt;
  ByteCursor c{_instructions};
  c.offset = offset;
  const auto ret = read_call_frame_instruction<E>(c, _address_size);
  if (!c.ok()) return std::unexpected(c.error);
  next = c.offset;
  return ret;
}

template <ElfEndian E>
std::expected<bits::span<const u8>, std::string> CallFrameReader<E>::entry_bytes(size_t offset) const {
  if (offset > _frame.size()) return std::unexpected("CIE_pointer is past the end of .debug_frame");
  ByteCursor c{_frame.subspan(offset)};
  const u32 length = c.fixed<U32<E>>();
  if (!c.ok()) return std::unexpected(c.error);
  const auto size = detail::unit_size(length, c.data.size());
  if (!size) return std::unexpected(size.error());
  return c.data.first(*size);
}

template <ElfEndian E>
std::expected<CommonInformationEntry, std::string> detail::read_common_information_entry(bits::span<const u8> bytes) {
  ByteCursor c{bytes};
  const auto header = c.fixed<PackedCommonInformationEntry<E>>();
  if (!c.ok()) return std::unexpected(c.error);
  else if (header.CIE_id != cie_id) return std::unexpected("CIE_pointer does not point to a CIE");
  else if (header.version != cie_version)
    return std::unexpected("unsupported CIE version " + std::to_string(header.version));
  else if (header.augmentation != 0) return std::unexpected("unsupported CIE augmentation");
  else if (header.segment_selector_size != 0) return std::unexpected("segment selectors are not supported");
  CommonInformationEntry ret{.address_size = header.address_size};
  ret.code_alignment_factor = c.uleb();
  ret.data_alignment_factor = c.sleb();
  ret.return_address_register = c.uleb();
  ret.initial_instructions = c.bytes(c.remaining());
  if (!c.ok()) return std::unexpected(c.error);
  return ret;
}

template <ElfEndian E>
auto CallFrameReader<E>::entry_at(size_t offset, size_t &next) const -> std::optional<value_type> {
  if (offset >= _frame.size()) return std::nullopt;
  const auto bytes = entry_bytes(offset);
  if (!bytes) return std::unexpected(bytes.error());
  next = offset + bytes->size();
  ByteCursor c{*bytes};
  const auto header = c.fixed<PackedFrameDescriptionEntry<E>>();
  if (!c.ok()) return std::unexpected(c.error);
  const bool is_cie = header.CIE_pointer == cie_id;
  const auto cie_bytes = is_cie ? bytes : entry_bytes(header.CIE_pointer);
  if (!cie_bytes) return std::unexpected(cie_bytes.error());
  const auto cie = detail::read_common_information_entry<E>(*cie_bytes);
  if (!cie) return std::unexpected(cie.error());
  CallFrameEntry ret{.offset = offset, .length = header.length, .cie = *cie};
  if (is_cie) return ret;
  FrameDescriptionEntry &fde = ret.fde.emplace(u32(header.CIE_pointer));
  fde.initial_location = detail::read_address<E>(c, cie->address_size);
  fde.address_range = detail::read_address<E>(c, cie->address_size);
  fde.instructions = c.bytes(c.remaining());
  if (!c.ok()) return std::unexpected(c.error);
  return ret;
}

} // namespace pepp::bts
