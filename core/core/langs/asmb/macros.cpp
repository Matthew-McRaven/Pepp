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
#include <algorithm>
#include <deque>
#include <fmt/ranges.h>
#include <ranges>
#include <utility>
#include "core/compile/ir_machine/attr_comment.hpp"
#include "core/compile/ir_machine/attr_debug_scope.hpp"
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_comment.hpp"
#include "core/compile/ir_machine/line_empty.hpp"
#include "core/compile/ir_machine/line_function.hpp"
#include "core/compile/ir_machine/line_macro.hpp"
#include "core/compile/ir_machine/line_symbol.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb/lexer.hpp"
#include "core/math/bitmanip/strings.hpp"

std::vector<std::string> pepp::tc::asmb::split_arguments(std::span<Token *const> tokens, const Lexer &lexer) {
  const auto is_comma = [](const Token *token) { return token->is_punct(lex::Punct::Comma); };
  std::vector<std::string> ret;
  if (tokens.empty()) return ret;
  // Each item is the text from its first token to its last excluding the ,. An empty item has no tokens.
  auto head = tokens.begin();
  while (true) {
    const auto tail = std::find_if(head, tokens.end(), is_comma);
    if (head == tail) ret.emplace_back();
    else ret.emplace_back(lexer.view({(*head)->location.span.lower(), (*(tail - 1))->location.span.upper()}));
    if (tail == tokens.end()) break;
    head = tail + 1;
  }
  return ret;
}

void pepp::tc::asmb::MacroCapture::begin(InlineMacroDefinition *definition) { _definition = definition; }

std::expected<void, pepp::tc::asmb::MacroCapture::Error>
pepp::tc::asmb::MacroCapture::capture(Cursor &cursor, Lexer &lexer, Context &ctx) {
  using Kind = Error::Kind;
  // Release the definition's tokens on every return, otherwise the next line's span includes them.
  Cursor::Checkpoint cp(cursor);
  const auto definition = std::exchange(_definition, nullptr);
  const std::string name(definition->name);
  const auto start = lexer.cursor().location();
  // Extent of the body's text, if it has any.
  std::optional<support::Location> first, last, end;
  for (int depth = 1; depth > 0;) {
    if (!input_remains(cursor, lexer))
      return std::unexpected(Error{Kind::Unterminated, {start, lexer.cursor().location()}, name});
    // Apply a marker now, since it also renumbers the lines after the definition.
    if (match_line_marker(cursor, lexer, ctx)) continue;
    const auto &token = cursor.advance();
    const auto location = token.location.span;
    if (token.is_category(Category::Directive)) {
      const auto dot = bits::to_upper(token.text);
      if (dot == "MACRO") ++depth;
      else if (dot == "ENDM" && --depth == 0) {
        end = location.upper();
        break;
      }
    }
    if (!first) first = location.lower();
    // The body excludes the newline ending its last line.
    if (!token.ends_line()) last = location.upper();
  }
  // Nothing may follow .ENDM on its line.
  if (input_remains(cursor, lexer))
    if (const auto &newline = cursor.advance(); !newline.ends_line())
      return std::unexpected(Error{Kind::MissingNewline, newline.location.span, name});

  auto macro = std::make_shared<MacroDefinition>();
  macro->name = name;
  for (const auto &parameter : definition->parameters)
    macro->parameters.emplace_back(
        MacroDefinition::Parameter{.name = std::string(parameter), .default_value = std::nullopt});
  if (first && last) {
    macro->body = lexer.view({*first, *last});
    definition->body = ctx.arena().copy_text(macro->body);
  }
  if (const auto header = definition->location.span.lower(); header.valid() && end)
    definition->source = ctx.arena().copy_text(lexer.view({support::Location(header.row, 0), *end}));
  if (!ctx.macros()->insert(macro))
    return std::unexpected(Error{Kind::Redefinition, {start, last.value_or(start)}, name});
  definition->macro = macro.get();
  return {};
}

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
