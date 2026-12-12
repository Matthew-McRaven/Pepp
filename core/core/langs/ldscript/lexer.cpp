/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "core/langs/ldscript/lexer.hpp"
#include <utility>
#include "core/math/bitmanip/strings.hpp"
#include "fmt/format.h"

namespace pepp::tc::ldscript {
namespace {

// Character set for unquoted names. Excludes = and : so that x=1 and .text: lex without spaces.
bool is_ident_char(char c) noexcept {
  if (bits::is_ascii_ident(c)) return true;
  switch (c) {
  case '.':
  case '$':
  case '/':
  case '\\':
  case '~':
  case '+':
  case '-':
  case '[':
  case ']':
  case '*':
  case '?':
  case '!':
  case '^': return true;
  default: return false;
  }
}

std::optional<std::pair<Punct, std::size_t>> match_punct(std::string_view rest) noexcept {
  if (rest.empty()) return std::nullopt;
  // Match assignment operators before names, since * and - are in the identifier character set.
  if (rest.starts_with("<<=")) return {{Punct::ShlEq, 3}};
  if (rest.starts_with(">>=")) return {{Punct::ShrEq, 3}};
  if (rest.size() >= 2 && rest[1] == '=') {
    switch (rest[0]) {
    case '+': return {{Punct::PlusEq, 2}};
    case '-': return {{Punct::MinusEq, 2}};
    case '*': return {{Punct::StarEq, 2}};
    case '/': return {{Punct::SlashEq, 2}};
    case '&': return {{Punct::AmpEq, 2}};
    case '|': return {{Punct::PipeEq, 2}};
    default: break;
    }
  }
  switch (rest[0]) {
  case '=': return {{Punct::Eq, 1}};
  case '{': return {{Punct::LBrace, 1}};
  case '}': return {{Punct::RBrace, 1}};
  case '(': return {{Punct::LParen, 1}};
  case ')': return {{Punct::RParen, 1}};
  case ';': return {{Punct::Semi, 1}};
  case ':': return {{Punct::Colon, 1}};
  case ',': return {{Punct::Comma, 1}};
  default: return std::nullopt;
  }
}

} // namespace

std::string_view to_string(Punct p) noexcept {
  switch (p) {
  case Punct::LBrace: return "{";
  case Punct::RBrace: return "}";
  case Punct::LParen: return "(";
  case Punct::RParen: return ")";
  case Punct::Semi: return ";";
  case Punct::Colon: return ":";
  case Punct::Comma: return ",";
  case Punct::Eq: return "=";
  case Punct::PlusEq: return "+=";
  case Punct::MinusEq: return "-=";
  case Punct::StarEq: return "*=";
  case Punct::SlashEq: return "/=";
  case Punct::AmpEq: return "&=";
  case Punct::PipeEq: return "|=";
  case Punct::ShlEq: return "<<=";
  case Punct::ShrEq: return ">>=";
  }
  return {};
}

std::string token_repr(const Token &tok) {
  using lex::TokenCategory;
  switch (tok.category) {
  case TokenCategory::Eof: return "EoF()";
  case TokenCategory::Ident: return fmt::format("Identifier({})", tok.text);
  case TokenCategory::String: return fmt::format("StringConstant({})", tok.text);
  case TokenCategory::Punct: return fmt::format("Literal({})", tok.text);
  case lex::category_of(Category::ExpressionPlaceholder): return fmt::format("ExpressionPlaceholder({})", tok.text);
  case TokenCategory::Comment:
    return tok.comment_kind() == CommentKind::Line ? fmt::format("InlineComment({})", tok.text)
                                                   : fmt::format("BlockComment({})", tok.text);
  default: return fmt::format("Invalid({})", tok.text);
  }
}

bool is_unquoted_identifier(std::string_view text) {
  if (text.empty()) return false;
  for (char c : text)
    if (!is_ident_char(c)) return false;
  return true;
}

Token Lexer::make_token(lex::TokenCategory category, support::Location start, std::string_view text) const noexcept {
  Token tok;
  static_cast<lex::TokenHeader &>(tok) = make_header(category, start, text);
  return tok;
}

Token Lexer::make_comment(CommentKind kind, support::Location start, std::string_view text) const noexcept {
  Token tok = make_token(lex::TokenCategory::Comment, start, text);
  tok.set_subcategory(kind);
  return tok;
}

Token Lexer::make_punct(Punct kind, support::Location start, std::string_view text) const noexcept {
  Token tok = make_token(lex::TokenCategory::Punct, start, text);
  tok.set_subcategory(kind);
  return tok;
}

Token *Lexer::next_token() { return _arena.make<Token>(read_token()); }

Token *Lexer::resume_after(support::SeekableData after, support::Location start, expr::Tree tree) {
  resume_at(std::move(after));
  auto tok = make_token(lex::category_of(Category::ExpressionPlaceholder), start, view(since(start)));
  tok.value = _expressions.size();
  _expressions.push_back(std::move(tree));
  return _arena.make<Token>(tok);
}

const expr::Tree &Lexer::expression(const Token &placeholder) const { return _expressions[placeholder.value]; }

void Lexer::release_tokens() noexcept {
  _arena.reset();
  _expressions.clear();
}

Token Lexer::read_token() {
  using lex::TokenCategory;
  skip_whitespace(/*skip_newlines=*/true);
  const auto start = _cursor.location();
  const auto rest = _cursor.rest();

  Token ret;
  if (rest.empty()) {
    ret = make_token(TokenCategory::Eof, start, {});
  } else if (rest[0] == '#') {
    const auto nl = rest.find('\n');
    const auto len = nl == std::string_view::npos ? rest.size() : nl;
    _cursor.advance(len);
    ret = make_comment(CommentKind::Line, start, _cursor.select().substr(1)); // Drop leading #
  } else if (rest.starts_with("/*")) {
    if (auto body = scan_block_comment()) ret = make_comment(CommentKind::Block, start, *body);
    else ret = make_token(TokenCategory::Invalid, start, _cursor.select());
  } else if (const auto punct = match_punct(rest)) {
    _cursor.advance(punct->second);
    ret = make_punct(punct->first, start, _cursor.select());
  } else if (rest[0] == '"') {
    std::size_t end = 1;
    while (end < rest.size() && rest[end] != '"' && rest[end] != '\n') ++end;
    if (end < rest.size() && rest[end] == '"') {
      _cursor.advance(end + 1);
      const auto text = _cursor.select();
      ret = make_token(TokenCategory::String, start, text.substr(1, text.size() - 2));
    } else {
      // An unclosed string consumes the rest of the input.
      _cursor.advance(rest.size());
      ret = make_token(TokenCategory::Invalid, start, _cursor.select());
    }
  } else if (is_ident_char(rest[0])) {
    std::size_t len = 1;
    while (len < rest.size() && is_ident_char(rest[len])) ++len;
    _cursor.advance(len);
    ret = make_token(TokenCategory::Ident, start, _cursor.select());
  } else {
    _cursor.advance(1);
    ret = make_token(TokenCategory::Invalid, start, _cursor.select());
  }

  // Advance selection start past this token before expr::parse reads from _cursor.
  _cursor.skip(0);
  return ret;
}

} // namespace pepp::tc::ldscript
