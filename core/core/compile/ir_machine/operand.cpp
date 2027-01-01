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
#include "core/compile/ir_machine/operand.hpp"
#include <algorithm>
#include <fmt/format.h>
#include <iterator>
#include <optional>
#include <stdexcept>
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/langs/expr/evaluator.hpp"
#include "core/math/bitmanip/copy.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "core/text/escaping.hpp"
#include "core/type_traits.hpp"

namespace {
using enum pepp::tc::expr::Signedness;

// Write the value to the destination in the given byte order, and return the integer's size in bytes, capped at the
// maximum.
[[nodiscard]] u32 serialize_integer(u64 value, u8 size, bits::span<u8> dest, bits::Order dest_endian, u32 max_size) {
  bits::memcpy_endian(dest, dest_endian, value);
  return std::min<std::size_t>(max_size, size);
}

// Copy the text to the destination, truncated to the maximum size. Returns the number of bytes copied.
[[nodiscard]] u32 serialize_text(std::string_view text, bits::span<u8> dest, u32 max_size) {
  const auto size = std::min<std::size_t>(max_size, text.size());
  std::span<const u8> src(reinterpret_cast<const u8 *>(text.data()), size);
  bits::memcpy(dest.first(size), src);
  return size;
}

// Write the character to the destination's least significant byte in the given byte order, and zero the other bytes up
// to the maximum size. Returns the number of bytes written.
[[nodiscard]] u32 serialize_character(char value, bits::span<u8> dest, bits::Order dest_endian, u32 max_size) {
  auto out = dest.first(std::min<std::size_t>(max_size, dest.size()));
  std::ranges::fill(out, 0);
  const auto byte = static_cast<u8>(value);
  bits::memcpy_endian(out, dest_endian, bits::span<const u8>{&byte, 1}, bits::hostOrder());
  return static_cast<u32>(out.size());
}

// Returns the bytes as source text, escaping each backslash, each unprintable byte, and each delimiting quote.
std::string escaped(std::string_view bytes, char delimiter, bits::NumericEscapes numeric) {
  std::string out;
  for (auto byte : bytes) {
    // byte_to_escaped() and byte_to_gas_escaped() print quotes raw, so escape the delimiting quote first.
    if (byte == delimiter) out += '\\';
    if (numeric == bits::NumericEscapes::Gas) bits::byte_to_gas_escaped(byte, std::back_inserter(out));
    else bits::byte_to_escaped(byte, std::back_inserter(out));
  }
  return out;
}
} // namespace

u64 pepp::tc::asmb::serialized_size(const Operand &operand) {
  const auto f = [](const auto &n) -> u64 {
    using T = std::decay_t<decltype(n)>;
    if constexpr (std::is_same_v<T, std::monostate>) return 0;
    else if constexpr (std::is_same_v<T, Register>) return 1;
    else if constexpr (is_one_of<T, Immediate, SymbolReference, Expression>) return n.size;
    else return n.bytes.size();
  };
  return std::visit(f, operand);
}

const pepp::core::symbol::Entry *pepp::tc::asmb::lone_symbol(const Operand &operand) {
  const auto *reference = std::get_if<SymbolReference>(&operand);
  return reference && reference->target.addend == 0 ? reference->target.symbol : nullptr;
}

u64 pepp::tc::asmb::immediate_value(const Operand &operand) {
  const auto *immediate = std::get_if<Immediate>(&operand);
  if (!immediate) throw std::logic_error("immediate_value: the operand is not an immediate");
  return immediate->value & bits::mask(immediate->size);
}

u64 pepp::tc::asmb::minimum_size(const Operand &operand, const core::symbol::SymbolTable &symtab) {
  const auto f = [&](const auto &n) -> u64 {
    using T = std::decay_t<decltype(n)>;
    if constexpr (std::is_same_v<T, Immediate>) {
      if (n.format == LiteralFormat::SignedDecimal) return bits::signed_bytecount(static_cast<i64>(n.value));
      else if (n.format == LiteralFormat::Character) return n.size;
      return bits::unsigned_bytecount(n.value);
    } else if constexpr (is_one_of<T, SymbolReference, Expression>) {
      if (const auto value = evaluate(operand, symtab); value)
        return std::min(bits::unsigned_bytecount(value->bits), bits::signed_bytecount(value->as_signed()));
      return n.size;
    } else return serialized_size(operand);
  };
  return std::visit(f, operand);
}

u32 pepp::tc::asmb::serialize(const Operand &operand, const core::symbol::SymbolTable &symtab, bits::span<u8> dest,
                              bits::Order dest_endian, u32 max_size) {
  const auto f = [&](const auto &n) -> u32 {
    using T = std::decay_t<decltype(n)>;
    if constexpr (std::is_same_v<T, std::monostate>) return 0;
    else if constexpr (std::is_same_v<T, Register>) return serialize_integer(n.number, 1, dest, dest_endian, max_size);
    else if constexpr (std::is_same_v<T, Immediate>) {
      if (n.format == LiteralFormat::Character)
        return serialize_character(static_cast<char>(n.value), dest, dest_endian, max_size);
      return serialize_integer(n.value, n.size, dest, dest_endian, max_size);
    } else if constexpr (is_one_of<T, SymbolReference, Expression>) {
      const auto value = evaluate(operand, symtab);
      return serialize_integer(value ? value->bits : 0, n.size, dest, dest_endian, max_size);
    } else return serialize_text(n.bytes, dest, max_size);
  };
  return std::visit(f, operand);
}

std::string pepp::tc::asmb::to_string(const Operand &operand, bits::NumericEscapes numeric) {
  const auto f = [numeric](const auto &n) -> std::string {
    using T = std::decay_t<decltype(n)>;
    if constexpr (std::is_same_v<T, std::monostate>) return std::string{};
    else if constexpr (std::is_same_v<T, Register>) return fmt::format("{}", n.number);
    else if constexpr (std::is_same_v<T, Immediate>) {
      if (n.format == LiteralFormat::SignedDecimal) return fmt::format("{:d}", static_cast<i64>(n.value));
      else if (n.format == LiteralFormat::UnsignedDecimal) return fmt::format("{:d}", n.value);
      else if (n.format == LiteralFormat::Hexadecimal) return fmt::format("0x{:0{}X}", n.value, 2 * n.size);
      const auto character = static_cast<char>(n.value);
      return fmt::format("'{}'", escaped(std::string_view(&character, 1), '\'', bits::NumericEscapes::TwoHexDigits));
    } else if constexpr (std::is_same_v<T, SymbolReference>) {
      const auto &[symbol, addend] = n.target;
      if (addend == 0) return std::string(symbol->name);
      return fmt::format("{}{:+d}", symbol->name, addend);
    } else if constexpr (std::is_same_v<T, Expression>) return expr::to_infix(*n.tree);
    else return fmt::format("\"{}\"", escaped(n.bytes, '"', numeric));
  };
  return std::visit(f, operand);
}

std::expected<pepp::tc::expr::Value, pepp::tc::expr::EvaluationError>
pepp::tc::asmb::evaluate(const Operand &operand, const core::symbol::SymbolTable &symtab) {
  using Result = std::expected<expr::Value, expr::EvaluationError>;
  const auto f = [&](const auto &n) -> Result {
    using T = std::decay_t<decltype(n)>;
    if constexpr (std::is_same_v<T, Register>) return expr::Value{n.number, {8, Unsigned}};
    else if constexpr (std::is_same_v<T, Immediate>) {
      expr::Type type{static_cast<u8>(n.size * 8), Bits};
      if (n.format == LiteralFormat::SignedDecimal) type.sign = Signed;
      else if (n.format == LiteralFormat::UnsignedDecimal) type.sign = Unsigned;
      return expr::Value{n.value & bits::mask(n.size), type};
    } else if constexpr (std::is_same_v<T, SymbolReference>) {
      auto value = symbol_value(*n.target.symbol, {static_cast<u8>(n.size * 8), Unsigned});
      value.bits = (value.bits + static_cast<u64>(n.target.addend)) & bits::mask(value.type.bits / 8);
      return value;
    } else if constexpr (std::is_same_v<T, Expression>) {
      return evaluate(n, values_of(symtab, n.default_type));
    } else return std::unexpected(expr::EvaluationError{std::nullopt, expr::NullaryError::Evaluation_Empty});
  };
  return std::visit(f, operand);
}

std::expected<pepp::tc::expr::Value, pepp::tc::expr::EvaluationError>
pepp::tc::asmb::evaluate(const Expression &expression, const expr::ValueOf &value_of) {
  auto value = expr::evaluate_expression(*expression.tree, expression.default_type, value_of, expression.operators);
  if (value && value->type.sign == Bits) value->type.sign = expression.default_type.sign;
  return value;
}

pepp::tc::expr::Value pepp::tc::asmb::symbol_value(const core::symbol::Entry &entry, expr::Type default_type) {
  const u64 value = numeric_value(entry);
  if (const auto *constant = std::get_if<core::symbol::Constant>(&aliased_symbol(entry).value)) {
    const u8 width = static_cast<u8>(constant->bytes * 8);
    if (width == 8 || width == 16 || width == 32 || width == 64)
      return {value, {width, constant->is_signed ? Signed : Bits}};
  }
  return {value & bits::mask(default_type.bits / 8), {default_type.bits, Unsigned}};
}

pepp::tc::expr::ValueOf pepp::tc::asmb::constants_of(const core::symbol::SymbolTable &symtab, expr::Type default_type) {
  return [table = &symtab, default_type](const expr::Identifier &id) -> expr::EvaluatedSymbol {
    const auto *entry = table->get(id.name);
    if (!entry) return {};
    else if (entry->is_constant()) return {entry->state, symbol_value(*entry, default_type)};
    return {entry->state, std::nullopt};
  };
}

pepp::tc::expr::ValueOf pepp::tc::asmb::values_of(const core::symbol::SymbolTable &symtab, expr::Type default_type) {
  return [table = &symtab, default_type](const expr::Identifier &id) -> expr::EvaluatedSymbol {
    if (const auto *entry = table->get(id.name)) return {entry->state, symbol_value(*entry, default_type)};
    return {};
  };
}

pepp::tc::expr::TypeOf pepp::tc::asmb::types_of(const core::symbol::SymbolTable &symtab, expr::Type default_type) {
  return [table = &symtab, default_type](const expr::Identifier &id) -> expr::Type {
    if (const auto *entry = table->get(id.name)) return symbol_value(*entry, default_type).type;
    return {default_type.bits, Unsigned};
  };
}
