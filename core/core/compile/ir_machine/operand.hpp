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
#include "core/langs/expr/evaluator.hpp"
#include "core/langs/expr/operators.hpp"
#include "core/langs/expr/tree.hpp"
#include "core/langs/expr/value.hpp"
#include "core/math/bitmanip/order.hpp"
#include "core/math/bitmanip/span.hpp"
#include "core/text/escaping.hpp"

namespace pepp::core::symbol {
class Entry;
class SymbolTable;
} // namespace pepp::core::symbol

namespace pepp::tc::asmb {

// A symbol plus a constant offset.
struct SymbolOffset {
  // The symbol targeted by a relocation, stored in the hi bytes of r_info. The symbol table owns the entry.
  const core::symbol::Entry *symbol = nullptr;
  i64 addend = 0; // Constant from `symbol + constant`, added to the addend derived for the symbol by the ELF writer.
  bool operator==(const SymbolOffset &) const = default;
};

// A notation for writing an immediate. The two decimal formats also set the signedness of its value.
enum class LiteralFormat : u8 { SignedDecimal, UnsignedDecimal, Hexadecimal, Character };

struct Register {
  u8 number = 0;
  bool operator==(const Register &) const = default;
};
struct Immediate {
  u64 value = 0; // Bit pattern. Sign-extend a negative number to 64 bits.
  u8 size = 0;   // In bytes.
  LiteralFormat format = LiteralFormat::UnsignedDecimal;
  bool operator==(const Immediate &) const = default;
};
struct SymbolReference {
  SymbolOffset target;
  u8 size = 0; // In bytes.
  bool operator==(const SymbolReference &) const = default;
};
// A parsed expression, owned by the arena. Its literals and symbol addresses take the default type's width.
struct Expression {
  const expr::Tree *tree = nullptr;
  expr::Type default_type;
  expr::Operators operators = expr::Operators::C;
  u8 size = 0; // In bytes.
  // Compares trees by address, so two parses of the same text are unequal.
  bool operator==(const Expression &) const = default;
};
// A string's bytes, owned by the arena.
struct String {
  std::string_view bytes;
  bool operator==(const String &) const = default;
};

// An instruction's operand or a directive's argument. The default, std::monostate, means neither (e.g., .END).
using Operand = std::variant<std::monostate, Register, Immediate, SymbolReference, Expression, String>;
static_assert(std::is_trivially_destructible_v<Operand>, "Operand must be trivially destructible");
static_assert(std::is_trivially_copyable_v<Operand>, "Operand must be trivially copyable");

inline bool is_empty(const Operand &operand) { return std::holds_alternative<std::monostate>(operand); }
// Returns false for a symbol or expression with the value 0.
inline bool is_zero(const Operand &operand) {
  const auto *immediate = std::get_if<Immediate>(&operand);
  return immediate && immediate->value == 0;
}
// True if the operand is an immediate written in decimal or hexadecimal.
inline bool is_integer(const Operand &operand) {
  const auto *immediate = std::get_if<Immediate>(&operand);
  return immediate && immediate->format != LiteralFormat::Character;
}
inline bool is_hexadecimal(const Operand &operand) {
  const auto *immediate = std::get_if<Immediate>(&operand);
  return immediate && immediate->format == LiteralFormat::Hexadecimal;
}
inline bool is_symbol(const Operand &operand) { return std::holds_alternative<SymbolReference>(operand); }
// Returns the operand's symbol if the operand is a symbol without an offset, otherwise null.
const core::symbol::Entry *lone_symbol(const Operand &operand);

// Returns the value of an immediate, masked to its size. Throws std::logic_error for any other operand.
u64 immediate_value(const Operand &operand);
// Returns the object-code size of the operand, in bytes.
u64 serialized_size(const Operand &operand);
// Returns the fewest bytes that hold the operand's value, or serialized_size() for a register, string or empty operand.
// An immediate counts as signed only if its format is SignedDecimal, and a character keeps its size. A symbol reference
// or expression uses the smaller of its signed and unsigned widths, or its size if evaluate() fails.
u64 minimum_size(const Operand &operand, const core::symbol::SymbolTable &symtab);
// Writes the operand's bytes to the destination and returns the count written. A symbol reference or expression that
// fails to evaluate writes zeros.
[[nodiscard]] u32 serialize(const Operand &operand, const core::symbol::SymbolTable &symtab, bits::span<u8> dest,
                            bits::Order dest_endian = bits::Order::BigEndian,
                            u32 max_size = std::numeric_limits<u32>::max());
// Returns the operand serialized into an integer of the requested type, in host byte order, truncated to its width.
template <std::integral I> I value_as(const Operand &operand, const core::symbol::SymbolTable &symtab) {
  I ret = 0;
  (void)serialize(operand, symtab, bits::span<u8>{reinterpret_cast<u8 *>(&ret), sizeof(ret)}, bits::hostOrder(),
                  sizeof(I));
  return ret;
}
// Returns the operand as source text, with a register as its number. The escape syntax applies only to strings.
std::string to_string(const Operand &operand, bits::NumericEscapes numeric = bits::NumericEscapes::TwoHexDigits);
// Returns the operand's value. An expression looks up its identifiers in the symbol table.
std::expected<expr::Value, expr::EvaluationError> evaluate(const Operand &operand,
                                                           const core::symbol::SymbolTable &symtab);
// A value of Signedness::Bits takes the default type's sign (e.g., ~15 is -16 in RISC-V).
std::expected<expr::Value, expr::EvaluationError> evaluate(const Expression &expression, const expr::ValueOf &value_of);

// Returns a constant as Signed or Bits at its own width if that width is 1, 2, 4 or 8 bytes. Otherwise returns the
// value masked to the default type's width, or 0 for a symbol without a value.
expr::Value symbol_value(const core::symbol::Entry &entry, expr::Type default_type);
// Returns a lookup that reports each symbol's state, and the value of a constant (an .EQUATE at its own width). The
// lookup holds a pointer to the table, so the table must outlive the lookup.
expr::ValueOf constants_of(const core::symbol::SymbolTable &symtab, expr::Type default_type);
// Like constants_of, but reports every symbol's value, using 0 where a symbol has none.
expr::ValueOf values_of(const core::symbol::SymbolTable &symtab, expr::Type default_type);
// Returns the type of a symbol's value from values_of, or the unsigned default type for a name the table lacks.
expr::TypeOf types_of(const core::symbol::SymbolTable &symtab, expr::Type default_type);

} // namespace pepp::tc::asmb
