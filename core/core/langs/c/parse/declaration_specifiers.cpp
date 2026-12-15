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
 *
 * Portions of this file are derived from slimcc under the MIT License.
 *
 * Copyright (c) 2019 Rui Ueyama
 * Copyright (c) 2023-2026 Hsiang-Ying Fu
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include <optional>
#include <span>
#include <vector>
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/declaration_specifiers.hpp"
#include "core/langs/c/parse/type_specifiers.hpp"
#include "core/langs/c/types/builtin.hpp"

namespace pepp::tc::c {

namespace {

struct Specifier {
  Keyword keyword;
  SourceSite site;
};

// Returns true for extern and static.
bool is_storage_class(Keyword keyword) { return keyword == Keyword::Extern || keyword == Keyword::Static; }

// Consume the leading specifiers, and return them in source order.
std::vector<Specifier> read_specifiers(ParserTokens &tokens, const CompileContext &ctx) {
  std::vector<Specifier> specifiers;
  while (const auto keyword = specifier_keyword_at(tokens.peek(), ctx))
    specifiers.push_back({*keyword, tokens.advance()});
  return specifiers;
}

// Returns the storage class, or an error at a second `extern` or `static`.
std::expected<StorageClass, ParseError> select_storage(std::span<const Specifier> specifiers) {
  auto storage = StorageClass::None;
  for (const auto &[keyword, site] : specifiers) {
    if (!is_storage_class(keyword)) continue;
    if (storage != StorageClass::None) return std::unexpected(ParseError{ParseErrorCode::ConflictingStorage, site});
    storage = keyword == Keyword::Extern ? StorageClass::Extern : StorageClass::Static;
  }
  return storage;
}

struct BaseType {
  BuiltinKind kind;
  SourceSite site;
};

// Returns the built-in type and the first type specifier's site.
// Under C89 implicit int, the site is the first specifier's.
std::expected<BaseType, ParseError> select_base_type(std::span<const Specifier> specifiers, CStd standard) {
  BuiltinTypeSpecifiers type_specifiers;
  auto site = specifiers.front().site;
  for (const auto &specifier : specifiers) {
    // _Atomic is unsupported, so it must reach the check below.
    const bool atomic = specifier.keyword == Keyword::Atomic;
    if (is_storage_class(specifier.keyword) || (is_type_qualifier(specifier.keyword) && !atomic)) continue;
    if (!is_builtin_type_specifier(specifier.keyword))
      return std::unexpected(ParseError{ParseErrorCode::UnsupportedSpecifier, specifier.site});
    if (type_specifiers.empty()) site = specifier.site;
    if (const auto added = type_specifiers.add(specifier.keyword, standard); !added)
      return std::unexpected(ParseError{added.error(), specifier.site});
  }
  if (type_specifiers.empty() && standard != CStd::C89)
    return std::unexpected(ParseError{.code = ParseErrorCode::ExpectedType,
                                      .site = site_after_token(specifiers.back().site),
                                      .prefer_token_diagnostic = true});
  else return BaseType{type_specifiers.kind(), site};
}

struct Qualifiers {
  TypeQualifiers qualifiers;
  // Report an invalid qualification at the first `restrict`.
  std::optional<SourceSite> restrict_site;
};

Qualifiers collect_qualifiers(std::span<const Specifier> specifiers) {
  Qualifiers result;
  for (const auto &[keyword, site] : specifiers) {
    if (keyword == Keyword::Const) result.qualifiers.is_const = true;
    else if (keyword == Keyword::Volatile) result.qualifiers.is_volatile = true;
    else if (keyword == Keyword::Restrict) {
      result.qualifiers.is_restrict = true;
      if (!result.restrict_site) result.restrict_site = site;
    }
  }
  return result;
}

// Returns the declaration's properties. Requires at least one specifier.
std::expected<DeclarationProperties, ParseError> resolve_specifiers(std::span<const Specifier> specifiers,
                                                                    CompileContext &ctx) {
  const auto storage = select_storage(specifiers);
  if (!storage) return std::unexpected(storage.error());
  const auto base = select_base_type(specifiers, ctx.options().std);
  if (!base) return std::unexpected(base.error());
  const auto [qualifiers, restrict_site] = collect_qualifiers(specifiers);
  const auto type = qualify(ctx.builtin_types().get(base->kind), qualifiers);
  if (!type) return std::unexpected(ParseError{ParseErrorCode::RestrictedObject, *restrict_site});
  return DeclarationProperties{*type, *storage, base->site, specifiers.back().site};
}

} // namespace

bool is_type_qualifier(Keyword keyword) {
  switch (keyword) {
  case Keyword::Const:
  case Keyword::Volatile:
  case Keyword::Restrict:
  case Keyword::Atomic: return true;
  default: return false;
  }
}

std::optional<Keyword> specifier_keyword_at(const Token &token, const CompileContext &ctx) {
  const auto keyword = keyword_at(token, ctx);
  if (!keyword || token.has_flag(CTokenFlag::Diagnosed) || !is_type_keyword(*keyword)) return std::nullopt;
  else return keyword;
}

std::expected<DeclarationProperties, ParseError> read_declaration_specifiers(ParserTokens &tokens,
                                                                             CompileContext &ctx) {
  const auto specifiers = read_specifiers(tokens, ctx);
  if (specifiers.empty())
    return std::unexpected(ParseError{
        .code = ParseErrorCode::ExpectedSpecifier, .site = tokens.peek(), .prefer_token_diagnostic = true});
  else return resolve_specifiers(specifiers, ctx);
}

} // namespace pepp::tc::c
