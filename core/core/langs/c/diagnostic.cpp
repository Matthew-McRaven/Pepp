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

#include <algorithm>
#include <utility>
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/diagnostic.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

namespace {

DiagnosticNote argument_note(const CompileContext &ctx, const ArgumentExpansion &argument) {
  const auto parameter_name = ctx.idents().text(argument.parameter);
  const auto &receiving_macro = std::get<MacroExpansion>(ctx.locations().expansion(argument.parent));
  const auto macro_name = ctx.idents().text(receiving_macro.macro_name);
  return {argument.parameter_site, fmt::format("in argument '{}' of macro '{}'", parameter_name, macro_name)};
}

// Visit an argument's prior expansion before the receiving macro, recording shared ancestors once.
void add_expansion_notes(const CompileContext &ctx, ExpansionID id, std::vector<ExpansionID> &seen,
                         std::vector<DiagnosticNote> &notes) {
  while (id && std::ranges::find(seen, id) == seen.end()) {
    seen.push_back(id);
    const auto &expansion = ctx.locations().expansion(id);
    if (const auto *macro = std::get_if<MacroExpansion>(&expansion)) {
      const auto macro_name = ctx.idents().text(macro->macro_name);
      notes.push_back({macro->invocation_site, fmt::format("in expansion of macro '{}'", macro_name)});
      id = macro->parent;
    } else {
      const auto &argument = std::get<ArgumentExpansion>(expansion);
      notes.push_back(argument_note(ctx, argument));
      add_expansion_notes(ctx, argument.prior_expansion, seen, notes);
      id = argument.parent;
    }
  }
}

} // namespace

void report_diagnostic(CompileContext &ctx, SourceSite site, Severity severity, std::string message,
                       std::vector<DiagnosticNote> notes) {
  std::vector<DiagnosticNote> expansion_notes;
  std::vector<ExpansionID> seen;
  add_expansion_notes(ctx, site.expansion, seen, expansion_notes);
  expansion_notes.insert(expansion_notes.end(), notes.begin(), notes.end());
  ctx.report(site.location, severity, std::move(message), std::move(expansion_notes));
}

} // namespace pepp::tc::c
