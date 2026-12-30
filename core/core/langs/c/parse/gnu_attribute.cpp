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
#include "core/langs/c/parse/gnu_attribute.hpp"
#include <algorithm>
#include "core/langs/c/context.hpp"
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/lex/identifier.hpp"
#include "core/langs/c/parse/adjacent_string_literals.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

namespace {

// GCC attributes with no effect on a program's result.
constexpr std::string_view accepted_attributes[] = {
    "access",
    "alloc_align",
    "alloc_size",
    "always_inline",
    "artificial",
    "assume",
    "assume_aligned",
    "cold",
    "common",
    "const",
    "counted_by",
    "deprecated",
    "designated_init",
    "externally_visible",
    "fallthrough",
    "flatten",
    "format",
    "format_arg",
    "hot",
    "leaf",
    "malloc",
    "may_alias",
    "no_icf",
    "no_instrument_function",
    "no_reorder",
    "noclone",
    "nocommon",
    "noinline",
    "noipa",
    "nonnull",
    "nonstring",
    "noreturn",
    "nothrow",
    "optimize",
    "pure",
    "retain",
    "returns_nonnull",
    "sentinel",
    "tls_model",
    "uninitialized",
    "unused",
    "used",
    "visibility",
    "warn_unused_result",
};

// GCC attributes able to change a program's result.
constexpr std::string_view unsupported_attributes[] = {
    "alias",       "aligned",       "cleanup",
    "constructor", "copy",          "destructor",
    "gnu_inline",  "hardbool",      "ifunc",
    "interrupt",   "mode",          "musttail",
    "naked",       "noinit",        "packed",
    "persistent",  "returns_twice", "scalar_storage_order",
    "section",     "symver",        "transparent_union",
    "vector_size", "weak",          "weakref",
};

// Consume any '(' at the next token, through its matching ')'.
void skip_gnu_attribute_arguments(Cursor &tokens) {
  std::size_t open_count = match(tokens, Punct::LParen) ? 1 : 0;
  while (open_count != 0) {
    if (tokens.peek().is_eof() || next_is(tokens, Punct::Semi))
      throw missing_syntax(ParseErrorCode::ExpectedRightParen, tokens);
    else if (next_is(tokens, Punct::LParen)) ++open_count;
    else if (next_is(tokens, Punct::RParen)) --open_count;
    tokens.advance();
  }
}

// ['(' [<string-literal>+] ')']
// Returns any deprecated, noinline, noreturn or warn_unused_result attribute, consuming a clause only after deprecated.
// Callers must consume the attribute's name first.
EntityAttributes parse_gnu_entity_attribute(Cursor &tokens, CompileContext &ctx, const Token &word) {
  const auto name = strip_underscores(word.text);
  constexpr std::string_view deprecated = name_of(StandardAttribute::Deprecated);
  constexpr std::string_view unused_result = "warn_unused_result";
  if (name == unused_result) return {.nodiscard = {unused_result, {}}};
  else if (name == name_of(StandardAttribute::Noreturn)) return {.is_noreturn = true};
  else if (name == "noinline") return {.is_noinline = true};
  else if (name != deprecated) return {};
  else if (!match(tokens, Punct::LParen)) return {.deprecated = {deprecated, {}}};
  const auto message = next_is(tokens, Punct::RParen) ? std::string_view{} : parse_attribute_message(tokens, ctx);
  expect_punct(tokens, Punct::RParen);
  return {.deprecated = {deprecated, message}};
}

// <gnu-attrib> ::= [<any-word> ['(' <gnu-attribute-arguments> ')']]
// <any-word> ::= <identifier> | <keyword>
void parse_gnu_attrib(Cursor &tokens, CompileContext &ctx, AttributeSpecifiers &attributes) {
  if (next_is(tokens, Punct::Comma) || next_is(tokens, Punct::RParen)) return;
  else if (tokens.peek().category != lex::TokenCategory::Identifier)
    throw missing_syntax_at_next(ParseErrorCode::ExpectedName, tokens);
  const Token &word = tokens.advance();
  if (!check_gnu_attribute(word, ctx))
    report_diagnostic(ctx, word, Severity::Warning,
                      fmt::format("'{}' attribute directive ignored", strip_underscores(word.text)));
  parse_gnu_attribute_argument_clause(tokens, ctx, word, attributes);
  skip_gnu_attribute_arguments(tokens);
}

} // namespace

AttributeSpecifiers parse_gnu_attributes(Cursor &tokens, CompileContext &ctx) {
  AttributeSpecifiers attributes;
  while (keyword_at(tokens.peek(), ctx) == Keyword::Attribute) {
    const Token &keyword = tokens.advance();
    if (!attributes.site) attributes.site = keyword;
    expect_punct(tokens, Punct::LParen);
    expect_punct(tokens, Punct::LParen);
    do {
      parse_gnu_attrib(tokens, ctx, attributes);
    } while (match(tokens, Punct::Comma));
    expect_punct(tokens, Punct::RParen);
    expect_punct(tokens, Punct::RParen);
  }
  return attributes;
}

bool check_gnu_attribute(const Token &word, CompileContext &ctx) {
  const auto name = strip_underscores(word.text);
  const bool is_unsupported = std::ranges::contains(unsupported_attributes, name);
  if (is_unsupported) report_error(ctx, ParseError{ParseErrorCode::UnsupportedAttribute, word, name}, word);
  return is_unsupported || std::ranges::contains(accepted_attributes, name);
}

void parse_gnu_attribute_argument_clause(Cursor &tokens, CompileContext &ctx, const Token &word,
                                         AttributeSpecifiers &attributes) {
  if (strip_underscores(word.text) == name_of(StandardAttribute::Fallthrough))
    attributes.add(StandardAttribute::Fallthrough, word);
  attributes.entity.merge(parse_gnu_entity_attribute(tokens, ctx, word));
}

std::string_view parse_attribute_message(Cursor &tokens, CompileContext &ctx) {
  if (!next_is_string(tokens)) throw missing_syntax_at_next(ParseErrorCode::ExpectedStringLiteral, tokens);
  const auto literal = join_string_literals(parse_string_literals(tokens, ctx), ctx);
  if (literal.encoding != LiteralEncoding::None && literal.encoding != LiteralEncoding::Utf8) return {};
  // Omit the terminating zero.
  else return literal.bytes.substr(0, literal.bytes.size() - 1);
}

} // namespace pepp::tc::c
