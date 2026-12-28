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

#include "core/langs/c/lower/lower.hpp"
#include <initializer_list>
#include <span>
#include <stdexcept>
#include <unordered_set>
#include <utility>
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/lower/data.hpp"
#include "core/langs/c/lower/function.hpp"
#include "core/langs/c/lower/function_info.hpp"
#include "core/langs/c/lower/module_state.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

namespace {
// Appends the IL of a function or object definition.
void lower_declaration(ModuleState &module_state, const Declaration &declaration) {
  module_state.declarations.try_emplace(declaration.entity, &declaration);
  if (is_function(declaration.type.type)) {
    module_state.record_noreturn(declaration);
    if (!declaration.body) return;
    module_state.module.functions.push_back(lower_function(module_state, declaration));
  } else if (declaration.definition == DefinitionKind::Definition) lower_data_definition(module_state, declaration);
}

// Places a declaration for each used function that no lowered function defines, in order of first use. Skips a function
// that arrange_free_function_type rejects. A record result defines its IL type, even if the function is skipped.
void declare_undefined_functions(ModuleState &module_state) {
  ssa::Module &module = module_state.module;
  std::unordered_set<bts::StringID, bts::handle_hash<bts::StringID>> defined;
  for (const auto &fn : module.functions) defined.insert(fn->name);
  for (const auto &[symbol, type] : module_state.used_functions) {
    if (defined.contains(symbol)) continue;
    try {
      const auto info = arrange_free_function_type(module_state, *type, {});
      const std::span<ssa::AbiParam> params = module.arena.copy_array<ssa::AbiParam>(info.params);
      module.declarations.push_back(
          {.name = symbol,
           .signature = {.params = params, .result = info.result, .variadic = type->prototype == Prototype::Variadic}});
    } catch (const LowerError &) {
      // lower_call reports this error at each call. A use of only the address reports nothing.
    }
  }
}
} // namespace

void lower_to_ssa(CompileContext &ctx, const TranslationUnit &unit, ssa::Module &module) {
  module.layout = ctx.layout();
  module.form = ssa::IlForm::SSA;
  ModuleState module_state(ctx, module);
  for (const std::span<const Declaration> declarations : {unit.declarations, unit.tentative_definitions}) {
    for (const Declaration &declaration : declarations) {
      try {
        lower_declaration(module_state, declaration);
      } catch (const LowerError &error) {
        // A failed statement leaves its function half built, so resume at the next file-scope declaration.
        report_diagnostic(ctx, error.site, Severity::Error,
                          fmt::format("sorry, unimplemented: lowering {}", to_string(error.code)));
      }
    }
  }
  declare_undefined_functions(module_state);
  if (const auto errors = ssa::verify(module); !errors.empty())
    throw std::logic_error("lower_to_ssa: " + ssa::to_string(errors.front().code, errors.front().argument));
}

} // namespace pepp::tc::c
