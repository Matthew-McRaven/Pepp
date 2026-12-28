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

#include "core/langs/c/parse/declaration.hpp"
#include <variant>
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/declaration_static_assert.hpp"
#include "core/langs/c/parse/declarator.hpp"
#include "core/langs/c/parse/function_body.hpp"
#include "core/langs/c/parse/initialization.hpp"
#include "core/langs/c/parse/initializer.hpp"
#include "core/langs/c/parse/ordinary_identifier.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"
#include "core/langs/c/parse/specifier_record.hpp"
#include "core/langs/c/parse/type_derivation.hpp"
#include "core/langs/c/types/builtin.hpp"

namespace pepp::tc::c {

namespace {

// Returns the linkage of the identifier being declared (C23 6.2.2p3-6). An 'extern' declaration, or a function without
// a storage class, copies any linkage from a visible declaration.
Linkage declaration_linkage(const DeclarationSpecifiers &specifiers, QualifiedType type, const Token &name,
                            const ScopedSymbolTable &symbols) {
  const auto storage = specifiers.storage.specifier;
  const auto *visible = lookup_with_linkage(symbols, name.ident_id());
  const auto earlier = visible ? linkage_of(*visible) : Linkage::None;
  const bool declares_function = is_function(type.type);
  // A block-scope object without 'extern' has no linkage (C23 6.2.2p6).
  if (!symbols.at_file_scope() && storage != StorageSpecifier::Extern && !declares_function) return Linkage::None;
  // At file scope, 'constexpr' gives internal linkage (C23 6.2.2p3).
  else if (storage == StorageSpecifier::Static || specifiers.storage.constexpr_site) return Linkage::Internal;
  else if ((storage == StorageSpecifier::Extern || declares_function) && earlier != Linkage::None) return earlier;
  else return Linkage::External;
}

// Returns the chunk making the declarator a function, or null.
const FunctionDeclarator *function_declarator_of(const Declarator &declarator) {
  if (declarator.chunks.empty()) return nullptr;
  else return std::get_if<FunctionDeclarator>(&declarator.chunks.front());
}

// Returns true if a function body follows the declarator. Only file scope takes one (C23 6.9p1), and the declarator
// must declare the function itself, not through a typedef name (C23 6.9.1p2).
bool function_body_follows(Cursor &tokens, const Declarator &declarator, const ScopedSymbolTable &symbols) {
  return symbols.at_file_scope() && function_declarator_of(declarator) && next_is(tokens, Punct::LBrace);
}

// Returns true for an 'extern' declaration at block scope, which takes no initializer (C23 6.7.10p6).
bool is_block_scope_extern(StorageClass storage, const ScopedSymbolTable &symbols) {
  return storage == StorageClass::Extern && !symbols.at_file_scope();
}

// Returns the definition made by a declaration of an object or function (C23 6.7p6, 6.9.2p1, p2). An initializer or a
// function body makes a definition. Callers must consume any '=' first.
DefinitionKind definition_of(Cursor &tokens, StorageSpecifier storage, QualifiedType type, const Declarator &declarator,
                             const ScopedSymbolTable &symbols, bool has_initializer) {
  const bool at_file_scope = symbols.at_file_scope();
  if (is_function(type.type))
    return !has_initializer && function_body_follows(tokens, declarator, symbols) ? DefinitionKind::Definition
                                                                                  : DefinitionKind::DeclarationOnly;
  else if (at_file_scope && has_initializer) return DefinitionKind::Definition;
  else if (storage == StorageSpecifier::Extern) return DefinitionKind::DeclarationOnly;
  else if (at_file_scope) return DefinitionKind::TentativeDefinition;
  else return DefinitionKind::Definition;
}

// Returns the identifier's kind. Typedef storage takes precedence over a function type.
OrdinaryIdentifier identifier_of(const DeclarationSpecifiers &specifiers, QualifiedType type, SourceSite site,
                                 Linkage linkage, EntityID entity, DefinitionKind definition,
                                 const ScopedSymbolTable &symbols) {
  if (specifiers.storage.specifier == StorageSpecifier::Typedef) return TypedefName{type, site};
  else if (is_function(type.type)) {
    const bool is_inline = static_cast<bool>(specifiers.function_specifiers.inline_site);
    // A block-scope declaration never rules out an inline definition. A file-scope one must be 'inline' without
    // 'extern' (C23 6.7.4p7).
    const bool allows_inline_definition =
        !symbols.at_file_scope() || (is_inline && specifiers.storage.specifier != StorageSpecifier::Extern);
    return FunctionName{.type = type,
                        .site = site,
                        .linkage = linkage,
                        .entity = entity,
                        .is_defined = definition == DefinitionKind::Definition,
                        .is_inline = is_inline,
                        .allows_inline_definition = allows_inline_definition};
  } else
    return ObjectName{.type = type,
                      .site = site,
                      .linkage = linkage,
                      .storage = storage_class_of(specifiers.storage.specifier),
                      .entity = entity,
                      .duration = storage_duration_of(specifiers, symbols),
                      .alignment = specifiers.alignment,
                      .definition = definition};
}

// Copy a declared function's parameters into the long arena. Returns an empty span for other declarators.
std::span<const Parameter> parameters_of(const Declarator &declarator, CompileContext &ctx) {
  if (const auto *function = function_declarator_of(declarator))
    return ctx.long_arena().copy_array(std::span<const Parameter>(function->list.parameters));
  else return {};
}

// <initializer> ::= <assignment-expression> | <braced-initializer> (C23 6.7.10)
// Returns the unconverted initializer of an underspecified declaration, which has no type specifier or is 'constexpr'
// (C23 6.7p12). A temporary entry hides the declared identifier and any outer declaration of the same name
// (C23 6.2.1p7).
std::expected<ParsedInitializer, ParseError> parse_underspecified_initializer(ParserState &parser, IdentID name,
                                                                              SourceSite name_site) {
  const HidingScope scope(parser.symbols);
  parser.symbols.define(name, ObjectName{.site = name_site, .in_own_initializer = true});
  return parse_initializer_without_tags(parser, name_site);
}

// Initialize the declared object with its scope entry's type, which has any bound from an earlier declaration
// (C23 6.2.7p3, p4). Returns the initializer. Stores the completed type in the entry and the declaration, and any named
// constant (C23 6.6p7) in the entry.
std::expected<Initializer, ParseError> initialize_declared_object(const ParsedInitializer &parsed,
                                                                  Declaration &declaration,
                                                                  const DeclarationSpecifiers &specifiers,
                                                                  ScopedSymbolTable &symbols, CompileContext &ctx) {
  auto object = std::get<ObjectName>(*symbols.lookup_innermost(declaration.name));
  const auto initialized = initialize_object(parsed, object.type, object.duration, specifiers, ctx);
  if (!initialized) return std::unexpected(initialized.error());
  object.type = initialized->type;
  object.named_constant = initialized->named_constant;
  symbols.define(declaration.name, object);
  declaration.type = object.type;
  return initialized->initializer;
}

// Returns an error if the declared type is a function or an incomplete structure or union (C23 6.7.10p4), otherwise
// nullopt.
std::optional<ParseError> not_initializable_error(const Declaration &declaration, const Token &equal,
                                                CompileContext &ctx) {
  const auto element_type = strip_array_types(declaration.type).type;
  if (is_function(declaration.type.type)) return ParseError{ParseErrorCode::NotInitializable, equal};
  else if (is_record(element_type) && !is_complete_object(element_type))
    return ParseError{ParseErrorCode::UnknownStorageSize, declaration.name_site, ctx.idents().text(declaration.name)};
  else return std::nullopt;
}

// Declare an identifier, and return the innermost scope's entry for it.
std::expected<const OrdinaryIdentifier *, ParseError> declare(ScopedSymbolTable &symbols, const Token &name,
                                                              const DeclarationSpecifiers &specifiers,
                                                              QualifiedType type, DefinitionKind definition,
                                                              CompileContext &ctx) {
  const auto linkage = declaration_linkage(specifiers, type, name, symbols);
  const auto identifier = identifier_of(specifiers, type, name, linkage, ctx.next_entity_id(), definition, symbols);
  if (const auto declared = declare_identifier(symbols, name, identifier, ctx); !declared)
    return std::unexpected(declared.error());
  else return symbols.lookup_innermost(name.ident_id());
}

// Declare the identifier of a non-abstract declarator. The next token must follow the declarator and any '='. Reject a
// void object, an invalid storage class on a function, a misplaced 'thread_local', function specifier or alignment
// specifier, an alignment less strict than the type's, a tag declared with 'constexpr', an invalid 'constexpr' object
// or one without an initializer (C23 6.7.1p5), and an incomplete type where C23 6.7p8 or 6.9.2p3 requires a complete
// one. Return the appended declaration, or null for a typedef name.
std::expected<Declaration *, ParseError>
declare_declarator(ParserState &parser, const DeclarationSpecifiers &specifiers, const Declarator &declarator,
                   std::vector<Declaration> &declarations, bool has_initializer) {
  const auto &storage = specifiers.storage;
  const auto &function_specifiers = specifiers.function_specifiers;
  const bool is_typedef = storage.specifier == StorageSpecifier::Typedef;
  const Token &name = *declarator.name;
  auto type = derive_type(specifiers.type, declarator.chunks, parser.ctx);
  if (!type) return std::unexpected(type.error());
  else if (!is_typedef && is_void(type->type)) return std::unexpected(ParseError{ParseErrorCode::VoidObject, name});
  // A function declaration takes no 'thread_local' (C23 6.7.1p4).
  else if (storage.thread_local_site && is_function(type->type))
    return std::unexpected(ParseError{ParseErrorCode::ThreadLocalFunction, storage.thread_local_site});
  else if (const auto error = thread_local_scope_error(specifiers, parser.symbols)) return std::unexpected(*error);
  // Only a function's identifier takes 'inline' or '_Noreturn', so objects and typedef names, even of function type,
  // take neither (C23 6.7.4p2).
  else if (const auto error = function_specifier_error(specifiers); error && (is_typedef || !is_function(type->type)))
    return std::unexpected(*error);
  else if (const auto error = alignment_specifier_error(specifiers)) return std::unexpected(*error);
  // A function declaration takes no alignment specifier either (C23 6.7.5p2).
  else if (specifiers.alignas_site && is_function(type->type))
    return std::unexpected(ParseError{ParseErrorCode::AlignasWrongDeclType, specifiers.alignas_site});
  else if (const auto error = underaligned_error(specifiers, type->type, parser.ctx.layout()))
    return std::unexpected(*error);
  else if (const auto error = constexpr_tag_error(specifiers)) return std::unexpected(*error);
  // A block-scope function takes no storage class other than 'extern' (C23 6.7.1p9).
  else if (!is_typedef && is_function(type->type) && !parser.symbols.at_file_scope() &&
           storage.specifier != StorageSpecifier::None && storage.specifier != StorageSpecifier::Extern) {
    const auto code = storage.specifier == StorageSpecifier::Static ? ParseErrorCode::StaticBlockFunction
                                                                    : ParseErrorCode::IllegalFunctionStorage;
    return std::unexpected(ParseError{code, storage.site});
  }
  if (storage.constexpr_site) {
    if (const auto error = constexpr_type_error(specifiers, *type, name)) return std::unexpected(*error);
    else if (!has_initializer) return std::unexpected(error_at(ParseErrorCode::ConstexprRequiresInitializer, name));
    else type = constexpr_object_type_of(*type, parser.ctx);
  }

  const auto definition =
      definition_of(parser.tokens, storage.specifier, *type, declarator, parser.symbols, has_initializer);
  if (const auto entry = declare(parser.symbols, name, specifiers, *type, definition, parser.ctx); !entry)
    return std::unexpected(entry.error());
  else if (is_typedef) return nullptr;
  // A tentative definition with internal linkage (C23 6.9.2p3), or an object with no linkage and no initializer (C23
  // 6.7p8), must have a complete type.
  else if (const auto *object = std::get_if<ObjectName>(*entry);
           object &&
           ((definition == DefinitionKind::TentativeDefinition && object->linkage == Linkage::Internal) ||
            (object->linkage == Linkage::None && !has_initializer)) &&
           !is_complete_object(object->type.type))
    return std::unexpected(error_at(ParseErrorCode::UnknownStorageSize, name));
  else
    return &declarations.emplace_back(Declaration{
        .name = name.ident_id(),
        .type = *type,
        .storage = storage_class_of(storage.specifier),
        .linkage = linkage_of(**entry),
        .type_site = specifiers.type_site,
        .name_site = name,
        .parameters = parameters_of(declarator, parser.ctx),
        .entity = entity_of(**entry),
        .definition = definition,
        .duration = is_function(type->type) ? StorageDuration::Static : storage_duration_of(specifiers, parser.symbols),
        .is_inline = static_cast<bool>(function_specifiers.inline_site),
        .alignment = specifiers.alignment});
}

// Returns an error if an 'auto' declarator is more than an identifier or has no '=' (C23 6.7.9p2), otherwise nullopt.
std::optional<ParseError> auto_declarator_error(const DeclarationSpecifiers &specifiers, const Declarator &declarator,
                                                const Token *equal) {
  if (!specifiers.storage.auto_site) return std::nullopt;
  else if (!declarator.chunks.empty()) return error_at(ParseErrorCode::AutoRequiresIdentifier, *declarator.name);
  else if (!equal) return error_at(ParseErrorCode::AutoRequiresInitializer, *declarator.name);
  else return std::nullopt;
}

struct DeclaratorInitializer {
  // An 'auto' initializer has no braces.
  ParsedInitializer initializer;
  // The declaration's specifiers, with the inferred type for 'auto'.
  DeclarationSpecifiers specifiers;
};

// Returns the initializer of an 'auto' declaration without its braces, and the specifiers with the inferred type
// (C23 6.7.9p2). Rejects a second declarator (C23 6.7p12).
std::expected<DeclaratorInitializer, ParseError> infer_type(Cursor &tokens, CompileContext &ctx,
                                                            const ParsedInitializer &parsed, const Token &equal,
                                                            const Token &name,
                                                            const DeclarationSpecifiers &specifiers) {
  const auto value = scalar_initializer_expression(parsed);
  if (!value) return std::unexpected(value.error());
  // Follow Clang, which rejects inferring a type from a bit-field.
  else if (source_bit_field(*value)) return std::unexpected(ParseError{ParseErrorCode::AutoBitField, equal});
  else if (next_is(tokens, Punct::Comma))
    return std::unexpected(error_at(ParseErrorCode::AutoMultipleDeclarators, tokens.peek()));
  const QualifiedType converted = ctx.types().unqualified(decay(*value, ctx).type);
  // qualify fails only for 'restrict' on a type other than an object pointer.
  const auto type = ctx.types().qualify(converted, specifiers.type.qualifiers);
  if (!type) return std::unexpected(error_at(ParseErrorCode::RestrictedObject, name));
  DeclaratorInitializer inferred{.initializer = {.start = parsed.start, .value = *value}, .specifiers = specifiers};
  inferred.specifiers.type = *type;
  return inferred;
}

// Reads the '=' initializer of an underspecified declaration (C23 6.7p12), and infers an 'auto' declaration's type
// from it.
std::expected<DeclaratorInitializer, ParseError>
parse_underspecified_declarator_initializer(ParserState &parser, const DeclarationSpecifiers &specifiers,
                                            const Token &name, const Token &equal) {
  const auto parsed = parse_underspecified_initializer(parser, name.ident_id(), name);
  if (!parsed) return std::unexpected(parsed.error());
  else if (specifiers.storage.auto_site) return infer_type(parser.tokens, parser.ctx, *parsed, equal, name, specifiers);
  else return DeclaratorInitializer{.initializer = *parsed, .specifiers = specifiers};
}

// ['=' <initializer>] (C23 6.7)
// Declare the identifier in the innermost scope, append any object or function, and return the declaration, or null for
// a typedef name. An underspecified declaration reads its initializer first, since its identifier's scope starts when
// the definition is complete (C23 6.2.1p7, 6.7p12).
std::expected<Declaration *, ParseError> declare_with_initializer(ParserState &parser,
                                                                  const DeclarationSpecifiers &specifiers,
                                                                  const Declarator &declarator,
                                                                  std::vector<Declaration> &declarations) {
  const Token &name = *declarator.name;
  const Token *equal = match(parser.tokens, Punct::Eq);
  if (const auto error = auto_declarator_error(specifiers, declarator, equal)) return std::unexpected(*error);
  else if (equal && is_block_scope_extern(storage_class_of(specifiers.storage.specifier), parser.symbols))
    return std::unexpected(ParseError{ParseErrorCode::BlockExternInitializer, name});
  std::optional<DeclaratorInitializer> pending;
  if (equal && (specifiers.storage.auto_site || specifiers.storage.constexpr_site)) {
    auto value = parse_underspecified_declarator_initializer(parser, specifiers, name, *equal);
    if (!value) return std::unexpected(value.error());
    else pending = std::move(*value);
  }
  const auto declaration = declare_declarator(parser, pending ? pending->specifiers : specifiers, declarator,
                                              declarations, equal != nullptr);
  if (!declaration || !equal) return declaration;
  else if (!*declaration) return std::unexpected(ParseError{ParseErrorCode::NotInitializable, *equal});
  else if (const auto error = not_initializable_error(**declaration, *equal, parser.ctx))
    return std::unexpected(*error);
  if (!pending) {
    auto value = parse_initializer(parser);
    if (!value) return std::unexpected(value.error());
    else pending = DeclaratorInitializer{.initializer = std::move(*value), .specifiers = specifiers};
  }
  const auto initializer =
      initialize_declared_object(pending->initializer, **declaration, pending->specifiers, parser.symbols, parser.ctx);
  if (!initializer) return std::unexpected(initializer.error());
  (*declaration)->initializer = *initializer;
  return *declaration;
}

// <init-declarator> ::= <declarator> ['=' <initializer>] (C23 6.7)
// Appends the declared object or function to the declarations.
std::expected<void, ParseError> parse_init_declarator(ParserState &parser, const DeclarationSpecifiers &specifiers,
                                                      std::vector<Declaration> &declarations) {
  const auto declarator = parse_declarator(parser, DeclaratorName::Required);
  if (!declarator) return std::unexpected(declarator.error());
  const auto declaration = declare_with_initializer(parser, specifiers, *declarator, declarations);
  if (!declaration) return std::unexpected(declaration.error());
  else return {};
}

// <init-declarator-list> ';' | <declarator> <function-body> (C23 6.7, 6.9.1)
// Stops at the first failed declarator, keeping the names and declarations of earlier ones.
std::expected<void, ParseError> parse_declarators(ParserState &parser, const DeclarationSpecifiers &specifiers,
                                                  std::vector<Declaration> &declarations) {
  const auto declarator = parse_declarator(parser, DeclaratorName::Required);
  if (!declarator) return std::unexpected(declarator.error());
  const auto declaration = declare_with_initializer(parser, specifiers, *declarator, declarations);
  if (!declaration) return std::unexpected(declaration.error());
  // The storage class of a function definition must not be 'typedef' (C23 6.9.1p4).
  else if (*declaration && function_body_follows(parser.tokens, *declarator, parser.symbols))
    return parse_function_body(parser, **declaration, function_declarator_of(*declarator)->list.prototype_scope);
  else
    return parse_remaining_declarators(parser.tokens,
                                       [&] { return parse_init_declarator(parser, specifiers, declarations); });
}

} // namespace

std::expected<void, ParseError> parse_declaration(ParserState &parser, std::vector<Declaration> &declarations) {
  if (keyword_at(parser.tokens.peek(), parser.ctx) == Keyword::StaticAssert)
    return parse_static_assert_declaration(parser);
  else if (starts_forward_declaration(parser.tokens, parser.ctx)) return parse_forward_declaration(parser);
  const auto specifiers = parse_declaration_specifiers(parser);
  if (!specifiers) return std::unexpected(specifiers.error());
  else if (const auto error = file_scope_storage_error(*specifiers, parser.symbols)) return std::unexpected(*error);
  // Without a declarator, 'inline' and '_Noreturn' have no function to apply to (C23 6.7.4p2).
  else if (const auto error = function_specifier_error(*specifiers); error && next_is(parser.tokens, Punct::Semi))
    return std::unexpected(*error);
  // C23 6.7.5p2 forbids an alignment specifier beside 'typedef' or 'register', even without a declarator.
  else if (const auto error = alignment_specifier_error(*specifiers); error && next_is(parser.tokens, Punct::Semi))
    return std::unexpected(*error);
  // Reject 'enum' <identifier> <enum-type-specifier> without an enumerator list unless it is a whole declaration (C23
  // 6.7.2.2p6).
  else if (declares_enum_without_enumerator_list(*specifiers)) {
    if (!storage_site_of(*specifiers) && specifiers->type.qualifiers == TypeQualifiers{} &&
        match(parser.tokens, Punct::Semi))
      return {};
    else return std::unexpected(ParseError{ParseErrorCode::EnumBaseInTypeSpecifier, specifiers->type_site});
  }
  // A specifier that declares a tag or the members of an enumeration needs no declarator (C23 6.7p2).
  else if (declares_or_defines_tag(*specifiers) && !defines_untagged_record(*specifiers) &&
           match(parser.tokens, Punct::Semi))
    return {};
  // Reject a declaration that declares nothing (C23 6.7p2).
  else if (next_is(parser.tokens, Punct::Semi))
    return std::unexpected(ParseError{ParseErrorCode::DeclaresNothing, specifiers->type_site});
  else return parse_declarators(parser, *specifiers, declarations);
}

} // namespace pepp::tc::c
