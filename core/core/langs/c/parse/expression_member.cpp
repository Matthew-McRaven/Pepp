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
#include "core/langs/c/parse/expression_member.hpp"
#include "core/langs/c/lex/operator.hpp"
#include "core/langs/c/parse/expression_address.hpp"

namespace pepp::tc::c {

namespace {

// Returns the operand of '.', or '*E1' for 'E1->m' (C23 6.5.2.3p4), which must have a complete structure or union type
// (C23 6.5.2.3p1, p2).
std::expected<Expression, ParseError> accessed_record(const Token &op, const Expression &operand, CompileContext &ctx) {
  const auto record = op.is_punct(Punct::Arrow) ? apply_indirection(op, operand, ctx) : operand;
  if (!record || !is_record(record->type.type) || !is_complete_object(record->type.type))
    return std::unexpected(ParseError{.code = ParseErrorCode::InvalidMemberAccess, .site = op});
  else return record;
}

// Returns the member with the name, or the anonymous member containing the name, or null.
const Member *find_member(const RecordType &record, IdentID name) {
  for (const Member &member : record.members())
    if (member.name == name ||
        (member.is_anonymous() && find_member(*std::get<const RecordType *>(member.type.type), name)))
      return &member;
  return nullptr;
}

// Returns the access to the named member, through each anonymous member that contains it. Callers must pass the member
// returned by find_member for the name. The result has the value category and qualifiers of the structure or union (C23
// 6.5.2.3p3).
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

std::expected<Expression, ParseError> read_member_access(ParserTokens &tokens, CompileContext &ctx,
                                                         const Expression &operand) {
  const Token &op = tokens.advance();
  const auto record = accessed_record(op, operand, ctx);
  if (!record) return record;
  const auto name = read_name(tokens, ctx);
  if (!name) return std::unexpected(name.error());
  const auto *member = find_member(*std::get<const RecordType *>(record->type.type), name->ident_id());
  if (!member) return std::unexpected(error_at(ParseErrorCode::UnknownMember, *name));
  else return access_member(op, *record, *member, name->ident_id(), ctx);
}

} // namespace pepp::tc::c
