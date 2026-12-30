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

#include <span>
#include "core/compile/source/source_table.hpp"
#include "core/integers.h"
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/token.hpp"

namespace pepp::tc::c {

// An intmax_t or uintmax_t value, sign- or zero-extended to 64 bits.
struct PPValue {
  u64 bits = 0;
  bool is_unsigned = false;

  bool is_negative() const noexcept { return !is_unsigned && static_cast<i64>(bits) < 0; }
};

/*
 * TODO: Replace this evaluator with langs/expr, so that the assembler, ld, and #if share one. That needs:
 *   - A ternary node. Kind is a bit mask the assembler matches on, so the printer, traversal, and evaluator change too.
 *     The evaluator already short-circuits && and ||, so ?: would skip the untaken arm the same way.
 *   - C integer constants in the expression lexer: octal, 0b, u/l/ll/wb suffixes, and C23 separators (see
 *     parse_integer_constant).
 *   - Character constants that keep the multi-character, wide, and u/U forms the C lexer decodes.
 *   - A token source, so the preprocessor does not rebuild text from its expanded list and map error locations back.
 * Tests of #if in test/core/langs/c/pp/preprocessor.cpp must keep passing.
 */
PPValue evaluate_if(CompileContext &ctx, std::span<const Token> tokens, support::SourceLocation line_end);

} // namespace pepp::tc::c
