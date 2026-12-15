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

#include "core/langs/c/pp/directive.hpp"

namespace pepp::tc::c {

using lex::TokenCategory;

Directive directive_of(const Token &tok) {
  if (tok.is_category(CCategory::PPNum)) return Directive::LineMarker;
  if (tok.category != TokenCategory::Ident) return Directive::Unknown;
  const auto id = tok.ident_id();
  if (id >= id_of(ReservedIdent::Count)) return Directive::Unknown;
  switch (static_cast<ReservedIdent>(id.value)) {
  case ReservedIdent::Include: return Directive::Include;
  case ReservedIdent::IncludeNext: return Directive::IncludeNext;
  case ReservedIdent::Define: return Directive::Define;
  case ReservedIdent::Undef: return Directive::Undef;
  case ReservedIdent::If: return Directive::If;
  case ReservedIdent::Ifdef: return Directive::Ifdef;
  case ReservedIdent::Ifndef: return Directive::Ifndef;
  case ReservedIdent::Elif: return Directive::Elif;
  case ReservedIdent::Elifdef: return Directive::Elifdef;
  case ReservedIdent::Elifndef: return Directive::Elifndef;
  case ReservedIdent::Else: return Directive::Else;
  case ReservedIdent::Endif: return Directive::Endif;
  case ReservedIdent::Line: return Directive::Line;
  case ReservedIdent::Error: return Directive::Error;
  case ReservedIdent::Warning: return Directive::Warning;
  case ReservedIdent::Pragma: return Directive::Pragma;
  default: return Directive::Unknown;
  }
}

} // namespace pepp::tc::c
