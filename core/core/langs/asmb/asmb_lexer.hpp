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
#include <vector>
#include "core/compile/lex/lexer_base.hpp"
#include "core/compile/lex/token_buffer.hpp"
#include "core/ds/alloc/object_arena.hpp"
#include "core/langs/asmb/asmb_tokens.hpp"
#include "core/langs/expr/parser.hpp"

namespace pepp::tc::lex {
// Syntax choices that differ between the assemblers.
struct AsmbOptions {
  bool allow_dot_in_ident = true;
  bool allow_parens = false;          // Lex ( and ) as punctuation rather than invalid tokens.
  bool allow_macro_arguments = false; // Macros arguments start with a backslash like \arg1
  bool allow_at_in_ident = false;     // Allow @ in identifiers, which is used for macros instantiations in Pep/10.
  bool allow_local_labels = false;    // Declare a GNU local label, .L<name>:, rather than lexing a dot command.
  std::string line_comment_leader = ";";
};

class AsmbLexer : public LexerBase {
public:
  explicit AsmbLexer(support::SeekableData &&data, AsmbOptions options = AsmbOptions{});

  // Returns the next token, valid until release_tokens() frees it.
  AsmbToken *next_token();
  // Resume lexing where a sub-parser stopped, and return a token for the text it consumed, valid until
  // release_tokens() frees it. The token keeps the expression read by the sub-parser.
  AsmbToken *resume_after(support::SeekableData after, support::Location start,
                          std::shared_ptr<const expr::Parsed> parsed);
  // Returns the expression kept by a token from resume_after().
  const std::shared_ptr<const expr::Parsed> &expression(const AsmbToken &placeholder) const;
  // Frees every token returned so far, and the expressions they keep. The cursor calls this once it holds none of them.
  void release_tokens() noexcept;

private:
  // Lexes the next token without storing it, leaving storage to next_token().
  AsmbToken read_token();
  AsmbToken make_token(TokenCategory category, support::Location start, std::string_view text) const noexcept;
  template <typename Kind>
  AsmbToken make_token(Kind kind, support::Location start, std::string_view text) const noexcept;
  // Returns the length of the identifier starting the text, or 0 if there is none.
  std::size_t identifier_length(std::string_view rest) const noexcept;

  AsmbOptions _opts;
  bts::ObjectArena _arena;
  // Indexed by AsmbToken::value of an ExpressionPlaceholder.
  std::vector<std::shared_ptr<const expr::Parsed>> _expressions;
};

using AsmbCursor = TokenBuffer<AsmbLexer, AsmbToken>;

// Consume and return the next token if it has the given category.
std::optional<AsmbToken> match(AsmbCursor &cursor, TokenCategory c);
std::optional<AsmbToken> match(AsmbCursor &cursor, AsmbPunct p);
std::optional<AsmbToken> match(AsmbCursor &cursor, AsmbCategory kind);
// Consume a newline or the end of input, and return false without consuming anything if neither is next.
bool match_line_end(AsmbCursor &cursor);
// Consume tokens up to the end of the line, or optionally up to a comment.
void skip_to_line_end(AsmbCursor &cursor, bool before_comment);
// True if the cursor holds unread tokens or the lexer holds unread text.
bool input_remains(const AsmbCursor &cursor, const AsmbLexer &lexer);
// The interval spanned by the tokens consumed since the last release().
support::LocationInterval matched_interval(const AsmbCursor &cursor);

} // namespace pepp::tc::lex
