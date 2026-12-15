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

#include <optional>
#include "core/compile/lex/token_buffer.hpp"
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/pp/preproc.hpp"

namespace pepp::tc::c {

class Parser {
public:
  // The preprocessor must be open and use the same context.
  Parser(CompileContext &ctx, Preprocessor &preprocessor);

  // Return the next complete declaration, or an empty result at EOF. Report errors through the context.
  std::optional<ObjectDeclaration> next_declaration();
  // Collect declarations remaining in the stream.
  TranslationUnit parse_translation_unit();

private:
  CompileContext &_ctx;
  lex::TokenBuffer<Token, Preprocessor> _tokens;
};

} // namespace pepp::tc::c
