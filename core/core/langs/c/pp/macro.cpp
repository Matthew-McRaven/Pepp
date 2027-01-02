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
 *
 * Portions of this file are derived from slimcc under the MIT License.
 *
 * Copyright (c) 2019 Rui Ueyama
 * Copyright (c) 2023-2026 Hsiang-Ying Fu
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/langs/c/pp/macro.hpp"
#include <algorithm>
#include <expected>
#include <type_traits>
#include <utility>
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/lex/identifier.hpp"
#include "core/langs/c/lex/lexer.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/span_cursor.hpp"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

// The parameter list after a macro's name, empty for an object-like macro.
struct MacroParams {
  bool function_like = false;
  std::vector<IdentID> param_ids;
  // Unset for a non-variadic macro.
  IdentID va_args_id;
};

// Returns the tokens of a command-line option's text, each at the given location.
std::vector<Token> lex_command_line(CompileContext &ctx, std::string_view text, support::SourceLocation location) {
  auto tokens = lex_text(ctx, text, ctx.long_arena());
  for (Token &token : tokens) token.location = location;
  return tokens;
}

// Returns an arena copy of a replacement list without its leading white space (C23 6.10.4p7).
std::span<const Token> copy_replacement_list(bts::ObjectArena &arena, std::span<const Token> tokens) {
  const auto copy = arena.copy_array(tokens);
  if (!copy.empty()) copy.front().set_flag(lex::TokenFlag::HasSpace, false);
  return copy;
}

// Returns an error if a replacement list or __VA_OPT__ operand is malformed.
std::expected<void, PPError> check_replacement_list(const Macro &macro, std::span<const Token> tokens) {
  for (std::size_t i = 0; i < tokens.size(); ++i) {
    const Token &t = tokens[i];
    if (macro.function_like && t.is_punct(Punct::Hash)) {
      const Token &operand = token_at(tokens, i + 1);
      const bool is_param =
          operand.category == TokenCategory::Identifier &&
          (std::ranges::find(macro.parameters, operand.ident_id()) != macro.parameters.end() ||
           (macro.is_variadic() && (operand.is_ident(macro.va_args_id) || operand.is_ident(PPIdent::VaOpt))));
      if (!is_param) return std::unexpected(PPError(t.location, PPNullaryError::HashWithoutParameter));
    } else if (macro.is_variadic() && t.is_ident(PPIdent::VaOpt)) {
      const auto operand = va_opt_operand(tokens, i);
      if (!operand) return std::unexpected(PPError(t, PPNullaryError::UnterminatedVaOpt));
      const auto nested = std::ranges::find_if(*operand, [](const Token &tok) { return tok.is_ident(PPIdent::VaOpt); });
      if (nested != operand->end()) return std::unexpected(PPError(*nested, PPNullaryError::NestedVaOpt));
      // The operand must be a valid replacement list too (C23 6.10.4.1p3).
      else if (auto ok = check_replacement_list(macro, *operand); !ok) return ok;
      i += va_opt_length(*operand) - 1;
    }
  }
  if (!tokens.empty() && (tokens.front().is_punct(Punct::Hash2) || tokens.back().is_punct(Punct::Hash2))) {
    const Token &at = tokens.front().is_punct(Punct::Hash2) ? tokens.front() : tokens.back();
    return std::unexpected(PPError(at.location, PPNullaryError::PasteAtEdge));
  }
  return {};
}

// Returns the name token of a #define or #undef. Returns the given error if no identifier is next.
std::expected<const Token *, PPError> read_macro_name(SpanCursor &cursor, const PPError &missing) {
  const Token *name = match(cursor, TokenCategory::Identifier);
  if (!name) return std::unexpected(missing);
  // C23 6.10.9p2 forbids 'defined' as the name.
  else if (name->is_ident(PPIdent::Defined))
    return std::unexpected(PPError(name->location, PPNullaryError::DefinedAsMacroName));
  return name;
}

// Returns the parameters after a macro's name. Only a parenthesis adjacent to the name starts a parameter list.
std::expected<MacroParams, PPError> read_macro_params(CompileContext &ctx, SpanCursor &cursor) {
  MacroParams params;
  if (!cursor.peek().is_punct(Punct::LParen) || cursor.peek().has_space()) return params;
  cursor.advance();
  params.function_like = true;
  if (match(cursor, Punct::RParen)) return params;
  do {
    const Token *param = match(cursor, TokenCategory::Identifier);
    if (!param && !cursor.peek().is_punct(Punct::Dot3))
      return std::unexpected(PPError(cursor.location(), PPNullaryError::ExpectedParameterName));
    else if (param && std::ranges::find(params.param_ids, param->ident_id()) != params.param_ids.end())
      return std::unexpected(PPError(param->location, PPUnaryError::DuplicateParameter, param->text));
    if (param && cursor.peek().is_punct(Punct::Dot3) && !ctx.options().gnu_mode)
      report_error(ctx, {*param, PPNullaryError::NamedVariadicMacro}, Severity::Warning);
    if (match(cursor, Punct::Dot3)) params.va_args_id = param ? param->ident_id() : id_of(PPIdent::VaArgs);
    else params.param_ids.push_back(param->ident_id());
  } while (!params.va_args_id && match(cursor, Punct::Comma));
  if (match(cursor, Punct::RParen)) return params;
  const bool missing_comma = !params.va_args_id && !cursor.at_end();
  return std::unexpected(PPError(cursor.location(), missing_comma ? PPNullaryError::ExpectedParameterComma
                                                                  : PPNullaryError::UnterminatedParameterList));
}

// Returns true if the definitions match, white space between tokens included (C23 6.10.4p1, p2).
bool have_same_definition(const Macro &lhs, const Macro &rhs) {
  const auto is_same_token = [](const Token &left, const Token &right) {
    return left.text == right.text && left.has_space() == right.has_space();
  };
  return lhs.function_like == rhs.function_like && lhs.va_args_id == rhs.va_args_id &&
         std::ranges::equal(lhs.parameters, rhs.parameters) && std::ranges::equal(lhs.body, rhs.body, is_same_token);
}

// Returns true for a built-in macro, as in GCC, or a predefined one reserved by C23 6.10.9p2.
bool is_reserved(const Macro &macro, std::string_view name) {
  return macro.builtin != BuiltinMacro::None || (!macro.definition.file && name.starts_with("__STDC_"));
}

// Warn if a definition changes a macro (C23 6.10.4p2) or replaces a reserved one.
void check_macro_redefinition(CompileContext &ctx, const Macro &previous, const Macro &next, const Token &name) {
  if (!is_reserved(previous, name.text) && have_same_definition(previous, next)) return;
  std::vector<DiagnosticNote> notes;
  // A built-in macro has no definition to show.
  if (previous.builtin == BuiltinMacro::None) {
    const auto location = previous.definition.file
                              ? previous.definition
                              : support::SourceLocation{ctx.sources().find_or_add("<built-in>"), {}};
    notes.push_back({location, "this is the location of the previous definition"});
  }
  report_diagnostic(ctx, name, Severity::Warning, to_string(PPUnaryError::MacroRedefined, name.text), std::move(notes));
}

} // namespace

std::size_t skip_until(std::span<const Token> tokens, Punct punct) {
  std::size_t depth = 0, i = 0;
  for (; i < tokens.size() && (depth != 0 || !tokens[i].is_punct(punct)); ++i) {
    if (tokens[i].is_punct(Punct::LParen)) ++depth;
    else if (depth != 0 && tokens[i].is_punct(Punct::RParen)) --depth;
  }
  return i;
}

std::optional<std::span<const Token>> va_opt_operand(std::span<const Token> tokens, std::size_t i) {
  if (!token_at(tokens, i + 1).is_punct(Punct::LParen)) return std::nullopt;
  const auto rest = tokens.subspan(i + 2);
  const auto size = skip_until(rest, Punct::RParen);
  return size == rest.size() ? std::nullopt : std::optional(rest.first(size));
}

void check_variadic_identifiers(CompileContext &ctx, std::span<const Token> tokens) {
  for (const Token &tok : tokens) {
    if (tok.is_ident(PPIdent::VaArgs) || tok.is_ident(PPIdent::VaOpt))
      report_error(ctx, {tok, PPUnaryError::MisplacedVariadicIdentifier, tok.text}, Severity::Warning);
  }
}

std::vector<MacroArg> bind_macro_args(CompileContext &ctx, const Macro &macro, const Token &call,
                                      std::span<const Token> remaining) {
  std::vector<MacroArg> args;
  for (const IdentID parameter : macro.parameters) {
    // Unless arguments are missing, a comma starts the remaining tokens.
    if (!args.empty() && remaining.empty()) report_error(ctx, {call, PPUnaryError::TooFewArguments, call.text});
    else if (!args.empty()) remaining = remaining.subspan(1);
    const auto size = skip_until(remaining, Punct::Comma);
    args.push_back({parameter, remaining.first(size)});
    remaining = remaining.subspan(size);
  }

  if (macro.is_variadic()) {
    // As in GCC, F() for F(...) omits the variable arguments only in GNU modes.
    const bool is_omitted = remaining.empty() && (!args.empty() || ctx.options().gnu_mode);
    if (!args.empty() && !is_omitted) remaining = remaining.subspan(1);
    args.push_back(
        {.ident_id = macro.va_args_id, .unexpanded = remaining, .is_va_args = true, .is_omitted = is_omitted});
  } else if (!remaining.empty()) {
    report_error(ctx, {call, PPUnaryError::TooManyArguments, call.text});
  }
  return args;
}

Macro *MacroTable::find(const Token &name) const {
  return name.category == TokenCategory::Identifier ? find(name.ident_id()) : nullptr;
}

Macro *MacroTable::find(std::string_view name) const {
  const auto id = find_id(name);
  return id ? find(id) : nullptr;
}

Macro *MacroTable::find(IdentID id) const {
  const auto it = _macros.find(id);
  return it == _macros.end() ? nullptr : it->second;
}

void MacroTable::define(std::string_view name, const Macro &macro) {
  set(_idents.intern(name.contains('\\') ? expand_ucns(name) : name), macro);
}

void MacroTable::define(const Token &name, const Macro &macro) { set(name.ident_id(), macro); }

void MacroTable::set(IdentID id, const Macro &macro) {
  static_assert(std::is_trivially_destructible_v<Macro>, "A redefinition must not leave a finalizer");
  _macros[id] = _arena.make<Macro>(macro);
}

void MacroTable::undef(std::string_view name) {
  if (const auto id = find_id(name)) _macros.erase(id);
}

IdentID MacroTable::find_id(std::string_view name) const {
  return _idents.find(name.contains('\\') ? expand_ucns(name) : name);
}

std::expected<void, PPError> read_macro_definition(CompileContext &ctx, MacroTable &macros, SpanCursor &cursor) {
  auto name = read_macro_name(cursor, {cursor.location(), PPNullaryError::ExpectedMacroName});
  if (!name) return std::unexpected(name.error());
  auto params = read_macro_params(ctx, cursor);
  if (!params) return std::unexpected(params.error());
  // C23 6.10.4p3 requires white space after the name of an object-like macro, unlike C89.
  else if (!params->function_like && !cursor.at_end() && !cursor.peek().has_space() &&
           ctx.options().std >= LangStandard::C99)
    return std::unexpected(PPError(**name, PPNullaryError::MissingSpaceAfterMacroName));

  // As in GCC, a named parameter (e.g., x...) bars __VA_ARGS__ and __VA_OPT__ from the replacement list.
  const bool has_va_args = params->va_args_id == id_of(PPIdent::VaArgs);
  const std::span<const Token> line = cursor.line();
  check_variadic_identifiers(ctx, has_va_args ? line.first(line.size() - cursor.rest().size()) : line);

  Macro macro;
  macro.function_like = params->function_like;
  macro.parameters = ctx.long_arena().copy_array(std::span<const IdentID>(params->param_ids));
  macro.va_args_id = params->va_args_id;
  macro.body = copy_replacement_list(ctx.long_arena(), cursor.rest());
  macro.definition = (*name)->location;
  if (auto ok = check_replacement_list(macro, macro.body); !ok) return ok;
  if (const Macro *previous = macros.find(**name)) check_macro_redefinition(ctx, *previous, macro, **name);
  macros.define(**name, macro);
  return {};
}

std::expected<void, PPError> define_macro(CompileContext &ctx, MacroTable &macros, std::string_view definition,
                                          support::SourceLocation location) {
  auto tokens = lex_command_line(ctx, definition, location);
  SpanCursor cursor(tokens, location);
  return read_macro_definition(ctx, macros, cursor);
}

std::expected<void, PPError> read_macro_undefinition(CompileContext &ctx, MacroTable &macros, SpanCursor &cursor,
                                                     SourceSite site) {
  auto name = read_macro_name(cursor, {site, PPNullaryError::ExpectedMacroNameAfterUndef});
  if (!name) return std::unexpected(name.error());
  const auto text = (*name)->text;
  if (const Macro *macro = macros.find(**name); macro && is_reserved(*macro, text))
    report_error(ctx, {**name, PPUnaryError::UndefiningMacro, text}, Severity::Warning);
  macros.undef(text);
  return {};
}

std::expected<void, PPError> undefine_macro(CompileContext &ctx, MacroTable &macros, std::string_view text,
                                            support::SourceLocation location) {
  auto tokens = lex_command_line(ctx, text, location);
  SpanCursor cursor(tokens, location);
  return read_macro_undefinition(ctx, macros, cursor, location);
}

void define_object_like_macro(CompileContext &ctx, MacroTable &macros, std::string_view name, std::string_view body) {
  auto &arena = ctx.long_arena();
  const auto tokens = lex_text(ctx, body, arena);
  macros.define(name, {.body = copy_replacement_list(arena, tokens)});
}

} // namespace pepp::tc::c
