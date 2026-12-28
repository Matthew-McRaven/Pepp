/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include "core/langs/asmb/asmb_lexer.hpp"
#include "core/compile/lex/literal_length.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb/expression_operand.hpp"
#include "core/langs/expr/lexer.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::lex {
namespace {
// Symbols use the same identifier set as expression operands.
constexpr auto symbols = expr::Options::Identifiers::Gas;

// Returns the length of the name at the start of the text, given the length of its prefix, or 0 for an empty prefix.
std::size_t name_length(std::string_view text, std::size_t head) noexcept {
  if (head == 0) return 0;
  while (const std::size_t part = expr::name_part_length(text.substr(head), symbols)) head += part;
  return head;
}

// Returns the length of the directive starting the text, or 0 if there is none.
std::size_t directive_length(std::string_view rest) noexcept {
  if (rest.size() < 2 || rest[0] != '.' || !bits::is_ascii_alpha(rest[1])) return 0;
  std::size_t len = 2;
  while (len < rest.size() && bits::is_ascii_ident(rest[len])) ++len;
  return len;
}

// Returns the length of the symbol declaration starting the text, including its trailing :, or 0 if there is none.
std::size_t symbol_length(std::string_view text, bool local) noexcept {
  const std::size_t head = local && text.starts_with(".L") ? 2 : expr::name_start_length(text, symbols);
  const std::size_t end = name_length(text, head);
  return end > 0 && end < text.size() && text[end] == ':' ? end + 1 : 0;
}

// Returns the length of the macro argument starting the text, including its leading \, or 0 if there is none.
std::size_t macro_argument_length(std::string_view rest) noexcept {
  if (rest.size() < 2 || rest[0] != '\\') return 0;
  if (rest.starts_with("\\()")) return 3;
  const char head = rest[1];
  if (!(bits::is_ascii_alpha(head) || head == '_' || head == '@' || head == '+')) return 0;
  std::size_t len = 2;
  while (len < rest.size() && (bits::is_ascii_ident(rest[len]) || rest[len] == '.')) ++len;
  return len;
}
} // namespace

bool is_symbol_name(std::string_view text) noexcept {
  return !text.empty() && name_length(text, expr::name_start_length(text, symbols)) == text.size();
}

AsmbLexer::AsmbLexer(support::SeekableData &&data, AsmbOptions options, support::SourceFileID file)
    : LexerWithArena(std::move(data), file), _opts(std::move(options)) {}

AsmbToken AsmbLexer::make_token(TokenCategory category, support::Location start, std::string_view text) const noexcept {
  AsmbToken tok;
  static_cast<TokenHeader &>(tok) = make_header(category, start, text);
  return tok;
}

template <typename Kind>
AsmbToken AsmbLexer::make_token(Kind kind, support::Location start, std::string_view text) const noexcept {
  if constexpr (std::is_same_v<Kind, AsmbPunct>) {
    AsmbToken tok = make_token(TokenCategory::Punct, start, text);
    tok.set_subcategory(kind);
    return tok;
  } else {
    return make_token(category_of(kind), start, text);
  }
}

AsmbToken *AsmbLexer::resume_after(support::SeekableData after, const support::SeekableData &start) {
  resume_at(std::move(after));
  return token_arena().make<AsmbToken>(
      make_token(AsmbCategory::ExpressionPlaceholder, start.location(), text_since(start)));
}

AsmbToken *AsmbLexer::next_token() { return token_arena().make<AsmbToken>(read_token()); }

std::size_t AsmbLexer::identifier_length(std::string_view rest) const noexcept {
  const bool at = _opts.allow_at_in_ident && rest.starts_with('@');
  return name_length(rest, at ? 1 : expr::name_start_length(rest, symbols));
}

AsmbToken AsmbLexer::read_token() {
  while (input_remains() && _cursor.peek() != '\n' && bits::is_ascii_space(_cursor.peek())) _cursor.skip(1);
  const auto start = _cursor.location();
  const auto rest = _cursor.rest();
  const auto token = [&](auto kind, std::size_t len, std::size_t drop_front = 0, std::size_t drop_back = 0) {
    _cursor.advance(len);
    const auto text = _cursor.select();
    return make_token(kind, start, text.substr(drop_front, text.size() - drop_front - drop_back));
  };

  AsmbToken ret;
  std::size_t len = 0;
  if (rest.empty()) ret = make_token(TokenCategory::Eof, start, {});
  else if (rest[0] == '\n') {
    _cursor.advance(1);
    _cursor.newline();
    ret = make_token(TokenCategory::Newline, start, _cursor.select());
  } else if (rest[0] == ',') ret = token(AsmbPunct::Comma, 1);
  else if (_opts.allow_parens && rest[0] == '(') ret = token(AsmbPunct::LParen, 1);
  else if (_opts.allow_parens && rest[0] == ')') ret = token(AsmbPunct::RParen, 1);
  else if ((len = macro_argument_length(rest)))
    ret = _opts.allow_macro_arguments ? token(AsmbCategory::MacroArgument, len, 1) : token(TokenCategory::Invalid, len);
  else if ((len = symbol_length(rest, _opts.allow_local_labels)))
    ret = token(AsmbCategory::SymbolDeclaration, len, 0, 1);
  else if ((len = identifier_length(rest))) ret = token(TokenCategory::Ident, len);
  else if ((len = directive_length(rest))) ret = token(AsmbCategory::Directive, len, 1);
  else if (rest[0] == '.') ret = token(TokenCategory::Invalid, 1);
  else if (rest.starts_with("0x") || rest.starts_with("0X")) {
    // 0x without digits is invalid.
    if ((len = bits::c_integer_length(rest)) == 2) ret = token(TokenCategory::Invalid, len);
    else {
      ret = token(TokenCategory::Int, len);
      ret.value = bits::saturating_u64(ret.text.substr(2), 16);
      ret.set_subcategory(bits::Radix::Hexadecimal);
    }
  } else if (bits::is_ascii_digit(rest[0])) {
    ret = token(TokenCategory::Int, bits::c_integer_length(rest));
    ret.value = bits::saturating_u64(ret.text, 10);
    ret.set_subcategory(bits::Radix::Decimal);
  } else if (rest.starts_with(_opts.line_comment_leader)) {
    const auto newline = rest.find('\n');
    ret = token(TokenCategory::Comment, newline == rest.npos ? rest.size() : newline, _opts.line_comment_leader.size());
  } else if ((len = char_constant_length(rest))) ret = token(TokenCategory::Char, len, 1, 1);
  else if ((len = string_constant_length(rest))) ret = token(TokenCategory::String, len, 1, 1);
  else ret = token(TokenCategory::Invalid, 1);
  _cursor.skip(0);
  return ret;
}

std::optional<AsmbToken> match(AsmbCursor &cursor, TokenCategory c) {
  if (cursor.peek().category != c) return std::nullopt;
  return cursor.advance();
}

std::optional<AsmbToken> match(AsmbCursor &cursor, AsmbPunct p) {
  if (!cursor.peek().is_punct(p)) return std::nullopt;
  return cursor.advance();
}

std::optional<AsmbToken> match(AsmbCursor &cursor, AsmbCategory kind) {
  if (!cursor.peek().is_category(kind)) return std::nullopt;
  return cursor.advance();
}

bool match_line_end(AsmbCursor &cursor) {
  if (!cursor.peek().ends_line()) return false;
  cursor.advance();
  return true;
}

bool match_line_marker(AsmbCursor &cursor, AsmbContext &ctx) {
  AsmbCursor::Checkpoint cp(cursor);
  const auto hash = match(cursor, TokenCategory::Invalid);
  if (!hash || hash->text != "#" || hash->location.span.lower().column != 0) return cp.rollback(), false;
  const auto number = match(cursor, TokenCategory::Int);
  if (!number) return cp.rollback(), false;
  const auto name = match(cursor, TokenCategory::String);
  if (!name) return cp.rollback(), false;
  while (match(cursor, TokenCategory::Int)) {
  }
  if (!match_line_end(cursor)) return cp.rollback(), false;
  // A macro expansion has no file to renumber.
  if (!hash->location.file) return true;
  const auto presumed_name = pepp::tc::parser::string_operand(ctx.arena(), name->text).bytes;
  const auto presumed_file = ctx.sources().find_or_add(std::string(presumed_name));
  const u32 next_line = hash->location.physical_line() + 1;
  ctx.line_directives().add(hash->location.file, next_line, static_cast<i64>(number->value) - next_line, presumed_file);
  return true;
}

void skip_to_line_end(AsmbCursor &cursor, bool before_comment) {
  while (!cursor.peek().ends_line() && !(before_comment && cursor.peek().category == TokenCategory::Comment))
    cursor.advance();
}

bool input_remains(const AsmbCursor &cursor, const AsmbLexer &lexer) {
  return !cursor.lookahead().empty() || lexer.input_remains();
}

support::LocationInterval matched_interval(const AsmbCursor &cursor) {
  const auto tokens = cursor.matched();
  if (tokens.empty()) return {};
  return {tokens.front()->location.span.lower(), tokens.back()->location.span.upper()};
}

} // namespace pepp::tc::lex
