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

#include "core/compile/backend/pep10/slot_labels.hpp"
#include <memory>
#include <set>
#include <unordered_map>
#include <utility>
#include "core/compile/ir_machine/attr_comment.hpp"
#include "core/compile/ir_ssa/traversal.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/langs/asmb/lexer.hpp"

namespace pepp::tc::backend::pep10 {

std::vector<core::symbol::Entry *> create_slot_labels(const FrameLayout &frame, asmb::Context &ctx) {
  std::vector<core::symbol::Entry *> ret(frame.offsets.size());
  for (std::size_t tmp = 0; tmp < ret.size(); ++tmp)
    if (frame.offsets[tmp]) ret[tmp] = ctx.local_symbol();
  return ret;
}

std::unordered_set<bts::StringID, bts::handle_hash<bts::StringID>> find_slot_names(const ssa::Module &module) {
  // The function whose temporaries have the name, or null if a second function or a symbol has it too.
  std::unordered_map<bts::StringID, const ssa::Function *, bts::handle_hash<bts::StringID>> owners;
  const auto add_symbol = [&](bts::StringID name) { owners[name] = nullptr; };
  for (const ssa::Declaration &declaration : module.declarations) add_symbol(declaration.name);
  for (const ssa::DataDefinition &data : module.data) add_symbol(data.name);
  // An extern object has no declaration, so visit each use of an address too.
  ssa::for_each_address_use(module.data, add_symbol);
  for (const auto &fn : module.functions) {
    add_symbol(fn->name);
    for (const ssa::Con &con : fn->cons)
      if (const auto *address = std::get_if<ssa::SymbolAddress>(&con.value)) add_symbol(address->symbol);
  }
  for (const auto &fn : module.functions) {
    if (ssa::is_declaration_for_linker(fn->linkage)) continue;
    for (const ssa::Tmp &tmp : fn->tmps)
      if (const auto [owner, inserted] = owners.try_emplace(tmp.name, fn.get()); owner->second != fn.get())
        owner->second = nullptr;
  }

  std::unordered_set<bts::StringID, bts::handle_hash<bts::StringID>> ret;
  for (const auto &[name, owner] : owners)
    // IL text allows names that the assembler rejects.
    if (owner && asmb::is_symbol_name(module.names.text(name))) ret.insert(name);
  return ret;
}

void replace_slot_labels(const ssa::Function &fn, const ssa::Module &module, const FrameLayout &frame,
                         const std::unordered_set<bts::StringID, bts::handle_hash<bts::StringID>> &slot_names,
                         std::span<core::symbol::Entry *> labels, asmb::Context &ctx) {
  // Include the empty name, so that a slot shared with an unnamed temporary keeps its local label.
  std::set<std::pair<u32, bts::StringID>> names_by_slot;
  for (std::size_t tmp = 0; tmp < frame.offsets.size(); ++tmp)
    if (frame.offsets[tmp]) names_by_slot.emplace(*frame.offsets[tmp], fn.tmps[tmp].name);
  std::unordered_map<u32, u32> name_counts;
  std::unordered_map<bts::StringID, u32, bts::handle_hash<bts::StringID>> slot_counts;
  for (const auto &[offset, name] : names_by_slot) {
    ++name_counts[offset];
    ++slot_counts[name];
  }

  std::unordered_map<bts::StringID, core::symbol::Entry *, bts::handle_hash<bts::StringID>> symbols;
  for (std::size_t tmp = 0; tmp < frame.offsets.size(); ++tmp) {
    const bts::StringID name = fn.tmps[tmp].name;
    const std::optional<u32> offset = frame.offsets[tmp];
    if (!offset || name_counts[*offset] != 1 || slot_counts[name] != 1 || !slot_names.contains(name)) continue;
    core::symbol::Entry *&symbol = symbols[name];
    if (!symbol) symbol = ctx.symbol_table()->define(module.names.text(name)).get();
    labels[tmp] = symbol;
  }
}

void append_slot_equates(const ssa::Function &fn, const ssa::Module &module, const FrameLayout &frame,
                         std::span<core::symbol::Entry *const> labels, asmb::StreamerBase &streamer) {
  bts::ObjectArena &arena = streamer.context().arena();
  for (std::size_t tmp = 0; tmp < frame.offsets.size(); ++tmp)
    if (const std::optional<u32> offset = frame.offsets[tmp]) {
      core::symbol::Entry *label = tmp < labels.size() ? labels[tmp] : nullptr;
      // The temporaries of one slot may share a symbol.
      if (label && label->is_constant()) continue;
      // Append the line before setting the value, since append_equate() throws on a null label.
      EquateDirective *line = streamer.append_equate(label, asmb::Immediate{.value = *offset, .size = 2});
      label->value = std::make_shared<core::symbol::ConstantValue>(*offset, 2);
      const std::string_view name = module.names.text(fn.tmps[tmp].name);
      // The context may outlive the Module, which owns the name.
      if (!name.empty() && name != label->name) line->insert<Comment>(arena, arena.copy_text(name));
    }
}

} // namespace pepp::tc::backend::pep10
