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
#include <string>
#include <string_view>
#include "core/compile/lex/lexer_base.hpp"
#include "core/compile/lex/punct.hpp"
#include "core/compile/lex/token_buffer.hpp"
#include "core/langs/asmb/asmb_tokens.hpp"
#include "core/langs/expr/parser.hpp"

namespace pepp::tc {
class AsmbContext;
} // namespace pepp::tc

namespace pepp::tc::lex {
// Syntax choices that differ between the assemblers.
struct AsmbOptions {
  bool allow_parens = false; // Lex ( and ) as punctuation rather than invalid tokens.
  std::string line_comment_leader = ";";
};

class AsmbLexer : public LexerWithArena<AsmbToken> {
public:
  explicit AsmbLexer(support::SeekableData &&data, AsmbOptions options = AsmbOptions{},
                     support::SourceFileID file = {});

  // Returns the next token, valid until release_tokens() frees it.
  AsmbToken *next_token();

private:
  // Lexes the next token without storing it, leaving storage to next_token().
  AsmbToken read_token();

  AsmbOptions _opts;
};

using AsmbCursor = TokenBuffer<AsmbToken, AsmbLexer>;

// Returns true if declarations and operands both accept the text as a symbol. Excludes local labels (e.g., .L1).
bool is_symbol_name(std::string_view text) noexcept;
// Consume a newline or the end of input, and return false without consuming anything if neither is next.
bool match_line_end(AsmbCursor &cursor);
// Consume a line marker (e.g., # 7 "a.c" 1) and renumber the lines after it, or consume nothing and return false.
bool match_line_marker(AsmbCursor &cursor, AsmbContext &ctx);
// Consume tokens up to the end of the line, or optionally up to a comment.
void skip_to_line_end(AsmbCursor &cursor, bool before_comment);
// True if the cursor holds unread tokens or the lexer holds unread text.
bool input_remains(const AsmbCursor &cursor, const AsmbLexer &lexer);
// The interval spanned by the tokens consumed since the last release().
support::LocationInterval matched_interval(const AsmbCursor &cursor);

} // namespace pepp::tc::lex
