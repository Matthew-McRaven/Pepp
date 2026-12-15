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

#include <span>
#include <vector>
#include "core/langs/c/parse/declaration.hpp"
#include "core/langs/c/parse/parser.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/recovery.hpp"

namespace pepp::tc::c {

Parser::Parser(CompileContext &ctx, Preprocessor &preprocessor) : _ctx(ctx), _tokens(preprocessor) {
  _symbols.push_scope(); // File scope.
}

std::optional<ObjectDeclaration> Parser::next_declaration() {
  if (_next_object_index < _pending_objects.size()) return _pending_objects[_next_object_index++];
  _pending_objects.clear();
  _next_object_index = 0;
  // Keep reading past typedefs and failed declarations, which yield no object.
  while (!_tokens.peek().is_eof()) {
    ParserTokens::Checkpoint checkpoint(_tokens);
    const auto result = read_declaration(_tokens, _ctx, _symbols, _pending_objects);
    if (!result) {
      _pending_objects.clear();
      report_parse_error(_ctx, result.error(), _tokens.peek());
      recover_declaration(_tokens, _ctx, _symbols, result.error().code);
    } else if (!_pending_objects.empty()) return _pending_objects[_next_object_index++];
  }
  return std::nullopt;
}

TranslationUnit Parser::parse_translation_unit() {
  std::vector<ObjectDeclaration> declarations;
  while (const auto declaration = next_declaration()) declarations.push_back(*declaration);
  return {_ctx.long_arena().copy_array(std::span<const ObjectDeclaration>(declarations))};
}

} // namespace pepp::tc::c
