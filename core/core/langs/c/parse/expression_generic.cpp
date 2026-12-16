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
#include "core/langs/c/parse/expression_generic.hpp"
#include <algorithm>
#include <optional>
#include <vector>
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_assignment.hpp"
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

// Returns IncompleteAssociationType, NonObjectAssociationType or CompatibleAssociationTypes at the first token of the
// type name, or nothing if the type is a complete object type that no earlier association has (C23 6.5.1.1p2).
std::expected<void, ParseError> check_association_type(const Token &first, QualifiedType type,
                                                       const Selection &selection, CompileContext &ctx) {
  const auto repeats_type = [&](QualifiedType earlier) {
    return are_compatible(earlier, type, ctx.types(), ctx.builtin_types());
  };
  if (is_function(type.type)) return std::unexpected(ParseError{ParseErrorCode::NonObjectAssociationType, first});
  else if (!is_complete_object(type.type))
    return std::unexpected(ParseError{ParseErrorCode::IncompleteAssociationType, first});
  else if (std::ranges::any_of(selection.types, repeats_type))
    return std::unexpected(ParseError{ParseErrorCode::CompatibleAssociationTypes, first});
  else return {};
}

// Read the type name that starts an association and check it, or consume 'default' and return nullopt.
std::expected<std::optional<QualifiedType>, ParseError>
read_association_type(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                      const Selection &selection) {
  const Token &first = tokens.peek();
  if (keyword_at(first, ctx) == Keyword::Default) {
    // A generic selection has at most one 'default' association (C23 6.5.1.1p2).
    if (selection.fallback) return std::unexpected(ParseError{ParseErrorCode::DuplicateDefaultAssociation, first});
    tokens.advance();
    return std::nullopt;
  }
  const auto type = read_type_name(tokens, ctx, symbols);
  if (!type) return std::unexpected(type.error());
  else if (const auto checked = check_association_type(first, *type, selection, ctx); !checked)
    return std::unexpected(checked.error());
  else return std::optional(*type);
}

// Read one association, and keep its expression if it is the default or matches the controlling type. Every other
// expression is dropped, since it is never evaluated (C23 6.5.1.1p3).
std::expected<void, ParseError> read_association(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                 Selection &selection) {
  const auto type = read_association_type(tokens, ctx, symbols, selection);
  if (!type) return std::unexpected(type.error());
  else if (const auto colon = read_punct(tokens, Punct::Colon, ParseErrorCode::ExpectedColon); !colon) return colon;
  const auto result = read_assignment_expression(tokens, ctx, symbols);
  if (!result) return std::unexpected(result.error());
  else if (!*type) selection.fallback = *result;
  else {
    selection.types.push_back(**type);
    if (are_compatible(selection.controlling, **type, ctx.types(), ctx.builtin_types())) selection.matching = *result;
  }
  return {};
}

} // namespace

std::expected<Expression, ParseError> read_generic_selection(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols) {
  const Token &keyword = tokens.advance();
  if (const auto open = read_punct(tokens, Punct::LParen, ParseErrorCode::ExpectedLeftParen); !open)
    return std::unexpected(open.error());
  const auto controlling = read_assignment_expression(tokens, ctx, symbols);
  if (!controlling) return controlling;
  else if (const auto comma = read_punct(tokens, Punct::Comma, ParseErrorCode::ExpectedComma); !comma)
    return std::unexpected(comma.error());
  Selection selection{.controlling = convert_to_rvalue(*controlling, ctx).type};
  do {
    if (const auto read = read_association(tokens, ctx, symbols, selection); !read)
      return std::unexpected(read.error());
  } while (match(tokens, Punct::Comma));
  if (const auto close = read_punct(tokens, Punct::RParen, ParseErrorCode::ExpectedRightParen); !close)
    return std::unexpected(close.error());
  // Use the 'default' association only if no association type is compatible with the controlling type (C23 6.5.1.1p3).
  const auto &chosen = selection.matching ? selection.matching : selection.fallback;
  // Without a 'default', the controlling type must be compatible with one association type (C23 6.5.1.1p2).
  if (!chosen) return std::unexpected(ParseError{ParseErrorCode::NoMatchingAssociation, controlling->site});
  // The selection takes the type, value and category of the chosen expression (C23 6.5.1.1p4).
  const GenericSelectionExpression node{ctx.long_arena().make<Expression>(*chosen)};
  return Expression{chosen->type, chosen->category, keyword, node};
}

} // namespace pepp::tc::c
