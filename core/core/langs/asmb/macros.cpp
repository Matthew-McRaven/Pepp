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

namespace pepp::tc::asmb {
namespace {
// Returns a comment line holding a copy of the text.
CommentLine *make_comment_line(Context &ctx, std::string_view text) {
  return ctx.make_line<CommentLine>(Comment(ctx.arena().copy_text(text)));
}

// Returns a definition's source as comment lines.
std::vector<MachineIR *> definition_lines(Context &ctx, const InlineMacroDefinition &definition) {
  std::vector<MachineIR *> ret;
  // A leading space becomes the comment leader. Otherwise, the leader is prepended.
  for (const auto row : std::views::split(definition.source, '\n')) {
    std::string_view text(row.begin(), row.end());
    if (text.starts_with(' ')) text.remove_prefix(1);
    auto *comment = make_comment_line(ctx, text);
    comment->location = definition.location;
    ret.emplace_back(comment);
  }
  return ret;
}

// Returns the lines replacing an instantiation. The caller must flatten any macros among them.
std::vector<MachineIR *> expansion_lines(Context &ctx, const MacroInstantiation &instantiation,
                                         const std::optional<MacroComments> &comments) {
  using namespace bits;
  std::vector<MachineIR *> ret;
  if (const auto symbol = instantiation.typed_attribute<SymbolDeclaration>(); symbol)
    ret.emplace_back(ctx.make_line<SymbolLine>(SymbolDeclaration{symbol->entry}));
  // Allow individual macros to opt out of start/end comments
  const bool enable_comments =
      comments && !any(instantiation.line_flags & MachineIR::Flags::ExpansionCommentsSuppressed);
  // The leader only reserves the comment's column, since the comment line adds its own.
  const std::string leader(1, comments ? comments->comment_leader : ' ');
  if (enable_comments) {
    const auto comment = instantiation.typed_attribute<Comment>();
    const auto args = fmt::format("{}", fmt::join(instantiation.arguments, comments->argument_separator));
    auto start = comments->columns(leader, instantiation.macro->name, args,
                                   comment ? fmt::format("{}{}", leader, comment->value) : "");
    ret.emplace_back(make_comment_line(ctx, start.substr(1)));
  }
  // Omit the EmptyLine parsed from a line marker at the end of the body.
  const auto &body = instantiation.lines;
  const bool trailing_empty_line = !body.empty() && body.back()->type() == EmptyLine::TYPE;
  ret.insert(ret.end(), body.begin(), body.end() - (trailing_empty_line ? 1 : 0));
  if (enable_comments) {
    auto end = comments->columns(leader, "End " + instantiation.macro->name, "", "");
    ret.emplace_back(make_comment_line(ctx, end.substr(1)));
  }
  // Rows in a macro body are not rows of the original source file. Map the inner lines back to the source.
  const auto *scope = instantiation.typed_attribute<DebugScope>();
  for (auto *line : ret) {
    line->location = instantiation.location;
    if (scope) line->insert<DebugScope>(ctx.arena(), scope->id);
  }
  return ret;
}
} // namespace
} // namespace pepp::tc::asmb

std::vector<pepp::tc::MachineIR *> pepp::tc::asmb::flatten_macros(Context &ctx, std::span<MachineIR *const> program,
                                                                  const std::optional<MacroComments> &comments) {
  std::vector<MachineIR *> ret;
  for (auto *line : program) {
    switch (line->type()) {
    case InlineMacroDefinition::TYPE:
      if (comments && comments->list_definition) {
        const auto comment_lines = definition_lines(ctx, *static_cast<const InlineMacroDefinition *>(line));
        ret.insert(ret.end(), comment_lines.begin(), comment_lines.end());
      }
      break;
    case MachineFunction::TYPE: {
      auto *function = static_cast<MachineFunction *>(line);
      function->lines = ctx.arena().copy_array<MachineIR *>(flatten_macros(ctx, function->lines, comments));
      ret.emplace_back(function);
      break;
    }
    case MacroInstantiation::TYPE: {
      const auto *instantiation = static_cast<const MacroInstantiation *>(line);
      const auto flat_lines = flatten_macros(ctx, expansion_lines(ctx, *instantiation, comments), comments);
      ret.insert(ret.end(), flat_lines.begin(), flat_lines.end());
      break;
    }
    default: ret.emplace_back(line);
    }
  }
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
