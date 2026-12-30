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

#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include "core/arch/riscv/isa/rv_extensions.hpp"
#include "core/langs/c/lex/lexer.hpp"
#include "core/langs/c/pp/embed_parameters.hpp"
#include "core/langs/c/pp/macro.hpp"
#include "core/langs/c/types/bit_int.hpp"
#include "core/math/bitmanip/enums.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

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

// Returns the suffix that gives an integer constant the promoted type (e.g., UL).
std::string_view integer_suffix(const DataLayout &layout, IntKind kind) noexcept {
  switch (kind) {
  // An unsigned type narrower than int promotes to int.
  case IntKind::UChar: [[fallthrough]];
  case IntKind::UShort: return layout.int_spec(kind).size < layout.int_t.size ? "" : "U";
  case IntKind::UInt: return "U";
  case IntKind::Long: return "L";
  case IntKind::ULong: return "UL";
  case IntKind::LLong: return "LL";
  case IntKind::ULLong: return "ULL";
  default: return "";
  }
}

void define_function_like_macro(CompileContext &ctx, MacroTable &macros, std::string_view definition) {
  if (!define_macro(ctx, macros, definition, {}))
    throw std::logic_error("define_function_like_macro: a predefined macro is malformed");
}

// The macros derived from an integer type (e.g., __INTMAX_MAX__).
struct IntegerTypeMacros {
  void define(std::string_view type, std::string_view property, std::string_view body) {
    define_object_like_macro(ctx, macros, fmt::format("__{}_{}__", type, property), body);
  }
  void define_max(std::string_view type, IntKind kind) {
    define(type, "MAX", fmt::format("{:#x}{}", layout.max_value(kind), integer_suffix(layout, kind)));
  }
  void define_width(std::string_view type, IntKind kind) {
    define(type, "WIDTH", fmt::to_string(layout.int_spec(kind).size * 8));
  }
  void define_type_and_max(std::string_view type, IntKind kind) {
    define(type, "TYPE", int_kind_name(kind));
    define_max(type, kind);
  }
  void define_signed_and_unsigned(std::string_view type, IntKind kind) {
    define_type_and_max(type, kind);
    define_type_and_max(fmt::format("U{}", type), DataLayout::to_unsigned(kind));
  }
  void define_with_width(std::string_view type, IntKind kind) {
    define_signed_and_unsigned(type, kind);
    define_width(type, kind);
  }
  // Defines a macro adding the type's suffix to a constant (e.g., __INT64_C).
  void define_constant(std::string_view type, IntKind kind) {
    const auto suffix = integer_suffix(layout, kind);
    const auto paste = suffix.empty() ? "" : " ## ";
    define_function_like_macro(ctx, macros, fmt::format("__{}_C(c) c{}{}", type, paste, suffix));
  }
  void define_signed_and_unsigned_constants(std::string_view type, IntKind kind) {
    define_constant(type, kind);
    define_constant(fmt::format("U{}", type), DataLayout::to_unsigned(kind));
  }

  CompileContext &ctx;
  MacroTable &macros;
  const DataLayout &layout;
};

// Defines the limit, type, width and integer constant macros read by <limits.h> and <stdint.h>.
void define_integer_type_macros(CompileContext &ctx, MacroTable &macros) {
  const auto &layout = ctx.layout();
  IntegerTypeMacros type_macros{ctx, macros, layout};

  constexpr std::pair<std::string_view, IntKind> standard_types[] = {{"SCHAR", IntKind::SChar},
                                                                     {"SHRT", IntKind::Short},
                                                                     {"INT", IntKind::Int},
                                                                     {"LONG", IntKind::Long},
                                                                     {"LONG_LONG", IntKind::LLong}};
  for (const auto &[type, kind] : standard_types) {
    type_macros.define_max(type, kind);
    type_macros.define_width(type, kind);
  }

  const std::pair<std::string_view, IntKind> stddef_types[] = {
      {"SIZE", layout.size_type}, {"PTRDIFF", layout.ptrdiff_type}, {"WCHAR", layout.wchar_type}};
  for (const auto &[type, kind] : stddef_types) {
    type_macros.define_type_and_max(type, kind);
    type_macros.define_width(type, kind);
  }
  type_macros.define("WCHAR", "MIN", DataLayout::is_signed(layout.wchar_type) ? "(-__WCHAR_MAX__ - 1)" : "0U");

  type_macros.define_with_width("INTMAX", layout.intmax_type);
  type_macros.define_with_width("INTPTR", layout.ptrdiff_type);
  type_macros.define_signed_and_unsigned_constants("INTMAX", layout.intmax_type);
  for (const u8 bytes : {1, 2, 4, 8}) {
    const int width = bytes * 8;
    const IntKind exact = layout.exact_width_type(bytes);
    // GCC defines no width macro for the exact types.
    type_macros.define_signed_and_unsigned(fmt::format("INT{}", width), exact);
    type_macros.define_signed_and_unsigned_constants(fmt::format("INT{}", width), exact);
    type_macros.define_with_width(fmt::format("INT_LEAST{}", width), exact);
    type_macros.define_with_width(fmt::format("INT_FAST{}", width), layout.fastest_type(bytes));
  }
}

// GCC's default -mtune defines __riscv_misaligned_slow. See: https://github.com/riscv-non-isa/riscv-c-api-doc
constexpr std::string_view riscv_macros[] = {"__riscv", "__riscv_arch_test", "__riscv_cmodel_medlow",
                                             "__riscv_float_abi_soft", "__riscv_misaligned_slow"};

} // namespace

void install_predefined_macros(CompileContext &ctx, MacroTable &macros) {
  const auto define = [&](std::string_view name, std::string_view body) {
    define_object_like_macro(ctx, macros, name, body);
  };
  using namespace bits;
  const auto &layout = ctx.layout();
  define("__STDC__", "1");
  // A freestanding implementation may provide only part of the library (C23 5.1.2.1p1).
  define("__STDC_HOSTED__", "0");
  define("__STDC_UTF_16__", "1");
  define("__STDC_UTF_32__", "1");
  define("__STDC_EMBED_NOT_FOUND__", fmt::to_string(bits::to_underlying(EmbedResult::NotFound)));
  define("__STDC_EMBED_FOUND__", fmt::to_string(bits::to_underlying(EmbedResult::Found)));
  define("__STDC_EMBED_EMPTY__", fmt::to_string(bits::to_underlying(EmbedResult::Empty)));
  define("__STDC_NO_COMPLEX__", "1");
  define("__STDC_NO_THREADS__", "1");
  define("__STDC_NO_VLA__", "1");
  define("__STDC_NO_ATOMICS__", "1");
  // As in GCC, __STRICT_ANSI__ tells headers to hide their extensions.
  if (!ctx.options().gnu_keywords) define("__STRICT_ANSI__", "1");

  switch (ctx.options().std) {
  case LangStandard::C89: break;
  case LangStandard::C99: define("__STDC_VERSION__", "199901L"); break;
  case LangStandard::C11: define("__STDC_VERSION__", "201112L"); break;
  case LangStandard::C17: define("__STDC_VERSION__", "201710L"); break;
  case LangStandard::C23: define("__STDC_VERSION__", "202311L"); break;
  }

  define("__ORDER_LITTLE_ENDIAN__", "1234");
  define("__ORDER_BIG_ENDIAN__", "4321");
  define("__BYTE_ORDER__", layout.byte_order == bits::Order::BigEndian ? "4321" : "1234");

  define("__CHAR_BIT__", "8");
  define("__BIGGEST_ALIGNMENT__", fmt::to_string(layout.max_align));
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
  define("__CHAR_UNSIGNED__", "1");
  define_integer_type_macros(ctx, macros);
  define("__BITINT_MAXWIDTH__", fmt::to_string(max_bit_int_width));

  switch (layout.arch) {
  case Architecture::PEP10: define("__pep10__", "1"); break;
  case Architecture::RISCV:
    define("__riscv_xlen", fmt::to_string(layout.ptr_t.size * 8));
    for (const auto name : riscv_macros) define(name, "1");
    for (const auto &info : riscv::supported_extensions())
      if (any(ctx.subtarget().extensions & info.extension))
        define(fmt::format("__riscv_{}", info.name), fmt::to_string(info.major * 1'000'000 + info.minor * 1'000));
    break;
  default: break;
  }

  constexpr std::pair<std::string_view, BuiltinMacro> builtins[] = {
      {"__FILE__", BuiltinMacro::File},
      {"__LINE__", BuiltinMacro::Line},
      {"__COUNTER__", BuiltinMacro::Counter},
      {"__BASE_FILE__", BuiltinMacro::BaseFile},
      {"__INCLUDE_LEVEL__", BuiltinMacro::IncludeLevel},
      {"__DATE__", BuiltinMacro::Date},
      {"__TIME__", BuiltinMacro::Time},
      {"__has_include", BuiltinMacro::HasInclude},
      {"__has_include_next", BuiltinMacro::HasIncludeNext},
      {"__has_embed", BuiltinMacro::HasEmbed},
      {"__has_attribute", BuiltinMacro::HasAttribute},
      {"__has_c_attribute", BuiltinMacro::HasStdAttribute},
      {"__has_builtin", BuiltinMacro::HasBuiltin},
  };
  for (const auto &[name, builtin] : builtins) macros.define(name, {.builtin = builtin});
}

} // namespace pepp::tc::c
