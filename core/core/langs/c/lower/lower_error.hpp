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

#pragma once

#include <string_view>
#include "core/langs/c/source_site.hpp"

namespace pepp::tc::c {

enum class UnimplementedCode {
  VariadicDefinition,
  NoFixedPrototype,
  FunctionTypeWithoutValueClass,
  Condition,
  SwitchCondition,
  Expression,
  Statement,
  ObjectWithoutLayout,
  ObjectWithoutSize,
  ObjectWithoutValueClass,
  ObjectWithoutDataType,
  AggregateCopySize,
  VolatileAggregate,
  VolatileRecord,
  VolatileAggregateInitializer,
  BracedInitializer,
  BitFieldInitializer,
  FloatingInitializer,
  NotConstantInitializer,
  InitializerWithoutValueClass,
  ArrayInitializedByExpression,
  RecordInitializedByExpression,
  EmbedInWideArray,
  UndeclaredEntity,
  UnknownAddressBase,
  IncompleteRecord,
  RecordSize,
  EmptyUnion,
  BitFieldMember,
  FlexibleArrayMember,
  ArrayMemberLength,
  MemberWithoutSize,
  MemberType,
};

// A construct rejected by lowering for now.
struct Unimplemented {
  SourceSite site;
  UnimplementedCode code;
};

// Returns the text following "sorry, unimplemented: lowering " in the diagnostic.
std::string_view to_string(UnimplementedCode code);

} // namespace pepp::tc::c
