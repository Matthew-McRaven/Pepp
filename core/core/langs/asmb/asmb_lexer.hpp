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
#include <map>
#include <optional>
#include <string>
#include "core/compile/lex/lexer_base.hpp"
#include "core/compile/lex/token_cursor.hpp"
#include "core/langs/asmb/asmb_tokens.hpp"

namespace pepp::tc::lex {
struct AsmbOptions {
  bool allow_dot_in_ident = true;
  bool allow_parens = false;          // Tokenize ( and ) as literals rather than invalid tokens.
  bool allow_macro_arguments = false; // Macros arguments start with a backslash like \arg1
  bool allow_at_in_ident = false;     // Allow @ in identifiers, which is used for macros instantiations in Pep/10.
  bool allow_local_labels = false;    // Declare a GNU local label, .L<name>:, rather than lexing a dot command.
  std::string line_comment_leader = ";";
};

class AsmbLexer : public LexerBase {
public:
  explicit AsmbLexer(support::SeekableData &&data, AsmbOptions options = AsmbOptions{});

  AsmbToken next_token();
  // Provide a string view between two locations.
  // Only works for already-parsed locations. If interval outside of parsed text, will return empty stringview.
  std::string_view view(support::LocationInterval loc) const;
  // Resume lexing at after, the end of the text a sub-parser read from start. Returns a token standing in for that
  // text.
  AsmbToken resume_after(support::SeekableData after, support::Location start);

private:
  AsmbToken make_token(TokenCategory category, support::Location start, std::string_view text) const noexcept;
  template <typename Kind>
  AsmbToken make_token(Kind kind, support::Location start, std::string_view text) const noexcept;
  // Length of the identifier at the start of rest, or 0 if there is none.
  std::size_t identifier_length(std::string_view rest) const noexcept;

  AsmbOptions _opts;
  // Not needed in base lexer since we only need it to support macros/conditionals.
  std::map<decltype(support::Location::row), size_t> _row_to_streampos;
};

using AsmbCursor = TokenCursor<AsmbLexer, AsmbToken>;

// Consumes and returns the next token if it has category c.
std::optional<AsmbToken> match(AsmbCursor &cursor, TokenCategory c);
std::optional<AsmbToken> match(AsmbCursor &cursor, AsmbPunct p);
std::optional<AsmbToken> match(AsmbCursor &cursor, AsmbCategory kind);
// Consume a newline or the end of input. Returns false, consuming nothing, if neither is next.
bool match_line_end(AsmbCursor &cursor);
// Consumes tokens up to the end of the line. If before_comment, also stops at a comment.
void skip_to_line_end(AsmbCursor &cursor, bool before_comment);
// True if the cursor holds unread tokens or the lexer holds unread text.
bool input_remains(const AsmbCursor &cursor, const AsmbLexer &lexer);
// The interval spanned by the tokens consumed since the cursor last reclaimed them.
support::LocationInterval matched_interval(const AsmbCursor &cursor);

} // namespace pepp::tc::lex
