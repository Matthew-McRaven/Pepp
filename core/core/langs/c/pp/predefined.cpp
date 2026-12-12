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

#include "core/langs/c/pp/preprocessor.hpp"
#include <bit>
#include <utility>
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

std::string_view int_kind_name(IntKind kind) noexcept {
  switch (kind) {
  case IntKind::SChar: return "signed char";
  case IntKind::UChar: return "unsigned char";
  case IntKind::Short: return "short int";
  case IntKind::UShort: return "short unsigned int";
  case IntKind::Int: return "int";
  case IntKind::UInt: return "unsigned int";
  case IntKind::Long: return "long int";
  case IntKind::ULong: return "long unsigned int";
  case IntKind::LLong: return "long long int";
  case IntKind::ULLong: return "long long unsigned int";
  }
  return "int";
}

} // namespace

void Preprocessor::init_predefined_macros() {
  const auto &layout = _ctx.layout();
  define("__STDC__", "1");
  define("__STDC_HOSTED__", "0");
  define("__STDC_UTF_16__", "1");
  define("__STDC_UTF_32__", "1");
  define("__STDC_NO_COMPLEX__", "1");
  define("__STDC_NO_THREADS__", "1");
  if (!layout.has_atomics) define("__STDC_NO_ATOMICS__", "1");

  switch (_ctx.options().std) {
  case CStd::C89: break;
  case CStd::C99: define("__STDC_VERSION__", "199901L"); break;
  case CStd::C11: define("__STDC_VERSION__", "201112L"); break;
  case CStd::C17: define("__STDC_VERSION__", "201710L"); break;
  case CStd::C23: define("__STDC_VERSION__", "202311L"); break;
  }

  define("__ORDER_LITTLE_ENDIAN__", "1234");
  define("__ORDER_BIG_ENDIAN__", "4321");
  define("__BYTE_ORDER__", layout.byte_order == std::endian::big ? "4321" : "1234");

  define("__CHAR_BIT__", "8");
  define("__SIZEOF_SHORT__", fmt::to_string(layout.short_t.size));
  define("__SIZEOF_INT__", fmt::to_string(layout.int_t.size));
  define("__SIZEOF_LONG__", fmt::to_string(layout.long_t.size));
  define("__SIZEOF_LONG_LONG__", fmt::to_string(layout.llong_t.size));
  define("__SIZEOF_FLOAT__", fmt::to_string(layout.float_t.size));
  define("__SIZEOF_DOUBLE__", fmt::to_string(layout.double_t.size));
  define("__SIZEOF_LONG_DOUBLE__", fmt::to_string(layout.ldouble_t.size));
  define("__SIZEOF_POINTER__", fmt::to_string(layout.ptr_t.size));
  define("__SIZEOF_SIZE_T__", fmt::to_string(layout.int_spec(layout.size_type).size));
  define("__SIZEOF_PTRDIFF_T__", fmt::to_string(layout.int_spec(layout.ptrdiff_type).size));
  define("__SIZEOF_WCHAR_T__", fmt::to_string(layout.int_spec(layout.wchar_type).size));
  define("__SIZE_TYPE__", int_kind_name(layout.size_type));
  define("__PTRDIFF_TYPE__", int_kind_name(layout.ptrdiff_type));
  define("__WCHAR_TYPE__", int_kind_name(layout.wchar_type));

  switch (layout.arch) {
  case Architecture::PEP10: define("__pep10__", "1"); break;
  case Architecture::RISCV:
    define("__riscv", "1");
    define("__riscv_xlen", fmt::to_string(layout.ptr_t.size * 8));
    break;
  default: break;
  }

  constexpr std::pair<std::string_view, Builtin> builtins[] = {
      {"__FILE__", Builtin::File},
      {"__LINE__", Builtin::Line},
      {"__COUNTER__", Builtin::Counter},
      {"__BASE_FILE__", Builtin::BaseFile},
      {"__INCLUDE_LEVEL__", Builtin::IncludeLevel},
      {"__DATE__", Builtin::Date},
      {"__TIME__", Builtin::Time},
      {"__has_include", Builtin::HasInclude},
      {"__has_include_next", Builtin::HasIncludeNext},
      {"__has_attribute", Builtin::HasFeature},
      {"__has_c_attribute", Builtin::HasFeature},
      {"__has_builtin", Builtin::HasFeature},
  };
  for (const auto &[name, builtin] : builtins) _macros.add(std::string(name), {.builtin = builtin});
}

void Preprocessor::define_cli(std::string_view spec) {
  const auto eq = spec.find('=');
  if (eq == std::string_view::npos) define(spec, "1");
  else define(spec.substr(0, eq), spec.substr(eq + 1));
}

void Preprocessor::define(std::string_view name, std::string_view body) {
  Macro m;
  const auto tokens = lex_text(_ctx, body, _ctx.long_arena());
  m.body = _ctx.long_arena().copy_array(std::span<const Token>(tokens));
  _macros.add(std::string(name), std::move(m));
}

void Preprocessor::undef(std::string_view name) { _macros.remove(name); }

bool Preprocessor::is_defined(std::string_view name) const noexcept { return _macros.contains(name); }

} // namespace pepp::tc::c
