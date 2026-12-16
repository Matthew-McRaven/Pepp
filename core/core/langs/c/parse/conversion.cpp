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
#include "core/langs/c/parse/constant_expression.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

Expression decay(const Expression &expression, CompileContext &ctx) {
  const auto pointer = ctx.types().decayed_type(expression.type.type);
  if (!pointer) return expression;
  const Conversion node{ctx.long_arena().make<Expression>(expression), ConversionKind::Decay};
  return {{*pointer, {}}, ValueCategory::RValue, expression.site, node};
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

std::optional<Expression> convert_for_assignment(const Expression &expression, QualifiedType object,
                                                 CompileContext &ctx) {
  const auto value = decay(expression, ctx);
  const bool is_null_pointer = is_pointer(object.type) && is_null_pointer_constant(expression);
  if (is_null_pointer || can_assign(object.type, value.type.type, ctx.types(), ctx.builtin_types()))
    return convert_implicitly(value, object.type, ctx);
  else return std::nullopt;
}

} // namespace pepp::tc::c
