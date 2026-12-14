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
#include "core/langs/c/pp/error.hpp"
#include <algorithm>
#include "core/macros.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

std::string to_string(PPNullaryError err) {
  switch (err) {
  case PPNullaryError::UnterminatedConditional: return "unterminated conditional directive";
  case PPNullaryError::StrayElif: return "stray #elif directive";
  case PPNullaryError::StrayElse: return "stray #else directive";
  case PPNullaryError::StrayEndif: return "stray #endif directive";
  case PPNullaryError::ExpectedIncludeFilename: return "expected filename in #include";
  case PPNullaryError::IncludeDepthExceeded: return "maximum #include nesting depth exceeded";
  case PPNullaryError::ExpectedMacroName: return "expected macro name";
  case PPNullaryError::ExpectedMacroNameAfterUndef: return "expected macro name in #undef";
  case PPNullaryError::ExpectedMacroNameAfterIfdef: return "expected macro name in #ifdef/#ifndef";
  case PPNullaryError::ExpectedMacroNameAfterElifdef: return "expected macro name in #elifdef/#elifndef";
  case PPNullaryError::ExpectedMacroNameAfterDefined: return "expected macro name after 'defined'";
  case PPNullaryError::ExpectedRParenAfterDefined: return "expected ')' after defined(macro)";
  case PPNullaryError::ExpectedParameterComma: return "expected ',' in macro parameter list";
  case PPNullaryError::ExpectedParameterName: return "expected macro parameter name";
  case PPNullaryError::UnterminatedParameterList: return "unterminated macro parameter list";
  case PPNullaryError::HashWithoutParameter: return "'#' is not followed by a macro parameter";
  case PPNullaryError::PasteAtEdge: return "'##' cannot appear at either end of a macro expansion";
  case PPNullaryError::ExpectedLineNumber: return "expected line number in #line directive";
  case PPNullaryError::InvalidLineNumber: return "invalid line number in #line directive";
  case PPNullaryError::PragmaOperand: return "_Pragma takes a parenthesized string literal";
  }
  PEPP_UNREACHABLE();
}

std::string to_string(PPUnaryError err, std::string_view arg) {
  switch (err) {
  case PPUnaryError::InvalidDirective: return fmt::format("invalid preprocessing directive '#{}'", arg);
  case PPUnaryError::HeaderNotFound: return fmt::format("header '{}' not found", arg);
  case PPUnaryError::CannotOpenInclude: return fmt::format("cannot open included file '{}'", arg);
  case PPUnaryError::CannotOpenSource: return fmt::format("cannot open source file '{}'", arg);
  case PPUnaryError::SourceAlreadyRead: return fmt::format("source '{}' was already read", arg);
  case PPUnaryError::DuplicateParameter: return fmt::format("duplicate macro parameter '{}'", arg);
  case PPUnaryError::UnterminatedInvocation: return fmt::format("unterminated invocation of macro '{}'", arg);
  case PPUnaryError::TooFewArguments: return fmt::format("too few arguments to macro '{}'", arg);
  case PPUnaryError::TooManyArguments: return fmt::format("too many arguments to macro '{}'", arg);
  case PPUnaryError::ExpectedLParenAfter: return fmt::format("expected '(' after {}", arg);
  case PPUnaryError::ExpectedRParenAfterOperand: return fmt::format("expected ')' after {} operand", arg);
  case PPUnaryError::StrayCharacter: return fmt::format("stray '{}' in program", arg);
  }
  PEPP_UNREACHABLE();
}

std::string to_string(PPBinaryError err, std::string_view lhs, std::string_view rhs) {
  switch (err) {
  case PPBinaryError::InvalidPaste:
    return fmt::format("pasting '{}' and '{}' does not produce a valid token", lhs, rhs);
  }
  PEPP_UNREACHABLE();
}

std::string to_string(const PPErrorCode &code, std::string_view arg, std::string_view second_arg) {
  if (const auto *nullary = std::get_if<PPNullaryError>(&code)) return to_string(*nullary);
  if (const auto *unary = std::get_if<PPUnaryError>(&code)) return to_string(*unary, arg);
  if (const auto *binary = std::get_if<PPBinaryError>(&code)) return to_string(*binary, arg, second_arg);
  return std::string(to_string(std::get<LexError>(code)));
}

PPError::PPError(ErrorSite site, PPNullaryError err) : site(site), code(err) {}

PPError::PPError(ErrorSite site, PPUnaryError err, std::string_view arg)
    : site(site), code(err), argument(arg) {}

PPError::PPError(ErrorSite site, PPBinaryError err, std::string_view lhs, std::string_view rhs)
    : site(site), code(err), argument(lhs), second_argument(rhs) {}

PPError::PPError(ErrorSite site, LexError err) : site(site), code(err) {}

namespace {

// Returns the note for an argument, at the parameter that received it.
DiagnosticNote argument_note(const CompileContext &ctx, const ArgumentExpansion &argument) {
  const auto parameter = ctx.idents().text(argument.parameter);
  const auto &parent = std::get<MacroExpansion>(ctx.locations().expansion(argument.parent));
  const auto macro = ctx.idents().text(parent.macro_name);
  return {argument.parameter_site, fmt::format("in argument '{}' of macro '{}'", parameter, macro)};
}

// Append a note for each expansion in a chain, innermost first, and skip expansions already noted. An argument's note
// comes first, followed by the chain of the expansion that produced the argument's tokens.
void add_expansion_notes(const CompileContext &ctx, ExpansionID id, std::vector<ExpansionID> &seen,
                         std::vector<DiagnosticNote> &notes) {
  while (id && std::ranges::find(seen, id) == seen.end()) {
    seen.push_back(id);
    const auto &expansion = ctx.locations().expansion(id);
    if (const auto *macro = std::get_if<MacroExpansion>(&expansion)) {
      const auto name = ctx.idents().text(macro->macro_name);
      notes.push_back({macro->call_site, fmt::format("in expansion of macro '{}'", name)});
      id = macro->parent;
    } else {
      const auto &argument = std::get<ArgumentExpansion>(expansion);
      notes.push_back(argument_note(ctx, argument));
      add_expansion_notes(ctx, argument.written, seen, notes);
      id = argument.parent;
    }
  }
}

} // namespace

void report_error(CompileContext &ctx, const PPError &error, Severity severity) {
  std::vector<DiagnosticNote> notes;
  std::vector<ExpansionID> seen;
  add_expansion_notes(ctx, error.site.expansion, seen, notes);
  ctx.report(error.site.location, severity, error.message(), std::move(notes));
}

} // namespace pepp::tc::c
