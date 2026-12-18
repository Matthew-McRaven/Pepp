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
#include <utility>
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/lower/function.hpp"

namespace pepp::tc::c {

namespace {
// Appends the IL of a function definition. Returns Unimplemented for an object definition until static data is
// lowered.
std::expected<void, Unimplemented> lower_declaration(const CompileContext &ctx, ssa::Module &module,
                                                     const Declaration &declaration) {
  if (is_function(declaration.type.type)) {
    if (!declaration.body) return {};
    auto fn = lower_function(ctx, module, declaration);
    if (!fn) return std::unexpected(fn.error());
    module.functions.push_back(std::move(*fn));
  } else if (declaration.definition == DefinitionKind::Definition)
    return std::unexpected(Unimplemented{declaration.name_site, "an object definition"});
  return {};
}
} // namespace

void lower_to_ssa(CompileContext &ctx, const TranslationUnit &unit, ssa::Module &module) {
  module.layout = ctx.layout();
  for (const std::span<const Declaration> declarations : {unit.declarations, unit.tentative_definitions})
    for (const Declaration &declaration : declarations)
      if (const auto lowered = lower_declaration(ctx, module, declaration); !lowered)
        report_diagnostic(ctx, lowered.error().site, Severity::Error,
                          "sorry, unimplemented: lowering " + std::string(lowered.error().construct));
}

} // namespace pepp::tc::c
