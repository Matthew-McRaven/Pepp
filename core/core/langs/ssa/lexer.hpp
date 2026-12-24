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
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include "core/compile/lex/lexer_base.hpp"
#include "core/compile/lex/token_header.hpp"

namespace pepp::tc::ssa {

enum class Punct : u16 {
  LBrace,
  RBrace,
  LParen,
  RParen,
  LBrack,
  RBrack,
  Colon,
  Comma,
  Eq,
  Plus,
  Minus,
  Arrow,
  Dot3,
  LAngleBrace,
  RAngleBrace,
};

// A token kind specific to the IL. Except Keyword, each enumerator follows a production of the text form (e.g.,
// value-id).
enum class Category : u8 {
  Keyword = static_cast<u8>(lex::TokenCategory::FirstUser),
  ValueId,
  CaretId,
  SymbolRefId,
  TypeAlias,
  Float,
};

// A word with a fixed meaning in the grammar (e.g., define). Data types and operation names are not keywords.
enum class Keyword : u16 {
  Target,
  Form,
  Define,
  Declare,
  Attributes,
  Internal,
  Common,
  Global,
  Constant,
  Zeroinitializer,
  X,
  C,
  Undef,
};

// A token of the IL, whose text omits any sigil and surrounding quotes. An Int stores its value in two's complement.
struct Token : lex::TokenHeader {
  constexpr bool is_keyword(Keyword k) const noexcept {
    return is_category(Category::Keyword) && subcategory<Keyword>() == k;
  }
  constexpr Punct punct() const noexcept { return subcategory<Punct>(); }
  // Returns the text with its escapes decoded. The token must be a name or a string.
  std::string string_value() const;
};

static_assert(std::is_trivially_destructible_v<Token>);

// Returns the punctuation's characters (e.g., ->).
std::string_view to_string(Punct p) noexcept;
std::string_view to_string(Keyword k) noexcept;
// Returns the keyword with the given characters, or nullopt if there is none.
std::optional<Keyword> classify_keyword(std::string_view name) noexcept;
// Formats a token as Category(text) for diagnostics and tests.
std::string token_repr(const Token &tok);

// Returns true for an ASCII letter, digit, '_', '.' or '$'.
bool is_ident_char(char c) noexcept;

// Lexer for the text form of the IL. Skips ';' comments and all whitespace, including newlines.
class Lexer : public lex::LexerWithArena {
public:
  using lex::LexerWithArena::LexerWithArena;
  // Returns the next token, valid until release_tokens().
  Token *next_token();

private:
  void skip_blanks();
  // Lexes the token at the cursor. next_token() stores it.
  Token read_token();
  // Consume one token of a known length.
  Token take(lex::TokenCategory category, std::size_t length);
  Token take_punct(Punct kind, std::size_t length);
  // Consume an identifier or a keyword of the given length.
  Token take_word(std::size_t length);
  // Consume a decimal literal of the given length.
  Token take_int(std::size_t length);
  // Consume a string, or a quoted name if a sigil of the given length precedes the quote.
  Token take_string(std::size_t sigil_length);
  // Consume a sigil and the name after it, or return nullopt if no name follows.
  std::optional<Token> take_name(Category category, bool (*predicate)(char) noexcept);
};

} // namespace pepp::tc::ssa
