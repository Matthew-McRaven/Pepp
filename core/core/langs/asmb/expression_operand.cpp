/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "core/langs/asmb/expression_operand.hpp"
#include <array>
#include <stdexcept>
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/langs/expr/traversal.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/text/escaping.hpp"
#include "core/text/numbers.hpp"

namespace {
namespace expr = pepp::tc::expr;
} // namespace

std::expected<pepp::tc::asmb::Operand, pepp::tc::expr::Error> pepp::tc::asmb::lower(bts::ObjectArena &arena,
                                                                                    const expr::Parsed &operand,
                                                                                    core::symbol::SymbolTable &symtab,
                                                                                    expr::Type default_type, u8 size) {
  using namespace bits;
  using K = expr::Kind;
  static constexpr std::array lone_integer{K::Integer};
  static constexpr std::array lone_character{K::Character};
  static constexpr std::array lone_identifier{K::Identifier};
  static constexpr std::array signed_integer{K::Integer, K::Plus | K::Minus};
  const auto &tree = operand.tree;
  const auto &kinds = tree.kinds();
  const auto *integer = std::get_if<expr::Integer>(&tree[0]);
  const bool decimal = integer && integer->radix == bits::Radix::Decimal;

  if (expr::matches(kinds, lone_integer) && decimal)
    return Immediate{.value = integer->value, .size = size, .format = LiteralFormat::UnsignedDecimal};
  else if (expr::matches(kinds, lone_integer))
    return Immediate{.value = integer->value, .size = size, .format = LiteralFormat::Hexadecimal};
  else if (expr::matches(kinds, lone_character))
    return Immediate{.value = std::get<expr::Character>(tree[0]).value, .size = 1, .format = LiteralFormat::Character};
  else if (expr::matches(kinds, lone_identifier))
    return SymbolReference{.target = {symtab.reference(std::get<expr::Identifier>(tree[0]).name), 0}, .size = size};
  // Only a decimal may be signed. -0x10 is an expression.
  else if (expr::matches(kinds, signed_integer) && decimal && kinds[1] == K::Minus)
    return Immediate{.value = static_cast<u64>(-static_cast<i64>(integer->value)),
                     .size = size,
                     .format = LiteralFormat::SignedDecimal};
  else if (expr::matches(kinds, signed_integer) && decimal)
    return Immediate{.value = integer->value, .size = size, .format = LiteralFormat::UnsignedDecimal};

  // Walk from the root rather than over every node to allow control of symbol visibility.
  expr::walk(tree, [&](expr::NodeId, const expr::Node &node) {
    if (const auto *id = std::get_if<expr::Identifier>(&node)) (void)symtab.reference(id->name);
    return true;
  });
  if (expr::is_constant_expression(tree))
    if (const auto evaluated = expr::evaluate_expression(tree, default_type, values_of(symtab, default_type));
        !evaluated) {
      const auto &error = evaluated.error();
      const auto root = operand.locations[tree.root()];
      return std::unexpected(expr::Error{error.node ? operand.locations[*error.node] : root, error});
    }
  return Expression{.tree = arena.make<expr::Tree>(tree), .default_type = default_type, .size = size};
}

pepp::tc::asmb::String pepp::tc::asmb::string_operand(bts::ObjectArena &arena, std::string_view text,
                                                      bits::NumericEscapes numeric) {
  std::string bytes;
  while (!text.empty()) {
    const auto length = text[0] == '\\' ? bits::escape_length(text, numeric) : 1;
    const auto byte = bits::escaped_to_byte(text.substr(0, length), numeric);
    if (!byte) throw std::logic_error("Invalid escape sequence in string");
    bytes.push_back(static_cast<char>(*byte));
    text.remove_prefix(length);
  }
  return String{arena.copy_text(bytes)};
}

std::expected<std::optional<pepp::tc::expr::Value>, pepp::tc::expr::Error>
pepp::tc::asmb::equate_value(const Operand &arg, const core::symbol::SymbolTable &symtab,
                             support::LocationInterval location) {
  using namespace bits;
  if (const auto *symbolic = std::get_if<SymbolReference>(&arg)) {
    if (!symbolic->target.symbol->is_constant()) return std::nullopt;
  } else if (const auto *expression = std::get_if<Expression>(&arg)) {
    const auto &tree = *expression->tree;
    const auto result =
        expr::evaluate_expression(tree, expression->default_type, constants_of(symtab, expression->default_type));
    if (result) return *result;
    // Failing at a symbol means the symbol is not a constant
    else if (result.error().node && any(tree.kinds()[*result.error().node] & expr::Kind::Symbolic))
      return std::nullopt;
    return std::unexpected(expr::Error{location, result.error()});
  }
  if (const auto value = evaluate(arg, symtab)) return *value;
  // evaluate() fails for a string, so read its bytes as an integer.
  return expr::Value{value_as<u64>(arg, symtab), {64, expr::Signedness::Bits}};
}

pepp::core::symbol::Constant pepp::tc::asmb::to_constant(const expr::Value &value, u8 bytes) {
  const bool is_signed =
      value.type.sign == expr::Signedness::Signed && bits::signed_bytecount(value.as_signed()) <= bytes;
  return {value.bits, bytes, is_signed};
}

std::expected<pepp::tc::asmb::ExpressionResult, pepp::tc::expr::Error>
pepp::tc::asmb::parse_expression(Tokens &tokens, Lexer &lexer, const expr::Options &options,
                                 const expr::NameLocationCounter &location_counter, const expr::ValueOf &constant_of) {
  if (const auto lookahead = tokens.lookahead(); !lookahead.empty()) {
    // The caller has a bug. Report it as an error in the source.
    return std::unexpected(expr::Error{lookahead.front()->location.span, expr::NullaryError::Syntax_BufferedToken});
  }

  // Record where the expression starts, for the placeholder's location and text.
  const auto start = lexer.first_character();
  auto result = expr::parse(lexer.cursor(), options, location_counter, constant_of);
  if (const auto *error = std::get_if<expr::Error>(&result)) return std::unexpected(*error);
  auto *parsed = std::get_if<expr::Parsed>(&result);
  if (!parsed) return nullptr;

  tokens.push(lexer.resume_after(parsed->after, start));
  tokens.advance();
  return std::make_shared<const expr::Parsed>(std::move(*parsed));
}
