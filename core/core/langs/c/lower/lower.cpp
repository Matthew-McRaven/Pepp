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
#include <expected>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/lower/function.hpp"
#include "core/langs/c/lower/module_state.hpp"

namespace pepp::tc::c {

namespace {
// Appends the IL of a function definition. Returns Unimplemented for an object definition until static data is
// lowered.
std::expected<void, Unimplemented> lower_declaration(ModuleState &module_state, const Declaration &declaration) {
  if (is_function(declaration.type.type)) {
    if (!declaration.body) return {};
    auto fn = lower_function(module_state, declaration);
    if (!fn) return std::unexpected(fn.error());
    module_state.module.functions.push_back(std::move(*fn));
  } else if (declaration.definition == DefinitionKind::Definition)
    return std::unexpected(Unimplemented{declaration.name_site, "an object definition"});
  return {};
}

// Interns the name of each declared function, so a body may call a function defined later in the unit.
void record_function_symbols(ModuleState &module_state, std::span<const Declaration> declarations) {
  for (const Declaration &declaration : declarations)
    if (is_function(declaration.type.type)) {
      const std::string_view name = module_state.ctx.idents().text(declaration.name);
      module_state.symbols.try_emplace(declaration.entity, module_state.module.names.intern(name));
    }
}
} // namespace

void lower_to_ssa(CompileContext &ctx, const TranslationUnit &unit, ssa::Module &module) {
  module.layout = ctx.layout();
  ModuleState module_state(ctx, module);
  record_function_symbols(module_state, unit.declarations);
  for (const std::span<const Declaration> declarations : {unit.declarations, unit.tentative_definitions})
    for (const Declaration &declaration : declarations)
      if (const auto lowered = lower_declaration(module_state, declaration); !lowered)
        report_diagnostic(ctx, lowered.error().site, Severity::Error,
                          "sorry, unimplemented: lowering " + std::string(lowered.error().construct));
}

} // namespace pepp::tc::c
