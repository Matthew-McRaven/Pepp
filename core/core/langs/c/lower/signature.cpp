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

#include "core/langs/c/lower/signature.hpp"
#include <variant>
#include "core/langs/c/lower/record_type.hpp"
#include "core/langs/c/lower/types.hpp"

namespace pepp::tc::c {

namespace {
// Returns the signature type of a record, which crosses a call as the address of its bytes.
std::expected<ssa::AbiParam, Unimplemented> classify_record(ModuleState &state, const RecordType &record,
                                                            ssa::ArgumentPurpose purpose, SourceSite site) {
  const auto aggregate = get_or_create_record_type(state, record, site);
  if (!aggregate) return std::unexpected(aggregate.error());
  return ssa::AbiParam{.type = ssa::pointer_type(state.module.layout), .purpose = purpose, .aggregate = *aggregate};
}

// Returns the signature type of a parameter, after classifyArgumentType in Clang. A record parameter is a
// StructArgument.
std::expected<ssa::AbiParam, Unimplemented> classify_argument_type(ModuleState &state, TypeRef type, SourceSite site) {
  if (const auto *record = std::get_if<const RecordType *>(&type))
    return classify_record(state, **record, ssa::ArgumentPurpose::StructArgument, site);
  const auto access = object_access(type, state.module.layout);
  if (!access) return std::unexpected(Unimplemented{site, "a function type with no value class"});
  return ssa::AbiParam{abi_type(*access)};
}

// Returns the signature type of a result, after classifyReturnType in Clang. A record result becomes the address of
// its bytes.
std::expected<ssa::AbiParam, Unimplemented> classify_return_type(ModuleState &state, TypeRef type, SourceSite site) {
  if (is_void(type)) return ssa::AbiParam{};
  else if (const auto *record = std::get_if<const RecordType *>(&type))
    return classify_record(state, **record, ssa::ArgumentPurpose::Normal, site);
  else return classify_argument_type(state, type, site);
}
} // namespace

std::expected<FunctionInfo, Unimplemented> arrange_free_function_type(ModuleState &state, const FunctionType &type,
                                                                      SourceSite site) {
  const auto result = classify_return_type(state, type.result, site);
  if (!result) return std::unexpected(result.error());
  FunctionInfo info{{}, *result};
  for (const TypeRef parameter : type.parameters) {
    const auto param = classify_argument_type(state, parameter, site);
    if (!param) return std::unexpected(param.error());
    info.params.push_back(*param);
  }
  return info;
}

} // namespace pepp::tc::c
