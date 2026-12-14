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

#include "core/langs/c/pp/preproc.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {

Token *Preprocessor::expand_builtin(Builtin builtin, Token *tok) {
  switch (builtin) {
  case Builtin::File: {
    const auto id = _ctx.locations().file_of(*tok);
    return make_synthetic_string(_ctx.short_arena(), *tok, id ? _ctx.sources().name(id) : "<stdin>");
  }
  case Builtin::Line: return make_synthetic_int(_ctx.short_arena(), *tok, _ctx.locations().line_of(*tok));
  case Builtin::Counter: return make_synthetic_int(_ctx.short_arena(), *tok, _ctx.next_counter());
  case Builtin::BaseFile: return make_synthetic_string(_ctx.short_arena(), *tok, _sources.base_file());
  case Builtin::IncludeLevel: return make_synthetic_int(_ctx.short_arena(), *tok, _sources.include_depth());
  // Fix __DATE__ and __TIME__ to the Unix epoch so that output is reproducible.
  case Builtin::Date: return make_synthetic_string(_ctx.short_arena(), *tok, "Jan  1 1970");
  case Builtin::Time: return make_synthetic_string(_ctx.short_arena(), *tok, "00:00:00");
  case Builtin::HasInclude:
  case Builtin::HasIncludeNext: {
    auto call = collect_operand(tok);
    return has_include(tok, call, builtin == Builtin::HasIncludeNext);
  }
  case Builtin::HasFeature: {
    collect_operand(tok);
    // No attribute or built-in function is supported yet, so __has_attribute, __has_c_attribute, and __has_builtin
    // report 0 for any operand.
    return make_synthetic_int(_ctx.short_arena(), *tok, 0);
  }
  case Builtin::None: break;
  }
  PEPP_UNREACHABLE();
}

std::vector<Token> Preprocessor::collect_operand(Token *tok) {
  std::vector<Token> list{*tok};
  if (_sources.peek()->is_punct(Punct::LParen)) {
    int depth = 0;
    do {
      const auto pulled = _sources.pull();
      Token *t = pulled.tok;
      if (t->is_eof()) {
        _sources.unpull(pulled);
        break;
      }
      list.push_back(*t);
      if (t->is_punct(Punct::LParen)) ++depth;
      else if (t->is_punct(Punct::RParen)) --depth;
    } while (depth > 0);
  }
  return list;
}

} // namespace pepp::tc::c
