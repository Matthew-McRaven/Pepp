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

#include "core/langs/c/parse/type_derivation.hpp"
#include <ranges>
#include <variant>
#include <vector>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/layout.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {

namespace {

// Returns the array type for one pair of brackets, checking its size (C23 6.7.6.2p1).
ArrayType sized_array_type(QualifiedType element, const ArrayDeclarator &array, CompileContext &ctx) {
  if (array.is_star) return ArrayType{.element = element, .is_variable = true};
  else if (!array.bound) return ArrayType{.element = element};
  else if (!is_integer(array.bound->type.type))
    throw ParseError{ParseErrorCode::NonIntegerArrayBound, array.bound->site};
  const auto count = evaluate_integer_constant(*array.bound);
  // Since C99, a size that is not constant makes a variable length array type (C23 6.7.6.2p4).
  if (!count && count.error().code == ConstantErrorCode::NotConstant && ctx.options().std >= LangStandard::C99) {
    const auto size = convert_implicitly(*array.bound, ctx.builtin_types().size_type(), ctx);
    return ArrayType{
        .element = element, .is_variable = true, .size_expression = ctx.long_arena().make<Expression>(size)};
  } else if (!count) throw to_parse_error(count.error());
  else if (is_negative(*count) || count->bits == 0)
    throw ParseError{ParseErrorCode::InvalidArrayBound, array.bound->site};
  else return ArrayType{.element = element, .count = count->bits};
}

// Returns the parse error for a rejected array element, located at the brackets.
ParseError to_parse_error(ArrayTypeError error, SourceSite site) {
  switch (error) {
  case ArrayTypeError::IncompleteElement: return {ParseErrorCode::IncompleteElement, site};
  case ArrayTypeError::FunctionElement: return {ParseErrorCode::FunctionElement, site};
  case ArrayTypeError::FlexibleArrayMemberElement: return {ParseErrorCode::FlexibleArrayInArray, site};
  }
  PEPP_UNREACHABLE();
}

// Returns a qualified pointer to the type. For a function type, rejects restrict (C23 6.7.3p2).
QualifiedType derive_pointer(QualifiedType pointee, const PointerDeclarator &pointer, CompileContext &ctx) {
  if (const auto type = ctx.types().qualify({ctx.types().pointer_to(pointee), {}}, pointer.qualifiers); !type)
    throw ParseError{ParseErrorCode::RestrictedObject, pointer.site};
  else return *type;
}

// Returns an array of the element type. Rejects an invalid bound, and any element or size rejected by
// derive_array_type. Ignores 'static' and qualifiers, which the caller rejects or applies.
QualifiedType derive_array(QualifiedType element, const ArrayDeclarator &array, CompileContext &ctx) {
  return derive_array_type(sized_array_type(element, array, ctx), array.site, ctx);
}

// Returns a function type. Rejects an array or function as its result (C23 6.7.6.3p1).
QualifiedType derive_function(QualifiedType result, const FunctionDeclarator &function, CompileContext &ctx) {
  const auto &list = function.list;
  // C23 6.7.6.3p13 reads () as (void). Before C23, () declares no prototype.
  const auto prototype =
      list.prototype == Prototype::None && ctx.options().std >= LangStandard::C23 ? Prototype::Fixed : list.prototype;
  std::vector<TypeRef> types;
  // A variable size in a prototype counts as '*' (C23 6.7.6.2p5).
  for (const auto &parameter : list.parameters)
    types.push_back(ctx.types().with_unspecified_sizes(parameter.type_as_written.type));
  if (const auto type = ctx.types().function_of(result, types, prototype); !type)
    throw ParseError{ParseErrorCode::InvalidReturnType, function.site};
  else return QualifiedType{*type, {}};
}

} // namespace

QualifiedType derive_array_type(const ArrayType &array, SourceSite site, CompileContext &ctx) {
  if (const auto type = ctx.types().array_of(array); !type) throw to_parse_error(type.error(), site);
  // The size of a complete type is at most SIZE_MAX (C23 6.2.5p28).
  else if (object_layout(*type, ctx.layout()) == std::unexpected(LayoutError::TooLarge))
    throw ParseError{ParseErrorCode::ArrayTooLarge, site};
  else return QualifiedType{*type, {}};
}

QualifiedType derive_type(QualifiedType base, std::span<const DeclaratorChunk> chunks, CompileContext &ctx) {
  QualifiedType type = base;
  for (const auto &chunk : std::views::reverse(chunks)) {
    if (const auto *pointer = std::get_if<PointerDeclarator>(&chunk)) type = derive_pointer(type, *pointer, ctx);
    else if (const auto *array = std::get_if<ArrayDeclarator>(&chunk)) {
      if (array->is_static || array->qualifiers != TypeQualifiers{})
        throw ParseError{ParseErrorCode::MisplacedBracketKeyword, array->site};
      type = derive_array(type, *array, ctx);
    } else type = derive_function(type, std::get<FunctionDeclarator>(chunk), ctx);
  }
  return type;
}

ParameterType derive_parameter_type(QualifiedType base, std::span<const DeclaratorChunk> chunks, CompileContext &ctx) {
  const auto *outermost = chunks.empty() ? nullptr : std::get_if<ArrayDeclarator>(&chunks.front());
  // derive_type rejects 'static' and qualifiers, which only the outermost array may hold (C23 6.7.6.2p1), so derive
  // that array here.
  auto derived = derive_type(base, chunks.subspan(outermost ? 1 : 0), ctx);
  if (outermost) derived = derive_array(derived, *outermost, ctx);
  const auto adjusted = ctx.types().adjust_parameter(derived);
  const auto *variable_length_array = is_variable_length_array(derived.type)
                                          ? std::get<const ArrayType *>(ctx.types().canonical_type(derived).type)
                                          : nullptr;
  // derive_array rejects an array of functions, so the adjusted type points to an object and qualify cannot fail.
  return {outermost ? *ctx.types().qualify(adjusted, outermost->qualifiers) : adjusted, variable_length_array};
}

} // namespace pepp::tc::c
