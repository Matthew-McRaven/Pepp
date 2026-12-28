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

std::string_view to_string(UnimplementedCode code) {
  switch (code) {
  case UnimplementedCode::VariadicDefinition: return "a variadic function definition";
  case UnimplementedCode::NoFixedPrototype: return "a call of a function with no fixed prototype";
  case UnimplementedCode::FunctionTypeWithoutValueClass: return "a function type with no value class";
  case UnimplementedCode::Condition: return "this condition";
  case UnimplementedCode::SwitchCondition: return "this switch condition";
  case UnimplementedCode::Expression: return "this expression";
  case UnimplementedCode::Statement: return "this statement";
  case UnimplementedCode::ObjectWithoutLayout: return "an object of a type with no layout";
  case UnimplementedCode::ObjectWithoutSize: return "an object with no size";
  case UnimplementedCode::ObjectWithoutValueClass: return "an object of a type with no value class";
  case UnimplementedCode::ObjectWithoutDataType: return "an object of a size with no data type";
  case UnimplementedCode::AggregateCopySize: return "a type with no layout or a size of 2^24 bytes or more";
  case UnimplementedCode::VolatileAggregate: return "a volatile aggregate";
  case UnimplementedCode::VolatileRecord: return "a volatile record";
  case UnimplementedCode::VolatileAggregateInitializer: return "a volatile aggregate initializer";
  case UnimplementedCode::BracedInitializer: return "a braced initializer";
  case UnimplementedCode::BitFieldInitializer: return "a bit-field initializer";
  case UnimplementedCode::FloatingInitializer: return "a floating initializer";
  case UnimplementedCode::NotConstantInitializer: return "an initializer that is not constant";
  case UnimplementedCode::InitializerWithoutValueClass: return "an initializer of a type with no value class";
  case UnimplementedCode::ArrayInitializedByExpression: return "an array initialized by an expression";
  case UnimplementedCode::RecordInitializedByExpression: return "a record initialized by an expression";
  case UnimplementedCode::EmbedInWideArray: return "an #embed run in a wide array";
  case UnimplementedCode::UndeclaredEntity: return "the address of an undeclared entity";
  case UnimplementedCode::UnknownAddressBase: return "an address constant with an unknown base";
  case UnimplementedCode::IncompleteRecord: return "an incomplete record";
  case UnimplementedCode::RecordSize: return "a record of this size";
  case UnimplementedCode::EmptyUnion: return "a union with no members";
  case UnimplementedCode::BitFieldMember: return "a bit-field member";
  case UnimplementedCode::FlexibleArrayMember: return "a flexible array member";
  case UnimplementedCode::ArrayMemberLength: return "an array member of this length";
  case UnimplementedCode::MemberWithoutSize: return "a member with no size";
  case UnimplementedCode::MemberType: return "a member of this type";
  }
  PEPP_UNREACHABLE();
}

} // namespace pepp::tc::c
