/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include <memory>
#include <utility>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/ir_machine/line/macro.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/langs/asmb/parser.hpp"
#include "core/langs/asmb/parser_detail.hpp"
#include "core/text/ascii.hpp"

namespace {
namespace support = pepp::tc::support;
using pepp::tc::asmb::Context;
using pepp::tc::asmb::Lexer;
using pepp::tc::asmb::Tokens;

// The source occupied by a macro's body and .ENDM.
struct MacroExtent {
  // Excludes the newline ending the last line. A blank body has no interval.
  std::optional<support::LocationInterval> body;
  // The location just past .ENDM.
  support::Location end;
};

// Consume a body through its .ENDM and return its extent, or nullopt if the input ends first.
std::optional<MacroExtent> parse_macro_extent(Tokens &tokens, const Lexer &lexer, Context &ctx) {
  MacroExtent ret;
  std::optional<support::Location> first, last;
  int depth = 1;
  while (depth > 0 && input_remains(tokens, lexer)) {
    // Apply a marker now, since it also renumbers the lines after the definition.
    if (match_line_marker(tokens, lexer, ctx)) continue;
    const auto &token = tokens.advance();
    const auto location = token.location.span;
    const auto dot =
        token.is_category(pepp::tc::asmb::Category::Directive) ? bits::to_upper(token.text) : std::string{};
    if (dot == "MACRO") ++depth;
    else if (dot == "ENDM") --depth;

    if (depth == 0) ret.end = location.upper();
    else {
      if (!first) first = location.lower();
      if (!token.ends_line()) last = location.upper();
    }
  }
  if (depth > 0) return std::nullopt;
  else if (first && last) ret.body = support::LocationInterval{*first, *last};
  return ret;
}

// Returns the text with each CRLF line ending turned into LF.
std::string with_lf_endings(std::string_view text) {
  std::string ret;
  ret.reserve(text.size());
  for (std::size_t it = 0; it < text.size(); it++)
    if (!text.substr(it).starts_with("\r\n")) ret += text[it];
  return ret;
}

// Returns false if a macro already has this name and parameter count.
bool register_macro(pepp::tc::InlineMacroDefinition &definition, const MacroExtent &extent, const Lexer &lexer,
                    Context &ctx) {
  auto macro = std::make_shared<pepp::tc::MacroDefinition>();
  macro->name = std::string(definition.name);
  for (const auto &parameter : definition.parameters)
    macro->parameters.emplace_back(
        pepp::tc::MacroDefinition::Parameter{.name = std::string(parameter), .default_value = std::nullopt});
  if (extent.body) {
    macro->body = with_lf_endings(lexer.view(*extent.body));
    definition.body = ctx.arena().copy_text(macro->body);
  }
  if (const auto header = definition.location.span.lower(); header.valid())
    definition.source =
        ctx.arena().copy_text(with_lf_endings(lexer.view({support::Location(header.row, 0), extent.end})));
  if (!ctx.macros().insert(macro)) return false;
  definition.macro = macro.get();
  return true;
}

// Assume that an expansion nested deeper than this recurses forever.
constexpr std::size_t max_expansion_depth = 4;
} // namespace

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_macro_definition() {
  auto &tokens = active_tokens();
  // A macro's name is not a symbol, and may use characters which expressions cannot (e.g., @TEST).
  auto name = match(tokens, lex::TokenCategory::Identifier);
  if (!name) throw error(NullaryError::Argument_ExpectedIdentifier);
  return _ctx.make_line<InlineMacroDefinition>(_ctx.arena().copy_text(name->text),
                                               _ctx.arena().copy_texts(split_remaining_arguments()));
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_endm() { throw error(NullaryError::Macro_UnmatchedEndm); }

void pepp::tc::asmb::Parser::parse_macro_body(DiagnosticTable &diag, InlineMacroDefinition &definition) {
  auto &tokens = active_tokens();
  const auto &lexer = active_lexer();
  const auto extent = parse_macro_extent(tokens, lexer, _ctx);
  if (!extent) throw ParseError(NullaryError::Macro_Unterminated, definition.location);
  else if (!match_line_end(tokens))
    throw ParseError(NullaryError::Token_MissingNewline, {lexer.file(), tokens.peek().location.span});
  else if (!register_macro(definition, *extent, lexer, _ctx)) {
    // match_line_end() consumed the newline, so a throw would make synchronize() skip the following line.
    diag.add_message(diagnostic_location(definition.location),
                     to_string(UnaryError::Macro_Redefinition, definition.name), Severity::Fatal);
  }
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_macro_instantiation(DiagnosticTable &diag, const std::string &macro,
                                                                       std::string_view written_name,
                                                                       Tokens::TokenIndex arguments_start,
                                                                       const std::optional<ParseError> &operand_error) {
  const auto args = split_arguments_after(arguments_start);
  // A name may have one definition per number of parameters.
  const auto definition = _ctx.macros().find(macro, args.size());
  if (!definition && operand_error) throw *operand_error;
  else if (!definition) throw error(UnaryError::Macro_WrongArgumentCount, written_name);

  // Collect the expansion's diagnostics apart, so that the instruction's error can replace them.
  DiagnosticTable expansion;
  auto *ret = expand(operand_error ? expansion : diag, definition.get(), args);
  // Both parses failed, so report the instruction's error.
  if (expansion.count(Severity::Error) > 0) throw *operand_error;
  diag.merge(std::move(expansion));
  return ret;
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::expand(DiagnosticTable &diag, const MacroDefinition *definition,
                                                    std::span<const std::string> args) {
  if (_inputs.size() > max_expansion_depth) throw error(NullaryError::Macro_ExcessiveRecursion);
  const auto instantiation_location = diagnostic_location();
  auto replacements = _ctx.macro_counters().counters_for(definition->name);
  for (std::size_t it = 0; it < definition->parameters.size(); it++) {
    const auto &parameter = definition->parameters[it];
    replacements["\\" + parameter.name] = it < args.size() ? args[it] : parameter.default_value.value_or("");
  }

  const auto body =
      _ctx.arena().copy_text(bits::rtrimmed_view(replace_macro_arguments(definition->body, replacements)));
  // Pass no file, since positions in the body do not index the source. flatten_macros() replaces each line's location.
  _inputs.emplace(support::SeekableData{body}, _options.lexer, support::SourceFileID{}, instantiation_location);

  auto *ret = _ctx.make_line<MacroInstantiation>(definition, _ctx.arena().copy_texts(args));
  using namespace bits;
  if (!definition->expansion_comments) ret->line_flags |= MachineIR::Flags::ExpansionCommentsSuppressed;
  std::vector<MachineIR *> lines;
  parse_statements(diag, &lines);
  ret->lines = _ctx.arena().copy_array<MachineIR *>(lines);
  if (!definition->list_conditionals)
    for (const auto &line : ret->lines)
      if (line->type() == ConditionalDirective::TYPE) line->line_flags |= MachineIR::Flags::HiddenFromListing;
  _inputs.pop();
  return ret;
}
