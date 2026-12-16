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
#include "core/langs/c/parse/specifier_record.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/declaration_specifiers.hpp"

namespace pepp::tc::c {

namespace {

// Returns the record of the earlier declaration. Without one, declares the tag in the innermost scope and returns a new
// record. Rejects a keyword differing from the earlier declaration's.
std::expected<StructOrUnionSpecifier, ParseError> bind_tag(CompileContext &ctx, ScopedSymbolTable &symbols,
                                                           const TagDecl *previous, Keyword keyword,
                                                           SourceSite keyword_site, const Token &name) {
  const IdentID tag = name.ident_id();
  const auto kind = keyword == Keyword::Union ? TagTypeKind::Union : TagTypeKind::Struct;
  // Declarations of one type must use the same keyword (C23 6.7.2.3p1).
  if (previous && previous->type->kind() != kind)
    return std::unexpected(ParseError{.code = ParseErrorCode::RedeclaredKind,
                                      .site = keyword_site,
                                      .quoted_text = name.text,
                                      .previous_site = previous->site});
  else if (previous) return StructOrUnionSpecifier{previous->type, {}};
  RecordType *type = ctx.types().make_record(kind, tag);
  symbols.define_tag(tag, {type, name});
  return StructOrUnionSpecifier{type, tag};
}

} // namespace

std::expected<StructOrUnionSpecifier, ParseError>
read_struct_or_union_specifier(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols, Keyword keyword,
                               SourceSite keyword_site) {
  const ParseError unsupported{ParseErrorCode::UnsupportedSpecifier, keyword_site};
  // Member lists are unsupported.
  if (next_is(tokens, Punct::LCurly)) return std::unexpected(unsupported);
  const auto name = read_name(tokens, ctx);
  if (!name) return std::unexpected(name.error());
  else if (next_is(tokens, Punct::LCurly)) return std::unexpected(unsupported);

  // Reuse the visible tag, or declare one if there is none (C23 6.7.2.3p12, p13).
  return bind_tag(ctx, symbols, symbols.lookup_tag(name->ident_id()), keyword, keyword_site, *name);
}

bool starts_forward_declaration(ParserTokens &tokens, const CompileContext &ctx) {
  const auto keyword = specifier_keyword_at(tokens.peek(), ctx);
  if (keyword != Keyword::Struct && keyword != Keyword::Union) return false;
  ParserTokens::Savepoint lookahead(tokens);
  tokens.advance();
  const bool starts = read_name(tokens, ctx) && next_is(tokens, Punct::Semi);
  lookahead.rollback();
  return starts;
}

std::expected<void, ParseError> read_forward_declaration(ParserTokens &tokens, CompileContext &ctx,
                                                         ScopedSymbolTable &symbols) {
  const Token &keyword_token = tokens.advance();
  const Token &name = tokens.advance();
  // A forward declaration hides a tag of an outer scope (C23 6.7.2.3p11).
  const TagDecl *previous = symbols.lookup_innermost_tag(name.ident_id());
  const auto specifier = bind_tag(ctx, symbols, previous, *keyword_at(keyword_token, ctx), keyword_token, name);
  // On error, leave the ';' for recovery.
  if (!specifier) return std::unexpected(specifier.error());
  tokens.advance();
  return {};
}

} // namespace pepp::tc::c
