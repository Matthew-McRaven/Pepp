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

#include "core/langs/c/types/builtin_function.hpp"
#include <algorithm>
#include <vector>
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/type_table.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {

namespace {

using enum PrototypeType;

// core/crt/libc must define each function.
constexpr BuiltinFunction builtin_functions[] = {
    {.name = "abort", .result = Void, .parameters = {}, .is_noreturn = true},
    {.name = "abs", .result = Int, .parameters = {Int}},
    {.name = "calloc", .result = Pointer, .parameters = {Size, Size}},
    {.name = "exit", .result = Void, .parameters = {Int}, .is_noreturn = true},
    {.name = "free", .result = Void, .parameters = {Pointer}},
    {.name = "isdigit", .result = Int, .parameters = {Int}},
    {.name = "isprint", .result = Int, .parameters = {Int}},
    {.name = "malloc", .result = Pointer, .parameters = {Size}},
    {.name = "memchr", .result = Pointer, .parameters = {ConstPointer, Int, Size}},
    {.name = "memcmp", .result = Int, .parameters = {ConstPointer, ConstPointer, Size}},
    {.name = "memcpy", .result = Pointer, .parameters = {Pointer, ConstPointer, Size}},
    {.name = "memmove", .result = Pointer, .parameters = {Pointer, ConstPointer, Size}},
    {.name = "memset", .result = Pointer, .parameters = {Pointer, Int, Size}},
    {.name = "printf", .result = Int, .parameters = {ConstString}, .is_variadic = true},
    {.name = "puts", .result = Int, .parameters = {ConstString}},
    {.name = "snprintf", .result = Int, .parameters = {String, Size, ConstString}, .is_variadic = true},
    {.name = "sprintf", .result = Int, .parameters = {String, ConstString}, .is_variadic = true},
    {.name = "strchr", .result = String, .parameters = {ConstString, Int}},
    {.name = "strcmp", .result = Int, .parameters = {ConstString, ConstString}},
    {.name = "strcpy", .result = String, .parameters = {String, ConstString}},
    {.name = "strcspn", .result = Size, .parameters = {ConstString, ConstString}},
    {.name = "strlen", .result = Size, .parameters = {ConstString}},
    {.name = "strncmp", .result = Int, .parameters = {ConstString, ConstString, Size}},
    {.name = "strncpy", .result = String, .parameters = {String, ConstString, Size}},
    {.name = "strrchr", .result = String, .parameters = {ConstString, Int}},
    {.name = "strspn", .result = Size, .parameters = {ConstString, ConstString}},
    {.name = "strstr", .result = String, .parameters = {ConstString, ConstString}},
};

// Returns the C type for an entry other than None.
TypeRef type_of(PrototypeType type, TypeTable &types, const BuiltinTypes &builtins) {
  const auto pointer_to = [&](BuiltinKind pointee, TypeQualifiers qualifiers) {
    return types.pointer_to({builtins.get(pointee), qualifiers});
  };
  switch (type) {
  case None: break;
  case Void: return builtins.get(BuiltinKind::Void);
  case Int: return builtins.get(BuiltinKind::Int);
  case Size: return builtins.size_type();
  case Pointer: return pointer_to(BuiltinKind::Void, {});
  case ConstPointer: return pointer_to(BuiltinKind::Void, {.is_const = true});
  case String: return pointer_to(BuiltinKind::Char, {});
  case ConstString: return pointer_to(BuiltinKind::Char, {.is_const = true});
  }
  PEPP_UNREACHABLE();
}

} // namespace

const BuiltinFunction *find_builtin_function(std::string_view name) noexcept {
  constexpr std::string_view prefix = "__builtin_";
  if (!name.starts_with(prefix)) return nullptr;
  const auto *function = std::ranges::find(builtin_functions, name.substr(prefix.size()), &BuiltinFunction::name);
  return function == std::ranges::end(builtin_functions) ? nullptr : function;
}

TypeRef va_list_type(TypeTable &types, const BuiltinTypes &builtins) { return type_of(Pointer, types, builtins); }

const FunctionType *function_type_of(const BuiltinFunction &function, TypeTable &types, const BuiltinTypes &builtins) {
  std::vector<TypeRef> parameters;
  for (const PrototypeType parameter : function.parameters)
    if (parameter != None) parameters.push_back(type_of(parameter, types, builtins));
  const QualifiedType result{type_of(function.result, types, builtins), {}};
  return types.function_of(result, parameters, function.is_variadic ? Prototype::Variadic : Prototype::Fixed).value();
}

} // namespace pepp::tc::c
