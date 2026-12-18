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
#include <ranges>
#include <stdexcept>
#include <vector>
#include "core/compile/ssa/verifier.hpp"
#include "core/langs/c/lower/declaration.hpp"
#include "core/langs/c/lower/statement.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

namespace {
// Places the allocs before the other instructions of the start block, where promote looks for them. idup reverses the
// placed order, so both loops place the last instruction first.
void place_allocations(FunctionState &state, ssa::Block &start) {
  for (const ssa::Ins &ins : std::views::reverse(start.ins)) state.builder.place(ins);
  for (const ssa::Ins &ins : std::views::reverse(state.allocations)) state.builder.place(ins);
  state.builder.idup(&start);
}
} // namespace

std::expected<std::unique_ptr<ssa::Function>, Unimplemented>
lower_function(const CompileContext &ctx, ssa::Module &module, const Declaration &declaration) {
  const FunctionType &type = *std::get<const FunctionType *>(declaration.type.type);
  const auto result = object_access(type.result, module.layout);
  if (!result)
    return std::unexpected(
        Unimplemented{declaration.name_site, "a function result of a type with no value class"});

  auto fn = std::make_unique<ssa::Function>();
  fn->name = module.names.intern(ctx.idents().text(declaration.name));
  fn->linkage = declaration.storage == StorageClass::Static ? ssa::Linkage::Internal : ssa::Linkage::External;
  fn->signature.result = ssa::AbiParam{abi_type(*result)};
  FunctionState state(module, *fn);
  std::vector<ssa::AbiParam> params;
  for (const Parameter &parameter : declaration.parameters) {
    const auto param = lower_parameter(state, parameter);
    if (!param) return std::unexpected(param.error());
    params.push_back(*param);
  }
  fn->signature.params = fn->arena.copy_array<ssa::AbiParam>(params);
  if (const auto lowered = lower_compound_statement(state, *declaration.body); !lowered)
    return std::unexpected(lowered.error());
  // A non-null current block means control can reach the closing brace.
  else if (state.current)
    return std::unexpected(Unimplemented{declaration.name_site, "a function that can end without a return"});
  place_allocations(state, *fn->start());

  // A verifier error means lowering built a malformed function.
  if (const auto errors = ssa::verify(*fn, module); !errors.empty())
    throw std::logic_error("lower_function: " + ssa::to_string(errors.front().code, errors.front().argument));
  return fn;
}

} // namespace pepp::tc::c
