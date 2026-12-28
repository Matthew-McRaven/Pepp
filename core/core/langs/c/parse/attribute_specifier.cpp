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
#include "core/langs/c/parse/attribute_specifier.hpp"
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/lex/identifier.hpp"
#include "core/langs/c/parse/gnu_attribute.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

namespace {

// '(' [<balanced-token-sequence>] ')' (C23 6.7.12.1)
// Consumes the clause. The next token must be the '('.
void skip_balanced_tokens(Cursor &tokens) {
  std::vector<Punct> closers;
  do {
    const Token &token = tokens.peek();
    const bool is_closer =
        token.is_punct(Punct::RParen) || token.is_punct(Punct::RBrack) || token.is_punct(Punct::RBrace);
    if (const auto closer = closing_bracket(token)) closers.push_back(*closer);
    else if (token.is_eof() || (is_closer && !token.is_punct(closers.back())))
      throw missing_syntax(missing_punct_code(closers.back()), tokens);
    else if (is_closer) closers.pop_back();
    tokens.advance();
  } while (!closers.empty());
}

// [<attribute-argument-clause>] (C23 6.7.12.1)
// Returns the message, or an empty text without a string literal. Callers must consume the attribute token first.
std::string_view parse_attribute_argument_clause(Cursor &tokens, CompileContext &ctx, StandardAttribute attribute,
                                                 const Token &word) {
  if (!next_is(tokens, Punct::LParen)) return {};
  // The argument of nodiscard and deprecated is a string literal (C23 6.7.12.2p1, 6.7.12.4p2).
  else if (attribute == StandardAttribute::Nodiscard || attribute == StandardAttribute::Deprecated)
    return parse_parenthesized(tokens, [&] { return parse_attribute_message(tokens, ctx); });
  report_error(ctx, error_at(ParseErrorCode::AttributeTakesNoArguments, word), word);
  skip_balanced_tokens(tokens);
  return {};
}

// Consumes an attribute token's identifier, which may be a keyword (C23 6.7.12.1p3).
const Token &parse_attribute_identifier(Cursor &tokens) {
  if (tokens.peek().category == lex::TokenCategory::Identifier) return tokens.advance();
  else throw missing_syntax_at_next(ParseErrorCode::ExpectedName, tokens);
}

// <attribute> ::= <attribute-token> [<attribute-argument-clause>] (C23 6.7.12.1)
void parse_attribute(Cursor &tokens, CompileContext &ctx, AttributeSpecifiers &attributes) {
  const Token &word = parse_attribute_identifier(tokens);
  const auto standard = find_standard_attribute(word.text);
  if (match(tokens, Punct::Colon2)) {
    const Token &name = parse_attribute_identifier(tokens);
    if (strip_underscores(word.text) != "gnu" || !check_gnu_attribute(name, ctx))
      report_diagnostic(ctx, word, Severity::Warning,
                        fmt::format("'{}::{}' scoped attribute directive ignored", word.text, name.text));
    else attributes.entity.merge(parse_gnu_entity_attribute(tokens, ctx, name));
    if (next_is(tokens, Punct::LParen)) skip_balanced_tokens(tokens);
  } else if (standard) {
    auto &site = attributes.attribute_sites[static_cast<std::size_t>(*standard)];
    if (!site) site = word;
    const auto message = parse_attribute_argument_clause(tokens, ctx, *standard, word);
    const EntityAttribute marked{name_of(*standard), message};
    if (*standard == StandardAttribute::Deprecated) attributes.entity.merge({.deprecated = marked});
    else if (*standard == StandardAttribute::Nodiscard) attributes.entity.merge({.nodiscard = marked});
  } else {
    // An attribute without a prefix must be a standard one (C23 6.7.12.1p2).
    report_diagnostic(ctx, word, Severity::Warning, fmt::format("'{}' attribute ignored", word.text));
    if (next_is(tokens, Punct::LParen)) skip_balanced_tokens(tokens);
  }
}

bool may_appertain(StandardAttribute attribute, AttributeSubject subject) {
  using enum AttributeSubject;
  switch (attribute) {
  // C23 6.7.12.4p1
  case StandardAttribute::Deprecated:
    return subject == Function || subject == Object || subject == TypedefName || subject == Member ||
           subject == Enumerator || subject == Tag || subject == TagDefinition;
  // C23 6.7.12.5p1
  case StandardAttribute::Fallthrough: return subject == SwitchAttributeDeclaration;
  // C23 6.7.12.3p1
  case StandardAttribute::MaybeUnused: return subject == Label || may_appertain(StandardAttribute::Deprecated, subject);
  // C23 6.7.12.2p1
  case StandardAttribute::Nodiscard: return subject == Function || subject == TagDefinition;
  // C23 6.7.12.6p2
  case StandardAttribute::Noreturn: return subject == Function;
  // C23 6.7.12.7p2
  case StandardAttribute::Reproducible: [[fallthrough]];
  case StandardAttribute::Unsequenced: return subject == FunctionType;
  }
  throw std::logic_error("may_appertain: unknown attribute");
}

} // namespace

bool starts_attribute_specifier(Cursor &tokens) {
  if (!next_is(tokens, Punct::LBrack)) return false;
  Cursor::Savepoint lookahead(tokens);
  tokens.advance();
  const bool starts = next_is(tokens, Punct::LBrack);
  lookahead.rollback();
  return starts;
}

// <attribute-specifier> ::= '[' '[' [<attribute>] (',' [<attribute>])* ']' ']' (C23 6.7.12.1)
AttributeSpecifiers parse_attribute_specifier_sequence(Cursor &tokens, CompileContext &ctx) {
  AttributeSpecifiers attributes;
  while (starts_attribute_specifier(tokens)) {
    const Token &open = tokens.advance();
    if (!attributes.site) attributes.site = open;
    tokens.advance();
    do {
      if (!next_is(tokens, Punct::Comma) && !next_is(tokens, Punct::RBrack)) parse_attribute(tokens, ctx, attributes);
    } while (match(tokens, Punct::Comma));
    expect_punct(tokens, Punct::RBrack);
    expect_punct(tokens, Punct::RBrack);
  }
  return attributes;
}

void report_misplaced_attributes(const AttributeSpecifiers &attributes, AttributeSubject subject, CompileContext &ctx) {
  for (std::size_t i = 0; i < standard_attributes.size(); ++i)
    if (attributes.attribute_sites[i] && !may_appertain(static_cast<StandardAttribute>(i), subject))
      report_diagnostic(ctx, attributes.attribute_sites[i], Severity::Warning,
                        fmt::format("'{}' attribute ignored", standard_attributes[i].name));
}

} // namespace pepp::tc::c
