/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "core/langs/asmb/macros.hpp"
#include <deque>
#include <fmt/ranges.h>
#include <ranges>
#include "core/compile/ir_machine/attr/comment.hpp"
#include "core/compile/ir_machine/attr/debug_scope.hpp"
#include "core/compile/ir_machine/attr/symbol.hpp"
#include "core/compile/ir_machine/line/comment.hpp"
#include "core/compile/ir_machine/line/empty.hpp"
#include "core/compile/ir_machine/line/function.hpp"
#include "core/compile/ir_machine/line/macro.hpp"
#include "core/compile/ir_machine/line/symbol.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/langs/asmb/context.hpp"

std::vector<pepp::tc::MachineIR *> pepp::tc::asmb::flatten_macros(Context &ctx, std::span<MachineIR *const> program,
                                                                  std::optional<MacroComments> comments) {
  std::vector<MachineIR *> ret;
  // Nested expansions are pushed to the front of the queue so they can be recursively flattened.
  std::deque<MachineIR *> work_queue(program.begin(), program.end());
  // The leader only reserves the comment's column, since the comment line adds its own.
  const std::string leader(1, comments ? comments->comment_leader : ' ');
  const auto comment_line = [&ctx](std::string_view text) {
    return ctx.make_line<CommentLine>(Comment(ctx.arena().copy_text(text)));
  };
  while (!work_queue.empty()) {
    auto *line = work_queue.front();
    work_queue.pop_front();
    switch (line->type()) {
    case InlineMacroDefinition::TYPE: {
      if (!comments || !comments->list_definition) continue;
      // A leading space becomes the comment leader. Otherwise, the leader is prepended.
      const auto *definition = static_cast<const InlineMacroDefinition *>(line);
      for (const auto row : std::views::split(definition->source, '\n')) {
        std::string_view text(row.begin(), row.end());
        if (text.starts_with(' ')) text.remove_prefix(1);
        auto comment = comment_line(text);
        comment->location = definition->location;
        ret.emplace_back(comment);
      }
      continue;
    }
    case MachineFunction::TYPE: {
      auto *function = static_cast<MachineFunction *>(line);
      function->lines = ctx.arena().copy_array<MachineIR *>(flatten_macros(ctx, function->lines, comments));
      ret.emplace_back(function);
      continue;
    }
    case MacroInstantiation::TYPE: {
      // The symbol, an opening comment, the body, and a closing comment.
      using namespace bits;
      const auto *macro = static_cast<const MacroInstantiation *>(line);
      std::vector<MachineIR *> expansion;
      if (const auto symbol = macro->typed_attribute<SymbolDeclaration>(); symbol)
        expansion.emplace_back(ctx.make_line<SymbolLine>(SymbolDeclaration{symbol->entry}));
      // Allow individual macros to opt out of start/end comments
      const bool enable_comments = comments && !any(macro->line_flags & MachineIR::Flags::ExpansionCommentsSuppressed);
      if (enable_comments) {
        const auto comment = macro->typed_attribute<Comment>();
        const auto args = fmt::format("{}", fmt::join(macro->arguments, comments->argument_separator));
        auto start = comments->columns(leader, macro->macro->name, args,
                                       comment ? fmt::format("{}{}", leader, comment->value) : "");
        expansion.emplace_back(comment_line(start.substr(1)));
      }
      // Drop the body's final newline for nicer listing output.
      const auto &body = macro->lines;
      const bool trailing_newline = !body.empty() && body.back()->type() == EmptyLine::TYPE;
      expansion.insert(expansion.end(), body.begin(), body.end() - (trailing_newline ? 1 : 0));
      if (enable_comments) {
        auto end = comments->columns(leader, "End " + macro->macro->name, "", "");
        expansion.emplace_back(comment_line(end.substr(1)));
      }
      // Rows in a macro body are not rows of the original source file. Map the inner lines back to the source.
      const auto *scope = macro->typed_attribute<DebugScope>();
      for (const auto &expanded : expansion) {
        expanded->location = macro->location;
        if (scope) expanded->insert<DebugScope>(ctx.arena(), scope->id);
      }
      work_queue.insert(work_queue.begin(), expansion.begin(), expansion.end());
      continue;
    }
    default: ret.emplace_back(line);
    }
  }
  return ret;
}

std::vector<pepp::tc::MachineIR *> pepp::tc::asmb::flatten_functions(std::span<MachineIR *const> program) {
  std::vector<MachineIR *> ret;
  for (auto *line : program) {
    if (line->type() != MachineFunction::TYPE) ret.emplace_back(line);
    else ret.insert(ret.end(), line->children().begin(), line->children().end());
  }
  return ret;
}

std::vector<pepp::tc::MachineIR *> pepp::tc::asmb::formatted_lines(std::span<MachineIR *const> program) {
  using namespace bits;
  auto ret = flatten_functions(program);
  std::erase_if(ret, [](const MachineIR *line) { return any(line->line_flags & MachineIR::Flags::HiddenFromSource); });
  return ret;
}

std::vector<const pepp::tc::InlineMacroDefinition *>
pepp::tc::asmb::defined_macros(std::span<MachineIR *const> program) {
  std::vector<const InlineMacroDefinition *> ret;
  for_each_line(program, [&](MachineIR *line) {
    if (line->type() == InlineMacroDefinition::TYPE) ret.emplace_back(static_cast<const InlineMacroDefinition *>(line));
  });
  return ret;
}
