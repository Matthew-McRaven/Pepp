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
#include "core/langs/c/parse/initializer.hpp"
#include <utility>
#include <vector>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/expression_assignment.hpp"
#include "core/langs/c/parse/expression_conditional.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/integer_value.hpp"

namespace pepp::tc::c {

namespace {

// Returns true if the next token starts a designator (C23 6.7.10p1).
bool next_is_designator(ParserTokens &tokens) { return next_is(tokens, Punct::LBrack) || next_is(tokens, Punct::Dot); }

// '[' <constant-expression> ']' (C23 6.7.10p1)
// Returns the designator of a nonnegative subscript. Callers must consume the '[' first.
std::expected<Designator, ParseError> parse_array_designator(ParserState &parser, const Token &bracket) {
  const auto expression = parse_conditional_expression(parser);
  if (!expression) return std::unexpected(expression.error());
  // A subscript must be an integer constant expression (C23 6.7.10p7).
  const auto value = evaluate_integer_constant(*expression);
  if (!value) return std::unexpected(to_parse_error(value.error()));
  else if (is_negative(*value))
    return std::unexpected(ParseError{ParseErrorCode::ArrayDesignatorNegative, expression->site});
  // Reject a GNU array range designator ('[' <constant-expression> '...' <constant-expression> ']'), which is
  // unsupported.
  else if (next_is(parser.tokens, Punct::Dot3))
    return std::unexpected(ParseError{ParseErrorCode::UnsupportedInitializer, parser.tokens.peek()});
  else if (const auto closed = read_punct(parser.tokens, Punct::RBrack); !closed)
    return std::unexpected(closed.error());
  else return Designator{bracket, ArraySubscript{value->bits, expression->site}};
}

// '.' <identifier> (C23 6.7.10p1)
// Returns the designator for a member name. Callers must consume the '.' first.
std::expected<Designator, ParseError> parse_member_designator(ParserTokens &tokens, CompileContext &ctx,
                                                              const Token &dot) {
  const auto name = read_name(tokens, ctx);
  if (!name) return std::unexpected(name.error());
  else return Designator{dot, *name};
}

// <designation> ::= <designator-list> '=' (C23 6.7.10p1)
// Returns the designators and consumes the '=' after them. Returns an empty list if no designator is next.
std::expected<std::vector<Designator>, ParseError> parse_designation(ParserState &parser) {
  std::vector<Designator> designators;
  while (next_is_designator(parser.tokens)) {
    const Token &opener = parser.tokens.advance();
    const auto designator = opener.is_punct(Punct::Dot) ? parse_member_designator(parser.tokens, parser.ctx, opener)
                                                        : parse_array_designator(parser, opener);
    if (!designator) return std::unexpected(designator.error());
    else designators.push_back(*designator);
  }
  if (!designators.empty() && !match(parser.tokens, Punct::Eq))
    return std::unexpected(missing_syntax(ParseErrorCode::ExpectedEqualOrDesignator, parser.tokens));
  else return designators;
}

bool next_is_embed(ParserTokens &tokens) {
  const auto &token = tokens.peek();
  return token.is_category(CCategory::Embed) && !token.has_flag(CTokenFlag::Diagnosed);
}

// Returns an initializer holding the bytes of the next token as one run. The next token must be an #embed resource.
std::expected<ParsedInitializer, ParseError> parse_embed_run(ParserState &parser) {
  const Token &embed = parser.tokens.advance();
  const QualifiedType type{parser.ctx.builtin_types().get(IntKind::Int), {}};
  return ParsedInitializer{
      .start = embed, .value = Expression{type, ValueCategory::RValue, embed, EmbedExpression{embed.decoded_str}}};
}

// [<designation>] <initializer> (C23 6.7.10p1)
// Returns the initializer with the designators written before it. An #embed resource stands for one initializer per
// byte (C23 6.10.3.1p6, p7).
std::expected<ParsedInitializer, ParseError> parse_designated_initializer(ParserState &parser) {
  auto designators = parse_designation(parser);
  if (!designators) return std::unexpected(designators.error());
  auto initializer = next_is_embed(parser.tokens) ? parse_embed_run(parser) : parse_initializer(parser);
  if (!initializer) return initializer;
  initializer->designators = std::move(*designators);
  return initializer;
}

// <braced-initializer> ::= '{' '}' | '{' <initializer-list> [','] '}' (C23 6.7.10)
// <initializer-list> ::= [<designation>] <initializer> (',' [<designation>] <initializer>)*
// Returns the items of the list, which are none for '{}'. The next token must be the '{'.
std::expected<std::vector<ParsedInitializer>, ParseError> parse_braced_initializer(ParserState &parser) {
  const Token &brace = parser.tokens.advance();
  std::vector<ParsedInitializer> items;
  if (match(parser.tokens, Punct::RBrace)) {
    if (parser.ctx.options().std >= CStd::C23) return items;
    else return std::unexpected(ParseError{ParseErrorCode::EmptyInitializerRequiresC23, brace});
  }
  do {
    auto item = parse_designated_initializer(parser);
    if (!item) return std::unexpected(item.error());
    else items.push_back(std::move(*item));
  } while (match_separator(parser.tokens));
  if (const auto closed = read_punct(parser.tokens, Punct::RBrace); !closed) return std::unexpected(closed.error());
  else return items;
}

} // namespace

std::expected<ParsedInitializer, ParseError> parse_initializer(ParserState &parser) {
  const Token &start = parser.tokens.peek();
  if (next_is(parser.tokens, Punct::LBrace)) {
    auto items = parse_braced_initializer(parser);
    if (!items) return std::unexpected(items.error());
    else return ParsedInitializer{.start = start, .value = std::move(*items)};
  } else if (auto value = parse_assignment_expression(parser); !value) return std::unexpected(value.error());
  else return ParsedInitializer{.start = start, .value = std::move(*value)};
}

std::expected<ParsedInitializer, ParseError> parse_initializer_without_tags(ParserState &parser, SourceSite site) {
  const auto tag_type_count = parser.ctx.types().tag_type_count();
  auto parsed = parse_initializer(parser);
  if (parsed && parser.ctx.types().tag_type_count() != tag_type_count)
    return std::unexpected(ParseError{ParseErrorCode::TagInUnderspecifiedDeclaration, site});
  else return parsed;
}

} // namespace pepp::tc::c
