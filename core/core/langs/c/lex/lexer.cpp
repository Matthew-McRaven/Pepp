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

#include "core/langs/c/lex/lexer.hpp"
#include <optional>
#include <utility>
#include "core/langs/c/lex/identifier.hpp"
#include "core/langs/c/lex/literal_encoding.hpp"
#include "core/langs/c/lex/pp_number.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

// An encoding prefix of a string literal or character constant.
struct EncodingPrefix {
  std::string_view text;
  LiteralEncoding encoding;
};

// Longest prefix first, with the empty prefix last.
constexpr EncodingPrefix encoding_prefixes[] = {
    {"u8", LiteralEncoding::Utf8}, {"u", LiteralEncoding::Utf16}, {"L", LiteralEncoding::Wide},
    {"U", LiteralEncoding::Utf32}, {"", LiteralEncoding::None},
};

struct LiteralMatch {
  LiteralEncoding encoding;
  std::size_t prefix_size;
  char quote;
};

std::optional<LiteralMatch> match_encoding_prefix(std::string_view text, LangStandard standard) noexcept {
  using LM = LiteralMatch;
  for (const auto &[prefix, encoding] : encoding_prefixes) {
    if (!text.starts_with(prefix)) continue;
    else if (const auto suffix = text.substr(prefix.size()); suffix.starts_with('"'))
      return LiteralMatch{encoding, prefix.size(), '"'};
    // C23 added u8 character constants.
    else if (suffix.starts_with('\'') && (encoding != LiteralEncoding::Utf8 || standard >= LangStandard::C23))
      return LiteralMatch{encoding, prefix.size(), '\''};
  }
  return std::nullopt;
}

constexpr bool is_blank(char c) noexcept { return c == ' ' || c == '\t' || c == '\v' || c == '\f'; }

} // namespace

Lexer::Lexer(CompileContext &ctx)
    : lex::LexerBase(support::SeekableData(std::string_view{})), _ctx(ctx), _text_arena(&ctx.long_arena()) {}

void Lexer::open(support::SourceFileID file) {
  open(file, SplicedSource::borrow(_ctx.sources().contents(file), _ctx.long_arena()), _ctx.long_arena());
}

void Lexer::open(std::string_view text, bts::ObjectArena &text_arena) {
  open({}, SplicedSource(text, text_arena), text_arena);
}

void Lexer::open(support::SourceFileID file, SplicedSource source, bts::ObjectArena &text_arena) {
  _source = std::move(source);
  _file = file;
  _text_arena = &text_arena;
  _in_directive = false;
  resume_at(support::SeekableData(_source.text()));
}

Token *Lexer::next_token() { return _ctx.short_arena().make<Token>(lex_next()); }

Token Lexer::lex_next() {
  const auto leading = skip_blanks();
  auto token = input_remains() ? lex_preprocessing_token() : make_token(lex::TokenCategory::Eof);
  token.set_flag(lex::TokenFlag::AtBol, leading.at_bol || token.is_eof());
  token.set_flag(lex::TokenFlag::HasSpace, leading.has_space);
  _in_directive = _in_directive || token.is_hash_at_bol();
  _cursor.skip(0);
  return token;
}

// Reduces each run of blanks and comments within a line to one flag, as C23 5.1.1.2p1 (phase 3) permits.
Lexer::Leading Lexer::skip_blanks() {
  Leading leading{.at_bol = _cursor.end() == 0, .has_space = false};
  // A cursor passed to resume_at() can carry an earlier selection.
  _cursor.skip(0);
  while (input_remains()) {
    const char c = _cursor.peek();
    if (c == '\n') {
      _cursor.skip(1);
      _cursor.newline();
      _in_directive = false;
      leading = {.at_bol = true, .has_space = false};
      continue;
    }
    if (is_blank(c)) {
      if (_in_directive) check_directive_blank();
      _cursor.skip(1);
    } else if (const auto text = _cursor.rest(); text.starts_with("//")) skip_line_comment();
    else if (text.starts_with("/*")) skip_block_comment();
    else break;
    leading.has_space = true;
  }
  return leading;
}

void Lexer::check_directive_blank() {
  const char c = _cursor.peek();
  if (_ctx.options().gnu_mode || (c != '\f' && c != '\v')) return;
  _ctx.report({_file, _source.interval(_cursor.start(), _cursor.start() + 1)}, Severity::Warning,
              fmt::format("{} in preprocessing directive", c == '\f' ? "form feed" : "vertical tab"));
}

void Lexer::skip_line_comment() {
  const auto text = _cursor.rest();
  const auto newline = text.find('\n', 2);
  _cursor.skip(newline == text.npos ? text.size() : newline);
}

void Lexer::skip_block_comment() {
  if (!scan_block_comment())
    _ctx.report({_file, _source.interval(_cursor.start(), _cursor.end())}, Severity::Error,
                "unterminated block comment");
  _cursor.skip(0);
}

Token Lexer::lex_preprocessing_token() {
  // Match string literals and character constants before identifiers so u8/U/L prefixes are not identifiers.
  // Match identifiers before punctuators so a leading \u or \U UCN does not scan as a bare backslash.
  if (const auto length = pp_number_length(_cursor.rest(), _ctx.options().std); length != 0) {
    _cursor.advance(length);
    return make_token(lex::category_of(Category::PPNumber));
  } else if (auto tok = lex_literal()) return *tok;
  else if (auto tok = lex_identifier()) return *tok;
  else if (auto tok = lex_punctuator()) return *tok;
  else return _cursor.advance(1), make_invalid(LexError::StrayCharacter);
}

Token Lexer::make_token(lex::TokenCategory category) {
  Token out;
  const auto interval = _source.interval(_cursor.start(), _cursor.end());
  static_cast<lex::TokenHeader &>(out) = make_header(category, interval, _cursor.select());
  return out;
}

Token Lexer::make_invalid(LexError error) {
  auto out = make_token(lex::TokenCategory::Invalid);
  out.set_subcategory(error);
  return out;
}

Token Lexer::make_punct(Punct punct) {
  auto out = make_token(lex::TokenCategory::Punctuator);
  out.set_subcategory(punct);
  return out;
}

Token Lexer::make_string(LiteralEncoding enc, std::string_view decoded) {
  auto out = make_token(lex::TokenCategory::StringLiteral);
  out.set_subcategory(enc);
  out.decoded_str = decoded;
  return out;
}

Token Lexer::make_char(LiteralEncoding enc, u64 val) {
  auto out = make_token(lex::TokenCategory::CharacterConstant);
  out.set_subcategory(enc);
  out.value = val;
  return out;
}

std::optional<Token> Lexer::lex_identifier() {
  const auto ident = scan_identifier(_cursor.rest());
  if (ident.length == 0) return std::nullopt;
  _cursor.advance(ident.length);
  if (!ident.valid) return make_invalid(LexError::InvalidIdentifier);
  auto out = make_token(lex::TokenCategory::Identifier);
  // A universal character name and its UTF-8 form are one identifier, so intern the decoded text.
  out.value = _ctx.idents().intern(ident.has_ucn ? expand_ucns(out.text) : out.text).value;
  return out;
}

std::optional<Token> Lexer::lex_punctuator() {
  // Amendment 1 (C94) added digraphs, and C99 is the first LangStandard that includes it.
  const auto match = match_punct(_cursor.rest(), _ctx.options().std >= LangStandard::C99);
  if (!match) return std::nullopt;
  _cursor.advance(match->second);
  return make_punct(match->first);
}

std::optional<Token> Lexer::lex_literal() {
  if (const auto match = match_encoding_prefix(_cursor.rest(), _ctx.options().std); !match) return std::nullopt;
  else if (match->quote == '"') return lex_string_literal(match->prefix_size, match->encoding);
  else return lex_character_constant(match->prefix_size, match->encoding);
}

Token Lexer::lex_string_literal(std::size_t prefix_size, LiteralEncoding enc) {
  const auto text = _cursor.rest();
  auto body = text.substr(prefix_size + 1);
  const auto value = read_string_value(body, enc, _ctx.layout(), *_text_arena);
  _cursor.advance(text.size() - body.size());
  if (!value) return make_invalid(value.error());
  return make_string(enc, *value);
}

Token Lexer::lex_character_constant(std::size_t prefix_size, LiteralEncoding enc) {
  const auto text = _cursor.rest();
  auto body = text.substr(prefix_size + 1);
  const auto value = read_char_value(body, enc, _ctx.layout());
  _cursor.advance(text.size() - body.size());
  if (!value) return make_invalid(value.error());
  return make_char(enc, *value);
}

std::vector<Token> lex_text(CompileContext &ctx, std::string_view text, bts::ObjectArena &text_arena) {
  Lexer lexer(ctx);
  lexer.open(text, text_arena);
  std::vector<Token> out;
  for (auto tok = lexer.lex_next(); !tok.is_eof(); tok = lexer.lex_next()) out.push_back(tok);
  return out;
}

std::optional<Token> lex_single_token(CompileContext &ctx, std::string_view text, bts::ObjectArena &text_arena) {
  Lexer lexer(ctx);
  lexer.open(text, text_arena);
  const auto first = lexer.lex_next();
  if (first.is_eof()) return std::nullopt;
  if (lexer.lex_next().is_eof()) return first;

  // Drain the input to report unterminated comments and intern later identifiers.
  while (!lexer.lex_next().is_eof()) {
  }
  return std::nullopt;
}

} // namespace pepp::tc::c
