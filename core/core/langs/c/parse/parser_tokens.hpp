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
#include <stdexcept>
#include <utility>
#include <vector>
#include "core/compile/lex/token_buffer.hpp"
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/pragma_pack.hpp"
#include "core/langs/c/pp/preproc.hpp"

namespace pepp::tc::c {

// A token source that applies #pragma pack when the parser fetches it and drops every retained pragma.
// The parser recognizes no other pragma (C23 6.10.7p1).
class PragmaFilter {
public:
  PragmaFilter(Preprocessor &preprocessor, CompileContext &ctx, AlignPackStack &pack)
      : _preprocessor(preprocessor), _ctx(ctx), _pack(pack) {}

  Token *next_token() {
    Token *token = _preprocessor.next_token();
    while (token->has_flag(TokenFlag::Pragma)) {
      // A pragma runs from its '#' to the next token that lacks the Pragma flag or begins a line with '#'.
      _line.clear();
      do {
        _line.push_back(*token);
        token = _preprocessor.next_token();
      } while (token->has_flag(TokenFlag::Pragma) && !token->is_hash_at_bol());
      apply_pragma(_pack, _ctx, _line);
    }
    return token;
  }
  void release_tokens() { _preprocessor.release_tokens(); }

private:
  Preprocessor &_preprocessor;
  CompileContext &_ctx;
  AlignPackStack &_pack;
  std::vector<Token> _line;
};

using Cursor = lex::TokenBuffer<Token, PragmaFilter>;

// Pass only expanded tokens, since keywords may be macro names.
inline std::optional<Keyword> keyword_at(const Token &token, const CompileContext &ctx) {
  if (token.category != lex::TokenCategory::Identifier) return std::nullopt;
  else return ctx.keywords().classify(token.ident_id(), ctx.options());
}

// Returns true if the next token is the given punctuator and has no preprocessing diagnostic.
inline bool next_is(Cursor &tokens, Punct punct) {
  const auto &token = tokens.peek();
  return token.is_punct(punct) && !token.has_flag(TokenFlag::Diagnosed);
}

// Returns an error for syntax missing just past the last consumed token, which must exist.
inline ParseError missing_syntax(ParseErrorCode code, const Cursor &tokens) {
  return missing_syntax(code, site_after_token(*tokens.matched().back()));
}

// Returns an error for syntax missing at the next token, or just past the last consumed token at EOF.
inline ParseError missing_syntax_at_next(ParseErrorCode code, Cursor &tokens) {
  return tokens.peek().is_eof() ? missing_syntax(code, tokens) : missing_syntax(code, tokens.peek());
}

// Returns an error located at the token and quoting its text.
inline ParseError error_at(ParseErrorCode code, const Token &token) { return {code, token, token.text}; }

// Returns an error located at the token and quoting its text, with a note at an earlier declaration.
inline ParseError error_at(ParseErrorCode code, const Token &token, SourceSite previous_site) {
  return {code, token, token.text, previous_site};
}

// Consume the punctuator and return its token. Return null if it is missing.
inline const Token *match(Cursor &tokens, Punct punct) { return next_is(tokens, punct) ? &tokens.advance() : nullptr; }

// Consume any ',' and return true if a list item follows it. Return false for a trailing ',' before a '}'.
inline bool match_separator(Cursor &tokens) { return match(tokens, Punct::Comma) && !next_is(tokens, Punct::RBrace); }

// The punctuators required by expect_punct, each paired with the code for its absence.
inline constexpr std::pair<Punct, ParseErrorCode> missing_punct_codes[] = {
    {Punct::Colon, ParseErrorCode::ExpectedColon},       {Punct::Comma, ParseErrorCode::ExpectedComma},
    {Punct::LParen, ParseErrorCode::ExpectedLeftParen},  {Punct::RBrack, ParseErrorCode::ExpectedRightBracket},
    {Punct::RBrace, ParseErrorCode::ExpectedRightBrace}, {Punct::RParen, ParseErrorCode::ExpectedRightParen},
    {Punct::Semi, ParseErrorCode::ExpectedSemicolon},
};

// Returns the code for a missing punctuator. Throws std::logic_error for one outside the table.
inline ParseErrorCode missing_punct_code(Punct punct) {
  for (const auto &[required, code] : missing_punct_codes)
    if (required == punct) return code;
  throw std::logic_error("missing_punct_code: no error code for the punctuator");
}

// Consume the punctuator. If it is missing, throw and leave the next token for recovery.
inline void expect_punct(Cursor &tokens, Punct punct) {
  if (!match(tokens, punct)) throw missing_syntax(missing_punct_code(punct), tokens);
}

// '(' <item> ')'
// Returns the parsed <item>.
template <class Parse> auto parse_parenthesized(Cursor &tokens, Parse parse) {
  expect_punct(tokens, Punct::LParen);
  auto item = parse();
  expect_punct(tokens, Punct::RParen);
  return item;
}

// Returns true if the next token is a non-keyword identifier without a preprocessing diagnostic.
inline bool next_is_name(Cursor &tokens, const CompileContext &ctx) {
  const auto &token = tokens.peek();
  return token.category == lex::TokenCategory::Identifier && !token.has_flag(TokenFlag::Diagnosed) &&
         !keyword_at(token, ctx);
}

// Returns true if the next two tokens are a name and the punctuator. Consumes nothing.
inline bool next_is_name_then(Cursor &tokens, const CompileContext &ctx, Punct punct) {
  if (!next_is_name(tokens, ctx)) return false;
  Cursor::Savepoint lookahead(tokens);
  tokens.advance();
  const bool follows = next_is(tokens, punct);
  lookahead.rollback();
  return follows;
}

// Returns true if the next token is an #embed resource without a preprocessing diagnostic.
inline bool next_is_embed(Cursor &tokens) {
  const auto &token = tokens.peek();
  return token.is_category(Category::Embed) && !token.has_flag(TokenFlag::Diagnosed);
}

// Read a non-keyword identifier. At EOF, place the error after the preceding token.
inline Token expect_name(Cursor &tokens, const CompileContext &ctx) {
  if (next_is_name(tokens, ctx)) return tokens.advance();
  else throw missing_syntax_at_next(ParseErrorCode::ExpectedName, tokens);
}

} // namespace pepp::tc::c
