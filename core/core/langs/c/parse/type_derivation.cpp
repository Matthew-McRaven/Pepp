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

#include <variant>
#include <vector>
#include "core/langs/c/parse/type_derivation.hpp"
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/types/layout.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {

namespace {

// Returns the element count, or nullopt for empty brackets. Evaluates the bound as an integer constant expression and
// rejects zero or a negative value (C23 6.7.6.2p1).
std::expected<std::optional<u64>, ParseError> evaluate_bound(const Expression *bound) {
  if (!bound) return std::nullopt;
  const auto value = evaluate_integer_constant(*bound);
  if (!value) return std::unexpected(to_parse_error(value.error()));
  else if (is_negative(*value) || value->bits == 0)
    return std::unexpected(ParseError{ParseErrorCode::InvalidArrayBound, bound->site});
  else return value->bits;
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
std::expected<QualifiedType, ParseError> derive_pointer(QualifiedType pointee, const PointerOperation &pointer,
                                                        CompileContext &ctx) {
  if (const auto type = ctx.types().qualify({ctx.types().pointer_to(pointee), {}}, pointer.qualifiers); !type)
    return std::unexpected(ParseError{ParseErrorCode::RestrictedObject, pointer.site});
  else return *type;
}

// Returns an array of the element type. Rejects an invalid bound, and any element or size rejected by
// derive_array_type. Ignores 'static' and qualifiers, which the caller rejects or applies.
std::expected<QualifiedType, ParseError> derive_array(QualifiedType element, const ArrayOperation &array,
                                                      CompileContext &ctx) {
  if (const auto count = evaluate_bound(array.bound); !count) return std::unexpected(count.error());
  else return derive_array_type(element, *count, array.site, ctx);
}

// Returns a function type. Rejects an array or function as its result (C23 6.7.6.3p1).
std::expected<QualifiedType, ParseError> derive_function(QualifiedType result, const FunctionOperation &function,
                                                         CompileContext &ctx) {
  const auto &list = function.list;
  // C23 6.7.6.3p13 reads () as (void). Before C23, () declares no prototype.
  const auto prototype =
      list.prototype == Prototype::None && ctx.options().std >= CStd::C23 ? Prototype::Fixed : list.prototype;
  std::vector<TypeRef> types;
  for (const auto &parameter : list.parameters) types.push_back(parameter.type.type);
  if (const auto type = ctx.types().function_of(result, types, prototype); !type)
    return std::unexpected(ParseError{ParseErrorCode::InvalidReturnType, function.site});
  else return QualifiedType{*type, {}};
}

} // namespace

std::expected<QualifiedType, ParseError> derive_array_type(QualifiedType element, std::optional<u64> count,
                                                           SourceSite site, CompileContext &ctx) {
  if (const auto type = ctx.types().array_of(element, count); !type)
    return std::unexpected(to_parse_error(type.error(), site));
  else if (object_layout(*type, ctx.layout()) == std::unexpected(LayoutError::TooLarge))
    return std::unexpected(ParseError{ParseErrorCode::ArrayTooLarge, site});
  else return QualifiedType{*type, {}};
}

std::expected<QualifiedType, ParseError>
derive_type(QualifiedType base, std::span<const DeclaratorOperation> operations, CompileContext &ctx) {
  std::expected<QualifiedType, ParseError> type = base;
  for (auto operation = operations.rbegin(); type && operation != operations.rend(); ++operation) {
    if (const auto *pointer = std::get_if<PointerOperation>(&*operation)) type = derive_pointer(*type, *pointer, ctx);
    else if (const auto *array = std::get_if<ArrayOperation>(&*operation)) {
      if (array->is_static || array->qualifiers != TypeQualifiers{})
        type = std::unexpected(ParseError{ParseErrorCode::MisplacedBracketKeyword, array->site});
      else type = derive_array(*type, *array, ctx);
    } else type = derive_function(*type, std::get<FunctionOperation>(*operation), ctx);
  }
  return type;
}

std::expected<QualifiedType, ParseError>
derive_parameter_type(QualifiedType base, std::span<const DeclaratorOperation> operations, CompileContext &ctx) {
  const auto *outermost = operations.empty() ? nullptr : std::get_if<ArrayOperation>(&operations.front());
  // derive_type rejects 'static' and qualifiers, which only the outermost array may hold (C23 6.7.6.2p1), so derive
  // that array here.
  auto derived = derive_type(base, operations.subspan(outermost ? 1 : 0), ctx);
  if (derived && outermost) derived = derive_array(*derived, *outermost, ctx);
  if (!derived) return derived;
  const auto adjusted = ctx.types().adjust_parameter(*derived);
  // derive_array rejects an array of functions, so the adjusted type points to an object and qualify cannot fail.
  if (!outermost) return adjusted;
  else return *ctx.types().qualify(adjusted, outermost->qualifiers);
}

} // namespace pepp::tc::c
