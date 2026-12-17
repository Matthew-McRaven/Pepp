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
#include "core/langs/c/parse/expression_compound_literal.hpp"
#include "core/langs/c/parse/expression_postfix.hpp"
#include "core/langs/c/parse/initializer.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

namespace {

// Returns an error if the declaration 'SC typeof(T) ID = { IL };' would reject the literal's specifiers at its scope
// (C23 6.5.2.5p4), or nullopt.
std::optional<ParseError> compound_literal_error(const TypeName &name, const SourceSite &open,
                                                 const CompileContext &ctx, const ScopedSymbolTable &symbols) {
  const auto &specifiers = name.specifiers;
  // The type is complete or an array of unknown size (C23 6.5.2.5p2).
  if (!is_complete_object(name.type.type) && !is_incomplete_array(name.type.type))
    return ParseError{ParseErrorCode::InvalidCompoundLiteralType, open};
  else if (const auto error = file_scope_storage_error(specifiers, symbols)) return error;
  else if (const auto error = thread_local_scope_error(specifiers, symbols)) return error;
  else if (const auto error = alignment_specifier_error(specifiers)) return error;
  // The alignment specifier must not be less strict than the type's (C23 6.7.5p5).
  else if (const auto error = underaligned_error(specifiers, name.type.type, ctx.layout())) return error;
  else if (specifiers.constexpr_site) return constexpr_type_error(specifiers, name.type, open);
  else return std::nullopt;
}

// Returns the storage duration of a declaration with the same specifiers (C23 6.5.2.5p4, 6.2.4p3, p4).
StorageDuration duration_of(const DeclarationProperties &specifiers, const ScopedSymbolTable &symbols) {
  if (specifiers.thread_local_site) return StorageDuration::Thread;
  else if (symbols.at_file_scope() || specifiers.storage == StorageSpecifier::Static) return StorageDuration::Static;
  else return StorageDuration::Automatic;
}

// The result of checking a 'constexpr' compound literal (C23 6.6p6).
struct ConstexprLiteral {
  QualifiedType type;
  const NamedConstant *constant;
};

// Returns the const-qualified type of a 'constexpr' literal (C23 6.7.1p12) and its named constant, after checking the
// initializer (C23 6.7.1p5).
std::expected<ConstexprLiteral, ParseError> make_constexpr_literal(const Initializer &initializer, QualifiedType type,
                                                                   const SourceSite &open, CompileContext &ctx) {
  const auto object_type = constexpr_object_type_of(type, ctx);
  const auto constant = make_named_constant(initializer, object_type, open, ctx);
  if (!constant) return std::unexpected(constant.error());
  else return ConstexprLiteral{object_type, ctx.long_arena().make<NamedConstant>(*constant)};
}

// '(' [<storage-class-specifiers>] <type-name> ')' <braced-initializer> (C23 6.5.2.5p1)
// Returns the postfix expression starting with the compound literal, reading the braced initializer at the next '{'.
std::expected<Expression, ParseError> read_compound_literal(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols, const SourceSite &open,
                                                            const TypeName &name) {
  const auto &specifiers = name.specifiers;
  if (const auto error = compound_literal_error(name, open, ctx, symbols)) return std::unexpected(*error);
  QualifiedType type = name.type;
  const Token &start = tokens.peek();
  const auto duration = duration_of(specifiers, symbols);
  // Give a 'constexpr' initializer static duration, since it must be constant (C23 6.7.1p5, 6.7.10p5).
  const auto initializer_duration = specifiers.constexpr_site ? StorageDuration::Static : duration;
  const auto parsed = read_initializer(tokens, ctx, symbols);
  if (!parsed) return std::unexpected(parsed.error());
  const auto initializer = convert_parsed_initializer(*parsed, type, initializer_duration, ctx);
  if (!initializer) return std::unexpected(initializer.error());
  else if (is_incomplete_array(type.type)) {
    const auto completed = complete_array_type(*initializer, type, start, ctx);
    if (!completed) return std::unexpected(completed.error());
    type = *completed;
  }
  const NamedConstant *constant = nullptr;
  if (specifiers.constexpr_site) {
    const auto literal = make_constexpr_literal(*initializer, type, open, ctx);
    if (!literal) return std::unexpected(literal.error());
    type = literal->type;
    constant = literal->constant;
  }
  const CompoundLiteral node{.initializer = ctx.long_arena().make<Initializer>(*initializer),
                             .entity = ctx.next_entity_id(),
                             .duration = duration,
                             .storage = storage_class_of(specifiers.storage),
                             .alignment = specifiers.alignment,
                             .named_constant = constant};
  return read_postfix_suffixes(tokens, ctx, symbols, Expression{type, ValueCategory::LValue, open, node});
}

} // namespace

std::expected<std::variant<QualifiedType, Expression>, ParseError>
read_type_name_or_compound_literal(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols) {
  const SourceSite open = tokens.peek();
  const auto name = read_parenthesized_type_name_with_specifiers(tokens, ctx, symbols);
  if (!name) return std::unexpected(name.error());
  else if (next_is(tokens, Punct::LCurly)) {
    const auto literal = read_compound_literal(tokens, ctx, symbols, open, *name);
    if (!literal) return std::unexpected(literal.error());
    else return *literal;
  } else if (const auto error = type_name_specifier_error(*name)) return std::unexpected(*error);
  else return name->type;
}

} // namespace pepp::tc::c
