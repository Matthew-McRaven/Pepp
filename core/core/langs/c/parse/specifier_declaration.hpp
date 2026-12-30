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
#pragma once

#include <optional>
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/parse/attribute_specifier.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_state.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"
#include "core/langs/c/parse/tag.hpp"

namespace pepp::tc::c {

// A declaration's storage-class specifier (C23 6.7.1). Unlike StorageClass, it includes Typedef and Auto.
enum class StorageSpecifier : u8 { None, Extern, Static, Typedef, Register, Auto };

// The storage-class specifiers of a declaration (C23 6.7.1p2).
struct Storage {
  StorageSpecifier specifier = StorageSpecifier::None;
  // Unset for StorageSpecifier::None.
  SourceSite site;
  // Unset without 'thread_local'.
  SourceSite thread_local_site;
  // Unset without 'constexpr'.
  SourceSite constexpr_site;
  // Site of the 'auto' inferring the type (C23 6.7.9p1). Unset without an inferred type. The storage-class specifier
  // excludes this 'auto'.
  SourceSite auto_site;
};

// The function specifiers of a declaration (C23 6.7.4p1).
struct FunctionSpecifiers {
  // Site of the first 'inline'. Unset without 'inline'.
  SourceSite inline_site;
  // Site of the first '_Noreturn'. Unset without '_Noreturn'.
  SourceSite noreturn_site;
};

struct DeclarationSpecifiers {
  // The specified type. 'void' plus the declaration's qualifiers until the initializer supplies an inferred type (C23
  // 6.7.9p2).
  QualifiedType type;
  Storage storage;
  FunctionSpecifiers function_specifiers;
  SourceSite type_site;
  // Site of the first 'alignas'. Unset without 'alignas'.
  SourceSite alignas_site;
  // The strictest alignment specified, in bytes. 0 if no alignment specifier has a nonzero operand.
  u32 alignment = 0;
  // Unset unless a struct, union or enum specifier gives the type.
  std::optional<TagUse> tag_use;
  // The attributes that appertain to each declared entity (C23 6.7p7).
  AttributeSpecifiers attributes = {};
  // The evaluated operand of a typeof specifier (C23 6.7.2.5p4), or null. Owned by the long arena.
  const Expression *typeof_operand = nullptr;
};

// Set the attributes written before the specifiers, keeping those of the GNU attributes among the specifiers.
void add_leading_attributes(DeclarationSpecifiers &specifiers, const AttributeSpecifiers &attributes);

// Returns the specifier's storage class, or None for Typedef and Auto. A block-scope object with None has automatic
// storage duration.
StorageClass storage_class_of(StorageSpecifier storage);
// Returns the storage duration of an object or compound literal with these specifiers in the innermost scope (C23
// 6.2.4p3 to p5, 6.5.2.5p4).
StorageDuration storage_duration_of(const DeclarationSpecifiers &specifiers, const ScopedSymbolTable &symbols);
// Returns the site of the storage-class specifier, else of 'thread_local', else of 'constexpr', else of an inferring
// 'auto'. Returns the default site if none is written.
SourceSite storage_site_of(const DeclarationSpecifiers &specifiers);
// Returns the error for 'inline', else for '_Noreturn', or nullopt if neither is written. Callers must report it only
// where no function is declared (C23 6.7.4p2).
std::optional<ParseError> function_specifier_error(const DeclarationSpecifiers &specifiers);
// Returns an error for an alignment specifier beside 'register' or 'typedef' (C23 6.7.5p2), or nullopt.
std::optional<ParseError> alignment_specifier_error(const DeclarationSpecifiers &specifiers);
// Returns an error for 'register' or 'auto' at file scope (C23 6.9p2), or nullopt.
std::optional<ParseError> file_scope_storage_error(const DeclarationSpecifiers &specifiers,
                                                   const ScopedSymbolTable &symbols);
// Returns an error for 'thread_local' in a block without 'static' or 'extern' (C23 6.7.1p3), or nullopt.
std::optional<ParseError> thread_local_scope_error(const DeclarationSpecifiers &specifiers,
                                                   const ScopedSymbolTable &symbols);
// Returns an error at the 'constexpr' for a function type, or at the object for a variably modified type or a volatile
// or restrict element or member (C23 6.7.1p5), otherwise nullopt.
std::optional<ParseError> constexpr_type_error(const DeclarationSpecifiers &specifiers, QualifiedType type,
                                               SourceSite object_site);
// Returns an error at the type specifier if a 'constexpr' declaration declares a tag, since an underspecified
// declaration allows only ordinary identifiers (C23 6.7p5), otherwise nullopt.
std::optional<ParseError> constexpr_tag_error(const DeclarationSpecifiers &specifiers);
// Returns the type plus 'const', the type of a 'constexpr' object (C23 6.7.1p12).
QualifiedType constexpr_object_type_of(QualifiedType type, CompileContext &ctx);
// Returns an error if the specified alignment is less strict than the type's (C23 6.7.5p5), or nullopt. Also returns
// nullopt for an incomplete type other than an array of unknown size.
std::optional<ParseError> underaligned_error(const DeclarationSpecifiers &specifiers, TypeRef type,
                                             const DataLayout &layout);
// Returns true for 'enum' <identifier> <enum-type-specifier> without an enumerator list (C23 6.7.2.2p6). The other ways
// to give an enumerated type without a list (i.e., 'enum' <identifier>, a typedef name, typeof) declare no tag.
bool declares_enum_without_enumerator_list(const DeclarationSpecifiers &specifiers);
// Returns true if a struct, union or enum specifier declares a tag or defines a type.
bool declares_or_defines_tag(const DeclarationSpecifiers &specifiers);
// Returns true for an untagged struct or union definition.
bool defines_untagged_record(const DeclarationSpecifiers &specifiers);
// Returns true for const, volatile, restrict, and _Atomic.
bool is_type_qualifier(Keyword keyword);
// Set the keyword's qualifier, and return true. Returns false for non-qualifiers and for _Atomic, which is unsupported.
bool add_qualifier(TypeQualifiers &qualifiers, Keyword keyword);
// Returns the keyword of an undiagnosed declaration specifier, otherwise nullopt.
std::optional<Keyword> specifier_keyword_at(const Token &token, const CompileContext &ctx);
// Returns the type of an undiagnosed typedef name, otherwise nullopt.
std::optional<QualifiedType> typedef_type_at(const Token &token, const ScopedSymbolTable &symbols);
// Returns true if the token is an undiagnosed specifier keyword or typedef name, or starts a GNU attribute.
bool starts_specifier(const Token &token, const CompileContext &ctx, const ScopedSymbolTable &symbols);
// <declaration-specifiers> ::=
//     (<gnu-attributes> <declaration-specifier>)+ <gnu-attributes> [<attribute-specifier-sequence>] (C23 6.7)
// Resolve the leading declaration specifiers, rejecting unsupported or conflicting combinations and an invalid _BitInt
// width.
DeclarationSpecifiers parse_declaration_specifiers(ParserState &parser);

// <specifier-qualifier-list> ::=
//     (<gnu-attributes> <type-specifier-qualifier>)+ <gnu-attributes> [<attribute-specifier-sequence>] (C23 6.7.2.1)
// Return the leading specifiers as parse_declaration_specifiers does, but reject storage-class and function
// specifiers, and 'enum' <identifier> <enum-type-specifier> without an enumerator list.
DeclarationSpecifiers parse_specifier_qualifier_list(ParserState &parser);

// [<storage-class-specifiers>] <specifier-qualifier-list> (C23 6.5.2.5p1)
// Returns a type name's specifiers as parse_specifier_qualifier_list does, but accepts leading
// 'static', 'thread_local', 'register' or 'constexpr' (C23 6.5.2.5p5) and rejects any other storage-class specifier.
// Callers must reject a leading storage-class specifier unless a compound literal follows.
DeclarationSpecifiers parse_compound_literal_specifiers(ParserState &parser);

} // namespace pepp::tc::c
