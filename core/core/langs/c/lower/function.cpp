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
#include <string_view>
#include "core/compile/ir_ssa/transforms/remove_unreachable_blocks.hpp"
#include "core/langs/c/lower/debug_location.hpp"
#include "core/langs/c/lower/declaration.hpp"
#include "core/langs/c/lower/signature.hpp"
#include "core/langs/c/lower/statement.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/type_table.hpp"

namespace pepp::tc::c {

namespace {
// Returns the result placed at the } that ends a function. That is the null Ref for void, 0 in main (C23 5.1.2.2.3p1),
// otherwise undef, because using the result has undefined behavior (C23 6.9.1p12).
ssa::Ref end_value(std::string_view name, TypeRef result) {
  if (is_void(result)) return {};
  return name == "main" && is_builtin(result, BuiltinKind::Int) ? ssa::zero_con : ssa::undef;
}
} // namespace

std::expected<std::unique_ptr<ssa::Function>, Unimplemented>
lower_function(ModuleState &module_state, const Declaration &declaration) {
  ssa::Module &module = module_state.module;
  const FunctionType &type = *std::get<const FunctionType *>(declaration.type.type);
  if (type.prototype == Prototype::Variadic)
    return std::unexpected(Unimplemented{declaration.name_site, UnimplementedCode::VariadicDefinition});
  const auto info = arrange_free_function_type(module_state, type, declaration.name_site);
  if (!info) return std::unexpected(info.error());

  auto fn = std::make_unique<ssa::Function>();
  fn->name = module_state.get_or_create_function_symbol(declaration.entity, declaration.name, type);
  // An inline definition provides no external definition (C23 6.7.4p7).
  fn->linkage = declaration.is_inline_definition ? ssa::Linkage::AvailableExternally : definition_linkage(declaration);
  fn->signature.params = fn->arena.copy_array<ssa::AbiParam>(info->params);
  fn->signature.result = info->result;
  FunctionState state(module_state, *fn);
  for (const Parameter &parameter : declaration.parameters) lower_parameter(state, parameter);
  if (const auto lowered = lower_compound_statement(state, *declaration.body); !lowered)
    return std::unexpected(lowered.error());
  // Control reaches the closing brace if a block is still current.
  else if (state.builder.current()) {
    const ApplyDebugLocation location(state, declaration.body->rbrace_site);
    state.builder.place_terminator({ssa::TerminatorOp::Ret, end_value(module.names.text(fn->name), type.result)});
  }

  ssa::remove_unreachable_blocks(*fn);
  return fn;
}

} // namespace pepp::tc::c
