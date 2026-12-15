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

#include <algorithm>
#include <vector>
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/declaration_specifiers.hpp"
#include "core/langs/c/parse/recovery.hpp"

namespace pepp::tc::c {

namespace {

// Update the open brackets. Returns true if the token is a ';' or '}' outside all brackets.
bool track_brackets(const Token &token, std::vector<Punct> &closers) {
  if (token.category != lex::TokenCategory::Punct) return false;
  switch (const auto punct = token.punct()) {
  case Punct::LParen: closers.push_back(Punct::RParen); return false;
  case Punct::LBrack: closers.push_back(Punct::RBrack); return false;
  case Punct::LCurly: closers.push_back(Punct::RCurly); return false;
  case Punct::RParen:
  case Punct::RBrack:
  case Punct::RCurly:
    if (const auto match = std::find(closers.rbegin(), closers.rend(), punct); match != closers.rend())
      closers.erase(match.base() - 1, closers.end());
    return closers.empty() && punct == Punct::RCurly;
  case Punct::Semi: return closers.empty();
  default: return false;
  }
}

// A scan for the end of a failed declaration.
struct RecoveryScan {
  std::vector<Punct> closers;
  bool after_pointer = false;

  // Returns true if the token starts the next declaration. After '*', a qualifier or typedef name does not.
  bool starts_next(const Token &token, const CompileContext &ctx, const ScopedSymbolTable &symbols) const {
    const auto keyword = specifier_keyword_at(token, ctx);
    if (!closers.empty()) return false;
    else if (keyword) return !after_pointer || !is_type_qualifier(*keyword);
    else return !after_pointer && typedef_type_at(token, symbols);
  }

  // Consume a token. Returns true at the end of the failed declaration.
  bool ends_after(const Token &token, const CompileContext &ctx) {
    const auto keyword = keyword_at(token, ctx);
    after_pointer = token.is_punct(Punct::Star) || (after_pointer && keyword && is_type_qualifier(*keyword));
    return track_brackets(token, closers);
  }
};

} // namespace

void recover_declaration(ParserTokens &tokens, const CompileContext &ctx, const ScopedSymbolTable &symbols,
                         ParseErrorCode code) {
  RecoveryScan scan;
  // Restore the open brackets and trailing '*' from the consumed tokens, none of which ends the declaration.
  // Skip this after a missing closer (whose bracket never closes) and before a ';' (which ends the declaration).
  if (code != ParseErrorCode::ExpectedRightParen && code != ParseErrorCode::ExpectedRightBracket &&
      !next_is(tokens, Punct::Semi))
    for (const Token *token : tokens.matched()) scan.ends_after(*token, ctx);
  bool ended = false;
  // Peeking pulls the next token from the preprocessor, so test ended first.
  while (!ended && !tokens.peek().is_eof() && !scan.starts_next(tokens.peek(), ctx, symbols))
    ended = scan.ends_after(tokens.advance(), ctx);
}

} // namespace pepp::tc::c
