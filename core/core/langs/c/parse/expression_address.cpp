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
#include "core/langs/c/parse/ordinary_identifier.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

namespace {

// Returns true if the expression is the result of '*', possibly in parentheses or a generic selection.
bool is_indirection(const Expression &expression) {
  return std::holds_alternative<IndirectionExpression>(ignore_parens(expression).node);
}

// Returns true if the expression designates an object or compound literal declared 'register', or a member of either,
// looking through parentheses, generic selections and '.' (C23 6.5.3.2p1, 6.5.2.5p5, 6.7.1p10).
bool is_register_object(const Expression &expression, const ScopedSymbolTable &symbols) {
  const auto &inner = ignore_parens(expression);
  if (const auto *access = std::get_if<MemberAccessExpression>(&inner.node))
    return is_register_object(*access->operand, symbols);
  else if (const auto *reference = std::get_if<IdentifierReference>(&inner.node)) {
    const auto *object = std::get_if<ObjectName>(symbols.lookup(reference->name));
    return object && object->entity == reference->entity && object->storage == StorageClass::Register;
  } else if (const auto *literal = std::get_if<CompoundLiteral>(&inner.node))
    return literal->storage == StorageClass::Register;
  else return false;
}

// Returns an rvalue pointer to the unconverted operand (C23 6.3.2.1p2 to p4), or InvalidOperand at the '&' unless the
// operand is a function designator, the result of '*', or an lvalue other than a bit-field (C23 6.5.3.2p1). If the
// operand is a 'register' object or a member of one, returns AddressOfRegister at the '&'.
std::expected<Expression, ParseError> address_of(const Token &op, const Expression &operand, CompileContext &ctx,
                                                 const ScopedSymbolTable &symbols) {
  if ((operand.category == ValueCategory::RValue && !is_indirection(operand)) || source_bit_field(operand))
    return std::unexpected(error_at(ParseErrorCode::InvalidOperand, op));
  else if (is_register_object(operand, symbols))
    return std::unexpected(ParseError{ParseErrorCode::AddressOfRegister, op});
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

} // namespace

std::expected<Expression, ParseError> apply_indirection(const Token &op, const Expression &operand,
                                                        CompileContext &ctx) {
  const auto value = convert_to_rvalue(operand, ctx);
  const auto *pointee = pointee_of(value.type.type);
  if (!pointee) return std::unexpected(error_at(ParseErrorCode::InvalidOperand, op));
  const IndirectionExpression node{ctx.long_arena().make<Expression>(value)};
  return Expression{*pointee, category_of_pointee(pointee->type), op, node};
}

std::expected<Expression, ParseError> read_address_expression(ParserTokens &tokens, CompileContext &ctx,
                                                              ScopedSymbolTable &symbols) {
  const Token &op = tokens.advance();
  const auto operand = read_cast_expression(tokens, ctx, symbols);
  if (!operand) return operand;
  else if (op.is_punct(Punct::Amp)) return address_of(op, *operand, ctx, symbols);
  else return apply_indirection(op, *operand, ctx);
}

} // namespace pepp::tc::c
