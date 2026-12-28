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
#include <algorithm>
#include <string_view>
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/transforms/remove_unreachable_blocks.hpp"
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/lower/debug_location.hpp"
#include "core/langs/c/lower/declaration.hpp"
#include "core/langs/c/lower/function_info.hpp"
#include "core/langs/c/lower/statement.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/type_table.hpp"

namespace pepp::tc::c {

namespace {
// Returns the result of reaching the } that ends a function. That is the null Ref for void, 0 in main
// (C23 5.1.2.2.3p1), otherwise undef, because using the result has undefined behavior (C23 6.9.1p12).
ssa::Ref end_value(std::string_view name, TypeRef result) {
  if (is_void(result)) return {};
  return name == "main" && is_builtin(result, BuiltinKind::Int) ? ssa::zero_con : ssa::undef;
}

// Returns the successors reachable from a block. A '_Noreturn' call leaves none, and a constant Brif leaves one.
std::vector<ssa::Block *> taken_successors(const FunctionState &state, const ssa::Block &block) {
  const ssa::Terminator &terminator = block.terminator;
  if (state.noreturn_blocks.contains(&block)) return {};
  else if (terminator.op != ssa::TerminatorOp::Brif || terminator.arg.kind != ssa::RefKind::Con)
    return ssa::successor_blocks(state.fn, terminator);
  // A constant that is not an integer is a symbol's address, which is never null.
  const i64 value = ssa::integer_constant(state.fn, terminator.arg).value_or(1);
  return {ssa::taken_successor(terminator, static_cast<u64>(value), ssa::ValueClass::I64).block};
}

// Returns true if control may reach the end of the current block.
bool is_end_reachable(const FunctionState &state) {
  const ssa::Block *current = state.builder.current();
  if (state.noreturn_blocks.contains(current)) return false;
  const auto successors = [&](const ssa::Block &block) { return taken_successors(state, block); };
  return std::ranges::contains(ssa::post_order(state.fn, successors), current);
}
} // namespace

std::unique_ptr<ssa::Function> lower_function(ModuleState &module_state, const Declaration &declaration) {
  ssa::Module &module = module_state.module;
  const FunctionType &type = *std::get<const FunctionType *>(declaration.type.type);
  if (type.prototype == Prototype::Variadic)
    throw LowerError{LowerErrorCode::VariadicDefinition, declaration.name_site};
  const auto info = arrange_free_function_type(module_state, type, declaration.name_site);

  auto fn = std::make_unique<ssa::Function>();
  fn->name = module_state.get_or_create_function_symbol(declaration.entity, declaration.name, type);
  // An inline definition provides no external definition (C23 6.7.4p7).
  fn->linkage = declaration.is_inline_definition ? ssa::Linkage::AvailableExternally : definition_linkage(declaration);
  fn->signature.params = fn->arena.copy_array<ssa::AbiParam>(info.params);
  fn->signature.result = info.result;
  FunctionState state(module_state, *fn);
  for (const Parameter &parameter : declaration.parameters) lower_parameter(state, parameter);
  lower_compound_statement(state, *declaration.body);
  // A block that is still current needs a ret at the closing brace.
  if (state.builder.current()) {
    const SourceSite end_site = declaration.body->rbrace_site;
    const ApplyDebugLocation location(state, end_site);
    const ssa::Ref value = end_value(module.names.text(fn->name), type.result);
    if (value == ssa::undef && is_end_reachable(state))
      report_diagnostic(module_state.ctx, end_site, Severity::Warning, "control reaches end of non-void function");
    state.builder.set_terminator({ssa::TerminatorOp::Ret, value});
  }
  ssa::remove_unreachable_blocks(*fn);
  return fn;
}

} // namespace pepp::tc::c
