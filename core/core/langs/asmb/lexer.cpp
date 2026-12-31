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

// Returns the length of the symbol declaration starting the text, including its trailing :, or 0 if there is none.
std::size_t symbol_length(std::string_view text) noexcept {
  // Treat a .L prefix as a GNU local label, not a directive.
  const std::size_t head = text.starts_with(".L") ? 2 : expr::name_start_length(text, symbols);
  const std::size_t end = name_length(text, head);
  return end > 0 && end < text.size() && text[end] == ':' ? end + 1 : 0;
}

// Returns the length of the identifier starting the text, or 0 if there is none. A macro's name may start with @.
std::size_t identifier_length(std::string_view rest) noexcept {
  return name_length(rest, rest.starts_with('@') ? 1 : expr::name_start_length(rest, symbols));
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

Token *Lexer::next_token() { return token_arena().make<Token>(lex_token()); }

Token Lexer::lex_token() {
  while (input_remains() && _cursor.peek() != '\n' && bits::is_ascii_space(_cursor.peek())) _cursor.skip(1);
  const auto start = _cursor.location();
  const auto rest = _cursor.rest();
  const auto token = [&](lex::TokenCategory category, std::size_t len, std::size_t drop_front = 0,
                         std::size_t drop_back = 0) {
    _cursor.advance(len);
    const auto text = _cursor.select();
    return make_token(category, start, text.substr(drop_front, text.size() - drop_front - drop_back));
  };
  const auto punct = [&](lex::Punct kind) {
    auto ret = token(lex::TokenCategory::Punctuator, 1);
    ret.set_subcategory(kind);
    return ret;
  };

  Token ret;
  std::size_t len = 0;
  if (rest.empty()) ret = make_token(lex::TokenCategory::Eof, start, {});
  else if (rest[0] == '\n') {
    _cursor.advance(1);
    _cursor.newline();
    ret = make_token(lex::TokenCategory::Newline, start, _cursor.select());
  } else if (rest[0] == ',') ret = punct(lex::Punct::Comma);
  else if (_opts.allow_parens && rest[0] == '(') ret = punct(lex::Punct::LParen);
  else if (_opts.allow_parens && rest[0] == ')') ret = punct(lex::Punct::RParen);
  else if ((len = macro_argument_length(rest))) ret = token(lex::category_of(Category::MacroArgument), len, 1);
  else if ((len = symbol_length(rest))) ret = token(lex::category_of(Category::SymbolDeclaration), len, 0, 1);
  else if ((len = identifier_length(rest))) ret = token(lex::TokenCategory::Identifier, len);
  else if ((len = directive_length(rest))) ret = token(lex::category_of(Category::Directive), len, 1);
  else if (rest[0] == '.') ret = token(lex::TokenCategory::Invalid, 1);
  else if (rest.starts_with("0x") || rest.starts_with("0X")) {
    // 0x without digits is invalid.
    if ((len = bits::c_integer_length(rest)) == 2) ret = token(lex::TokenCategory::Invalid, len);
    else {
      ret = token(lex::TokenCategory::IntegerConstant, len);
      ret.value = bits::saturating_u64(ret.text.substr(2), 16);
      ret.set_subcategory(bits::Radix::Hexadecimal);
    }
  } else if (bits::is_ascii_digit(rest[0])) {
    ret = token(lex::TokenCategory::IntegerConstant, bits::c_integer_length(rest));
    ret.value = bits::saturating_u64(ret.text, 10);
    ret.set_subcategory(bits::Radix::Decimal);
  } else if (const auto marker = start.column == 0 ? read_line_marker(rest, _opts.numeric_escapes) : std::nullopt;
             marker) {
    // Must precede comments, which start with # in RISC-V programs.
    ret = token(lex::category_of(Category::LineMarker), marker->length);
    ret.text = marker->file;
    ret.value = marker->line;
  } else if (rest.starts_with(_opts.line_comment_leader)) {
    const auto newline = rest.find('\n');
    ret = token(lex::TokenCategory::Comment, newline == rest.npos ? rest.size() : newline,
                _opts.line_comment_leader.size());
  } else if ((len = lex::char_constant_length(rest))) ret = token(lex::TokenCategory::CharacterConstant, len, 1, 1);
  else if ((len = lex::string_constant_length(rest, _opts.numeric_escapes)))
    ret = token(lex::TokenCategory::StringLiteral, len, 1, 1);
  else ret = token(lex::TokenCategory::Invalid, 1);
  _cursor.skip(0);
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

void skip_to_line_end(Tokens &tokens, bool before_comment) {
  while (!tokens.peek().ends_line() && !(before_comment && tokens.peek().category == lex::TokenCategory::Comment))
    tokens.advance();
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
