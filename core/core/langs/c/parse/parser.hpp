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
#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

class Parser {
public:
  // The preprocessor must be open and share the parser's context.
  Parser(CompileContext &ctx, Preprocessor &preprocessor);

  // Return the next object or function, or nullopt at EOF. Report a failed declaration and skip to its end. Still
  // return the objects and functions of declarators read before the error.
  std::optional<Declaration> next_declaration();
  // Return the definition implied at the end of the unit for each object's tentative definitions (C23 6.9.2p2), and
  // report each externally linked object whose type stays incomplete. Call once, after next_declaration returns
  // nullopt.
  std::vector<Declaration> tentative_definitions();
  // Report each inline function with external linkage that has no definition (C23 6.7.4p7). Call once, after
  // next_declaration returns nullopt.
  void report_undefined_inline_functions();
  // Warn of each function with internal linkage that is used in an expression and never defined (C23 6.9p3). Call once,
  // after next_declaration returns nullopt.
  void report_undefined_internal_functions();
  // Report each modifiable static object in a definition that is still an inline definition at the end of the unit (C23
  // 6.7.4p3), since a later declaration can make it external. Call once, after next_declaration returns nullopt.
  void report_inline_statics();
  // Set is_inline_definition on each inline definition (C23 6.7.4p7). Call after next_declaration returns nullopt.
  void mark_inline_definitions(std::span<Declaration> declarations);
  // Give each declaration its object's alignment or its function's noinline attribute, which another declaration may
  // set. Call after next_declaration returns nullopt.
  void apply_redeclarations(std::span<Declaration> declarations);
  // Return the remaining declarations and the tentative definitions. Calls the functions above.
  TranslationUnit parse_translation_unit();

private:
  CompileContext &_ctx;
  AlignPackStack _pack;
  PragmaFilter _pragma_filter;
  Cursor _tokens;
  ScopedSymbolTable _symbols;
  std::vector<Declaration> _pending_declarations;
  std::size_t _next_pending_index = 0;
};

} // namespace pepp::tc::c
