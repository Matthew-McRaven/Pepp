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

#include "core/compile/backend/static_data.hpp"
#include <algorithm>
#include <fmt/format.h>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include "core/compile/backend/symbols.hpp"
#include "core/compile/backend/unsupported.hpp"
#include "core/compile/ir_machine/attr_argument.hpp"
#include "core/compile/ir_machine/line_directive.hpp"
#include "core/compile/ir_tac/constant.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::backend {

namespace {
// Returns .rodata for a constant, .bss if every item is a run of zeros, and otherwise .data.
asmb::SectionDescriptor section_for(const tac::DataDefinition &data) {
  const auto is_zeros = [](const tac::DataItem &item) { return std::holds_alternative<tac::DataZeros>(item); };
  if (data.constant) return {.name = ".rodata", .flags = SectionFlags({.r = true})};
  else if (std::ranges::all_of(data.items, is_zeros))
    return {.name = ".bss", .flags = SectionFlags({.r = true, .w = true, .z = true})};
  return {.name = ".data", .flags = SectionFlags({.r = true, .w = true})};
}

void append_zeros(asmb::StreamerBase &streamer, const DataLayout &layout, u64 count) {
  const u64 limit = bits::mask(layout.ptr_t.size);
  if (count > limit) unsupported(fmt::format("a run of more than 0x{:X} zero bytes", limit));
  else if (count != 0)
    streamer.allocate_line<BlockDirective>(Argument{asmb::Immediate{.value = count, .size = layout.ptr_t.size}});
}

LiteralDirective::Which literal_directive(u32 size) {
  switch (size) {
  case 1: return LiteralDirective::Which::Byte1;
  case 2: return LiteralDirective::Which::Byte2;
  case 4: return LiteralDirective::Which::Byte4;
  default: throw std::logic_error("literal_directive: no directive has the size");
  }
}

// Appends the value as one directive, or as one per pointer-sized part if it is wider.
void append_int_value(asmb::StreamerBase &streamer, const DataLayout &layout, u64 value, u32 size) {
  const auto part_size = static_cast<u8>(std::min<u32>(size, layout.ptr_t.size));
  if (size == 0 || size % part_size != 0)
    throw std::logic_error("append_int_value: the size is not a positive multiple of the part size");
  for (u32 offset = 0; offset != size; offset += part_size) {
    const u32 low_byte = layout.byte_order == bits::Order::BigEndian ? size - part_size - offset : offset;
    const u64 part = (value >> (8 * low_byte)) & bits::mask(part_size);
    streamer.append_data(literal_directive(part_size),
                         asmb::Immediate{.value = part, .size = part_size, .format = asmb::LiteralFormat::Hexadecimal});
  }
}

void append_item(const tac::Module &module, const tac::DataItem &item, asmb::StreamerBase &streamer) {
  asmb::Context &ctx = streamer.context();
  const DataLayout &layout = module.subtarget.layout;
  if (const auto *zeros = std::get_if<tac::DataZeros>(&item)) append_zeros(streamer, layout, zeros->count);
  else if (const auto *string = std::get_if<tac::DataString>(&item)) {
    // The context may outlive the Module, which owns the bytes.
    const std::string_view bytes = ctx.arena().copy_text(module.names.text(string->bytes));
    streamer.append_data(LiteralDirective::Which::ASCII, asmb::String{bytes});
  } else {
    const auto &[type, constant] = std::get<tac::DataValue>(item);
    const u32 size = type.bits / 8;
    if (const auto *address = std::get_if<tac::SymbolAddress>(&constant.value)) {
      const std::string_view name = module.names.text(address->symbol);
      streamer.append_data(literal_directive(layout.ptr_t.size), symbol_reference(ctx, layout, name, address->offset));
    } else if (std::holds_alternative<tac::Undefined>(constant.value)) append_zeros(streamer, layout, size);
    else {
      const auto *integer = std::get_if<i64>(&constant.value);
      append_int_value(streamer, layout, integer ? static_cast<u64>(*integer) : tac::float_bits(constant).value(),
                       size);
    }
  }
}
} // namespace

void append_data(const tac::Module &module, asmb::StreamerBase &streamer) {
  const DataLayout &layout = module.subtarget.layout;
  std::string previous_section;
  for (const tac::DataDefinition &data : module.data) {
    const std::string_view name = module.names.text(data.name);
    if (tac::is_declaration_for_linker(data.linkage)) continue;
    else if (data.duration != tac::StorageDuration::Static) unsupported(fmt::format("thread storage of '{}'", name));
    else if (data.section.name) unsupported(fmt::format("the section of '{}'", name));

    const asmb::SectionDescriptor section = section_for(data);
    if (section.name != previous_section) streamer.append_section(section.name, section.flags);
    previous_section = section.name;
    if (data.alignment > 1) {
      const asmb::Immediate alignment{.value = data.alignment, .size = layout.ptr_t.size};
      streamer.allocate_line<AlignDirective>(AlignDirective::Which::ByteCount, Argument{alignment});
    }
    append_label(streamer, layout, name, data.linkage);
    for (const tac::DataItem &item : data.items) append_item(module, item, streamer);
    append_object_size(streamer, layout, name, tac::object_size(data, module));
  }
}

} // namespace pepp::tc::backend
