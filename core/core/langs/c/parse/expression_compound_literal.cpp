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
#include "core/langs/c/parse/expression_compound_literal.hpp"
#include "core/langs/c/parse/expression_postfix.hpp"
#include "core/langs/c/parse/initializer.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

namespace {

// '(' <type-name> ')' <braced-initializer> (C23 6.5.2.5p1)
// Returns the postfix expression starting with the compound literal, reading the braced initializer at the next '{'.
std::expected<Expression, ParseError> read_compound_literal(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols, const SourceSite &open,
                                                            const TypeName &name) {
  QualifiedType type = name.type;
  // The type is complete or an array of unknown size (C23 6.5.2.5p2).
  if (!is_complete_object(type.type) && !is_incomplete_array(type.type))
    return std::unexpected(ParseError{ParseErrorCode::InvalidCompoundLiteralType, open});
  // The alignment specifier must not be less strict than the type's (C23 6.7.5p5).
  else if (const auto error = underaligned_error(name.specifiers, type.type, ctx.layout()))
    return std::unexpected(*error);
  const Token &start = tokens.peek();
  const auto duration = symbols.at_file_scope() ? StorageDuration::Static : StorageDuration::Automatic;
  const auto initializer = read_braced_initializer(tokens, ctx, symbols, type, duration);
  if (!initializer) return std::unexpected(initializer.error());
  else if (is_incomplete_array(type.type)) {
    const auto completed = complete_array_type(*initializer, type, start, ctx);
    if (!completed) return std::unexpected(completed.error());
    type = *completed;
  }
  const CompoundLiteral node{ctx.long_arena().make<Initializer>(*initializer), ctx.next_entity_id(), duration,
                             name.specifiers.alignment};
  return read_postfix_suffixes(tokens, ctx, symbols, Expression{type, ValueCategory::LValue, open, node});
}

} // namespace

std::expected<std::variant<QualifiedType, Expression>, ParseError>
read_type_name_or_compound_literal(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols) {
  const SourceSite open = tokens.peek();
  const auto name = read_parenthesized_type_name_with_specifiers(tokens, ctx, symbols);
  if (!name) return std::unexpected(name.error());
  else if (next_is(tokens, Punct::LCurly)) {
    const auto literal = read_compound_literal(tokens, ctx, symbols, open, *name);
    if (!literal) return std::unexpected(literal.error());
    else return *literal;
  } else if (const auto error = alignas_in_type_name_error(*name)) return std::unexpected(*error);
  else return name->type;
}

} // namespace pepp::tc::c
