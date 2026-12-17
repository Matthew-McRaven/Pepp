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
#include "core/compile/ir_value/expression.hpp"
#include "core/compile/ir_value/numeric.hpp"
#include "core/compile/ir_value/symbolic.hpp"
#include "core/compile/ir_value/text.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/langs/expr/traversal.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
namespace expr = pepp::tc::expr;
} // namespace

std::expected<std::shared_ptr<pepp::ast::IRValue>, pepp::tc::expr::Error>
pepp::tc::parser::lower(const expr::Parsed &operand, std::shared_ptr<core::symbol::LeafTable> symtab,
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
    return std::make_shared<ast::UnsignedDecimal>(integer->value, size);
  else if (expr::matches(kinds, lone_integer)) return std::make_shared<ast::Hexadecimal>(integer->value, size);
  else if (expr::matches(kinds, lone_character))
    return std::make_shared<ast::Character>(static_cast<char>(std::get<expr::Character>(tree[0]).value));
  else if (expr::matches(kinds, lone_identifier))
    return std::make_shared<ast::Symbolic>(size, symtab->reference(std::get<expr::Identifier>(tree[0]).name));
  // Only a decimal may be signed. -0x10 is an expression.
  else if (expr::matches(kinds, signed_integer) && decimal && kinds[1] == K::Minus)
    return std::make_shared<ast::SignedDecimal>(-static_cast<i64>(integer->value), size);
  else if (expr::matches(kinds, signed_integer) && decimal)
    return std::make_shared<ast::UnsignedDecimal>(integer->value, size);

  // Walk from the root rather than over every node to allow control of symbol visibility.
  expr::walk(tree, [&](expr::NodeId, const expr::Node &node) {
    if (const auto *id = std::get_if<expr::Identifier>(&node)) (void)symtab->reference(id->name);
    return true;
  });
  auto value = std::make_shared<ast::Expression>(tree, symtab, default_type, size);
  if (!value->contains_symbols())
    if (const auto evaluated = value->evaluate(); !evaluated) {
      const auto &error = evaluated.error();
      const auto root = operand.locations[tree.root()];
      return std::unexpected(expr::Error{error.node ? operand.locations[*error.node] : root, error});
    }
  return value;
}

std::expected<pepp::tc::Operand, pepp::tc::expr::Error> pepp::tc::parser::lower(bts::ObjectArena &arena,
                                                                                const expr::Parsed &operand,
                                                                                core::symbol::LeafTable &symtab,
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
    return Immediate{.value = integer->value, .size = size, .radix = Radix::UnsignedDecimal};
  else if (expr::matches(kinds, lone_integer))
    return Immediate{.value = integer->value, .size = size, .radix = Radix::Hexadecimal};
  else if (expr::matches(kinds, lone_character))
    return Immediate{.value = std::get<expr::Character>(tree[0]).value, .size = 1, .radix = Radix::Character};
  else if (expr::matches(kinds, lone_identifier))
    return SymbolReference{.target = {symtab.reference(std::get<expr::Identifier>(tree[0]).name).get(), 0},
                           .size = size};
  // Only a decimal may be signed. -0x10 is an expression.
  else if (expr::matches(kinds, signed_integer) && decimal && kinds[1] == K::Minus)
    return Immediate{
        .value = static_cast<u64>(-static_cast<i64>(integer->value)), .size = size, .radix = Radix::SignedDecimal};
  else if (expr::matches(kinds, signed_integer) && decimal)
    return Immediate{.value = integer->value, .size = size, .radix = Radix::UnsignedDecimal};

  // Walk from the root rather than over every node to allow control of symbol visibility.
  expr::walk(tree, [&](expr::NodeId, const expr::Node &node) {
    if (const auto *id = std::get_if<expr::Identifier>(&node)) (void)symtab.reference(id->name);
    return true;
  });
  if (expr::is_constant_expression(tree))
    if (const auto evaluated = expr::evaluate_expression(tree, default_type, ast::values_of(symtab, default_type));
        !evaluated) {
      const auto &error = evaluated.error();
      const auto root = operand.locations[tree.root()];
      return std::unexpected(expr::Error{error.node ? operand.locations[*error.node] : root, error});
    }
  return Expression{.tree = arena.make<expr::Tree>(tree), .default_type = default_type, .size = size};
}

pepp::tc::String pepp::tc::parser::string_operand(bts::ObjectArena &arena, std::string_view text) {
  std::string bytes;
  for (auto it = text.begin(); it != text.end();) {
    u8 byte = 0;
    if (!bits::charactersToByte(it, text.end(), byte)) throw std::logic_error("Invalid escape sequence in string");
    bytes.push_back(static_cast<char>(byte));
  }
  return String{arena.copy_text(bytes)};
}

std::expected<std::optional<u64>, pepp::tc::expr::Error>
pepp::tc::parser::equate_value(const Operand &arg, const core::symbol::LeafTable &symtab,
                               support::LocationInterval location) {
  using namespace bits;
  if (const auto *symbolic = std::get_if<SymbolReference>(&arg)) {
    const auto &entry = *symbolic->target.symbol;
    if (!entry.is_constant()) return std::nullopt;
    return entry.value->value()();
  } else if (const auto *expression = std::get_if<Expression>(&arg)) {
    const auto &tree = *expression->tree;
    const auto result =
        expr::evaluate_expression(tree, expression->default_type, ast::constants_of(symtab, expression->default_type));
    if (result) return result->bits;
    // Failing at a symbol means the symbol is not a constant
    else if (result.error().node && any(tree.kinds()[*result.error().node] & expr::Kind::Symbolic))
      return std::nullopt;
    return std::unexpected(expr::Error{location, result.error()});
  }
  return value_as<u64>(arg, symtab);
}

std::expected<pepp::tc::parser::ExpressionResult, pepp::tc::expr::Error>
pepp::tc::parser::parse_expression(lex::AsmbCursor &cursor, lex::AsmbLexer &lexer, ExpressionCache &cache,
                                   const expr::Options &options,
                                   const expr::NameLocationCounter &location_counter,
                                   const expr::ValueOf &constant_of) {
  if (const auto lookahead = cursor.lookahead(); !lookahead.empty()) {
    // Re-use the previously-parsed result.
    if (lookahead.front()->is_category(lex::AsmbCategory::ExpressionPlaceholder))
      return cache[cursor.advance().value];
    // Host lexer already consumed so text. Expression parser can't "unwind" the parent. This is a bug in the caller,
    // but is reported as an error in the source rather than ending the program.
    return std::unexpected(expr::Error{lookahead.front()->location.span, expr::NullaryError::Syntax_BufferedToken});
  }

  // Record the current location so that the host lexer knows the correct line number
  const auto start = lexer.first_character();
  auto result = expr::parse(lexer.cursor(), options, location_counter, constant_of);
  if (const auto *error = std::get_if<expr::Error>(&result)) return std::unexpected(*error);
  auto *parsed = std::get_if<expr::Parsed>(&result);
  if (!parsed) return nullptr;

  const auto after = parsed->after;
  auto tree = std::make_shared<const expr::Parsed>(std::move(*parsed));
  // Force host lexer to skip over the text consumed by the child.
  auto *placeholder = lexer.resume_after(after, start);
  placeholder->value = cache.size();
  cache.push_back(tree);
  cursor.push(placeholder);
  cursor.advance();
  return tree;
}
