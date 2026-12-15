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
#include <expected>
#include <span>
#include <vector>
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/parse/parser.hpp"
#include "core/langs/c/pp/output.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {

namespace {

using Tokens = lex::TokenBuffer<Token, Preprocessor>;

enum class ParseErrorCode { ExpectedInt, ExpectedName, ExpectedSemicolon };

struct ParseError {
  ParseErrorCode code;
  SourceSite site;
};

struct DeclarationName {
  IdentID id;
  SourceSite site;
};

// Classify after expansion because preprocessing permits keywords as macro names.
std::optional<Keyword> keyword_at(const Token &token, const CompileContext &ctx) {
  if (token.category != lex::TokenCategory::Ident) return std::nullopt;
  return ctx.keywords().classify(token.ident_id(), ctx.options());
}

// Place an insertion point at the end of the last spelling, in its original file and expansion.
SourceSite site_after_spelling(SourceSite site) {
  site.location.span = support::LocationInterval(site.location.span.upper());
  return site;
}

// Consume the supported type specifier, leaving an unexpected token for recovery.
std::expected<SourceSite, ParseError> read_int_specifier(Tokens &tokens, const CompileContext &ctx) {
  const auto &token = tokens.peek();
  if (token.has_flag(CTokenFlag::Diagnosed) || keyword_at(token, ctx) != Keyword::Int)
    return std::unexpected(ParseError{ParseErrorCode::ExpectedInt, token});
  return SourceSite{tokens.advance()};
}

// Read a non-keyword identifier. At EOF, place the error after the type spelling.
std::expected<DeclarationName, ParseError> read_name(Tokens &tokens, const CompileContext &ctx, SourceSite type_site) {
  const auto &token = tokens.peek();
  if (token.category != lex::TokenCategory::Ident || token.has_flag(CTokenFlag::Diagnosed) || keyword_at(token, ctx)) {
    const auto site = token.is_eof() ? site_after_spelling(type_site) : SourceSite{token};
    return std::unexpected(ParseError{ParseErrorCode::ExpectedName, site});
  }
  tokens.advance();
  return DeclarationName{token.ident_id(), token};
}

// Leave the next token pending when a semicolon is missing after the name.
std::expected<void, ParseError> read_semicolon(Tokens &tokens, SourceSite name_site) {
  const auto &terminator = tokens.peek();
  if (!terminator.is_punct(Punct::Semi) || terminator.has_flag(CTokenFlag::Diagnosed))
    return std::unexpected(ParseError{ParseErrorCode::ExpectedSemicolon, site_after_spelling(name_site)});
  tokens.advance();
  return {};
}

std::expected<ObjectDeclaration, ParseError> read_declaration(Tokens &tokens, CompileContext &ctx) {
  const auto type_site = read_int_specifier(tokens, ctx);
  if (!type_site) return std::unexpected(type_site.error());
  const auto name = read_name(tokens, ctx, *type_site);
  if (!name) return std::unexpected(name.error());
  if (const auto semicolon = read_semicolon(tokens, name->site); !semicolon)
    return std::unexpected(semicolon.error());
  return ObjectDeclaration{name->id, ctx.builtin_types().get(IntKind::Int), *type_site, name->site};
}

const char *message(ParseErrorCode code) {
  switch (code) {
  case ParseErrorCode::ExpectedInt: return "expected 'int' at start of declaration";
  case ParseErrorCode::ExpectedName: return "expected identifier in declaration";
  case ParseErrorCode::ExpectedSemicolon: return "expected ';' after declaration";
  }
  PEPP_UNREACHABLE();
}

// Skip candidate boundaries inside nested delimiters. Leave the next file-scope int pending.
void recover_declaration(Tokens &tokens, const CompileContext &ctx) {
  std::vector<Punct> closers;
  for (;;) {
    const auto &token = tokens.peek();
    if (token.is_eof()) return;
    if (closers.empty() && !token.has_flag(CTokenFlag::Diagnosed) && keyword_at(token, ctx) == Keyword::Int) return;

    tokens.advance();
    if (token.category != lex::TokenCategory::Punct) continue;
    switch (const auto punct = token.punct()) {
    case Punct::LParen: closers.push_back(Punct::RParen); break;
    case Punct::LBrack: closers.push_back(Punct::RBrack); break;
    case Punct::LCurly: closers.push_back(Punct::RCurly); break;
    case Punct::RParen:
    case Punct::RBrack:
    case Punct::RCurly:
      if (const auto match = std::find(closers.rbegin(), closers.rend(), punct); match != closers.rend())
        closers.erase(match.base() - 1, closers.end());
      if (closers.empty() && punct == Punct::RCurly) return;
      break;
    case Punct::Semi:
      if (closers.empty()) return;
      break;
    default: break;
    }
  }
}

} // namespace

Parser::Parser(CompileContext &ctx, Preprocessor &preprocessor) : _ctx(ctx), _tokens(preprocessor) {}

std::optional<ObjectDeclaration> Parser::next_declaration() {
  while (!_tokens.peek().is_eof()) {
    Tokens::Checkpoint checkpoint(_tokens);
    const auto declaration = read_declaration(_tokens, _ctx);
    if (declaration) return *declaration;

    if (!report_if_invalid(_tokens.peek(), _ctx))
      report_diagnostic(_ctx, declaration.error().site, Severity::Error, message(declaration.error().code));
    recover_declaration(_tokens, _ctx);
  }
  return std::nullopt;
}

TranslationUnit Parser::parse_translation_unit() {
  std::vector<ObjectDeclaration> declarations;
  while (const auto declaration = next_declaration()) declarations.push_back(*declaration);
  return {_ctx.long_arena().copy_array(std::span<const ObjectDeclaration>(declarations))};
}

} // namespace pepp::tc::c
