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
#include "core/langs/c/parse/expression_address.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_cast.hpp"

namespace pepp::tc::c {

namespace {

std::unexpected<ParseError> invalid_operand(const Token &op) {
  return std::unexpected(ParseError{.code = ParseErrorCode::InvalidOperand, .site = op, .quoted_text = op.text});
}

// Returns true if the expression is the result of '*', possibly in parentheses.
bool is_indirection(const Expression &expression) {
  if (const auto *group = std::get_if<ParenthesizedExpression>(&expression.node)) return is_indirection(*group->inner);
  else return std::holds_alternative<IndirectionExpression>(expression.node);
}

// Returns an rvalue pointer to the unconverted operand (C23 6.3.2.1p2 to p4), or InvalidOperand at the '&' unless the
// operand is an lvalue, a function designator, or the result of '*' (C23 6.5.3.2p1).
std::expected<Expression, ParseError> address_of(const Token &op, const Expression &operand, CompileContext &ctx) {
  if (operand.category == ValueCategory::RValue && !is_indirection(operand)) return invalid_operand(op);
  const AddressOfExpression node{ctx.long_arena().make<Expression>(operand)};
  return Expression{{ctx.types().pointer_to(operand.type), {}}, ValueCategory::RValue, op, node};
}

// Returns the category of the result of dereferencing a pointer to the type, which is a function designator for a
// function type and an rvalue for void.
ValueCategory category_of_pointee(TypeRef pointee) {
  if (is_function(pointee)) return ValueCategory::FunctionDesignator;
  else if (is_void(pointee)) return ValueCategory::RValue;
  else return ValueCategory::LValue;
}

// Returns the object or function pointed to by the operand (C23 6.5.3.2p4), or InvalidOperand at the '*' unless the
// operand has pointer type after decay (p2).
std::expected<Expression, ParseError> indirection(const Token &op, const Expression &operand, CompileContext &ctx) {
  const auto value = convert_to_rvalue(operand, ctx);
  const auto *pointer = std::get_if<const PointerType *>(&value.type.type);
  if (!pointer) return invalid_operand(op);
  const IndirectionExpression node{ctx.long_arena().make<Expression>(value)};
  return Expression{(*pointer)->pointee, category_of_pointee((*pointer)->pointee.type), op, node};
}

} // namespace

std::expected<Expression, ParseError> read_address_expression(ParserTokens &tokens, CompileContext &ctx,
                                                              ScopedSymbolTable &symbols) {
  const Token &op = tokens.advance();
  const auto operand = read_cast_expression(tokens, ctx, symbols);
  if (!operand) return operand;
  else if (op.is_punct(Punct::Amp)) return address_of(op, *operand, ctx);
  else return indirection(op, *operand, ctx);
}

} // namespace pepp::tc::c
