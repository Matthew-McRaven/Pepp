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
#include "core/langs/c/parse/adjacent_string_literals.hpp"
#include <string>
#include "core/langs/c/lex/literal_encoding.hpp"

namespace pepp::tc::c {

namespace {

// Returns the literals' shared encoding prefix, or None. Rejects a mix of prefixes (C23 6.4.5p2).
LiteralEncoding joined_encoding(std::span<Token *const> literals) {
  auto encoding = LiteralEncoding::None;
  for (const Token *literal : literals) {
    if (literal->encoding() == LiteralEncoding::None || literal->encoding() == encoding) continue;
    else if (encoding != LiteralEncoding::None) throw ParseError{ParseErrorCode::MixedStringPrefixes, *literal};
    else encoding = literal->encoding();
  }
  return encoding;
}

// Returns the code units of a literal in the joined encoding. The view may point into the short arena, so copy it
// before the next parse step. Decode again for a literal with a different prefix, since escapes and source characters
// encode per prefix.
std::string_view code_units_of(const Token &literal, LiteralEncoding encoding, CompileContext &ctx) {
  if (literal.encoding() == encoding) return literal.decoded_str;
  auto body = literal.text.substr(literal.text.find('"') + 1);
  const auto units = read_string_value(body, encoding, ctx.layout(), ctx.short_arena());
  if (!units) throw ParseError{ParseErrorCode::UnconvertibleString, literal};
  else return *units;
}

} // namespace

bool next_is_string(Tokens &tokens) {
  const auto &token = tokens.peek();
  return token.category == lex::TokenCategory::StringLiteral && !token.has_flag(TokenFlag::Diagnosed);
}

std::span<Token *const> parse_string_literals(Tokens &tokens, CompileContext &ctx) {
  std::size_t count = 0;
  for (; next_is_string(tokens); ++count) tokens.advance();
  // The buffer may move its array of tokens when it reads more, so keep the pointers in the arena.
  return ctx.short_arena().copy_array(tokens.matched().last(count));
}

AdjacentStringLiterals join_string_literals(std::span<Token *const> literals, CompileContext &ctx) {
  const auto encoding = joined_encoding(literals);
  std::string bytes;
  for (const Token *literal : literals) {
    bytes += code_units_of(*literal, encoding, ctx);
  }
  bytes.append(code_unit_size(encoding, ctx.layout()), '\0');
  return AdjacentStringLiterals{ctx.long_arena().copy_text(bytes), encoding, *literals.front()};
}

std::string_view joined_source_text(std::span<Token *const> literals, CompileContext &ctx) {
  std::string joined;
  for (const Token *literal : literals) {
    if (!joined.empty()) joined += ' ';
    joined += literal->text;
  }
  return ctx.long_arena().copy_text(joined);
}

} // namespace pepp::tc::c
