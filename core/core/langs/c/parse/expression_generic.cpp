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
#include <algorithm>
#include <optional>
#include <vector>
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/composite.hpp"

namespace pepp::tc::c {

namespace {

// The associations read so far.
struct Selection {
  // The type of the controlling expression after lvalue, array and function conversion (C23 6.5.1.1p2).
  QualifiedType controlling;
  // The type of each association except 'default'.
  std::vector<QualifiedType> types;
  // The expression of the association with a type compatible with the controlling type, and of the 'default'
  // association.
  std::optional<Expression> matching;
  std::optional<Expression> fallback;
};

// Rejects an incomplete, function, variably modified or repeated association type (C23 6.5.1.1p2).
void check_association_type(const Token &first, QualifiedType type, const Selection &selection, CompileContext &ctx) {
  const auto repeats_type = [&](QualifiedType earlier) {
    return are_compatible(earlier, type, ctx.types(), ctx.builtin_types());
  };
  if (is_function(type.type)) throw ParseError{ParseErrorCode::NonObjectAssociationType, first};
  else if (!is_complete_object(type.type)) throw ParseError{ParseErrorCode::IncompleteAssociationType, first};
  else if (is_variably_modified(type.type)) throw ParseError{ParseErrorCode::VariablyModifiedAssociationType, first};
  else if (std::ranges::any_of(selection.types, repeats_type))
    throw ParseError{ParseErrorCode::CompatibleAssociationTypes, first};
}

// Read the type name that starts an association and check it, or consume 'default' and return nullopt.
std::optional<QualifiedType> parse_association_type(ParserState &parser, const Selection &selection) {
  const Token &first = parser.tokens.peek();
  if (keyword_at(first, parser.ctx) == Keyword::Default) {
    // A generic selection has at most one 'default' association (C23 6.5.1.1p2).
    if (selection.fallback) throw ParseError{ParseErrorCode::DuplicateDefaultAssociation, first};
    parser.tokens.advance();
    return std::nullopt;
  }
  const auto type = parse_type_name(parser).type;
  check_association_type(first, type, selection, parser.ctx);
  return type;
}

// Read one association, and keep its expression if it is the default or the only match for the controlling type. Every
// other expression is dropped, since it is never evaluated (C23 6.5.1.1p3).
void parse_generic_association(ParserState &parser, Selection &selection) {
  const SourceSite first = parser.tokens.peek();
  const auto type = parse_association_type(parser, selection);
  expect_punct(parser.tokens, Punct::Colon);
  const auto result = parse_assignment_expression(parser);
  if (!type) selection.fallback = result;
  else {
    selection.types.push_back(*type);
    if (!are_compatible(selection.controlling, *type, parser.ctx.types(), parser.ctx.builtin_types())) return;
    // The controlling type is compatible with at most one association type (C23 6.5.1.1p2).
    else if (selection.matching) throw ParseError{ParseErrorCode::MultipleMatchingAssociations, first};
    selection.matching = result;
  }
}

} // namespace

Expression parse_generic_selection(ParserState &parser) {
  const Token &keyword = parser.tokens.advance();
  expect_punct(parser.tokens, Punct::LParen);
  const BracketScope bracket(parser);
  const auto controlling = parse_assignment_expression(parser);
  expect_punct(parser.tokens, Punct::Comma);
  Selection selection{.controlling = convert_to_rvalue(controlling, parser.ctx).type};
  do {
    parse_generic_association(parser, selection);
  } while (match(parser.tokens, Punct::Comma));
  expect_punct(parser.tokens, Punct::RParen);
  // Use the 'default' association only if no association type is compatible with the controlling type (C23 6.5.1.1p3).
  const auto &chosen = selection.matching ? selection.matching : selection.fallback;
  // Without a 'default', the controlling type must be compatible with one association type (C23 6.5.1.1p2).
  if (!chosen) throw ParseError{ParseErrorCode::NoMatchingAssociation, controlling.site};
  // The selection takes the type, value and category of the chosen expression (C23 6.5.1.1p4).
  const GenericSelectionExpression node{parser.ctx.long_arena().make<Expression>(*chosen)};
  return Expression{chosen->type, chosen->category, keyword, node};
}

} // namespace pepp::tc::c
