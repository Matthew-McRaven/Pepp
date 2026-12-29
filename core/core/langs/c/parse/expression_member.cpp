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
#include "core/langs/c/lex/operator.hpp"
#include "core/langs/c/parse/attribute_warning.hpp"
#include "core/langs/c/parse/expression.hpp"

namespace pepp::tc::c {

namespace {

// Returns the operand of '.', or '*E1' for 'E1->m' (C23 6.5.2.3p4), which must have a complete structure or union type
// (C23 6.5.2.3p1, p2).
Expression accessed_record(const Token &op, const Expression &operand, CompileContext &ctx) {
  const auto record = op.is_punct(Punct::Arrow) ? apply_indirection(op, operand, ctx) : std::optional(operand);
  if (!record || !is_record(record->type.type) || !is_complete_object(record->type.type))
    throw ParseError{ParseErrorCode::InvalidMemberAccess, op};
  else return *record;
}

// Returns the access to the named member, through each anonymous member that contains it. Callers must pass the member
// returned by find_member for the name. The result has the qualifiers of the structure or union, and is an lvalue if
// that is one (C23 6.5.2.3p3).
Expression access_member(const Token &op, const Expression &record, const Member &member, IdentID name,
                         CompileContext &ctx) {
  // A member is never a function, and a record is never restrict-qualified, so qualify always succeeds.
  const auto type = *ctx.types().qualify(member.type, record.type.qualifiers);
  const MemberAccessExpression node{ctx.long_arena().make<Expression>(record), &member};
  const Expression access{type, record.category, op, node};
  if (member.name == name) return access;
  else return access_member(op, access, *find_member(*std::get<const RecordType *>(type.type), name), name, ctx);
}

} // namespace

Expression apply_member_access(ParserState &parser, const Token &op, const Expression &operand, const Token &name) {
  const auto record = accessed_record(op, operand, parser.ctx);
  const auto *member = find_member(*std::get<const RecordType *>(record.type.type), name.ident_id());
  if (!member) throw error_at(ParseErrorCode::UnknownMember, name);
  const auto access = access_member(op, record, *member, name.ident_id(), parser.ctx);
  report_deprecated_use(parser, name, std::get<MemberAccessExpression>(access.node).member->deprecated);
  return access;
}

Expression parse_member_access(ParserState &parser, const Expression &operand) {
  const Token &op = parser.tokens.advance();
  const auto name = expect_name(parser.tokens, parser.ctx);
  return apply_member_access(parser, op, operand, name);
}

} // namespace pepp::tc::c
