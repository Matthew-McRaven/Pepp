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
#include "core/langs/c/parse/declaration.hpp"
#include "core/langs/c/parse/ordinary_identifier.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_state.hpp"
#include "core/langs/c/parse/recovery.hpp"

namespace pepp::tc::c {

namespace {

// Returns the type, completing an array of unknown size to one element (C23 6.9.2p5).
QualifiedType completed_array(QualifiedType type, CompileContext &ctx) {
  if (!is_incomplete_array(type.type)) return type;
  // The element of an array type is complete, so array_of always succeeds.
  else return {*ctx.types().array_of(std::get<const ArrayType *>(type.type)->element, 1), type.qualifiers};
}

// Order names by first declaration, since entity IDs increase with it. Needed because a scope lists them in no
// particular order.
void sort_by_entity(std::vector<std::pair<IdentID, OrdinaryIdentifier>> &names) {
  std::ranges::sort(names, {}, [](const auto &entry) { return entity_of(entry.second); });
}

} // namespace

Parser::Parser(CompileContext &ctx, Preprocessor &preprocessor)
    : _ctx(ctx), _pragma_filter(preprocessor, ctx, _pack), _tokens(_pragma_filter) {
  _symbols.push_scope(); // File scope.
}

std::optional<Declaration> Parser::next_declaration() {
  if (_next_pending_index < _pending_declarations.size()) return _pending_declarations[_next_pending_index++];
  _pending_declarations.clear();
  _next_pending_index = 0;
  ParserState parser{_tokens, _ctx, _symbols, _pack};
  // Keep reading while a declaration yields nothing (e.g., a typedef, or an error before any declarator is declared).
  while (!_tokens.peek().is_eof()) {
    ParserTokens::Checkpoint checkpoint(_tokens);
    const auto result = read_declaration(parser, _pending_declarations);
    if (!result) {
      report_parse_error(_ctx, result.error(), _tokens.peek());
      recover_declaration(_tokens, _tokens.matched(), _ctx, _symbols, result.error().code);
    }
    if (!_pending_declarations.empty()) return _pending_declarations[_next_pending_index++];
  }
  return std::nullopt;
}

std::vector<Declaration> Parser::tentative_definitions() {
  std::vector<Declaration> definitions;
  auto file_scope = _symbols.copy_innermost_scope().ordinary;
  sort_by_entity(file_scope);
  for (const auto &[name, identifier] : file_scope) {
    const auto *object = std::get_if<ObjectName>(&identifier);
    if (!object || object->definition != DefinitionKind::TentativeDefinition) continue;
    const auto type = completed_array(object->type, _ctx);
    const bool is_internal = object->linkage == Linkage::Internal;
    if (is_complete_object(type.type))
      definitions.push_back({.name = name,
                             .type = type,
                             .storage = is_internal ? StorageClass::Static : StorageClass::None,
                             .type_site = object->site,
                             .name_site = object->site,
                             .entity = object->entity,
                             .definition = DefinitionKind::Definition,
                             .duration = object->duration,
                             .alignment = object->alignment});
    // declare_declarator already reported an incomplete type with internal linkage.
    else if (!is_internal)
      report_parse_error(
          _ctx,
          {.code = ParseErrorCode::UnknownStorageSize, .site = object->site, .quoted_text = _ctx.idents().text(name)},
          _tokens.peek());
  }
  return definitions;
}

void Parser::report_undefined_inline_functions() {
  auto names = _symbols.copy_external_scope();
  sort_by_entity(names);
  for (const auto &[name, identifier] : names) {
    const auto *function = std::get_if<FunctionName>(&identifier);
    if (function && function->linkage == Linkage::External && function->is_inline && !function->is_defined)
      report_parse_error(
          _ctx,
          {.code = ParseErrorCode::UndefinedInline, .site = function->site, .quoted_text = _ctx.idents().text(name)},
          _tokens.peek());
  }
}

void Parser::report_inline_statics() {
  for (const auto &[name, site] : _symbols.inline_statics()) {
    const auto *function = std::get_if<FunctionName>(_symbols.lookup_external_scope(name));
    if (function && function->allows_inline_definition)
      report_parse_error(_ctx, {ParseErrorCode::StaticLocalInExternInline, site}, _tokens.peek());
  }
}

void Parser::mark_inline_definitions(std::span<Declaration> declarations) {
  // GNU C89 exports a plain inline definition. TODO: export no 'extern inline' definition under GNU C89.
  if (_ctx.options().std < CStd::C99) return;
  for (Declaration &declaration : declarations) {
    if (!declaration.body) continue;
    const auto *function = std::get_if<FunctionName>(_symbols.lookup_external_scope(declaration.name));
    declaration.is_inline_definition =
        function && function->linkage == Linkage::External && function->allows_inline_definition;
  }
}

TranslationUnit Parser::parse_translation_unit() {
  std::vector<Declaration> declarations;
  while (const auto declaration = next_declaration()) declarations.push_back(*declaration);
  const auto implied = tentative_definitions();
  report_undefined_inline_functions();
  report_inline_statics();
  mark_inline_definitions(declarations);
  return {_ctx.long_arena().copy_array(std::span<const Declaration>(declarations)),
          _ctx.long_arena().copy_array(std::span<const Declaration>(implied))};
}

} // namespace pepp::tc::c
