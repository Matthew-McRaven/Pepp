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

#include "core/compile/backend/pep10/static_data.hpp"
#include <algorithm>
#include <fmt/format.h>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/symbols.hpp"
#include "core/compile/ir_machine/attr_argument.hpp"
#include "core/compile/ir_machine/line_dot.hpp"
#include "core/compile/ir_ssa/constant.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
[[noreturn]] void unsupported(std::string_view what) {
  throw std::runtime_error(fmt::format("{} is not supported", what));
}

// Returns .rodata for a constant, .bss if every item is a run of zeros, and otherwise .data.
SectionDescriptor section_for(const ssa::DataDefinition &data) {
  const auto is_zeros = [](const ssa::DataItem &item) { return std::holds_alternative<ssa::DataZeros>(item); };
  if (data.constant) return {.name = ".rodata", .flags = SectionFlags(true, false, false, false)};
  else if (std::ranges::all_of(data.items, is_zeros))
    return {.name = ".bss", .flags = SectionFlags(true, true, false, true)};
  return {.name = ".data", .flags = SectionFlags(true, true, false, false)};
}

void place_zeros(StreamerBase &streamer, u64 count) {
  if (count > bits::mask(word_bytes)) unsupported("a run of more than 0xFFFF zero bytes");
  else if (count != 0) streamer.allocate_line<DotBlock>(Argument{Immediate{.value = count, .size = word_bytes}});
}

// Places one .BYTE, or .WORDs with the high word first.
void place_int_value(StreamerBase &streamer, u64 value, u32 size) {
  if (size == 1)
    streamer.append_data(DotLiteral::Which::Byte1,
                         Immediate{.value = value & bits::mask(1), .size = 1, .radix = Radix::Hexadecimal});
  else if (size == 0 || size % word_bytes != 0)
    throw std::logic_error("place_int_value: the size is neither 1 nor a positive multiple of word_bytes");
  else
    for (u32 end = size; end != 0; end -= word_bytes) {
      const u64 word = (value >> (8 * (end - word_bytes))) & bits::mask(word_bytes);
      streamer.append_data(DotLiteral::Which::Byte2,
                           Immediate{.value = word, .size = word_bytes, .radix = Radix::Hexadecimal});
    }
}

void place_item(const ssa::Module &module, const ssa::DataItem &item, StreamerBase &streamer) {
  AsmbContext &ctx = streamer.context();
  if (const auto *zeros = std::get_if<ssa::DataZeros>(&item)) place_zeros(streamer, zeros->count);
  else if (const auto *string = std::get_if<ssa::DataString>(&item)) {
    // The context may outlive the Module, which owns the bytes.
    const std::string_view bytes = ctx.arena().copy_text(module.names.text(string->bytes));
    streamer.append_data(DotLiteral::Which::ASCII, String{bytes});
  } else {
    const auto &[type, constant] = std::get<ssa::DataValue>(item);
    const u32 size = type.bits / 8;
    if (const auto *address = std::get_if<ssa::SymbolAddress>(&constant.value)) {
      const std::string_view name = module.names.text(address->symbol);
      streamer.append_data(DotLiteral::Which::Byte2, symbol_reference(ctx, name, address->offset));
    } else if (std::holds_alternative<ssa::Undefined>(constant.value)) place_zeros(streamer, size);
    else {
      const auto *integer = std::get_if<i64>(&constant.value);
      place_int_value(streamer, integer ? static_cast<u64>(*integer) : ssa::float_bits(constant).value(), size);
    }
  }
}
} // namespace

void place_data(const ssa::Module &module, StreamerBase &streamer) {
  std::string previous_section;
  for (const ssa::DataDefinition &data : module.data) {
    const std::string_view name = module.names.text(data.name);
    if (ssa::is_declaration_for_linker(data.linkage)) continue;
    else if (data.duration != ssa::StorageDuration::Static) unsupported(fmt::format("thread storage of '{}'", name));
    else if (data.section.name) unsupported(fmt::format("the section of '{}'", name));

    const SectionDescriptor section = section_for(data);
    if (section.name != previous_section) streamer.append_section(section.name, section.flags);
    previous_section = section.name;
    if (data.alignment > 1) {
      const Immediate alignment{.value = data.alignment, .size = word_bytes};
      streamer.allocate_line<DotAlign>(DotAlign::Which::ByteCount, Argument{alignment});
    }
    place_label(streamer, name, data.linkage);
    for (const ssa::DataItem &item : data.items) place_item(module, item, streamer);
  }
}

} // namespace pepp::tc::backend::pep10
