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
#include <concepts>
#include <expected>
#include <limits>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include "core/integers.h"
#include "core/langs/expr/error.hpp"
#include "core/langs/expr/ir.hpp"
#include "core/langs/expr/value.hpp"
#include "core/math/bitmanip/order.hpp"
#include "core/math/bitmanip/span.hpp"

namespace pepp::core::symbol {
class Entry;
class LeafTable;
} // namespace pepp::core::symbol

namespace pepp::tc {

// A symbol plus a constant offset.
struct SymbolOffset {
  // The symbol targeted by a relocation, stored in the hi bytes of r_info. The symbol table owns the entry.
  const core::symbol::Entry *symbol = nullptr;
  i64 addend = 0; // Constant from `symbol + constant`, added to the addend derived for the symbol by the ELF writer.
};

// A notation for writing an immediate.
enum class Radix : u8 { SignedDecimal, UnsignedDecimal, Hexadecimal, Character };

struct Register {
  u8 number = 0;
};
struct Immediate {
  u64 value = 0; // Bit pattern. Sign-extend a negative number to 64 bits.
  u8 size = 0;   // In bytes.
  Radix radix = Radix::UnsignedDecimal;
};
struct SymbolReference {
  SymbolOffset target;
  u8 size = 0; // In bytes.
};
// A local label, not yet representable. Functions over an Operand throw std::logic_error for it.
struct LocalLabel {};
// A parsed expression, owned by the arena. Its literals and symbol addresses take the default type's width.
struct Expression {
  const expr::Tree *tree = nullptr;
  expr::Type default_type;
  u8 size = 0; // In bytes.
};
// A string's bytes, owned by the arena.
struct String {
  std::string_view bytes;
};

// An argument of an instruction or directive.
using Operand = std::variant<Register, Immediate, SymbolReference, LocalLabel, Expression, String>;
static_assert(std::is_trivially_destructible_v<Operand>, "Operand must be trivially destructible");
static_assert(std::is_trivially_copyable_v<Operand>, "Operand must be trivially copyable");

// Returns the object-code size of the operand, in bytes.
u64 serialized_size(const Operand &operand);
// Returns the fewest bytes that hold the operand's value, or serialized_size() for a register or string. An immediate
// counts as signed only if its radix is SignedDecimal, and a character keeps its size. A symbol reference or expression
// uses the smaller of its signed and unsigned widths, or its size if evaluate() fails.
u64 minimum_size(const Operand &operand, const core::symbol::LeafTable &symtab);
// Writes the operand's bytes to the destination and returns the count written. A symbol reference or expression that
// fails to evaluate writes zeros.
[[nodiscard]] u32 serialize(const Operand &operand, const core::symbol::LeafTable &symtab, bits::span<u8> dest,
                            bits::Order dest_endian = bits::Order::BigEndian,
                            u32 max_size = std::numeric_limits<u32>::max());
// Returns the operand serialized into an integer of the requested type, in host byte order, truncated to its width.
template <std::integral I> I value_as(const Operand &operand, const core::symbol::LeafTable &symtab) {
  I ret = 0;
  (void)serialize(operand, symtab, bits::span<u8>{reinterpret_cast<u8 *>(&ret), sizeof(ret)}, bits::hostOrder(),
                  sizeof(I));
  return ret;
}
// Returns the operand as source text. A register prints as its number, since the target defines register names.
std::string to_string(const Operand &operand);
// Returns the operand's value. An expression looks up its identifiers in the symbol table.
std::expected<expr::Value, expr::EvaluationError> evaluate(const Operand &operand,
                                                           const core::symbol::LeafTable &symtab);

} // namespace pepp::tc
