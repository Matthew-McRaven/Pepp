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
#pragma once
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include "core/compile/lex/lexer_base.hpp"
#include "core/compile/lex/punct.hpp"
#include "core/compile/lex/token_buffer.hpp"
#include "core/langs/asmb/token.hpp"
#include "core/langs/expr/parser.hpp"
#include "core/text/escaping.hpp"

namespace pepp::tc::asmb {
class Context;

// Syntax choices that differ between the assemblers.
struct LexerOptions {
  bool allow_parens = false; // Lex ( and ) as punctuation rather than invalid tokens.
  std::string line_comment_leader = ";";
  // Applies to strings. Character constants always use TwoHexDigits.
  bits::NumericEscapes numeric_escapes = bits::NumericEscapes::TwoHexDigits;
};

class Lexer : public lex::LexerWithArena<Token> {
public:
  explicit Lexer(support::SeekableData &&data, LexerOptions options = LexerOptions{}, support::SourceFileID file = {});

  const LexerOptions &options() const noexcept { return _opts; }
  // Returns the next token, valid until release_tokens() frees it.
  Token *next_token();

private:
  // Lexes the next token without storing it, leaving storage to next_token().
  Token lex_token();
  Token lex_newline();
  Token lex_punct(lex::Punct kind);
  // Like take(), but omits delimiters from the token's text. Returns nullopt for a length of 0.
  std::optional<Token> take_delimited(lex::TokenCategory category, std::size_t length, std::size_t prefix_length,
                                      std::size_t suffix_length = 0);
  // Read a decimal or hexadecimal integer. A 0x without digits is Invalid. The cursor must be at a digit.
  Token lex_integer();
  // Read an identifier or a symbol declaration, or return nullopt if no name starts at the cursor.
  std::optional<Token> lex_name();
  // Read a line marker at column 0, or return nullopt if there is none.
  std::optional<Token> lex_line_marker();
  // Read a comment, omitting the leader from its text. The cursor must be at the leader.
  Token lex_comment();

  LexerOptions _opts;
};

using Tokens = lex::TokenBuffer<Token, Lexer>;

// Returns true if declarations and operands both accept the text as a symbol. Excludes local labels (e.g., .L1).
bool is_symbol_name(std::string_view text) noexcept;
// Consume a newline or the end of input, and return false without consuming anything if neither is next.
bool match_line_end(Tokens &tokens);
// Consume a line marker (e.g., # 7 "a.c" 1) and renumber the lines after it, or consume nothing and return false.
bool match_line_marker(Tokens &tokens, const Lexer &lexer, Context &ctx);
// True if the buffer holds unread tokens or the lexer holds unread text.
bool input_remains(const Tokens &tokens, const Lexer &lexer);
// The interval spanned by the tokens consumed since the last release().
support::LocationInterval matched_interval(const Tokens &tokens);

} // namespace pepp::tc::asmb
