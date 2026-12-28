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

#include "core/langs/c/ast/constant_initializer.hpp"
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/builtin.hpp"

namespace pepp::tc::c {

namespace {

// Returns an lvalue of the type at address zero.
Expression object_at_zero(const Token &keyword, QualifiedType type, CompileContext &ctx) {
  const Expression null{{ctx.types().pointer_to(type), {}}, ValueCategory::RValue, keyword, NullptrConstant{}};
  return *apply_indirection(keyword, null, ctx);
}

// <member-designator> ::= <identifier> ('.' <identifier> | '[' <expression> ']')* (C23 6.5.2.1, 6.5.2.3)
// Returns the designated subobject of the operand.
Expression parse_offsetof_member_designator(ParserState &parser, const Token &keyword, const Expression &operand) {
  const auto name = expect_name(parser.tokens, parser.ctx);
  auto member = apply_member_access(keyword, operand, name, parser.ctx);
  while (next_is(parser.tokens, Punct::Dot) || next_is(parser.tokens, Punct::LBrack)) {
    if (next_is(parser.tokens, Punct::Dot)) member = parse_member_access(parser.tokens, parser.ctx, member);
    else member = parse_subscript(parser, member);
  }
  return member;
}

// Returns the offset of a subobject of the object at address zero. Rejects one without a constant address (C23 7.21p4).
u64 offset_of(ParserState &parser, const Token &keyword, const Expression &member) {
  if (source_bit_field(member)) throw error_at(ParseErrorCode::SizeofTypeofBitField, keyword);
  const auto address = address_of(keyword, member, parser.ctx, parser.symbols);
  const auto constant = evaluate_address_constant(address, parser.ctx.layout());
  if (!constant) throw ParseError{ParseErrorCode::NotConstant, constant.error().site};
  else return constant->offset;
}

} // namespace

Expression parse_builtin_offsetof(ParserState &parser) {
  const Token &keyword = parser.tokens.advance();
  return parse_parenthesized(parser.tokens, [&] {
    const auto object = object_at_zero(keyword, parse_type_name(parser), parser.ctx);
    expect_punct(parser.tokens, Punct::Comma);
    const auto member = parse_offsetof_member_designator(parser, keyword, object);
    const IntegerConstant node{offset_of(parser, keyword, member)};
    return Expression{{parser.ctx.builtin_types().size_type(), {}}, ValueCategory::RValue, keyword, node};
  });
}

} // namespace pepp::tc::c
