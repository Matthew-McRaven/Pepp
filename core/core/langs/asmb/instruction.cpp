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
#include "core/langs/asmb/instruction.hpp"
#include <algorithm>
#include <fmt/format.h>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/langs/expr/evaluator.hpp"
#include "core/math/bitmanip/copy.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
using enum pepp::tc::expr::Signedness;

template <typename T, typename... Alternatives> constexpr bool is_one_of = (std::is_same_v<T, Alternatives> || ...);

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

// Returns the bytes as source text, escaping each backslash and unprintable byte, and printing quotes raw.
std::string escaped(std::string_view bytes) {
  std::string out;
  for (auto byte : bytes) bits::byteToEscaped(byte, std::back_inserter(out));
  return out;
}
} // namespace

u64 pepp::tc::serialized_size(const Operand &operand) {
  const auto f = [](const auto &n) -> u64 {
    using T = std::decay_t<decltype(n)>;
    if constexpr (std::is_same_v<T, std::monostate>) return 0;
    else if constexpr (std::is_same_v<T, Register>) return 1;
    else if constexpr (is_one_of<T, Immediate, SymbolReference, Expression>) return n.size;
    else if constexpr (std::is_same_v<T, String>) return n.bytes.size();
    else throw std::logic_error("tc::serialized_size: local label operands have no fields");
  };
  return std::visit(f, operand);
}

u64 pepp::tc::minimum_size(const Operand &operand, const core::symbol::LeafTable &symtab) {
  const auto f = [&](const auto &n) -> u64 {
    using T = std::decay_t<decltype(n)>;
    if constexpr (std::is_same_v<T, Immediate>) {
      if (n.radix == Radix::SignedDecimal) return bits::signed_bytecount(static_cast<i64>(n.value));
      else if (n.radix == Radix::Character) return n.size;
      return bits::unsigned_bytecount(n.value);
    } else if constexpr (is_one_of<T, SymbolReference, Expression>) {
      if (const auto value = evaluate(operand, symtab); value)
        return std::min(bits::unsigned_bytecount(value->bits), bits::signed_bytecount(value->as_signed()));
      return n.size;
    } else if constexpr (is_one_of<T, std::monostate, Register, String>) return serialized_size(operand);
    else throw std::logic_error("tc::minimum_size: local label operands have no fields");
  };
  return std::visit(f, operand);
}

u32 pepp::tc::serialize(const Operand &operand, const core::symbol::LeafTable &symtab, bits::span<u8> dest,
                        bits::Order dest_endian, u32 max_size) {
  const auto f = [&](const auto &n) -> u32 {
    using T = std::decay_t<decltype(n)>;
    if constexpr (std::is_same_v<T, std::monostate>) return 0;
    else if constexpr (std::is_same_v<T, Register>) return serialize_integer(n.number, 1, dest, dest_endian, max_size);
    else if constexpr (std::is_same_v<T, Immediate>) {
      if (n.radix == Radix::Character)
        return serialize_character(static_cast<char>(n.value), dest, dest_endian, max_size);
      return serialize_integer(n.value, n.size, dest, dest_endian, max_size);
    } else if constexpr (is_one_of<T, SymbolReference, Expression>) {
      const auto value = evaluate(operand, symtab);
      return serialize_integer(value ? value->bits : 0, n.size, dest, dest_endian, max_size);
    } else if constexpr (std::is_same_v<T, String>) return serialize_text(n.bytes, dest, max_size);
    else throw std::logic_error("tc::serialize: local label operands have no fields");
  };
  return std::visit(f, operand);
}

std::string pepp::tc::to_string(const Operand &operand) {
  const auto f = [](const auto &n) -> std::string {
    using T = std::decay_t<decltype(n)>;
    if constexpr (std::is_same_v<T, std::monostate>) return std::string{};
    else if constexpr (std::is_same_v<T, Register>) return fmt::format("{}", n.number);
    else if constexpr (std::is_same_v<T, Immediate>) {
      if (n.radix == Radix::SignedDecimal) return fmt::format("{:d}", static_cast<i64>(n.value));
      else if (n.radix == Radix::UnsignedDecimal) return fmt::format("{:d}", n.value);
      else if (n.radix == Radix::Hexadecimal) return fmt::format("0x{:0{}X}", n.value, 2 * n.size);
      const auto character = static_cast<char>(n.value);
      return fmt::format("'{}'", escaped(std::string_view(&character, 1)));
    } else if constexpr (std::is_same_v<T, SymbolReference>) {
      const auto &[symbol, addend] = n.target;
      if (addend == 0) return std::string(symbol->name);
      return fmt::format("{}{:+d}", symbol->name, addend);
    } else if constexpr (std::is_same_v<T, Expression>) return expr::to_infix(*n.tree);
    else if constexpr (std::is_same_v<T, String>) return fmt::format("\"{}\"", escaped(n.bytes));
    else throw std::logic_error("tc::to_string: local label operands have no fields");
  };
  return std::visit(f, operand);
}

std::expected<pepp::tc::expr::Value, pepp::tc::expr::EvaluationError>
pepp::tc::evaluate(const Operand &operand, const core::symbol::LeafTable &symtab) {
  using Result = std::expected<expr::Value, expr::EvaluationError>;
  const auto f = [&](const auto &n) -> Result {
    using T = std::decay_t<decltype(n)>;
    if constexpr (std::is_same_v<T, Register>) return expr::Value{n.number, {8, Unsigned}};
    else if constexpr (std::is_same_v<T, Immediate>) {
      expr::Type type{static_cast<u8>(n.size * 8), Bits};
      if (n.radix == Radix::SignedDecimal) type.sign = Signed;
      else if (n.radix == Radix::UnsignedDecimal) type.sign = Unsigned;
      return expr::Value{n.value & bits::mask(n.size), type};
    } else if constexpr (std::is_same_v<T, SymbolReference>) {
      auto value = symbol_value(*n.target.symbol, {static_cast<u8>(n.size * 8), Unsigned});
      value.bits = (value.bits + static_cast<u64>(n.target.addend)) & bits::mask(value.type.bits / 8);
      return value;
    } else if constexpr (std::is_same_v<T, Expression>) {
      return expr::evaluate_expression(*n.tree, n.default_type, values_of(symtab, n.default_type));
    } else if constexpr (is_one_of<T, std::monostate, String>)
      return std::unexpected(expr::EvaluationError{std::nullopt, expr::NullaryError::Evaluation_Empty});
    else throw std::logic_error("tc::evaluate: local label operands have no fields");
  };
  return std::visit(f, operand);
}

pepp::tc::expr::Value pepp::tc::symbol_value(const core::symbol::Entry &entry, expr::Type default_type) {
  if (!entry.value) return {0, {default_type.bits, Unsigned}};
  auto value = entry.value->value();
  if (entry.is_constant()) {
    const u8 width = static_cast<u8>(value.byteCount * 8);
    if (width == 8 || width == 16 || width == 32 || width == 64) return {value(), {width, Bits}};
  }
  return {value() & bits::mask(default_type.bits / 8), {default_type.bits, Unsigned}};
}

pepp::tc::expr::ValueOf pepp::tc::constants_of(const core::symbol::LeafTable &symtab, expr::Type default_type) {
  return [table = &symtab, default_type](const expr::Identifier &id) -> expr::EvaluatedSymbol {
    const auto entry = table->get(id.name);
    if (!entry) return {};
    else if ((*entry)->is_constant()) return {(*entry)->state, symbol_value(**entry, default_type)};
    return {(*entry)->state, std::nullopt};
  };
}

pepp::tc::expr::ValueOf pepp::tc::values_of(const core::symbol::LeafTable &symtab, expr::Type default_type) {
  return [table = &symtab, default_type](const expr::Identifier &id) -> expr::EvaluatedSymbol {
    if (const auto entry = table->get(id.name)) return {(*entry)->state, symbol_value(**entry, default_type)};
    return {};
  };
}

pepp::tc::expr::TypeOf pepp::tc::types_of(const core::symbol::LeafTable &symtab, expr::Type default_type) {
  return [table = &symtab, default_type](const expr::Identifier &id) -> expr::Type {
    if (const auto entry = table->get(id.name)) return symbol_value(**entry, default_type).type;
    return {default_type.bits, Unsigned};
  };
}
