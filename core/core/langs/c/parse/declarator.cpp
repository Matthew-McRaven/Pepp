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

#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/declaration_specifiers.hpp"
#include "core/langs/c/parse/declarator.hpp"
#include "core/langs/c/parse/expression_conditional.hpp"

namespace pepp::tc::c {

namespace {

// Returns the keyword if the token is an undiagnosed type qualifier, otherwise nullopt.
std::optional<Keyword> qualifier_at(const Token &token, const CompileContext &ctx) {
  const auto keyword = specifier_keyword_at(token, ctx);
  if (!keyword || !is_type_qualifier(*keyword)) return std::nullopt;
  else return keyword;
}

// Consume and return the leading pointers in source order. Reject an _Atomic qualifier.
std::expected<std::vector<PointerOperation>, ParseError> read_pointers(ParserTokens &tokens,
                                                                       const CompileContext &ctx) {
  std::vector<PointerOperation> pointers;
  while (const Token *star = match(tokens, Punct::Star)) {
    PointerOperation pointer{.site = *star};
    while (const auto keyword = qualifier_at(tokens.peek(), ctx)) {
      if (!add_qualifier(pointer.qualifiers, *keyword))
        return std::unexpected(ParseError{ParseErrorCode::UnsupportedSpecifier, tokens.peek()});
      tokens.advance();
    }
    pointers.push_back(pointer);
  }
  return pointers;
}

// Read a non-keyword identifier. At EOF, place the error after the preceding token.
std::expected<Token, ParseError> read_name(ParserTokens &tokens, const CompileContext &ctx) {
  const auto &token = tokens.peek();
  if (token.is_eof()) return std::unexpected(missing_syntax(ParseErrorCode::ExpectedName, tokens));
  else if (token.category != lex::TokenCategory::Ident || token.has_flag(CTokenFlag::Diagnosed) ||
           keyword_at(token, ctx))
    return std::unexpected(
        ParseError{.code = ParseErrorCode::ExpectedName, .site = token, .prefer_token_diagnostic = true});
  tokens.advance();
  return token;
}

// Returns true for a parameter list and false for a parenthesized declarator. Call just after the '('.
bool starts_parameter_list(ParserTokens &tokens, const CompileContext &ctx, const ScopedSymbolTable &symbols) {
  // A typedef name starts a parameter list, since C23 6.7.6.3p10 takes it as a type.
  return next_is(tokens, Punct::RParen) || next_is(tokens, Punct::Dot3) || specifier_keyword_at(tokens.peek(), ctx) ||
         typedef_type_at(tokens.peek(), symbols);
}

// Consume the parameter list after a '(' and return a function operation located at that '('.
std::expected<DeclaratorOperation, ParseError> read_function_suffix(ParserTokens &tokens, CompileContext &ctx,
                                                                    ScopedSymbolTable &symbols, SourceSite open) {
  auto list = read_parameter_list(tokens, ctx, symbols);
  if (!list) return std::unexpected(list.error());
  else return FunctionOperation{std::move(*list), open};
}

// Consume and return a name, a parenthesized declarator, or an abstract declarator's parameter list. With an optional
// name, there may be none.
std::expected<Declarator, ParseError> read_direct_declarator(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols, DeclaratorName name_rule) {
  if (!next_is(tokens, Punct::LParen)) {
    if (name_rule == DeclaratorName::Optional && tokens.peek().category != lex::TokenCategory::Ident)
      return Declarator{};
    const auto name = read_name(tokens, ctx);
    if (!name) return std::unexpected(name.error());
    else return Declarator{*name, {}};
  }
  const SourceSite open = tokens.advance();
  if (name_rule == DeclaratorName::Optional && starts_parameter_list(tokens, ctx, symbols)) {
    const auto function = read_function_suffix(tokens, ctx, symbols, open);
    if (!function) return std::unexpected(function.error());
    else return Declarator{std::nullopt, {*function}};
  }
  auto grouped = read_declarator(tokens, ctx, symbols, name_rule);
  if (!grouped) return grouped;
  else if (const auto closed = read_punct(tokens, Punct::RParen, ParseErrorCode::ExpectedRightParen); !closed)
    return std::unexpected(closed.error());
  else return grouped;
}

// Returns the qualifier or the first 'static' at the token, or nullopt if it is neither.
std::optional<Keyword> bracket_keyword_at(const Token &token, const CompileContext &ctx, bool has_static) {
  if (const auto keyword = specifier_keyword_at(token, ctx); keyword == Keyword::Static && !has_static) return keyword;
  else return qualifier_at(token, ctx);
}

// Consume one array suffix, rejecting _Atomic and 'static' without a bound (C23 6.7.6.2p3).
std::expected<DeclaratorOperation, ParseError> read_array_suffix(ParserTokens &tokens, CompileContext &ctx,
                                                                 ScopedSymbolTable &symbols) {
  ArrayOperation array{.site = tokens.advance()};
  while (const auto keyword = bracket_keyword_at(tokens.peek(), ctx, array.is_static)) {
    if (ctx.options().std < CStd::C99)
      return std::unexpected(ParseError{ParseErrorCode::BracketKeywordRequiresC99, tokens.peek()});
    else if (*keyword == Keyword::Static) array.is_static = true;
    else if (!add_qualifier(array.qualifiers, *keyword))
      return std::unexpected(ParseError{ParseErrorCode::UnsupportedSpecifier, tokens.peek()});
    tokens.advance();
  }
  if (!tokens.peek().is_eof() && !next_is(tokens, Punct::RBrack)) {
    auto bound = read_conditional_expression(tokens, ctx, symbols);
    if (!bound) return std::unexpected(bound.error());
    array.bound = ctx.long_arena().make<Expression>(std::move(*bound));
  }
  if (const auto closed = read_punct(tokens, Punct::RBrack, ParseErrorCode::ExpectedRightBracket); !closed)
    return std::unexpected(closed.error());
  else if (array.is_static && !array.bound)
    return std::unexpected(ParseError{ParseErrorCode::StaticWithoutBound, array.site});
  else return array;
}

// Consume array and function suffixes, appending their operations left to right.
std::expected<void, ParseError> read_suffixes(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                              std::vector<DeclaratorOperation> &operations) {
  while (next_is(tokens, Punct::LBrack) || next_is(tokens, Punct::LParen)) {
    const auto suffix = next_is(tokens, Punct::LBrack) ? read_array_suffix(tokens, ctx, symbols)
                                                       : read_function_suffix(tokens, ctx, symbols, tokens.advance());
    if (!suffix) return std::unexpected(suffix.error());
    operations.push_back(*suffix);
  }
  return {};
}

} // namespace

std::expected<Declarator, ParseError> read_declarator(ParserTokens &tokens, CompileContext &ctx,
                                                      ScopedSymbolTable &symbols, DeclaratorName name_rule) {
  const auto pointers = read_pointers(tokens, ctx);
  if (!pointers) return std::unexpected(pointers.error());
  auto declarator = read_direct_declarator(tokens, ctx, symbols, name_rule);
  if (!declarator) return declarator;
  else if (const auto suffixes = read_suffixes(tokens, ctx, symbols, declarator->operations); !suffixes)
    return std::unexpected(suffixes.error());
  // The last '*' is nearest to the name.
  declarator->operations.insert(declarator->operations.end(), pointers->rbegin(), pointers->rend());
  return declarator;
}

} // namespace pepp::tc::c
