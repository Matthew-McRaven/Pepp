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
#include "core/langs/asmb/lexer.hpp"
#include <algorithm>
#include "core/compile/lex/literal_length.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb/expression_operand.hpp"
#include "core/langs/expr/lexer.hpp"
#include "core/text/ascii.hpp"
#include "core/text/escaping.hpp"
#include "core/text/numbers.hpp"

namespace pepp::tc::asmb {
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

// Returns the length of the symbol declaration whose name ends at the offset, or 0 if no : is there.
std::size_t declaration_length(std::string_view text, std::size_t name_end) noexcept {
  return text.substr(name_end).starts_with(':') ? name_end + 1 : 0;
}

// Returns the length of the local label starting the text, including its :, or 0 if there is none.
std::size_t local_label_length(std::string_view text) noexcept {
  return text.starts_with(".L") ? declaration_length(text, name_length(text, 2)) : 0;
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

// Consumes the blanks starting the text.
void skip_blanks(std::string_view &text) noexcept {
  while (!text.empty() && (text[0] == ' ' || text[0] == '\t')) text.remove_prefix(1);
}

struct LineMarker {
  u64 line;
  std::string_view file; // Without its quotes.
  std::size_t length;
};
// Returns the line marker starting the text, or nullopt if there is none.
std::optional<LineMarker> read_line_marker(std::string_view text, bits::NumericEscapes numeric) noexcept {
  if (!text.starts_with('#')) return std::nullopt;
  auto rest = text.substr(1);
  const auto consume = [&rest](std::size_t length) {
    const auto ret = rest.substr(0, length);
    rest.remove_prefix(length);
    skip_blanks(rest);
    return ret;
  };
  skip_blanks(rest);
  if (rest.empty() || !bits::is_ascii_digit(rest[0])) return std::nullopt;
  const u64 line = bits::saturating_u64(consume(bits::c_integer_length(rest)), 10);
  const auto file = consume(lex::string_constant_length(rest, numeric));
  if (file.empty()) return std::nullopt;
  // The assembler ignores the flags after the name.
  while (!rest.empty() && bits::is_ascii_digit(rest[0])) consume(bits::c_integer_length(rest));
  if (!rest.empty() && rest[0] != '\n' && rest[0] != '\r') return std::nullopt;
  return LineMarker{line, file.substr(1, file.size() - 2), text.size() - rest.size()};
}
} // namespace

bool is_symbol_name(std::string_view text) noexcept {
  return !text.empty() && name_length(text, expr::name_start_length(text, symbols)) == text.size();
}

Lexer::Lexer(support::SeekableData &&data, LexerOptions options, support::SourceFileID file)
    : LexerWithArena(std::move(data), file), _opts(std::move(options)) {}

Token *Lexer::next_token() {
  auto *ret = token_arena().make<Token>(lex_token());
  _cursor.skip(0);
  return ret;
}

Token Lexer::lex_token() {
  while (input_remains() && _cursor.peek() != '\n' && bits::is_ascii_space(_cursor.peek())) _cursor.skip(1);
  const auto rest = _cursor.rest();
  if (rest.empty()) return make_token(lex::TokenCategory::Eof, _cursor.location(), {});

  switch (rest.front()) {
  case '\n': return lex_newline();
  case ',': return lex_punct(lex::Punct::Comma);
  case '(':
    if (_opts.allow_parens) return lex_punct(lex::Punct::LParen);
    break;
  case ')':
    if (_opts.allow_parens) return lex_punct(lex::Punct::RParen);
    break;
  case '\\':
    if (const auto argument = take_delimited(lex::category_of(Category::MacroArgument), macro_argument_length(rest), 1))
      return *argument;
    break;
  case '.':
    // Must precede directives, since .L1: is a local label.
    if (const auto label =
            take_delimited(lex::category_of(Category::SymbolDeclaration), local_label_length(rest), 0, 1))
      return *label;
    else if (const auto directive = take_delimited(lex::category_of(Category::Directive), directive_length(rest), 1))
      return *directive;
    break;
  case '\'':
    if (const auto character =
            take_delimited(lex::TokenCategory::CharacterConstant, lex::char_constant_length(rest), 1, 1))
      return *character;
    break;
  case '"':
    if (const auto string = take_delimited(lex::TokenCategory::StringLiteral,
                                           lex::string_constant_length(rest, _opts.numeric_escapes), 1, 1))
      return *string;
    break;
  default: break;
  }

  if (bits::is_ascii_digit(rest.front())) return lex_integer();
  else if (const auto name = lex_name()) return *name;
  // Must precede comments, which start with # in RISC-V programs.
  else if (const auto marker = lex_line_marker()) return *marker;
  else if (rest.starts_with(_opts.line_comment_leader)) return lex_comment();
  else return take(lex::TokenCategory::Invalid, 1);
}

Token Lexer::lex_newline() {
  const auto start = _cursor.location();
  _cursor.advance(1);
  // make_token() ends the span at the cursor, so move to the next row first.
  _cursor.newline();
  return make_token(lex::TokenCategory::Newline, start, _cursor.select());
}

Token Lexer::lex_punct(lex::Punct kind) {
  auto ret = take(lex::TokenCategory::Punctuator, 1);
  ret.set_subcategory(kind);
  return ret;
}

std::optional<Token> Lexer::take_delimited(lex::TokenCategory category, std::size_t length, std::size_t prefix_length,
                                           std::size_t suffix_length) {
  if (length == 0) return std::nullopt;
  auto ret = take(category, length);
  ret.text.remove_prefix(prefix_length);
  ret.text.remove_suffix(suffix_length);
  return ret;
}

Token Lexer::lex_integer() {
  const auto rest = _cursor.rest();
  const bool hex = rest.starts_with("0x") || rest.starts_with("0X");
  const auto radix = hex ? bits::Radix::Hexadecimal : bits::Radix::Decimal;
  const auto length = bits::c_integer_length(rest);
  if (hex && length == 2) return take(lex::TokenCategory::Invalid, length);
  auto ret = take(lex::TokenCategory::IntegerConstant, length);
  ret.value = bits::saturating_u64(ret.text.substr(hex ? 2 : 0), bits::base_of(radix));
  ret.set_subcategory(radix);
  return ret;
}

std::optional<Token> Lexer::lex_name() {
  const auto rest = _cursor.rest();
  // A name starting with @ is a macro's name, never a symbol declaration.
  const bool is_macro_name = rest.starts_with('@');
  const auto end = name_length(rest, is_macro_name ? 1 : expr::name_start_length(rest, symbols));
  if (end == 0) return std::nullopt;
  else if (const auto length = is_macro_name ? 0 : declaration_length(rest, end))
    return take_delimited(lex::category_of(Category::SymbolDeclaration), length, 0, 1);
  else return take(lex::TokenCategory::Identifier, end);
}

std::optional<Token> Lexer::lex_line_marker() {
  if (_cursor.location().column != 0) return std::nullopt;
  const auto marker = read_line_marker(_cursor.rest(), _opts.numeric_escapes);
  if (!marker) return std::nullopt;
  auto ret = take(lex::category_of(Category::LineMarker), marker->length);
  ret.text = marker->file;
  ret.value = marker->line;
  return ret;
}

Token Lexer::lex_comment() {
  const auto rest = _cursor.rest();
  auto ret = take(lex::TokenCategory::Comment, std::min(rest.find('\n'), rest.size()));
  ret.text.remove_prefix(_opts.line_comment_leader.size());
  return ret;
}

bool match_line_end(Tokens &tokens) {
  if (!tokens.peek().ends_line()) return false;
  tokens.advance();
  return true;
}

bool match_line_marker(Tokens &tokens, const Lexer &lexer, Context &ctx) {
  Tokens::Mark mark(tokens);
  const auto marker = match(tokens, Category::LineMarker);
  if (!marker) return false;
  match_line_end(tokens);
  // A macro expansion has no file to renumber.
  if (!marker->location.file) return true;
  const auto presumed_name = string_operand(ctx.arena(), marker->text, lexer.options().numeric_escapes).bytes;
  const auto presumed_file = ctx.sources().find_or_add(std::string(presumed_name));
  ctx.line_directives().add(marker->location.file, marker->location.physical_line() + 1,
                            {presumed_file, static_cast<u32>(marker->value)});
  return true;
}

bool input_remains(const Tokens &tokens, const Lexer &lexer) {
  return !tokens.lookahead().empty() || lexer.input_remains();
}

support::LocationInterval matched_interval(const Tokens &tokens) {
  const auto matched = tokens.matched();
  if (matched.empty()) return {};
  return {matched.front()->location.span.lower(), matched.back()->location.span.upper()};
}

} // namespace pepp::tc::asmb
