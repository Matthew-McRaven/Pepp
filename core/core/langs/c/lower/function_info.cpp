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

#include "core/langs/c/lower/function_info.hpp"
#include <variant>
#include "core/langs/c/lower/record_type.hpp"
#include "core/langs/c/lower/types.hpp"

namespace pepp::tc::c {

namespace {
// Returns the signature type of a record, which crosses a call as the address of its bytes.
tac::AbiParam classify_record(ModuleState &state, const RecordType &record, tac::ArgumentPurpose purpose,
                              SourceSite site) {
  return tac::AbiParam{.type = tac::pointer_type(state.module.subtarget.layout),
                       .purpose = purpose,
                       .aggregate = get_or_create_record_type(state, record, site)};
}

// Returns the signature type of a parameter. A record parameter is a StructArgument.
tac::AbiParam classify_argument_type(ModuleState &state, TypeRef type, SourceSite site) {
  if (const auto *record = get_as<RecordType>(type))
    return classify_record(state, *record, tac::ArgumentPurpose::StructArgument, site);
  const auto access = object_access(type, state.module.subtarget.layout);
  if (!access) throw LowerError{LowerErrorCode::FunctionTypeWithoutValueClass, site};
  return tac::AbiParam{abi_type(*access)};
}

// Returns the signature type of an unnamed argument, widened to at least int, since va_arg loads a whole slot.
tac::AbiParam classify_unnamed_argument_type(ModuleState &state, TypeRef type, SourceSite site) {
  tac::AbiParam param = classify_argument_type(state, type, site);
  param.type = tac::data_type_of(tac::promoted_class(param.type, state.module.subtarget.layout).value());
  return param;
}

// Returns the signature type of a result. A record result becomes the address of its bytes.
tac::AbiParam classify_return_type(ModuleState &state, TypeRef type, SourceSite site) {
  if (is_void(type)) return tac::AbiParam{};
  else if (const auto *record = get_as<RecordType>(type))
    return classify_record(state, *record, tac::ArgumentPurpose::Normal, site);
  else return classify_argument_type(state, type, site);
}
} // namespace

FunctionInfo arrange_free_function_type(ModuleState &state, const FunctionType &type, SourceSite site) {
  FunctionInfo info{{}, classify_return_type(state, type.result, site), type.prototype == Prototype::Variadic};
  for (const TypeRef parameter : type.parameters) info.params.push_back(classify_argument_type(state, parameter, site));
  return info;
}

FunctionInfo arrange_free_function_call(ModuleState &state, const FunctionType &type,
                                        std::span<const Expression *const> arguments, SourceSite site) {
  FunctionInfo info = arrange_free_function_type(state, type, site);
  const auto unnamed = arguments.subspan(info.params.size());
  info.unnamed_params = static_cast<u32>(unnamed.size());
  for (const Expression *argument : unnamed)
    info.params.push_back(classify_unnamed_argument_type(state, argument->type.type, argument->site));
  return info;
}

} // namespace pepp::tc::c
