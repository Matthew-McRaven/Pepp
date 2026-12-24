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
#include <span>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>
#include "core/compile/ir_machine/line_function.hpp"
#include "core/ds/aho_corasick.hpp"
#include "core/integers.h"
#include "core/langs/asmb/context.hpp"
#include "fmt/format.h"
#include "spdlog/spdlog.h"

namespace pepp::tc {

template <typename Target>
concept PeepholeTarget = std::is_base_of_v<MachineIR, typename Target::Line> && requires(const MachineIR &line) {
  // The number standing for the line in PeepholeRule::sequences. Must be 0 if the line is not a Line or must stay
  // (e.g., a volatile access).
  { Target::opcode(line) } -> std::same_as<u8>;
};

template <PeepholeTarget Target> struct PeepholeMatch {
  // In program order.
  std::span<const typename Target::Line *const> lines;
};

// One change to a matched line.
template <PeepholeTarget Target> struct PeepholeEdit {
  // The line's index in PeepholeMatch::lines.
  std::size_t index;
  // Null deletes the line. Any other line must come from make_line(), and takes the location of the line it replaces.
  typename Target::Line *replacement = nullptr;
};

template <PeepholeTarget Target> struct PeepholeRule {
  std::string_view name;
  // The rule matches any one of these opcode sequences.
  std::vector<std::vector<u8>> sequences;
  // Returns at most one edit per matched line. If it returns none, the optimizer tries the next matching rule.
  std::vector<PeepholeEdit<Target>> (*rewrite)(const PeepholeMatch<Target> &match, AsmbContext &ctx);
};

template <PeepholeTarget Target> class PeepholeOptimizer {
public:
  // Of the sequences ending at one line, tries those of earlier rules first. Tries each sequence as soon as run() reads
  // its last line, so {A, B} comes before {A, B, C} whatever the order of their rules. Throws std::logic_error if a
  // sequence is empty or holds opcode 0.
  explicit PeepholeOptimizer(std::vector<PeepholeRule<Target>> rules);
  // Callers must pass the context that made the function, since the context's arena will hold the new lines.
  void run(MachineFunction &function, AsmbContext &ctx) const;

private:
  // Limit the number of rewrites without consuming new input to avoid rule loops.
  static constexpr int max_rewrite_depth = 10;
  struct RuleSequence {
    std::size_t rule_index, length;
  };
  struct Rewrite {
    const RuleSequence &sequence;
    std::vector<typename Target::Line *> edited_lines;
  };

  // Returns the first rewrite offered by a rule matching the last lines of the output, or nullopt if there is none.
  std::optional<Rewrite> find_rewrite(std::span<MachineIR *const> output, i32 state, AsmbContext &ctx) const;

  std::vector<PeepholeRule<Target>> _rules;
  // Indexed by the values in _matcher.
  std::vector<RuleSequence> _sequences;
  AhoCorasick _matcher;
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
std::optional<typename PeepholeOptimizer<Target>::Rewrite>
PeepholeOptimizer<Target>::find_rewrite(std::span<MachineIR *const> output, i32 state, AsmbContext &ctx) const {
  using Line = typename Target::Line;
  for (const i64 sequence_index : _matcher.values(state)) {
    const RuleSequence &sequence = _sequences[sequence_index];
    std::vector<Line *> matched;
    for (MachineIR *line : output.last(sequence.length)) matched.push_back(static_cast<Line *>(line));
    if (const auto edits = _rules[sequence.rule_index].rewrite(PeepholeMatch<Target>{matched}, ctx); !edits.empty()) {
      std::vector<Line *> edited_lines = matched;
      for (const auto &[index, replacement] : edits) {
        if (replacement) replacement->location = matched.at(index)->location;
        edited_lines.at(index) = replacement;
      }
      std::erase(edited_lines, nullptr);
      return Rewrite{sequence, std::move(edited_lines)};
    }
  }
  return std::nullopt;
}

template <PeepholeTarget Target>
void PeepholeOptimizer<Target>::run(MachineFunction &function, AsmbContext &ctx) const {
  // The lines to read before the next original line, in reverse.
  std::vector<MachineIR *> unread;
  std::vector<MachineIR *> output;
  // states[i] is the matcher's state after reading output[i].
  std::vector<i32> states;
  for (MachineIR *original : function.lines) {
    unread.push_back(original);
    int depth = 0;
    while (!unread.empty()) {
      MachineIR *line = unread.back();
      unread.pop_back();
      const i32 previous = states.empty() ? AhoCorasick::root : states.back();
      states.push_back(_matcher.next_state(previous, Target::opcode(*line)));
      output.push_back(line);

      const auto rewrite = depth < max_rewrite_depth ? find_rewrite(output, states.back(), ctx) : std::nullopt;
      if (rewrite) {
        output.resize(output.size() - rewrite->sequence.length);
        states.resize(output.size());
        unread.insert(unread.end(), rewrite->edited_lines.rbegin(), rewrite->edited_lines.rend());
        if (++depth == max_rewrite_depth)
          SPDLOG_WARN("Peephole rule {} reached the depth limit of {}", _rules[rewrite->sequence.rule_index].name,
                      max_rewrite_depth);
      }
    }
  }
  function.lines = ctx.arena().copy_array(std::span<MachineIR *const>(output));
}

} // namespace pepp::tc
