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
#include <ranges>
#include <string_view>
#include <vector>
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/transforms/remove_unreachable_blocks.hpp"
#include "core/langs/c/debug_info/debug_info.hpp"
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
tac::Ref end_value(std::string_view name, TypeRef result) {
  if (is_void(result)) return {};
  return name == "main" && is_builtin(result, BuiltinKind::Int) ? tac::zero_con : tac::undef;
}

// Returns the successors reachable from a block. A '_Noreturn' call leaves none, and a constant Brif leaves one.
std::vector<tac::Block *> taken_successors(const FunctionState &state, const tac::Block &block) {
  const tac::Terminator &terminator = block.terminator;
  if (state.noreturn_blocks.contains(&block)) return {};
  else if (terminator.op != tac::TerminatorOp::Brif || terminator.arg.kind != tac::RefKind::Con)
    return tac::successor_blocks(state.fn, terminator);
  // A constant that is not an integer is a symbol's address, which is never null.
  const i64 value = tac::integer_constant(state.fn, terminator.arg).value_or(1);
  return {tac::taken_successor(terminator, static_cast<u64>(value), tac::ValueClass::I64).block};
}

// Returns true if control may reach the end of the current block.
bool is_end_reachable(const FunctionState &state) {
  const tac::Block *current = state.builder.current();
  if (state.noreturn_blocks.contains(current)) return false;
  const auto successors = [&](const tac::Block &block) { return taken_successors(state, block); };
  return std::ranges::contains(tac::post_order(state.fn, successors), current);
}
} // namespace

std::unique_ptr<tac::Function> lower_function(ModuleState &module_state, const Declaration &declaration) {
  tac::Module &module = module_state.module;
  const FunctionType &type = cast_as<FunctionType>(declaration.type.type);
  const auto info = arrange_free_function_type(module_state, type, declaration.name_site);

  auto fn = std::make_unique<tac::Function>();
  fn->name = module_state.get_or_create_function_symbol(declaration.entity, declaration.name, type);
  // An inline definition provides no external definition (C23 6.7.4p7).
  fn->linkage = declaration.is_inline_definition ? tac::Linkage::AvailableExternally : definition_linkage(declaration);
  fn->is_noinline = declaration.is_noinline;
  fn->signature = {fn->arena.copy_array<tac::AbiParam>(info.params), info.result, info.variadic};
  if (module_state.debug_info) module_state.debug_info->append_function(declaration, module.names.text(fn->name));
  FunctionState state(module_state, *fn);
  {
    // The first location recorded is the prologue's, so record the function name's before any parameter's.
    const ApplyDebugLocation location(state, declaration.name_site);
    for (const Parameter &parameter : declaration.parameters) lower_parameter(state, parameter);
    for (const Parameter &parameter : declaration.parameters) lower_parameter_type(state, parameter);
  }
  lower_compound_statement(state, *declaration.body);
  if (module_state.debug_info) module_state.debug_info->append_slot_locations(state.object_slots);
  // A block that is still current needs a ret at the closing brace.
  if (state.builder.current()) {
    const SourceSite end_site = declaration.body->rbrace_site;
    const ApplyDebugLocation location(state, end_site);
    const tac::Ref value = end_value(module.names.text(fn->name), type.result);
    if (value == tac::undef && is_end_reachable(state))
      report_diagnostic(module_state.ctx, end_site, Severity::Warning, "control reaches end of non-void function");
    state.builder.set_terminator({tac::TerminatorOp::Ret, value});
  }
  for (const auto &rounding : state.roundings | std::views::reverse)
    state.allocs.insert(state.allocs.end(), rounding.begin(), rounding.end());
  state.entry->ins.insert(state.entry->ins.begin(), state.allocs.begin(), state.allocs.end());
  tac::remove_unreachable_blocks(*fn);
  return fn;
}

} // namespace pepp::tc::c
