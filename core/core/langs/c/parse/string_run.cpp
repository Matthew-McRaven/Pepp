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
#include "core/langs/c/parse/string_run.hpp"
#include <string>
#include "core/langs/c/lex/literal_encoding.hpp"
#include "core/langs/c/pp/token_util.hpp"
#include "core/macros.hpp"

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

// The code units of joined literals, followed by a zero code unit.
struct Joined {
  std::string bytes;
  LiteralEncoding encoding;
};

// Returns the joined literals, or the first error that joining them gives.
std::expected<Joined, ParseError> concatenate(std::span<Token *const> literals, CompileContext &ctx) {
  const auto encoding = joined_encoding(literals);
  if (!encoding) return std::unexpected(encoding.error());
  Joined joined{.encoding = *encoding};
  for (const Token *literal : literals) {
    if (const auto units = code_units_of(*literal, *encoding, ctx); !units) return std::unexpected(units.error());
    else joined.bytes += *units;
  }
  joined.bytes.append(code_unit_size(*encoding, ctx.layout()), '\0');
  return joined;
}

} // namespace

const BuiltinType *code_unit_type(LiteralEncoding encoding, const BuiltinTypes &types) {
  switch (encoding) {
  case LiteralEncoding::None: return types.get(BuiltinKind::Char);
  case LiteralEncoding::Utf8: return types.char8_type();
  case LiteralEncoding::Utf16: return types.char16_type();
  case LiteralEncoding::Utf32: return types.char32_type();
  case LiteralEncoding::Wide: return types.wchar_type();
  }
  PEPP_UNREACHABLE();
}

bool next_is_string(ParserTokens &tokens) {
  const auto &token = tokens.peek();
  return token.category == lex::TokenCategory::String && !token.has_flag(CTokenFlag::Diagnosed);
}

std::span<Token *const> read_string_literals(ParserTokens &tokens, CompileContext &ctx) {
  std::size_t count = 0;
  for (; next_is_string(tokens); ++count) tokens.advance();
  // The buffer may move its array of tokens when it reads more, so keep the pointers in the arena.
  return ctx.short_arena().copy_array(tokens.matched().last(count));
}

std::expected<StringRun, ParseError> join_string_literals(std::span<Token *const> literals, CompileContext &ctx) {
  const auto joined = concatenate(literals, ctx);
  if (!joined) return std::unexpected(joined.error());
  else return StringRun{copy_to_arena(ctx.long_arena(), joined->bytes), joined->encoding, *literals.front()};
}

std::expected<void, ParseError> check_string_literals(std::span<Token *const> literals, CompileContext &ctx) {
  if (const auto joined = concatenate(literals, ctx); !joined) return std::unexpected(joined.error());
  else return {};
}

std::expected<StringRun, ParseError> read_string_run(ParserTokens &tokens, CompileContext &ctx) {
  return join_string_literals(read_string_literals(tokens, ctx), ctx);
}

std::string_view joined_source_text(std::span<Token *const> literals, CompileContext &ctx) {
  std::string joined;
  for (const Token *literal : literals) {
    if (!joined.empty()) joined += ' ';
    joined += literal->text;
  }
  return copy_to_arena(ctx.long_arena(), joined);
}

} // namespace pepp::tc::c
