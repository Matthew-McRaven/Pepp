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

#include "core/langs/c/parse/parser.hpp"
#include <algorithm>
#include <span>
#include <variant>
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/parse/declaration.hpp"
#include "core/langs/c/parse/ordinary_identifier.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_state.hpp"
#include "core/langs/c/parse/recovery.hpp"
#include "core/langs/c/types/builtin_function.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

namespace {

// Returns the type, completing an array of unknown size to one element (C23 6.9.2p5).
QualifiedType completed_array(QualifiedType type, CompileContext &ctx) {
  if (!is_incomplete_array(type.type)) return type;
  // The element of an array type is complete, so array_of always succeeds.
  else return {*ctx.types().array_of(cast_as<ArrayType>(type.type).element, 1), type.qualifiers};
}

} // namespace

Parser::Parser(CompileContext &ctx, Preprocessor &preprocessor)
    : _ctx(ctx), _pragma_filter(preprocessor, ctx, _pack), _tokens(_pragma_filter) {
  _symbols.push_scope(); // File scope.
  const QualifiedType va_list{va_list_type(ctx.types(), ctx.builtin_types()), {}};
  const IdentID name = ctx.idents().intern("__builtin_va_list");
  _symbols.declare(name, TypedefName{.type = ctx.types().make_typedef(name, va_list, {}), .site = {}});
}

std::optional<Declaration> Parser::next_declaration() {
  if (_next_pending_index < _pending_declarations.size()) return _pending_declarations[_next_pending_index++];
  _pending_declarations.clear();
  _next_pending_index = 0;
  ParserState parser{_tokens, _ctx, _symbols, _pack};
  // Keep reading while a declaration yields nothing (e.g., a typedef, or an error before any declarator is declared).
  while (!_tokens.peek().is_eof()) {
    Cursor::Checkpoint checkpoint(_tokens);
    try {
      parse_declaration(parser, _pending_declarations, parse_attribute_specifier_sequence(_tokens, _ctx));
    } catch (const ParseError &error) {
      report_error(_ctx, error, _tokens.peek());
      synchronize(_tokens, _tokens.matched(), _ctx, _symbols, error.code);
    }
    if (!_pending_declarations.empty()) return _pending_declarations[_next_pending_index++];
  }
  return std::nullopt;
}

std::vector<Declaration> Parser::tentative_definitions() {
  std::vector<Declaration> definitions;
  for (const IdentID name : _symbols.names_with_linkage()) {
    // The file scope lacks a name declared only inside functions, so get_if receives null.
    const auto *object = std::get_if<ObjectName>(_symbols.lookup_innermost(name));
    if (!object || object->definition != DefinitionKind::TentativeDefinition) continue;
    const auto type = completed_array(object->type, _ctx);
    if (is_complete_object(type.type))
      definitions.push_back({.name = name,
                             .type = type,
                             .storage = StorageClass::None,
                             .linkage = object->linkage,
                             .type_site = object->site,
                             .name_site = object->site,
                             .entity = object->entity,
                             .definition = DefinitionKind::Definition,
                             .duration = object->duration});
    // declare_declarator already reported an incomplete type with internal linkage.
    else if (object->linkage != Linkage::Internal)
      report_error(_ctx, {ParseErrorCode::UnknownStorageSize, object->site, _ctx.idents().text(name)}, _tokens.peek());
  }
  return definitions;
}

void Parser::report_undefined_inline_functions() {
  for (const IdentID name : _symbols.names_with_linkage()) {
    const auto *function = std::get_if<FunctionName>(_symbols.lookup_external_scope(name));
    if (function && function->linkage == Linkage::External && function->is_inline && !function->is_defined)
      report_error(_ctx, {ParseErrorCode::UndefinedInline, function->site, _ctx.idents().text(name)}, _tokens.peek());
  }
}

void Parser::report_undefined_internal_functions() {
  const auto uses = _symbols.internal_function_uses();
  for (const IdentID name : _symbols.names_with_linkage()) {
    const auto *function = std::get_if<FunctionName>(_symbols.lookup_external_scope(name));
    if (function && function->linkage == Linkage::Internal && !function->is_defined &&
        std::ranges::contains(uses, name))
      report_diagnostic(_ctx, function->site, Severity::Warning,
                        fmt::format("'{}' used but never defined", _ctx.idents().text(name)));
  }
}

void Parser::report_inline_statics() {
  // An inline definition is external in GNU C89, so it may use any identifier.
  if (_ctx.options().std < LangStandard::C99) return;
  for (const auto &[name, site, internal_name] : _symbols.inline_statics()) {
    const auto *function = std::get_if<FunctionName>(_symbols.lookup_external_scope(name));
    if (!function || !function->allows_inline_definition) continue;
    else if (!internal_name) report_error(_ctx, {ParseErrorCode::StaticLocalInExternInline, site}, _tokens.peek());
    else
      report_diagnostic(_ctx, site, Severity::Warning,
                        fmt::format("'{}' is static but used in inline function '{}' which is not static",
                                    _ctx.idents().text(internal_name), _ctx.idents().text(name)));
  }
}

void Parser::mark_inline_definitions(std::span<Declaration> declarations) {
  // GNU C89 exports a plain inline definition. TODO: export no 'extern inline' definition under GNU C89.
  if (_ctx.options().std < LangStandard::C99) return;
  for (Declaration &declaration : declarations) {
    if (!declaration.body) continue;
    const auto *function = std::get_if<FunctionName>(_symbols.lookup_external_scope(declaration.name));
    declaration.is_inline_definition =
        function && function->linkage == Linkage::External && function->allows_inline_definition;
  }
}

void Parser::apply_redeclarations(std::span<Declaration> declarations) {
  for (Declaration &declaration : declarations) {
    const auto *identifier = _symbols.lookup_external_scope(declaration.name);
    if (const auto *object = std::get_if<ObjectName>(identifier)) declaration.alignment = object->alignment;
    else if (const auto *function = std::get_if<FunctionName>(identifier))
      declaration.is_noinline = function->is_noinline;
  }
}

// As in GCC and Clang, accepts an empty translation unit, which C23 6.9p1 forbids.
TranslationUnit Parser::parse_translation_unit() {
  std::vector<Declaration> declarations;
  while (const auto declaration = next_declaration()) declarations.push_back(*declaration);
  auto implied = tentative_definitions();
  report_undefined_inline_functions();
  report_undefined_internal_functions();
  report_inline_statics();
  mark_inline_definitions(declarations);
  apply_redeclarations(declarations);
  apply_redeclarations(implied);
  return {_ctx.long_arena().copy_array(std::span<const Declaration>(declarations)),
          _ctx.long_arena().copy_array(std::span<const Declaration>(implied))};
}

} // namespace pepp::tc::c
