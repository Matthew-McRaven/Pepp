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

#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/pragma_pack.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

class CompileContext;

struct ParserState {
  Cursor &tokens;
  CompileContext &ctx;
  ScopedSymbolTable &symbols;
  const AlignPackStack &pack;
  // The type of the enclosing function definition, or null at file scope. The result is void or a complete object type.
  const FunctionType *function_type = nullptr;
  // The name of the enclosing function definition, or falsey at file scope.
  IdentID function_name{};
  // The array designated by '__func__', or null before its first use. Owned by the long arena.
  const Expression *function_name_array = nullptr;
};

} // namespace pepp::tc::c
