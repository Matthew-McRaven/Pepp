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
#include "core/langs/c/parse/conversion.hpp"
#include <optional>
#include <variant>
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// Returns the pointee of the pointer an array or function type decays to, or nullopt for any other type.
std::optional<QualifiedType> decayed_pointee(TypeRef type) noexcept {
  if (const auto *array = std::get_if<const ArrayType *>(&type)) return (*array)->element;
  else if (const auto *function = std::get_if<const FunctionType *>(&type)) return QualifiedType{*function, {}};
  else return std::nullopt;
}

} // namespace

Expression decay(const Expression &expression, CompileContext &ctx) {
  const auto pointee = decayed_pointee(expression.type.type);
  if (!pointee) return expression;
  const Conversion node{ctx.long_arena().make<Expression>(expression), ConversionKind::Decay};
  return {{ctx.types().pointer_to(*pointee), {}}, ValueCategory::RValue, expression.site, node};
}

Expression convert_implicitly(const Expression &expression, TypeRef type, CompileContext &ctx) {
  const auto value = decay(expression, ctx);
  if (value.category == ValueCategory::RValue && value.type == QualifiedType{type, {}}) return value;
  const Conversion node{ctx.long_arena().make<Expression>(value), ConversionKind::Implicit};
  return {{type, {}}, ValueCategory::RValue, value.site, node};
}

Expression convert_to_rvalue(const Expression &expression, CompileContext &ctx) {
  const auto value = decay(expression, ctx);
  return convert_implicitly(value, value.type.type, ctx);
}

Expression convert_for_assignment(const Expression &expression, QualifiedType object, CompileContext &ctx) {
  if (is_arithmetic(object.type) && is_arithmetic(expression.type.type))
    return convert_implicitly(expression, object.type, ctx);
  else return convert_to_rvalue(expression, ctx);
}

} // namespace pepp::tc::c
