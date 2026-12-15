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

#include "core/langs/c/pp/directive_processor.hpp"
#include <utility>
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/macro.hpp"
#include "core/langs/c/vfs.hpp"

namespace pepp::tc::c {

DirectiveProcessor::DirectiveProcessor(CompileContext &ctx, MacroTable &macros, SourceStack &sources, Expander expand)
    : _ctx(ctx), _macros(macros), _sources(sources), _expand(std::move(expand)) {}

void DirectiveProcessor::run_define(SpanCursor &cursor) {
  if (const auto defined = read_macro_definition(_ctx, _macros, cursor); !defined)
    report_error(_ctx, defined.error());
}

void DirectiveProcessor::run_undef(const Token &hash, SpanCursor &cursor) {
  if (const auto undefined = read_macro_undefinition(_macros, cursor, hash); !undefined)
    report_error(_ctx, undefined.error());
}

std::optional<std::span<Token>> DirectiveProcessor::run_pragma(const Token &hash, SpanCursor &cursor) {
  if (match_ident(cursor, ReservedIdent::Once)) {
    if (hash.location.file)
      _pragma_once.insert(VirtualFS::normalize_path(_ctx.sources().name(hash.location.file)));
    return std::nullopt;
  }
  // Keep any other pragma for later stages and -E output.
  std::vector<Token> kept{hash};
  for (const Token &t : cursor.line()) kept.push_back(t);
  return _ctx.short_arena().copy_array(std::span<const Token>(kept));
}

} // namespace pepp::tc::c
