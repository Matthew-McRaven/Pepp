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

#include "core/langs/c/lower/lower_error.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {

std::string_view to_string(LowerErrorCode code) {
  switch (code) {
  case LowerErrorCode::VariadicDefinition: return "a variadic function definition";
  case LowerErrorCode::NoFixedPrototype: return "a call of a function with no fixed prototype";
  case LowerErrorCode::FunctionTypeWithoutValueClass: return "a function type with no value class";
  case LowerErrorCode::Condition: return "this condition";
  case LowerErrorCode::SwitchCondition: return "this switch condition";
  case LowerErrorCode::Expression: return "this expression";
  case LowerErrorCode::Statement: return "this statement";
  case LowerErrorCode::ObjectWithoutSize: return "an object with no size";
  case LowerErrorCode::ObjectWithoutValueClass: return "an object of a type with no value class";
  case LowerErrorCode::ObjectWithoutDataType: return "an object of a size with no data type";
  case LowerErrorCode::AggregateCopySize: return "a type with no layout or a size of 2^24 bytes or more";
  case LowerErrorCode::VolatileAggregate: return "a volatile aggregate";
  case LowerErrorCode::VolatileRecord: return "a volatile record";
  case LowerErrorCode::VolatileAggregateInitializer: return "a volatile aggregate initializer";
  case LowerErrorCode::BracedInitializer: return "a braced initializer";
  case LowerErrorCode::BitFieldInitializer: return "a bit-field initializer";
  case LowerErrorCode::FloatingInitializer: return "a floating initializer";
  case LowerErrorCode::NotConstantInitializer: return "an initializer that is not constant";
  case LowerErrorCode::InitializerWithoutValueClass: return "an initializer of a type with no value class";
  case LowerErrorCode::ArrayInitializedByExpression: return "an array initialized by an expression";
  case LowerErrorCode::RecordInitializedByExpression: return "a record initialized by an expression";
  case LowerErrorCode::EmbedInWideArray: return "an #embed run in a wide array";
  case LowerErrorCode::UndeclaredEntity: return "the address of an undeclared entity";
  case LowerErrorCode::UnknownAddressBase: return "an address constant with an unknown base";
  case LowerErrorCode::IncompleteRecord: return "an incomplete record";
  case LowerErrorCode::RecordSize: return "a record of this size";
  case LowerErrorCode::BitFieldMember: return "a bit-field member";
  }
  PEPP_UNREACHABLE();
}

} // namespace pepp::tc::c
