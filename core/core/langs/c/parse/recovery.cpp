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
#include "core/langs/c/parse/recovery.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"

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

// Returns the closer that a missing-closer error expected, or nullopt for any other error.
std::optional<Punct> missing_closer(ParseErrorCode code) {
  switch (code) {
  case ParseErrorCode::ExpectedRightParen: return Punct::RParen;
  case ParseErrorCode::ExpectedRightBracket: return Punct::RBrack;
  default: return std::nullopt;
  }
}

// Returns true if a closer matching the open bracket appears before the next ';' or brace. Consumes nothing.
bool closes_within_declaration(ParserTokens &tokens, Punct closer) {
  ParserTokens::Savepoint lookahead(tokens);
  std::vector<Punct> closers{closer};
  bool ended = false;
  // Peeking pulls the next token from the preprocessor, so test ended first.
  while (!ended && !closers.empty() && !tokens.peek().is_eof()) {
    const Token &token = tokens.advance();
    ended = token.is_punct(Punct::Semi) || token.is_punct(Punct::LCurly) || token.is_punct(Punct::RCurly);
    track_brackets(token, closers);
  }
  lookahead.rollback();
  return closers.empty();
}

// A scan for the end of a failed declaration.
struct RecoveryScan {
  std::vector<Punct> closers;
  // True after a '*' or a member or enumerator list, and through any qualifiers that follow.
  bool before_declarator = false;
  // True after a ';' outside all braces. A declaration cannot continue past it inside '(' or '['.
  bool after_semicolon = false;
  // True while identifiers or an enum type specifier follow a tag keyword. A '{' then opens a member or enumerator list.
  bool after_tag_keyword = false;
  // True after the ':' of an enum type specifier outside all brackets, until a '{' or ';' ends it.
  bool in_enum_type_specifier = false;
  // True inside an outermost '{' that starts a member or enumerator list.
  bool in_member_list = false;

  // Returns true if the token starts the next declaration. Before a declarator, a qualifier or typedef name does not.
  // Inside '(' or '[', returns false unless the token follows a ';'.
  bool starts_next(const Token &token, const CompileContext &ctx, const ScopedSymbolTable &symbols) const {
    const auto keyword = specifier_keyword_at(token, ctx);
    if (!closers.empty() && !after_semicolon) return false;
    else if (keyword) return !before_declarator || !is_type_qualifier(*keyword);
    else return !before_declarator && typedef_type_at(token, symbols);
  }

  // Consume a token. Returns true at the end of the failed declaration.
  bool ends_after(const Token &token, const CompileContext &ctx) {
    const auto keyword = keyword_at(token, ctx);
    before_declarator = token.is_punct(Punct::Star) || (before_declarator && keyword && is_type_qualifier(*keyword));
    if (token.is_punct(Punct::LCurly) && closers.empty()) in_member_list = after_tag_keyword;
    in_enum_type_specifier =
        !token.is_punct(Punct::LCurly) && !token.is_punct(Punct::Semi) &&
        (in_enum_type_specifier || (after_tag_keyword && closers.empty() && token.is_punct(Punct::Colon)));
    after_tag_keyword = in_enum_type_specifier || keyword == Keyword::Struct || keyword == Keyword::Union ||
                        keyword == Keyword::Enum ||
                        (after_tag_keyword && !keyword && token.category == lex::TokenCategory::Ident);
    bool ended = track_brackets(token, closers);
    // A declarator, a qualifier or ';' may follow a member or enumerator list, so its '}' does not end the declaration.
    if (in_member_list && ended && token.is_punct(Punct::RCurly)) {
      in_member_list = false;
      ended = false;
      before_declarator = true;
    }
    after_semicolon = token.is_punct(Punct::Semi) && std::ranges::find(closers, Punct::RCurly) == closers.end();
    return ended;
  }
};

} // namespace

void recover_declaration(ParserTokens &tokens, const CompileContext &ctx, const ScopedSymbolTable &symbols,
                         ParseErrorCode code) {
  RecoveryScan scan;
  // Restore the open brackets and trailing '*' from the consumed tokens, none of which ends the declaration.
  for (const Token *token : tokens.matched()) scan.ends_after(*token, ctx);
  const auto closer = missing_closer(code);
  // A missing closer leaves its bracket open, and a ';' next ends a declaration or a member. Either way, drop the
  // brackets inside the innermost brace and any trailing '*'.
  if (closer || next_is(tokens, Punct::Semi)) {
    while (!scan.closers.empty() && scan.closers.back() != Punct::RCurly) scan.closers.pop_back();
    scan.before_declarator = false;
  }
  // Also expect the missing closer if it appears later in the declaration, so the loop skips past it.
  if (closer && closes_within_declaration(tokens, *closer)) scan.closers.push_back(*closer);
  bool ended = false;
  // Peeking pulls the next token from the preprocessor, so test ended first.
  while (!ended && !tokens.peek().is_eof() && !scan.starts_next(tokens.peek(), ctx, symbols))
    ended = scan.ends_after(tokens.advance(), ctx);
}

} // namespace pepp::tc::c
