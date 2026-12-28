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

#include "core/compile/backend/pep10/symbols.hpp"
#include <fmt/format.h>
#include <string>
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/ir_machine/attr_argument.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
// The assembler accepts a leading period only in .L, so .str becomes .L.str.
std::string assembler_name(std::string_view name) {
  return name.starts_with('.') ? fmt::format(".L{}", name) : std::string(name);
}
} // namespace

asmb::SymbolReference symbol_reference(asmb::Context &ctx, std::string_view name, i64 offset) {
  const auto symbol = ctx.symbol_table()->reference(assembler_name(name));
  return {.target = {.symbol = symbol.get(), .addend = offset}, .size = word_bytes};
}

void define_symbols(asmb::Context &ctx, const ssa::Module &module) {
  for (const auto &fn : module.functions)
    if (!ssa::is_declaration_for_linker(fn->linkage))
      ctx.symbol_table()->define(assembler_name(module.names.text(fn->name)));
  for (const ssa::DataDefinition &data : module.data)
    if (!ssa::is_declaration_for_linker(data.linkage))
      ctx.symbol_table()->define(assembler_name(module.names.text(data.name)));
}

void append_label(asmb::StreamerBase &streamer, std::string_view name, ssa::Linkage linkage) {
  core::symbol::Entry *symbol = streamer.context().symbol_table()->get(assembler_name(name)).value().get();
  if (linkage != ssa::Linkage::Internal) {
    symbol->binding = core::symbol::Binding::Global;
    const asmb::SymbolReference reference{.target = {.symbol = symbol}, .size = word_bytes};
    streamer.allocate_line<asmb_pep::AnnotateDirective>(asmb_pep::AnnotateDirective::Which::EXPORT,
                                                        Argument{reference});
  }
  streamer.append_label(symbol);
}

} // namespace pepp::tc::backend::pep10
