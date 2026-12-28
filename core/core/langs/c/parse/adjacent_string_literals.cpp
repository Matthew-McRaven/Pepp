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

// Returns the one prefix shared by the prefixed literals (None if there is none), or MixedStringPrefixes at the first
// literal whose prefix differs (C23 6.4.5p2).
std::expected<LiteralEncoding, ParseError> joined_encoding(std::span<Token *const> literals) {
  auto encoding = LiteralEncoding::None;
  for (const Token *literal : literals) {
    if (literal->encoding() == LiteralEncoding::None || literal->encoding() == encoding) continue;
    else if (encoding != LiteralEncoding::None)
      return std::unexpected(ParseError{ParseErrorCode::MixedStringPrefixes, *literal});
    else encoding = literal->encoding();
  }
  return encoding;
}

// Returns the code units of a literal in the joined encoding, or UnconvertibleString if the literal's text cannot be
// encoded in it. The view may point into the short arena, so copy it before the next parse step. Decode again for a
// literal with a different prefix, since escapes and source characters encode per prefix.
std::expected<std::string_view, ParseError> code_units_of(const Token &literal, LiteralEncoding encoding,
                                                          CompileContext &ctx) {
  if (literal.encoding() == encoding) return literal.decoded_str;
  auto body = literal.text.substr(literal.text.find('"') + 1);
  const auto units = read_string_value(body, encoding, ctx.layout(), ctx.short_arena());
  if (!units) return std::unexpected(ParseError{ParseErrorCode::UnconvertibleString, literal});
  else return *units;
}

} // namespace

bool next_is_string(Cursor &tokens) {
  const auto &token = tokens.peek();
  return token.category == lex::TokenCategory::String && !token.has_flag(CTokenFlag::Diagnosed);
}

std::span<Token *const> parse_string_literals(Cursor &tokens, CompileContext &ctx) {
  std::size_t count = 0;
  for (; next_is_string(tokens); ++count) tokens.advance();
  // The buffer may move its array of tokens when it reads more, so keep the pointers in the arena.
  return ctx.short_arena().copy_array(tokens.matched().last(count));
}

std::expected<AdjacentStringLiterals, ParseError> join_string_literals(std::span<Token *const> literals,
                                                                       CompileContext &ctx) {
  const auto encoding = joined_encoding(literals);
  if (!encoding) return std::unexpected(encoding.error());
  std::string bytes;
  for (const Token *literal : literals) {
    if (const auto units = code_units_of(*literal, *encoding, ctx); !units) return std::unexpected(units.error());
    else bytes += *units;
  }
  bytes.append(code_unit_size(*encoding, ctx.layout()), '\0');
  return AdjacentStringLiterals{ctx.long_arena().copy_text(bytes), *encoding, *literals.front()};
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
