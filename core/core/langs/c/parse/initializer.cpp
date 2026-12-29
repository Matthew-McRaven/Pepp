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
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/integer_value.hpp"

namespace pepp::tc::c {

namespace {

// Returns true if the next token starts a designator (C23 6.7.10p1).
bool next_is_designator(Cursor &tokens) { return next_is(tokens, Punct::LBrack) || next_is(tokens, Punct::Dot); }

// '[' <constant-expression> ']' (C23 6.7.10p1)
// Returns the designator of a nonnegative subscript. Callers must consume the '[' first.
Designator parse_array_designator(ParserState &parser, const Token &open) {
  const BracketScope bracket(parser);
  const auto expression = parse_conditional_expression(parser);
  // A subscript must be an integer constant expression (C23 6.7.10p7).
  const auto value = evaluate_integer_constant(expression);
  if (!value) throw to_parse_error(value.error());
  else if (is_negative(*value)) throw ParseError{ParseErrorCode::ArrayDesignatorNegative, expression.site};
  // Reject a GNU array range designator ('[' <constant-expression> '...' <constant-expression> ']'), which is
  // unsupported.
  else if (next_is(parser.tokens, Punct::Dot3))
    throw ParseError{ParseErrorCode::UnsupportedInitializer, parser.tokens.peek()};
  expect_punct(parser.tokens, Punct::RBrack);
  return Designator{open, ArraySubscript{value->bits, expression.site}};
}

// '.' <identifier> (C23 6.7.10p1)
// Returns the designator for a member name. Callers must consume the '.' first.
Designator parse_member_designator(Cursor &tokens, CompileContext &ctx, const Token &dot) {
  return Designator{dot, expect_name(tokens, ctx)};
}

// <designation> ::= <designator-list> '=' (C23 6.7.10p1)
// Returns the designators and consumes the '=' after them. Returns an empty list if no designator is next.
std::vector<Designator> parse_designation(ParserState &parser) {
  std::vector<Designator> designators;
  while (next_is_designator(parser.tokens)) {
    const Token &opener = parser.tokens.advance();
    designators.push_back(opener.is_punct(Punct::Dot) ? parse_member_designator(parser.tokens, parser.ctx, opener)
                                                      : parse_array_designator(parser, opener));
  }
  if (!designators.empty() && !match(parser.tokens, Punct::Eq))
    throw missing_syntax(ParseErrorCode::ExpectedEqualOrDesignator, parser.tokens);
  else return designators;
}

// Returns an initializer holding the bytes of the next token as one run. The next token must be an #embed resource.
ParsedInitializer parse_embed_run(ParserState &parser) {
  const Token &embed = parser.tokens.advance();
  const QualifiedType type{parser.ctx.builtin_types().get(IntKind::Int), {}};
  return ParsedInitializer{
      .start = embed, .value = Expression{type, ValueCategory::RValue, embed, EmbedExpression{embed.decoded_str}}};
}

// [<designation>] <initializer> (C23 6.7.10p1)
// Returns the initializer with the designators written before it. An #embed resource stands for one initializer per
// byte (C23 6.10.3.1p6, p7).
ParsedInitializer parse_designated_initializer(ParserState &parser) {
  auto designators = parse_designation(parser);
  auto initializer = next_is_embed(parser.tokens) ? parse_embed_run(parser) : parse_initializer(parser);
  initializer.designators = std::move(designators);
  return initializer;
}

// <braced-initializer> ::= '{' '}' | '{' <initializer-list> [','] '}' (C23 6.7.10)
// <initializer-list> ::= [<designation>] <initializer> (',' [<designation>] <initializer>)*
// Returns the items of the list, which are none for '{}'. The next token must be the '{'.
std::vector<ParsedInitializer> parse_braced_initializer(ParserState &parser) {
  const Token &brace = parser.tokens.advance();
  const BracketScope bracket(parser);
  std::vector<ParsedInitializer> items;
  if (match(parser.tokens, Punct::RBrace)) {
    if (parser.ctx.options().std >= LangStandard::C23) return items;
    else throw ParseError{ParseErrorCode::EmptyInitializerRequiresC23, brace};
  }
  do {
    items.push_back(parse_designated_initializer(parser));
  } while (match_separator(parser.tokens));
  expect_punct(parser.tokens, Punct::RBrace);
  return items;
}

} // namespace

ParsedInitializer parse_initializer(ParserState &parser) {
  const Token &start = parser.tokens.peek();
  if (next_is(parser.tokens, Punct::LBrace))
    return ParsedInitializer{.start = start, .value = parse_braced_initializer(parser)};
  else return ParsedInitializer{.start = start, .value = parse_assignment_expression(parser)};
}

ParsedInitializer parse_initializer_without_tags(ParserState &parser, SourceSite site) {
  const auto tag_type_count = parser.ctx.types().tag_type_count();
  auto parsed = parse_initializer(parser);
  if (parser.ctx.types().tag_type_count() != tag_type_count)
    throw ParseError{ParseErrorCode::TagInUnderspecifiedDeclaration, site};
  else return parsed;
}

} // namespace pepp::tc::c
