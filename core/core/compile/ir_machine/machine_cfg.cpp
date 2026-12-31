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
#include "core/compile/ir_machine/machine_cfg.hpp"
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <variant>
#include "core/compile/ir_machine/attr_argument.hpp"
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_directive.hpp"
#include "core/compile/ir_machine/line_function.hpp"
#include "core/compile/ir_machine/line_macro.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/ds/sorted_vector.hpp"
#include "core/langs/expr/traversal.hpp"

namespace pepp::tc {

namespace {
// Returns the label declared by the line, or null.
const core::symbol::Entry *declared_label(const MachineIR &line) {
  // An equate's symbol has no position.
  if (line.type() == EquateDirective::TYPE) return nullptr;
  const auto *declaration = line.typed_attribute<SymbolDeclaration>();
  return declaration ? declaration->entry : nullptr;
}

// Returns the label stored by an address-sized literal (e.g., .WORD case0), or null.
const core::symbol::Entry *literal_label(const MachineIR &line) {
  if (line.type() != LiteralDirective::TYPE) return nullptr;
  const auto &literal = static_cast<const LiteralDirective &>(line);
  if (literal.which != LiteralDirective::Which::Byte2 && literal.which != LiteralDirective::Which::Address2)
    return nullptr;
  return lone_symbol(literal.argument.operand);
}

struct LineBlocks {
  std::vector<MachineBlock> blocks;
  std::unordered_map<const core::symbol::Entry *, u32> blocks_by_label;
  // The line of each label of data. Omits a label that shares its place with another.
  std::unordered_map<const core::symbol::Entry *, u32> data_lines_by_label;
  std::vector<std::pair<u32, u32>> edges;
  // Blocks after data that nothing falls into. Each has unknown predecessors if no edge enters it.
  std::vector<u32> blocks_after_data;
};

// Returns the blocks, joined only by fall-through edges.
LineBlocks split_into_blocks(std::span<MachineIR *const> lines, std::span<const std::optional<LineControlFlow>> flows) {
  LineBlocks ret;
  // The labels declared since the last instruction or data, and the line of the first.
  std::vector<const core::symbol::Entry *> pending;
  u32 first_label = 0;
  bool falls_through = false, data_since_instruction = false;
  for (u32 i = 0; i < lines.size(); ++i) {
    const int type = lines[i]->type();
    if (type == InlineMacroDefinition::TYPE || type == MacroInstantiation::TYPE || type == MachineFunction::TYPE)
      throw std::logic_error("MachineCFG: macros and function nodes must be flattened");
    if (const auto *label = declared_label(*lines[i])) {
      if (pending.empty()) first_label = i;
      pending.push_back(label);
    }
    if (const auto &flow = flows[i]) {
      if (falls_through && !data_since_instruction && pending.empty() &&
          flows[ret.blocks.back().lines.upper()]->flow == ControlFlow::FallThrough) {
        ret.blocks.back().lines = {ret.blocks.back().lines.lower(), i};
      } else {
        const u32 block = ret.blocks.size();
        const bool falls_into_data = falls_through && data_since_instruction;
        if (falls_into_data) ret.blocks.back().has_unknown_successors = true;
        else if (falls_through) ret.edges.emplace_back(block - 1, block);
        else if (data_since_instruction) ret.blocks_after_data.push_back(block);
        ret.blocks.push_back(
            {.lines = {pending.empty() ? i : first_label, i}, .has_unknown_predecessors = falls_into_data});
        for (const auto *label : pending) ret.blocks_by_label.emplace(label, block);
        pending.clear();
      }
      falls_through = flow->flow == ControlFlow::FallThrough || flow->flow == ControlFlow::ConditionalBranch;
      data_since_instruction = false;
    } else if (takes_space(*lines[i])) {
      data_since_instruction = true;
      if (pending.size() == 1) ret.data_lines_by_label.emplace(pending.front(), first_label);
      pending.clear();
    }
  }
  if (falls_through) ret.blocks.back().has_unknown_successors = true;
  return ret;
}

// An entry of a jump table read by a branch.
struct TableEntry {
  const core::symbol::Entry *table, *label;
  u32 line;
};

// Returns the entries of the jump table at a label, or none unless a label or the end of the lines ends the table.
std::vector<TableEntry> table_entries(std::span<MachineIR *const> lines, const LineBlocks &graph,
                                      const core::symbol::Entry *table) {
  std::vector<TableEntry> ret;
  const auto first = graph.data_lines_by_label.find(table);
  if (first == graph.data_lines_by_label.end()) return ret;
  for (u32 i = first->second; i < lines.size() && (i == first->second || !declared_label(*lines[i])); ++i)
    if (const auto *label = literal_label(*lines[i])) ret.push_back({table, label, i});
    else if (takes_space(*lines[i])) return {};
  return ret;
}

// Adds the edges of the branches. Returns the jump table entries read by them.
std::vector<TableEntry> add_branch_edges(std::span<MachineIR *const> lines,
                                         std::span<const std::optional<LineControlFlow>> flows, LineBlocks &graph) {
  std::vector<TableEntry> ret;
  for (u32 block = 0; block < graph.blocks.size(); ++block) {
    const LineControlFlow &last = *flows[graph.blocks[block].lines.upper()];
    const auto add_edge = [&](const core::symbol::Entry *label) {
      if (const auto to = graph.blocks_by_label.find(label); to != graph.blocks_by_label.end())
        graph.edges.emplace_back(block, to->second);
      else graph.blocks[block].has_unknown_successors = true;
    };
    if (!is_branch(last.flow)) continue;
    else if (last.branch_target) add_edge(last.branch_target);
    else {
      const auto entries = table_entries(lines, graph, last.jump_table);
      if (entries.empty()) graph.blocks[block].has_unknown_successors = true;
      for (const TableEntry &entry : entries) add_edge(entry.label);
      ret.insert(ret.end(), entries.begin(), entries.end());
    }
  }
  return ret;
}

// Adds the names of the symbols in an operand.
void add_mentions(const asmb::Operand &operand, std::unordered_set<std::string_view> &names) {
  if (const auto *reference = std::get_if<asmb::SymbolReference>(&operand))
    names.insert(reference->target.symbol->name);
  else if (const auto *expression = std::get_if<asmb::Expression>(&operand))
    expr::for_each_node<expr::Identifier>(*expression->tree,
                                          [&](const expr::Identifier &id) { names.insert(id.name); });
}

// Returns the names of the labels mentioned outside direct branches and the jump tables read by branches.
std::unordered_set<std::string_view> mentioned_labels(std::span<MachineIR *const> lines,
                                                      std::span<const std::optional<LineControlFlow>> flows,
                                                      std::span<const TableEntry> entries) {
  std::unordered_set<std::string_view> ret;
  std::vector<bool> in_table(lines.size());
  for (const TableEntry &entry : entries) in_table[entry.line] = true;
  for (std::size_t i = 0; i < lines.size(); ++i)
    if (const auto &flow = flows[i]) {
      if (!flow->branch_target && !flow->jump_table) add_mentions(flow->operand, ret);
    } else if (const auto *argument = lines[i]->typed_attribute<Argument>(); argument && !in_table[i])
      add_mentions(argument->operand, ret);
  // Code holding a table's address may jump to any of its labels.
  for (const TableEntry &entry : entries)
    if (ret.contains(entry.table->name)) ret.insert(entry.label->name);
  return ret;
}
} // namespace

bool takes_space(const MachineIR &line) {
  const int type = line.type();
  if (type == AlignDirective::TYPE || type == OrgDirective::TYPE || type == SectionDirective::TYPE) return true;
  return line.object_code_size(0).value_or(0) != 0;
}

MachineCFG::MachineCFG(std::span<MachineIR *const> lines, std::span<const std::optional<LineControlFlow>> flows) {
  LineBlocks graph = split_into_blocks(lines, flows);
  const auto entries = add_branch_edges(lines, flows, graph);
  const auto mentioned = mentioned_labels(lines, flows, entries);
  if (!graph.blocks.empty()) graph.blocks.front().has_unknown_predecessors = true;
  for (const auto &[label, block] : graph.blocks_by_label)
    if (mentioned.contains(label->name)) graph.blocks[block].has_unknown_predecessors = true;

  bts::sort_unique(graph.edges);
  _successors = bts::VecGraph<u32>(graph.blocks.size(), graph.edges);
  for (auto &[from, to] : graph.edges) std::swap(from, to);
  _predecessors = bts::VecGraph<u32>(graph.blocks.size(), graph.edges);
  for (const u32 block : graph.blocks_after_data)
    if (predecessors(block).empty()) graph.blocks[block].has_unknown_predecessors = true;
  _blocks = std::move(graph.blocks);
  _blocks_by_label = std::move(graph.blocks_by_label);
}

std::span<const MachineBlock> MachineCFG::blocks() const { return _blocks; }

std::span<const u32> MachineCFG::successors(u32 block) const { return _successors.successors(block); }

std::span<const u32> MachineCFG::predecessors(u32 block) const { return _predecessors.successors(block); }

std::optional<u32> MachineCFG::find_block(const core::symbol::Entry *label) const {
  const auto block = _blocks_by_label.find(label);
  if (block == _blocks_by_label.end()) return std::nullopt;
  return block->second;
}

} // namespace pepp::tc
