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
#include "core/langs/c/ast/constant_initializer.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/declaration_static_assert.hpp"
#include "core/langs/c/parse/declarator.hpp"
#include "core/langs/c/parse/expression_assignment.hpp"
#include "core/langs/c/parse/function_body.hpp"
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
Linkage declaration_linkage(const DeclarationProperties &properties, QualifiedType type, const Token &name,
                            const ScopedSymbolTable &symbols) {
  const auto storage = properties.storage;
  const auto *visible = lookup_with_linkage(symbols, name.ident_id());
  const auto earlier = visible ? linkage_of(*visible) : Linkage::None;
  const bool declares_function = is_function(type.type);
  // A block-scope object without 'extern' has no linkage (C23 6.2.2p6).
  if (!symbols.at_file_scope() && storage != StorageSpecifier::Extern && !declares_function) return Linkage::None;
  // At file scope, 'constexpr' gives internal linkage (C23 6.2.2p3).
  else if (storage == StorageSpecifier::Static || properties.constexpr_site) return Linkage::Internal;
  else if ((storage == StorageSpecifier::Extern || declares_function) && earlier != Linkage::None) return earlier;
  else return Linkage::External;
}

// Returns the operation making the declarator a function, or null.
const FunctionOperation *function_operation_of(const Declarator &declarator) {
  if (declarator.operations.empty()) return nullptr;
  else return std::get_if<FunctionOperation>(&declarator.operations.front());
}

// Returns true if a function body follows the declarator. Only file scope takes one (C23 6.9p1), and the declarator
// must declare the function itself, not through a typedef name (C23 6.9.1p2).
bool function_body_follows(ParserTokens &tokens, const Declarator &declarator, const ScopedSymbolTable &symbols) {
  return symbols.at_file_scope() && function_operation_of(declarator) && next_is(tokens, Punct::LCurly);
}

// Returns true for an 'extern' declaration at block scope, which takes no initializer (C23 6.7.10p6).
bool is_block_scope_extern(StorageClass storage, const ScopedSymbolTable &symbols) {
  return storage == StorageClass::Extern && !symbols.at_file_scope();
}

// Returns the definition made by a declaration of an object or function (C23 6.7p6, 6.9.2p1, p2). The next token must
// follow the declarator, since an '=' or a function body makes a definition.
DefinitionKind definition_of(ParserTokens &tokens, StorageSpecifier storage, QualifiedType type,
                             const Declarator &declarator, const ScopedSymbolTable &symbols) {
  const bool at_file_scope = symbols.at_file_scope();
  if (is_function(type.type))
    return function_body_follows(tokens, declarator, symbols) ? DefinitionKind::Definition
                                                              : DefinitionKind::DeclarationOnly;
  else if (at_file_scope && next_is(tokens, Punct::Eq)) return DefinitionKind::Definition;
  else if (storage == StorageSpecifier::Extern) return DefinitionKind::DeclarationOnly;
  else if (at_file_scope) return DefinitionKind::TentativeDefinition;
  else return DefinitionKind::Definition;
}

// Returns the identifier's kind. Typedef storage takes precedence over a function type.
OrdinaryIdentifier identifier_of(const DeclarationProperties &properties, QualifiedType type, SourceSite site,
                                 Linkage linkage, EntityID entity, DefinitionKind definition,
                                 const ScopedSymbolTable &symbols) {
  if (properties.storage == StorageSpecifier::Typedef) return TypedefName{type, site};
  else if (is_function(type.type)) {
    const bool is_inline = static_cast<bool>(properties.inline_site);
    // A block-scope declaration never rules out an inline definition. A file-scope one must be 'inline' without
    // 'extern' (C23 6.7.4p7).
    const bool allows_inline_definition =
        !symbols.at_file_scope() || (is_inline && properties.storage != StorageSpecifier::Extern);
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
                      .storage = storage_class_of(properties.storage),
                      .entity = entity,
                      .is_thread_local = static_cast<bool>(properties.thread_local_site),
                      .alignment = properties.alignment,
                      .definition = definition};
}

// Copy a declared function's parameters into the long arena. Returns an empty span for other declarators.
std::span<const Parameter> parameters_of(const Declarator &declarator, CompileContext &ctx) {
  if (const auto *function = function_operation_of(declarator))
    return ctx.long_arena().copy_array(std::span<const Parameter>(function->list.parameters));
  else return {};
}

// Store a 'constexpr' object's value in the innermost scope's entry, making the object a named constant (C23 6.6p7).
void store_named_constant(const NamedConstant &constant, const Declaration &declaration, ScopedSymbolTable &symbols,
                          CompileContext &ctx) {
  auto object = std::get<ObjectName>(*symbols.lookup_innermost(declaration.name));
  object.named_constant = ctx.long_arena().make<NamedConstant>(constant);
  symbols.define(declaration.name, object);
}

// Make a 'constexpr' scalar a named constant (C23 6.6p7) holding its initializer's value. Reject an initializer that
// C23 6.7.1p5 disallows.
std::expected<void, ParseError> define_named_constant(const Expression &value, const Declaration &declaration,
                                                      ScopedSymbolTable &symbols, CompileContext &ctx) {
  const auto constant = evaluate_named_constant(value, declaration.type.type);
  if (!constant) return std::unexpected(to_parse_error(constant.error()));
  store_named_constant(*constant, declaration, symbols, ctx);
  return {};
}

// Make a 'constexpr' array, structure or union a named constant (C23 6.6p7) after checking every scalar subobject of
// its converted initializer (C23 6.7.1p5).
std::expected<void, ParseError> define_named_subobjects(const Initializer &initializer, const Declaration &declaration,
                                                        ScopedSymbolTable &symbols, CompileContext &ctx) {
  if (const auto checked = check_constexpr_initializer(initializer, declaration.type, ctx); !checked) return checked;
  NamedConstant constant;
  if (is_record(declaration.type.type))
    constant.initializer = ctx.long_arena().make<InitializerList>(std::get<InitializerList>(initializer));
  store_named_constant(constant, declaration, symbols, ctx);
  return {};
}

// Convert a scalar's initializer to the object's type (C23 6.7.10p12). Reject a value forbidden by simple assignment
// (C23 6.5.16.1p1), or a non-constant value where a constant is required (C23 6.7.10p5). Record a 'constexpr' object's
// value as a named constant (C23 6.6p7).
std::expected<Expression, ParseError> convert_initializer(const Expression &value, const Declaration &declaration,
                                                          const DeclarationProperties &properties, const Token &equal,
                                                          ScopedSymbolTable &symbols, CompileContext &ctx) {
  if (!properties.constexpr_site) {
    const auto duration = storage_duration_of(*symbols.lookup_innermost(declaration.name));
    return convert_scalar_initializer(value, declaration.type, duration, equal, ctx);
  } else if (const auto converted = convert_for_assignment(value, declaration.type, ctx); !converted)
    return std::unexpected(ParseError{ParseErrorCode::InvalidAssignment, equal});
  // define_named_constant rejects a value that is not constant (C23 6.7.10p5).
  else if (const auto defined = define_named_constant(value, declaration, symbols, ctx); !defined)
    return std::unexpected(defined.error());
  else return *converted;
}

// <assignment-expression> | '{' <assignment-expression> [','] '}' (C23 6.7.9p2)
// Returns the initializer's expression, unconverted, after consuming any enclosing braces. Reads the initializer of an
// underspecified declaration, or of a 'constexpr' scalar. A temporary entry hides the declared identifier and any outer
// declaration of the same name (C23 6.2.1p7).
std::expected<Expression, ParseError> read_underspecified_initializer(ParserTokens &tokens, CompileContext &ctx,
                                                                      ScopedSymbolTable &symbols, IdentID name,
                                                                      SourceSite name_site) {
  const auto tag_type_count = ctx.types().tag_type_count();
  const ParseScope scope(symbols);
  symbols.define(name, ObjectName{.site = name_site, .in_own_initializer = true});
  const auto value = next_is(tokens, Punct::LCurly) ? read_braced_scalar(tokens, ctx, symbols)
                                                    : read_assignment_expression(tokens, ctx, symbols);
  // An underspecified declaration allows only ordinary identifiers, so reject a new struct, union or enum (C23 6.7p5).
  if (value && ctx.types().tag_type_count() != tag_type_count)
    return std::unexpected(ParseError{ParseErrorCode::TagInUnderspecifiedDeclaration, name_site});
  else return value;
}

// Returns the array bound set by an initializer (C23 6.7.10p15, p16, p23), or 0 for an empty list.
u64 initialized_bound(const Initializer &initializer) {
  if (const auto *string = std::get_if<Expression>(&initializer))
    return *std::get<const ArrayType *>(string->type.type)->count;
  const auto elements = std::get<InitializerList>(initializer).elements;
  return elements.empty() ? 0 : elements.back().index + 1;
}

// <initializer> ::= <assignment-expression> (C23 6.7.10)
// Returns a string literal with the array's type, and rejects any other expression (C23 6.7.10p15, p16, p17). The type
// must be an array.
std::expected<Initializer, ParseError> read_string_initializer(ParserTokens &tokens, CompileContext &ctx,
                                                               ScopedSymbolTable &symbols, QualifiedType type,
                                                               const Token &equal) {
  if (const auto value = read_assignment_expression(tokens, ctx, symbols); !value)
    return std::unexpected(value.error());
  else return convert_string_initializer(*value, type, equal, ctx);
}

// Make a 'constexpr' scalar a named constant holding its default initialization (C23 6.7.10p11). Returns an empty list
// as the initializer.
std::expected<Initializer, ParseError> define_empty_constant(const Declaration &declaration, const Token &equal,
                                                             ScopedSymbolTable &symbols, CompileContext &ctx) {
  // Zero converts to every scalar's default initialization (i.e., 0, 0.0, false or a null pointer).
  const QualifiedType type{ctx.builtin_types().get(IntKind::Int), {}};
  const Expression zero{type, ValueCategory::RValue, equal, IntegerConstant{0}};
  if (const auto defined = define_named_constant(zero, declaration, symbols, ctx); !defined)
    return std::unexpected(defined.error());
  else return InitializerList{};
}

// Consume a '{' immediately followed by a '}' and return true. Otherwise consume nothing.
bool match_empty_initializer(ParserTokens &tokens) {
  ParserTokens::Savepoint lookahead(tokens);
  if (match(tokens, Punct::LCurly) && match(tokens, Punct::RCurly)) return true;
  lookahead.rollback();
  return false;
}

// <initializer> ::= <assignment-expression> | <braced-initializer> (C23 6.7.10)
// Returns the declared object's initializer, completes an array of unknown size, and makes a 'constexpr' array,
// structure or union a named constant. The next token must be a '{', or the object must be an array.
std::expected<Initializer, ParseError> read_object_initializer(ParserTokens &tokens, CompileContext &ctx,
                                                               ScopedSymbolTable &symbols, Declaration &declaration,
                                                               const DeclarationProperties &properties,
                                                               const Token &equal) {
  // Use the entry's composite type, which has any bound from an earlier declaration (C23 6.2.7p4).
  auto object = std::get<ObjectName>(*symbols.lookup_innermost(declaration.name));
  const auto element_type = strip_array_types(object.type).type;
  // The entity to be initialized must be complete (C23 6.7.10p4).
  if (is_record(element_type) && !is_complete_object(element_type))
    return std::unexpected(ParseError{.code = ParseErrorCode::UnknownStorageSize,
                                      .site = declaration.name_site,
                                      .quoted_text = ctx.idents().text(declaration.name)});
  const Token &start = tokens.peek();
  // Read a 'constexpr' initializer with static duration, since it must be constant (C23 6.7.1p5, 6.7.10p5).
  const auto duration = properties.constexpr_site ? StorageDuration::Static : storage_duration_of(object);
  const auto initializer = next_is(tokens, Punct::LCurly)
                               ? read_braced_initializer(tokens, ctx, symbols, object.type, duration)
                               : read_string_initializer(tokens, ctx, symbols, object.type, equal);
  if (!initializer) return initializer;
  // Set the bound of an array of unknown size in both the declaration and the scope's entry (C23 6.7.10p15, p16, p23).
  else if (is_incomplete_array(object.type.type)) {
    const auto bound = initialized_bound(*initializer);
    // Reject an empty initializer for an array of unknown size (C23 6.7.10p4).
    if (bound == 0) return std::unexpected(ParseError{ParseErrorCode::InvalidArrayBound, start});
    const auto element = std::get<const ArrayType *>(object.type.type)->element;
    const auto completed = derive_array_type(element, bound, start, ctx);
    if (!completed) return std::unexpected(completed.error());
    object.type = *completed;
    symbols.define(declaration.name, object);
  }
  declaration.type = object.type;
  if (!properties.constexpr_site) return initializer;
  else if (const auto defined = define_named_subobjects(*initializer, declaration, symbols, ctx); !defined)
    return std::unexpected(defined.error());
  else return initializer;
}

// Read the initializer after a declarator. Return nullopt if no '=' follows. Convert a scalar's value as simple
// assignment does, and complete an array of unknown size. Reject a function (C23 6.7.10p4). Without braces, accept only
// a string literal for an array (C23 6.7.10p15, p16) and, for an automatic structure or union, an expression of
// compatible type (C23 6.7.10p14). For a 'constexpr' scalar, accept '{}' (C23 6.7.10p11) or a braced expression
// (C23 6.7.10p12). For a 'constexpr' array, accept a braced list or a string literal. For a 'constexpr' structure or
// union, accept a braced list. Check every scalar subobject (C23 6.7.1p5).
std::expected<std::optional<Initializer>, ParseError> read_initializer(ParserTokens &tokens, CompileContext &ctx,
                                                                       ScopedSymbolTable &symbols,
                                                                       Declaration &declaration,
                                                                       const DeclarationProperties &properties) {
  if (!next_is(tokens, Punct::Eq)) return std::nullopt;
  const Token &equal = tokens.advance();
  const QualifiedType type = declaration.type;
  if (is_function(type.type)) return std::unexpected(ParseError{ParseErrorCode::NotInitializable, equal});
  else if (is_array(type.type) ||
           (next_is(tokens, Punct::LCurly) && (!properties.constexpr_site || is_record(type.type))))
    return read_object_initializer(tokens, ctx, symbols, declaration, properties, equal);
  else if (properties.constexpr_site && is_record(type.type))
    return std::unexpected(ParseError{ParseErrorCode::UnsupportedInitializer, equal});
  else if (properties.constexpr_site && match_empty_initializer(tokens))
    return define_empty_constant(declaration, equal, symbols, ctx);
  // A ',' separates declarators, so read only an assignment expression (C23 6.7.10p1).
  else if (const auto value =
               properties.constexpr_site
                   ? read_underspecified_initializer(tokens, ctx, symbols, declaration.name, declaration.name_site)
                   : read_assignment_expression(tokens, ctx, symbols);
           !value)
    return std::unexpected(value.error());
  else return convert_initializer(*value, declaration, properties, equal, symbols, ctx);
}

// Declare an identifier, and return the innermost scope's entry for it.
std::expected<const OrdinaryIdentifier *, ParseError> declare(ScopedSymbolTable &symbols, const Token &name,
                                                              const DeclarationProperties &properties,
                                                              QualifiedType type, DefinitionKind definition,
                                                              CompileContext &ctx) {
  const auto linkage = declaration_linkage(properties, type, name, symbols);
  const auto identifier = identifier_of(properties, type, name, linkage, ctx.next_entity_id(), definition, symbols);
  if (const auto declared = declare_identifier(symbols, name, identifier, ctx); !declared)
    return std::unexpected(declared.error());
  else return symbols.lookup_innermost(name.ident_id());
}

bool is_volatile_or_restrict(const TypeQualifiers &qualifiers) noexcept {
  return qualifiers.is_volatile || qualifiers.is_restrict;
}

// Returns the declared type plus 'const', the type of a 'constexpr' object (C23 6.7.1p12). Returns an error for a
// function, a type with a volatile or restrict element or member, or a missing initializer (C23 6.7.1p5). For an
// inferred type, callers must have read the initializer. Otherwise the next token must follow the declarator.
std::expected<QualifiedType, ParseError> constexpr_object_type(ParserTokens &tokens, CompileContext &ctx,
                                                               QualifiedType type, const Token &name,
                                                               const DeclarationProperties &properties) {
  if (is_function(type.type))
    return std::unexpected(ParseError{ParseErrorCode::ConstexprNotVariable, properties.constexpr_site});
  else if (has_qualified_element_or_member(type, is_volatile_or_restrict))
    return std::unexpected(error_at(ParseErrorCode::ConstexprInvalidType, name));
  else if (!properties.auto_site && !next_is(tokens, Punct::Eq))
    return std::unexpected(error_at(ParseErrorCode::ConstexprRequiresInitializer, name));
  // Adding 'const' to an object type cannot fail.
  else return *ctx.types().qualify(type, {.is_const = true});
}

// Declare the identifier of a non-abstract declarator. The next token must follow the declarator or, for an inferred
// type, the initializer. Reject a void object, an invalid storage class on a function, a misplaced 'thread_local',
// function specifier or alignment specifier, an alignment less strict than the type's, a tag declared with 'constexpr',
// an invalid 'constexpr' object, and an incomplete tentative definition with internal linkage. Return the appended
// declaration, or null for a typedef name.
std::expected<Declaration *, ParseError> declare_declarator(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols,
                                                            const DeclarationProperties &properties,
                                                            const Declarator &declarator,
                                                            std::vector<Declaration> &declarations) {
  const bool is_typedef = properties.storage == StorageSpecifier::Typedef;
  const Token &name = *declarator.name;
  auto type = derive_type(properties.type, declarator.operations, ctx);
  if (!type) return std::unexpected(type.error());
  else if (!is_typedef && is_void(type->type)) return std::unexpected(ParseError{ParseErrorCode::VoidObject, name});
  // A function declaration takes no 'thread_local' (C23 6.7.1p4).
  else if (properties.thread_local_site && is_function(type->type))
    return std::unexpected(ParseError{ParseErrorCode::ThreadLocalFunction, properties.thread_local_site});
  // A block-scope object takes 'thread_local' only beside 'static' or 'extern' (C23 6.7.1p3).
  else if (properties.thread_local_site && !symbols.at_file_scope() && properties.storage == StorageSpecifier::None)
    return std::unexpected(ParseError{ParseErrorCode::ThreadLocalNonGlobal, properties.thread_local_site});
  // Only a function's identifier takes 'inline' or '_Noreturn', so objects and typedef names, even of function type,
  // take neither (C23 6.7.4p2).
  else if (const auto error = function_specifier_error(properties); error && (is_typedef || !is_function(type->type)))
    return std::unexpected(*error);
  else if (const auto error = alignment_specifier_error(properties)) return std::unexpected(*error);
  // A function declaration takes no alignment specifier either (C23 6.7.5p2).
  else if (properties.alignas_site && is_function(type->type))
    return std::unexpected(ParseError{ParseErrorCode::AlignasWrongDeclType, properties.alignas_site});
  else if (const auto error = underaligned_error(properties, type->type, ctx.layout())) return std::unexpected(*error);
  // 'constexpr' allows only ordinary identifiers, not a new tag (C23 6.7p5).
  else if (properties.constexpr_site && declares_or_defines_tag(properties))
    return std::unexpected(ParseError{ParseErrorCode::TagInUnderspecifiedDeclaration, properties.type_site});
  // A block-scope function takes no storage class other than 'extern' (C23 6.7.1p9).
  else if (!is_typedef && is_function(type->type) && !symbols.at_file_scope() &&
           properties.storage != StorageSpecifier::None && properties.storage != StorageSpecifier::Extern) {
    const auto code = properties.storage == StorageSpecifier::Static ? ParseErrorCode::StaticBlockFunction
                                                                     : ParseErrorCode::IllegalFunctionStorage;
    return std::unexpected(ParseError{code, properties.storage_site});
  }
  if (properties.constexpr_site) {
    type = constexpr_object_type(tokens, ctx, *type, name, properties);
    if (!type) return std::unexpected(type.error());
  }

  // The caller has consumed the '=', so definition_of cannot see that this is a definition.
  const auto definition = properties.auto_site ? DefinitionKind::Definition
                                               : definition_of(tokens, properties.storage, *type, declarator, symbols);
  if (const auto entry = declare(symbols, name, properties, *type, definition, ctx); !entry)
    return std::unexpected(entry.error());
  else if (is_typedef) return nullptr;
  // With internal linkage, a tentative definition needs a complete composite type (C23 6.9.2p3).
  else if (const auto *object = std::get_if<ObjectName>(*entry); definition == DefinitionKind::TentativeDefinition &&
                                                                 object->linkage == Linkage::Internal &&
                                                                 !is_complete_object(object->type.type))
    return std::unexpected(error_at(ParseErrorCode::UnknownStorageSize, name));
  else
    return &declarations.emplace_back(Declaration{.name = name.ident_id(),
                                                  .type = *type,
                                                  .storage = storage_class_of(properties.storage),
                                                  .type_site = properties.type_site,
                                                  .name_site = name,
                                                  .parameters = parameters_of(declarator, ctx),
                                                  .entity = entity_of(**entry),
                                                  .definition = definition,
                                                  .is_thread_local = static_cast<bool>(properties.thread_local_site),
                                                  .is_inline = static_cast<bool>(properties.inline_site),
                                                  .is_noreturn = static_cast<bool>(properties.noreturn_site),
                                                  .alignment = properties.alignment});
}

// Read any initializer into the declaration. A null declaration is a typedef name, so reject its '='.
std::expected<void, ParseError> read_declarator_initializer(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols,
                                                            const DeclarationProperties &properties,
                                                            Declaration *declaration) {
  if (!declaration) {
    if (const Token *equal = match(tokens, Punct::Eq))
      return std::unexpected(ParseError{ParseErrorCode::NotInitializable, *equal});
  } else if (is_block_scope_extern(declaration->storage, symbols) && next_is(tokens, Punct::Eq))
    return std::unexpected(ParseError{ParseErrorCode::BlockExternInitializer, declaration->name_site});
  else if (const auto initializer = read_initializer(tokens, ctx, symbols, *declaration, properties); !initializer)
    return std::unexpected(initializer.error());
  else if (*initializer) declaration->initializer = *initializer;
  return {};
}

// <init-declarator> ::= <declarator> ['=' <initializer>] (C23 6.7)
// Declare the identifier in the innermost scope, and append any object or function.
std::expected<void, ParseError> read_init_declarator(ParserTokens &tokens, CompileContext &ctx,
                                                     ScopedSymbolTable &symbols,
                                                     const DeclarationProperties &properties,
                                                     std::vector<Declaration> &declarations) {
  const auto declarator = read_declarator(tokens, ctx, symbols, DeclaratorName::Required);
  if (!declarator) return std::unexpected(declarator.error());
  const auto declaration = declare_declarator(tokens, ctx, symbols, properties, *declarator, declarations);
  if (!declaration) return std::unexpected(declaration.error());
  // An identifier is in scope within its own initializer (C23 6.2.1p7), so declare first. read_initializer hides a
  // 'constexpr' one.
  else return read_declarator_initializer(tokens, ctx, symbols, properties, *declaration);
}

// <direct-declarator> '=' (<assignment-expression> | '{' <assignment-expression> [','] '}') ';' (C23 6.7.9p2)
// Declare the identifier with the initializer's type after lvalue, array-to-pointer or function-to-pointer conversion,
// plus the declaration's qualifiers.
std::expected<void, ParseError> read_inferred_declaration(ParserTokens &tokens, CompileContext &ctx,
                                                          ScopedSymbolTable &symbols,
                                                          const DeclarationProperties &properties,
                                                          std::vector<Declaration> &declarations) {
  const auto declarator = read_declarator(tokens, ctx, symbols, DeclaratorName::Required);
  if (!declarator) return std::unexpected(declarator.error());
  const Token &name = *declarator->name;
  // Only parentheses may surround the identifier (C23 6.7.9p2).
  if (!declarator->operations.empty()) return std::unexpected(error_at(ParseErrorCode::AutoRequiresIdentifier, name));
  const Token *equal = match(tokens, Punct::Eq);
  if (!equal) return std::unexpected(error_at(ParseErrorCode::AutoRequiresInitializer, name));
  else if (is_block_scope_extern(storage_class_of(properties.storage), symbols))
    return std::unexpected(ParseError{ParseErrorCode::BlockExternInitializer, name});
  const auto value = read_underspecified_initializer(tokens, ctx, symbols, name.ident_id(), name);
  if (!value) return std::unexpected(value.error());
  // Follow Clang, which rejects inferring a type from a bit-field.
  else if (source_bit_field(*value)) return std::unexpected(ParseError{ParseErrorCode::AutoBitField, *equal});
  else if (properties.constexpr_site && is_record(value->type.type))
    return std::unexpected(ParseError{ParseErrorCode::UnsupportedInitializer, *equal});
  // Reject a second declarator, since an underspecified declaration declares one identifier (C23 6.7p12).
  else if (next_is(tokens, Punct::Comma))
    return std::unexpected(error_at(ParseErrorCode::AutoMultipleDeclarators, tokens.peek()));

  auto inferred_properties = properties;
  const QualifiedType converted = ctx.types().unqualified(decay(*value, ctx).type);
  // qualify fails only for 'restrict' on a type other than an object pointer.
  if (const auto type = ctx.types().qualify(converted, properties.type.qualifiers); !type)
    return std::unexpected(error_at(ParseErrorCode::RestrictedObject, name));
  else inferred_properties.type = *type;

  const auto declaration = declare_declarator(tokens, ctx, symbols, inferred_properties, *declarator, declarations);
  if (!declaration) return std::unexpected(declaration.error());
  // declare_declarator returns null only for a typedef name, and select_storage rejects 'typedef' beside an inferring
  // 'auto'.
  const auto initializer = convert_initializer(*value, **declaration, inferred_properties, *equal, symbols, ctx);
  if (!initializer) return std::unexpected(initializer.error());
  (*declaration)->initializer = *initializer;
  return read_punct(tokens, Punct::Semi);
}

// <init-declarator-list> ';' | <declarator> <function-body> (C23 6.7, 6.9.1)
// Stops at the first failed declarator, keeping the names and declarations of earlier ones.
std::expected<void, ParseError> read_declarators(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                 const DeclarationProperties &properties,
                                                 std::vector<Declaration> &declarations) {
  const auto declarator = read_declarator(tokens, ctx, symbols, DeclaratorName::Required);
  if (!declarator) return std::unexpected(declarator.error());
  const auto declaration = declare_declarator(tokens, ctx, symbols, properties, *declarator, declarations);
  if (!declaration) return std::unexpected(declaration.error());
  // The storage class of a function definition must not be 'typedef' (C23 6.9.1p4).
  else if (*declaration && function_body_follows(tokens, *declarator, symbols))
    return read_function_body(tokens, ctx, symbols, **declaration,
                              function_operation_of(*declarator)->list.prototype_scope);
  else if (const auto initialized = read_declarator_initializer(tokens, ctx, symbols, properties, *declaration);
           !initialized)
    return initialized;
  else
    return read_remaining_declarators(
        tokens, [&] { return read_init_declarator(tokens, ctx, symbols, properties, declarations); });
}

} // namespace

std::expected<void, ParseError> read_declaration(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                 std::vector<Declaration> &declarations) {
  if (keyword_at(tokens.peek(), ctx) == Keyword::StaticAssert)
    return read_declaration_static_assert(tokens, ctx, symbols);
  else if (starts_forward_declaration(tokens, ctx)) return read_forward_declaration(tokens, ctx, symbols);
  const auto properties = read_declaration_specifiers(tokens, ctx, symbols);
  if (!properties) return std::unexpected(properties.error());
  // C23 6.9p2
  else if (properties->storage == StorageSpecifier::Register && symbols.at_file_scope())
    return std::unexpected(ParseError{ParseErrorCode::FileScopeRegister, properties->storage_site});
  // C23 6.9p2
  else if (properties->storage == StorageSpecifier::Auto && symbols.at_file_scope())
    return std::unexpected(ParseError{ParseErrorCode::FileScopeAuto, properties->storage_site});
  // Without a declarator, 'inline' and '_Noreturn' have no function to apply to (C23 6.7.4p2).
  else if (const auto error = function_specifier_error(*properties); error && next_is(tokens, Punct::Semi))
    return std::unexpected(*error);
  // C23 6.7.5p2 forbids an alignment specifier beside 'typedef' or 'register', even without a declarator.
  else if (const auto error = alignment_specifier_error(*properties); error && next_is(tokens, Punct::Semi))
    return std::unexpected(*error);
  // Reject 'enum' <identifier> <enum-type-specifier> without an enumerator list unless it is a whole declaration (C23
  // 6.7.2.2p6).
  else if (declares_enum_without_enumerator_list(*properties)) {
    if (!storage_site_of(*properties) && properties->type.qualifiers == TypeQualifiers{} && match(tokens, Punct::Semi))
      return {};
    else return std::unexpected(ParseError{ParseErrorCode::EnumBaseInTypeSpecifier, properties->type_site});
  }
  // A specifier that declares a tag or the members of an enumeration needs no declarator (C23 6.7p2).
  else if (declares_or_defines_tag(*properties) && !defines_untagged_record(*properties) && match(tokens, Punct::Semi))
    return {};
  // Reject a declaration that declares nothing (C23 6.7p2).
  else if (next_is(tokens, Punct::Semi))
    return std::unexpected(ParseError{ParseErrorCode::DeclaresNothing, properties->type_site});
  else if (properties->auto_site) return read_inferred_declaration(tokens, ctx, symbols, *properties, declarations);
  else return read_declarators(tokens, ctx, symbols, *properties, declarations);
}

} // namespace pepp::tc::c
