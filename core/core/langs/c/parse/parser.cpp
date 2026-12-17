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

Parser::Parser(CompileContext &ctx, Preprocessor &preprocessor)
    : _ctx(ctx), _pragma_filter(preprocessor), _tokens(_pragma_filter) {
  _symbols.push_scope(); // File scope.
}

std::optional<Declaration> Parser::next_declaration() {
  if (_next_pending_index < _pending_declarations.size()) return _pending_declarations[_next_pending_index++];
  _pending_declarations.clear();
  _next_pending_index = 0;
  // Keep reading while a declaration yields nothing (e.g., a typedef, or an error before any declarator is declared).
  while (!_tokens.peek().is_eof()) {
    ParserTokens::Checkpoint checkpoint(_tokens);
    const auto result = read_declaration(_tokens, _ctx, _symbols, _pending_declarations);
    if (!result) {
      report_parse_error(_ctx, result.error(), _tokens.peek());
      recover_declaration(_tokens, _tokens.matched(), _ctx, _symbols, result.error().code);
    }
    if (!_pending_declarations.empty()) return _pending_declarations[_next_pending_index++];
  }
  return std::nullopt;
}

TranslationUnit Parser::parse_translation_unit() {
  std::vector<Declaration> declarations;
  while (const auto declaration = next_declaration()) declarations.push_back(*declaration);
  return {_ctx.long_arena().copy_array(std::span<const Declaration>(declarations))};
}

} // namespace pepp::tc::c
