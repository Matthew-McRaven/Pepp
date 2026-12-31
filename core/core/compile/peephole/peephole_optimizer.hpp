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
#pragma once

#include <algorithm>
#include <concepts>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>
#include "core/compile/ir_machine/attr_debug_scope.hpp"
#include "core/compile/ir_machine/line_function.hpp"
#include "core/compile/ir_machine/machine_liveness.hpp"
#include "core/ds/aho_corasick.hpp"
#include "core/integers.h"
#include "core/langs/asmb/context.hpp"
#include "fmt/format.h"
#include "spdlog/spdlog.h"

namespace pepp::tc {

template <typename Target>
concept PeepholeTarget = LivenessTarget<Target> && requires(const MachineIR &line) {
  // The number standing for the line in PeepholeRule::sequences. Must be 0 if the line is not a Line, must stay
  // (e.g., a volatile access) or branches through a jump table.
  { Target::opcode(line) } -> std::same_as<u8>;
};

template <PeepholeTarget Target> struct PeepholeMatch {
  // In program order.
  std::span<const typename Target::Line *const> lines;
  // The registers live after the last line or at the target of any branch in the match.
  typename Target::RegisterMask live_after;
  // The first instruction after the last line. Null if a line that takes space comes first or none follows.
  const typename Target::Line *next_instruction;
  // The first instruction at the last line's branch target, or null. Points to the original line, even if a rule has
  // rewritten it.
  const typename Target::Line *target_instruction;
  bool is_dead(typename Target::RegisterMask registers) const { return (live_after & registers) == 0; }
};

// One change to a matched line.
template <PeepholeTarget Target> struct PeepholeEdit {
  // The line's index in PeepholeMatch::lines.
  std::size_t index;
  // Null deletes the line. Others must come from make_line(), and take the old line's location, scope and CFA offset.
  typename Target::Line *replacement = nullptr;
};

template <PeepholeTarget Target> struct PeepholeRule {
  std::string_view name;
  // The rule matches any one of these opcode sequences.
  std::vector<std::vector<u8>> sequences;
  // Returns at most one edit per matched line. If it returns none, the optimizer tries the next matching rule.
  std::vector<PeepholeEdit<Target>> (*rewrite)(const PeepholeMatch<Target> &match, asmb::Context &ctx);
};

template <PeepholeTarget Target> class PeepholeOptimizer {
public:
  // Of the sequences ending at one line, tries those of earlier rules first. Tries each sequence as soon as run() reads
  // its last line, so {A, B} comes before {A, B, C} whatever the order of their rules. Throws std::logic_error if a
  // sequence is empty or holds opcode 0.
  explicit PeepholeOptimizer(std::vector<PeepholeRule<Target>> rules);
  // Callers must pass the context that made the function, since the context's arena will hold the new lines. Throws
  // std::logic_error if a rewrite makes another register live or adds bytes.
  void run(MachineFunction &function, asmb::Context &ctx) const;

private:
  using RegisterMask = typename Target::RegisterMask;
  // Limit the number of rewrites without consuming new input to avoid rule loops.
  static constexpr int max_rewrite_depth = 10;
  struct RuleSequence {
    std::size_t rule_index, length;
  };
  struct Rewrite {
    const RuleSequence &sequence;
    std::vector<typename Target::Line *> edited_lines;
  };
  struct LiveLine {
    MachineIR *line;
    RegisterMask live_after;
    RegisterMask live_before() const { return MachineLiveness<Target>::live_before(*line, live_after); }
  };

  // Returns PeepholeMatch::next_instruction. The lines must be in reverse order.
  static const typename Target::Line *first_unread_instruction(std::span<const LiveLine> unread);
  // Returns the first rewrite offered by a rule matching the last lines of the output, or nullopt if there is none.
  std::optional<Rewrite> find_rewrite(const MachineLiveness<Target> &liveness, std::span<const LiveLine> output,
                                      std::span<const LiveLine> unread, i32 state, asmb::Context &ctx) const;
  // Returns the edited lines with their live sets. Throws std::logic_error if they make a register live or add bytes.
  std::vector<LiveLine> recompute_liveness(const MachineLiveness<Target> &liveness, std::span<const LiveLine> matched,
                                           const Rewrite &rewrite, RegisterMask next) const;

  std::vector<PeepholeRule<Target>> _rules;
  // Indexed by the values in _matcher.
  std::vector<RuleSequence> _sequences;
  bts::AhoCorasick _matcher;
};

template <PeepholeTarget Target>
PeepholeOptimizer<Target>::PeepholeOptimizer(std::vector<PeepholeRule<Target>> rules) : _rules(std::move(rules)) {
  for (std::size_t rule_index = 0; rule_index < _rules.size(); ++rule_index)
    for (const auto &opcodes : _rules[rule_index].sequences) {
      if (opcodes.empty() || std::ranges::contains(opcodes, 0))
        throw std::logic_error(
            fmt::format("PeepholeOptimizer: rule {} has an empty sequence or an opcode of 0", _rules[rule_index].name));
      _matcher.add(opcodes, static_cast<i64>(_sequences.size()));
      _sequences.push_back({rule_index, opcodes.size()});
    }
  _matcher.compile();
}

template <PeepholeTarget Target>
const typename Target::Line *PeepholeOptimizer<Target>::first_unread_instruction(std::span<const LiveLine> unread) {
  for (const LiveLine &live : std::views::reverse(unread))
    if (const auto *instruction = as_instruction<Target>(*live.line)) return instruction;
    else if (takes_space(*live.line)) break;
  return nullptr;
}

template <PeepholeTarget Target>
std::optional<typename PeepholeOptimizer<Target>::Rewrite>
PeepholeOptimizer<Target>::find_rewrite(const MachineLiveness<Target> &liveness, std::span<const LiveLine> output,
                                        std::span<const LiveLine> unread, i32 state, asmb::Context &ctx) const {
  using Line = typename Target::Line;
  for (const i64 sequence_index : _matcher.values(state)) {
    const RuleSequence &sequence = _sequences[sequence_index];
    std::vector<Line *> matched;
    RegisterMask live_after = output.back().live_after;
    for (const LiveLine &live : output.last(sequence.length)) {
      matched.push_back(static_cast<Line *>(live.line));
      // Passing 0 for the next line leaves only the registers live at a branch target.
      live_after |= liveness.live_after(*live.line, 0);
    }
    const PeepholeMatch<Target> match{
        .lines = matched,
        .live_after = live_after,
        .next_instruction = first_unread_instruction(unread),
        .target_instruction = liveness.find_first_instruction(Target::control_flow(*matched.back()).branch_target)};
    if (const auto edits = _rules[sequence.rule_index].rewrite(match, ctx); !edits.empty()) {
      std::vector<Line *> edited_lines = matched;
      for (const auto &[index, replacement] : edits) {
        if (replacement) {
          replacement->location = matched.at(index)->location;
          replacement->cfa_offset = matched.at(index)->cfa_offset;
          if (const auto *scope = matched.at(index)->template typed_attribute<DebugScope>())
            replacement->template insert<DebugScope>(ctx.arena(), scope->id);
        }
        edited_lines.at(index) = replacement;
      }
      std::erase(edited_lines, nullptr);
      return Rewrite{sequence, std::move(edited_lines)};
    }
  }
  return std::nullopt;
}

template <PeepholeTarget Target>
std::vector<typename PeepholeOptimizer<Target>::LiveLine>
PeepholeOptimizer<Target>::recompute_liveness(const MachineLiveness<Target> &liveness,
                                              std::span<const LiveLine> matched, const Rewrite &rewrite,
                                              RegisterMask next) const {
  const auto size = [](const MachineIR &line) { return line.object_code_size(0).value_or(0); };
  u64 matched_size = 0, edited_size = 0;
  for (const LiveLine &live : matched) matched_size += size(*live.line);
  std::vector<LiveLine> ret(rewrite.edited_lines.size());
  for (std::size_t i = ret.size(); i-- > 0;) {
    MachineIR *line = rewrite.edited_lines[i];
    ret[i] = {line, liveness.live_after(*line, next)};
    next = ret[i].live_before();
    edited_size += size(*line);
  }
  const std::string_view rule = _rules[rewrite.sequence.rule_index].name;
  if ((next & ~matched.front().live_before()) != 0)
    throw std::logic_error(fmt::format("PeepholeOptimizer: rule {} makes a register live", rule));
  else if (edited_size > matched_size)
    throw std::logic_error(fmt::format("PeepholeOptimizer: rule {} adds bytes", rule));
  return ret;
}

template <PeepholeTarget Target>
void PeepholeOptimizer<Target>::run(MachineFunction &function, asmb::Context &ctx) const {
  const MachineLiveness<Target> liveness(function.lines);
  // In reverse order.
  std::vector<LiveLine> unread;
  for (std::size_t i = function.lines.size(); i-- > 0;) unread.push_back({function.lines[i], liveness.live_after(i)});
  std::vector<LiveLine> output;
  // states[i] is the matcher's state after reading output[i].
  std::vector<i32> states;
  int depth = 0;
  // The original lines left in unread. Replacements go on top, so equal sizes mean that the next line is original.
  std::size_t originals = unread.size();
  while (!unread.empty()) {
    if (unread.size() == originals) {
      --originals;
      depth = 0;
    }
    const LiveLine current = unread.back();
    unread.pop_back();
    const i32 previous = states.empty() ? bts::AhoCorasick::root : states.back();
    states.push_back(_matcher.next_state(previous, Target::opcode(*current.line)));
    output.push_back(current);

    const auto rewrite =
        depth < max_rewrite_depth ? find_rewrite(liveness, output, unread, states.back(), ctx) : std::nullopt;
    if (rewrite) {
      const RegisterMask next = unread.empty() ? MachineLiveness<Target>::all_registers : unread.back().live_before();
      const auto matched = std::span<const LiveLine>(output).last(rewrite->sequence.length);
      const auto edited = recompute_liveness(liveness, matched, *rewrite, next);
      output.resize(output.size() - rewrite->sequence.length);
      states.resize(output.size());
      unread.insert(unread.end(), edited.rbegin(), edited.rend());
      if (++depth == max_rewrite_depth)
        SPDLOG_WARN("Peephole rule {} reached the depth limit of {}", _rules[rewrite->sequence.rule_index].name,
                    max_rewrite_depth);
    }
  }
  std::vector<MachineIR *> lines(output.size());
  std::ranges::transform(output, lines.begin(), &LiveLine::line);
  function.lines = ctx.arena().copy_array(std::span<MachineIR *const>(lines));
}

} // namespace pepp::tc
