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

#include "core/langs/c/lower/function.hpp"
#include <stdexcept>
#include <string_view>
#include <vector>
#include "core/compile/ssa/verifier.hpp"
#include "core/langs/c/lower/declaration.hpp"
#include "core/langs/c/lower/statement.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

namespace {
// Returns the result placed at the } that ends a function: 0 in main (C23 5.1.2.2.3p1), otherwise undef, because using
// the result has undefined behavior (C23 6.9.1p12).
ssa::Ref end_value(std::string_view name, TypeRef result) {
  return name == "main" && is_builtin(result, BuiltinKind::Int) ? ssa::zero_con : ssa::undef;
}
} // namespace

std::expected<std::unique_ptr<ssa::Function>, Unimplemented>
lower_function(ModuleState &module_state, const Declaration &declaration) {
  ssa::Module &module = module_state.module;
  const FunctionType &type = *std::get<const FunctionType *>(declaration.type.type);
  const auto result = object_access(type.result, module.layout);
  if (!result)
    return std::unexpected(
        Unimplemented{declaration.name_site, "a function result of a type with no value class"});

  auto fn = std::make_unique<ssa::Function>();
  fn->name = module_state.symbols.at(declaration.entity);
  fn->linkage = declaration.storage == StorageClass::Static ? ssa::Linkage::Internal : ssa::Linkage::External;
  fn->signature.result = ssa::AbiParam{abi_type(*result)};
  FunctionState state(module_state, *fn);
  std::vector<ssa::AbiParam> params;
  for (const Parameter &parameter : declaration.parameters) {
    const auto param = lower_parameter(state, parameter);
    if (!param) return std::unexpected(param.error());
    params.push_back(*param);
  }
  fn->signature.params = fn->arena.copy_array<ssa::AbiParam>(params);
  if (const auto lowered = lower_compound_statement(state, *declaration.body); !lowered)
    return std::unexpected(lowered.error());
  // Control reaches the closing brace if a block is still current.
  else if (state.builder.current())
    state.builder.place_jump({ssa::JumpOp::Ret, end_value(module.names.text(fn->name), type.result)});

  // A verifier error means lowering built a malformed function.
  if (const auto errors = ssa::verify(*fn, module); !errors.empty())
    throw std::logic_error("lower_function: " + ssa::to_string(errors.front().code, errors.front().argument));
  return fn;
}

} // namespace pepp::tc::c
