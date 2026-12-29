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
 *
 * Portions of this file are derived from slimcc under the MIT License.
 *
 * Copyright (c) 2019 Rui Ueyama
 * Copyright (c) 2023-2026 Hsiang-Ying Fu
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/langs/c/parse/declarator.hpp"
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/gnu_attribute.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"

namespace pepp::tc::c {

namespace {

// Returns the keyword if the token is an undiagnosed type qualifier, otherwise nullopt.
std::optional<Keyword> qualifier_at(const Token &token, const CompileContext &ctx) {
  const auto keyword = specifier_keyword_at(token, ctx);
  if (!keyword || !is_type_qualifier(*keyword)) return std::nullopt;
  else return keyword;
}

// The pointers at the start of a declarator.
struct Pointers {
  // In source order.
  std::vector<PointerDeclarator> pointers;
  // GCC applies the GNU attributes among the qualifiers to the declared entity.
  EntityAttributes attributes;
};

// Consume and merge any GNU attributes, and return the qualifier at the token after them, if any.
std::optional<Keyword> next_pointer_qualifier(Cursor &tokens, CompileContext &ctx, EntityAttributes &attributes) {
  attributes.merge(parse_gnu_attributes(tokens, ctx).entity);
  return qualifier_at(tokens.peek(), ctx);
}

// Consume and return the leading pointers. Reject an _Atomic qualifier.
Pointers parse_pointer(Cursor &tokens, CompileContext &ctx) {
  Pointers result;
  while (const Token *star = match(tokens, Punct::Star)) {
    PointerDeclarator pointer{.site = *star};
    // The attributes after a '*' appertain to the pointer type (C23 6.7.6.1p1).
    report_misplaced_attributes(parse_attribute_specifier_sequence(tokens, ctx), AttributeSubject::OtherType, ctx);
    while (const auto keyword = next_pointer_qualifier(tokens, ctx, result.attributes)) {
      if (!add_qualifier(pointer.qualifiers, *keyword))
        throw ParseError{ParseErrorCode::UnsupportedSpecifier, tokens.peek()};
      tokens.advance();
    }
    result.pointers.push_back(pointer);
  }
  return result;
}

// Returns true for a parameter list and false for a parenthesized declarator. Call just after the '('.
bool starts_parameter_list(Cursor &tokens, const CompileContext &ctx, const ScopedSymbolTable &symbols) {
  // A typedef name starts a parameter list, since C23 6.7.6.3p10 takes it as a type.
  return next_is(tokens, Punct::RParen) || next_is(tokens, Punct::Dot3) || starts_attribute_specifier(tokens) ||
         starts_specifier(tokens.peek(), ctx, symbols);
}

// Consume the parameter list after a '(' and return a function chunk located at that '('.
DeclaratorChunk parse_function_suffix(ParserState &parser, SourceSite open) {
  const BracketScope bracket(parser);
  return FunctionDeclarator{parse_parameter_type_list(parser), open};
}

// Consume and return a name, a parenthesized declarator, or an abstract declarator's parameter list. With an optional
// name, there may be none.
Declarator parse_direct_declarator(ParserState &parser, DeclaratorName name_rule) {
  if (!next_is(parser.tokens, Punct::LParen)) {
    if (name_rule == DeclaratorName::Optional && parser.tokens.peek().category != lex::TokenCategory::Identifier)
      return Declarator{};
    const auto name = expect_name(parser.tokens, parser.ctx);
    return Declarator{name, {}, parse_attribute_specifier_sequence(parser.tokens, parser.ctx)};
  }
  const SourceSite open = parser.tokens.advance();
  const auto attributes = parse_gnu_attributes(parser.tokens, parser.ctx);
  if (name_rule == DeclaratorName::Optional && starts_parameter_list(parser.tokens, parser.ctx, parser.symbols))
    return Declarator{std::nullopt, {parse_function_suffix(parser, open)}};
  const BracketScope bracket(parser);
  auto grouped = parse_declarator(parser, name_rule);
  expect_punct(parser.tokens, Punct::RParen);
  grouped.attributes.entity.merge_earlier(attributes.entity);
  return grouped;
}

// Returns the qualifier or the first 'static' at the token, or nullopt if it is neither.
std::optional<Keyword> bracket_keyword_at(const Token &token, const CompileContext &ctx, bool has_static) {
  if (const auto keyword = specifier_keyword_at(token, ctx); keyword == Keyword::Static && !has_static) return keyword;
  else return qualifier_at(token, ctx);
}

// Returns true and consumes the '*' if it is the whole size of an array.
bool match_star_size(Cursor &tokens) {
  if (!next_is(tokens, Punct::Star)) return false;
  Cursor::Savepoint lookahead(tokens);
  tokens.advance();
  const bool is_whole_size = next_is(tokens, Punct::RBrack);
  if (!is_whole_size) lookahead.rollback();
  return is_whole_size;
}

// Consume one array suffix, rejecting _Atomic and a misplaced 'static' or '[*]' (C23 6.7.6.2p1, p4).
DeclaratorChunk parse_array_suffix(ParserState &parser) {
  ArrayDeclarator array{.site = parser.tokens.advance()};
  const BracketScope bracket(parser);
  while (const auto keyword = bracket_keyword_at(parser.tokens.peek(), parser.ctx, array.is_static)) {
    if (parser.ctx.options().std < LangStandard::C99)
      throw ParseError{ParseErrorCode::BracketKeywordRequiresC99, parser.tokens.peek()};
    else if (*keyword == Keyword::Static) array.is_static = true;
    else if (!add_qualifier(array.qualifiers, *keyword))
      throw ParseError{ParseErrorCode::UnsupportedSpecifier, parser.tokens.peek()};
    parser.tokens.advance();
  }
  if (parser.ctx.options().std >= LangStandard::C99 && match_star_size(parser.tokens)) array.is_star = true;
  else if (!parser.tokens.peek().is_eof() && !next_is(parser.tokens, Punct::RBrack)) {
    array.bound = parser.ctx.long_arena().make<Expression>(parse_assignment_expression(parser));
  }
  expect_punct(parser.tokens, Punct::RBrack);
  if (array.is_static && !array.bound) throw ParseError{ParseErrorCode::StaticWithoutBound, array.site};
  else if (array.is_star && !parser.in_parameter_list)
    throw ParseError{ParseErrorCode::StarOutsidePrototype, array.site};
  return array;
}

// Consume array and function suffixes, appending their chunks left to right.
void parse_suffixes(ParserState &parser, std::vector<DeclaratorChunk> &chunks) {
  while (next_is(parser.tokens, Punct::LBrack) || next_is(parser.tokens, Punct::LParen)) {
    const bool is_array = next_is(parser.tokens, Punct::LBrack);
    chunks.push_back(is_array ? parse_array_suffix(parser) : parse_function_suffix(parser, parser.tokens.advance()));
    // The attributes after a suffix appertain to the array or function type (C23 6.7.6.2p3, 6.7.6.3p4).
    report_misplaced_attributes(parse_attribute_specifier_sequence(parser.tokens, parser.ctx),
                                is_array ? AttributeSubject::OtherType : AttributeSubject::FunctionType, parser.ctx);
  }
}

} // namespace

Declarator parse_declarator(ParserState &parser, DeclaratorName name_rule) {
  const auto [pointers, attributes] = parse_pointer(parser.tokens, parser.ctx);
  auto declarator = parse_direct_declarator(parser, name_rule);
  parse_suffixes(parser, declarator.chunks);
  // The last '*' is nearest to the name.
  declarator.chunks.insert(declarator.chunks.end(), pointers.rbegin(), pointers.rend());
  declarator.attributes.entity.merge_earlier(attributes);
  return declarator;
}

} // namespace pepp::tc::c
