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

#include "core/compile/backend/symbols.hpp"
#include <fmt/format.h>
#include <stdexcept>
#include <string>
#include "core/compile/ir_machine/attr/symbol.hpp"
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/ir_machine/operand.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/langs/asmb/object/elf_symbol.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"
#include "core/langs/asmb_riscv/ir_lines.hpp"

namespace pepp::tc::backend {

namespace {
// The assembler accepts a leading period only in .L, so .str becomes .L.str.
std::string assembler_name(std::string_view name) {
  return name.starts_with('.') ? fmt::format(".L{}", name) : std::string(name);
}

// The name must be defined by define_symbols().
core::symbol::Entry *defined_symbol(asmb::Context &ctx, std::string_view name) {
  auto *symbol = ctx.symbol_table().get(assembler_name(name));
  if (!symbol) throw std::logic_error("defined_symbol: no symbol has this name");
  return symbol;
}
} // namespace

asmb::SymbolReference symbol_reference(asmb::Context &ctx, const DataLayout &layout, std::string_view name,
                                       i64 offset) {
  const auto *symbol = ctx.symbol_table().reference(assembler_name(name));
  return {.target = {.symbol = symbol, .addend = offset}, .size = layout.ptr_t.size};
}

void define_symbols(asmb::Context &ctx, const tac::Module &module) {
  for (const auto &fn : module.functions)
    if (!tac::is_declaration_for_linker(fn->linkage))
      ctx.symbol_table().define(assembler_name(module.names.text(fn->name)));
  for (const tac::DataDefinition &data : module.data)
    if (!tac::is_declaration_for_linker(data.linkage))
      ctx.symbol_table().define(assembler_name(module.names.text(data.name)));
}

void append_label(asmb::StreamerBase &streamer, const DataLayout &layout, std::string_view name, tac::Linkage linkage) {
  core::symbol::Entry *symbol = defined_symbol(streamer.context(), name);
  if (linkage != tac::Linkage::Internal) {
    symbol->binding = core::symbol::Binding::Global;
    const asmb::SymbolReference reference{.target = {.symbol = symbol}, .size = layout.ptr_t.size};
    if (layout.arch == Architecture::RISCV)
      streamer.allocate_line<asmb_riscv::SymbolDirective>(asmb_riscv::SymbolDirective::Which::Global, reference);
    else streamer.allocate_line<asmb_pep::AnnotateDirective>(asmb_pep::AnnotateDirective::Which::EXPORT, reference);
  }
  streamer.append_label(symbol);
}

void append_function_size(asmb::StreamerBase &streamer, const DataLayout &layout, std::string_view name) {
  asmb::Context &ctx = streamer.context();
  core::symbol::Entry *symbol = defined_symbol(ctx, name);
  core::symbol::Entry *counter = ctx.symbol_table().location_counter();
  expr::Tree tree;
  const auto end = tree.add(expr::LocationCounter{std::string(counter->name)});
  const auto start = tree.add(expr::Identifier{std::string(symbol->name)});
  tree.add(expr::Binary{expr::BinaryOp::Subtract, end, start});
  const asmb::Expression size{.tree = ctx.arena().make<expr::Tree>(std::move(tree)),
                              .default_type = {static_cast<u8>(layout.ptr_t.size * 8), expr::Signedness::Unsigned},
                              .size = layout.ptr_t.size};
  auto *line = streamer.allocate_line<SizeDirective>(symbol, size);
  line->insert<LocationCounterDeclaration>(ctx.arena(), counter);
}

void append_object_size(asmb::StreamerBase &streamer, const DataLayout &layout, std::string_view name, u64 size) {
  core::symbol::Entry *symbol = defined_symbol(streamer.context(), name);
  if (asmb::is_local_label(*symbol)) return;
  streamer.allocate_line<SizeDirective>(symbol, asmb::Immediate{.value = size, .size = layout.ptr_t.size});
}

} // namespace pepp::tc::backend
