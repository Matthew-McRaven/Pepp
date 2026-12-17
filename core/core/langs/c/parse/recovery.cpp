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
  for (const Punct closer : {Punct::RParen, Punct::RBrack})
    if (code == missing_punct_code(closer)) return closer;
  return std::nullopt;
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

// The position of a RecoveryScan within the failed declaration.
// Other follows any token not listed below.
// BeforeDeclarator follows a '*' or an outermost '}' closing a list or initializer, and lasts through qualifiers.
// AfterSemicolon follows a ';' with no '{' open.
// BeforeFunctionBody follows a ')' or 'else' outside all brackets, or the ']' closing the outermost '[' after such a
// token (e.g., '[3]' or '[[x]]').
// InSquareBrackets starts at a '[' in BeforeFunctionBody and ends at the ']' closing it, or at a ';'.
// InEnumTypeSpecifier follows a ':' outside all brackets, and lasts through keywords and parentheses.
// InFunctionBody starts at a '{' in BeforeFunctionBody and lasts until the body's '}', which ends the declaration.
enum class RecoveryState : u8 {
  Other,
  BeforeDeclarator,
  AfterSemicolon,
  BeforeFunctionBody,
  InSquareBrackets,
  InEnumTypeSpecifier,
  InFunctionBody
};

// A scan for the end of a failed declaration or block item.
struct RecoveryScan {
  // One closer per open bracket, innermost last.
  std::vector<Punct> closers;
  RecoveryState state = RecoveryState::Other;
  // Set by an '=' outside all brackets, and cleared by the next ';'. No '=' precedes a function body (C23 6.9.1p1).
  bool has_initializer = false;

  // Returns true if the token starts the next declaration. Before a declarator, a qualifier or typedef name does not.
  // Inside '(' or '[', returns false unless the token follows a ';'.
  bool starts_next(const Token &token, const CompileContext &ctx, const ScopedSymbolTable &symbols) const {
    const auto keyword = specifier_keyword_at(token, ctx);
    if (!closers.empty() && state != RecoveryState::AfterSemicolon) return false;
    else if (keyword) return state != RecoveryState::BeforeDeclarator || !is_type_qualifier(*keyword);
    else return state != RecoveryState::BeforeDeclarator && typedef_type_at(token, symbols);
  }

  bool in_braces() const { return std::ranges::find(closers, Punct::RCurly) != closers.end(); }

  // Returns true if the token is the '}' closing the enclosing block.
  bool closes_block(const Token &token, const ScopedSymbolTable &symbols) const {
    return !symbols.at_file_scope() && token.is_punct(Punct::RCurly) && !in_braces();
  }

  // Returns the state after a token. Callers must update the closers for the token first.
  RecoveryState next_state(const Token &token, const CompileContext &ctx) const {
    using enum RecoveryState;
    const auto keyword = keyword_at(token, ctx);
    const bool is_qualifier = keyword && is_type_qualifier(*keyword);
    const bool in_parentheses = token.is_punct(Punct::RParen) || (!closers.empty() && closers.back() == Punct::RParen);
    // Only the body's '}' empties the closers.
    if (state == InFunctionBody) return closers.empty() ? Other : InFunctionBody;
    // Brackets after a parameter list belong to the function's declarator (e.g., 'int (*f(void))[3]'). The cases below
    // take a ';', so that the next declaration may start after an unclosed '['.
    else if (state == InSquareBrackets && !token.is_punct(Punct::Semi))
      return closers.empty() ? BeforeFunctionBody : InSquareBrackets;
    // A function body follows its declarator (C23 6.9.1p1). After an '=', a '{' following a ')' starts a compound
    // literal instead (C23 6.5.2.5p1).
    else if (state == BeforeFunctionBody && token.is_punct(Punct::LCurly) && !has_initializer) return InFunctionBody;
    else if (state == BeforeFunctionBody && token.is_punct(Punct::LBrack)) return InSquareBrackets;
    // The '{' of an enumerator list may follow a ')' (e.g., 'enum E : _BitInt(8) {').
    else if ((state == InEnumTypeSpecifier && (keyword || in_parentheses)) ||
             (token.is_punct(Punct::Colon) && closers.empty()))
      return InEnumTypeSpecifier;
    else if (token.is_punct(Punct::Star) || (token.is_punct(Punct::RCurly) && closers.empty())) return BeforeDeclarator;
    else if (state == BeforeDeclarator && is_qualifier) return BeforeDeclarator;
    // Treat 'else' like ')', since the '}' of a block after it ends the failed statement.
    else if ((token.is_punct(Punct::RParen) || keyword == Keyword::Else) && closers.empty()) return BeforeFunctionBody;
    else if (token.is_punct(Punct::Semi) && !in_braces()) return AfterSemicolon;
    else return Other;
  }

  // Consume a token. Returns true at the end of the failed declaration.
  bool ends_after(const Token &token, const CompileContext &ctx) {
    const bool in_brackets = !closers.empty();
    const bool ended = track_brackets(token, closers);
    if (token.is_punct(Punct::Semi)) has_initializer = false;
    else if (closers.empty() && token.is_punct(Punct::Eq)) has_initializer = true;
    state = next_state(token, ctx);
    // More of the declaration follows the '}' closing a list or initializer. A stray '}' closes nothing and ends it.
    return ended && !(in_brackets && state == RecoveryState::BeforeDeclarator);
  }
};

} // namespace

void recover_declaration(ParserTokens &tokens, std::span<Token *const> consumed, const CompileContext &ctx,
                         const ScopedSymbolTable &symbols, ParseErrorCode code) {
  RecoveryScan scan;
  // Replay the consumed tokens to rebuild the scan's state. Continue past a ';' or '}' that precedes an 'else'.
  for (const Token *token : consumed) scan.ends_after(*token, ctx);
  const auto closer = missing_closer(code);
  // A missing closer leaves its bracket open, and a ';' next ends a declaration or a member. Either way, drop the
  // brackets inside the innermost brace and leave BeforeDeclarator.
  if (closer || next_is(tokens, Punct::Semi)) {
    while (!scan.closers.empty() && scan.closers.back() != Punct::RCurly) scan.closers.pop_back();
    if (scan.state == RecoveryState::BeforeDeclarator) scan.state = RecoveryState::Other;
  }
  // Also expect the missing closer if it appears later in the declaration, so the loop skips past it.
  if (closer && closes_within_declaration(tokens, *closer)) scan.closers.push_back(*closer);
  bool ended = false;
  // An 'else' after the end belongs to the failed 'if' statement (C23 6.8.4p1). Peeking pulls the next token from the
  // preprocessor, so peek past the end only at block scope, where an 'else' can follow.
  while ((!ended || (!symbols.at_file_scope() && keyword_at(tokens.peek(), ctx) == Keyword::Else)) &&
         !tokens.peek().is_eof() && !scan.closes_block(tokens.peek(), symbols) &&
         !scan.starts_next(tokens.peek(), ctx, symbols))
    ended = scan.ends_after(tokens.advance(), ctx);
}

} // namespace pepp::tc::c
