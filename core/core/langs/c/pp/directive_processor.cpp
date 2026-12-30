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

#include "core/langs/c/pp/directive_processor.hpp"
#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include "core/compile/conditional_stack.hpp"
#include "core/io/vfs.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/macro.hpp"
#include "core/langs/c/pp/source_stack.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

std::string join_tokens(std::span<const Token> tokens) {
  std::string out;
  for (const Token &t : tokens) {
    if (!out.empty() && t.has_space()) out.push_back(' ');
    out.append(t.text);
  }
  return out;
}

void report_user_diagnostic(CompileContext &ctx, support::SourceLocation location, Severity severity,
                            std::span<const Token> tokens) {
  ctx.report(location, severity, join_tokens(tokens));
}

// Returns the diagnostic for a conditional stack error.
PPNullaryError conditional_error(ConditionalStack::Error error) {
  switch (error) {
  case ConditionalStack::Error::UnmatchedElseif: return PPNullaryError::StrayElif;
  case ConditionalStack::Error::UnmatchedElse:
  case ConditionalStack::Error::MultipleElse: return PPNullaryError::StrayElse;
  case ConditionalStack::Error::UnmatchedEndif: return PPNullaryError::StrayEndif;
  }
  PEPP_UNREACHABLE();
}

struct LineDirective {
  u32 number;
  std::optional<std::string_view> presumed_name;
};

// Read the operands shared by #line and GNU line markers.
std::expected<LineDirective, PPError> read_line_directive(std::span<const Token> tokens, const Token &first) {
  const Token &number = token_at(tokens, 0);
  if (!number.is_category(Category::PPNumber))
    return std::unexpected(PPError(first, PPNullaryError::ExpectedLineNumber));
  // A line number is decimal even with a leading zero, and may hold digit separators (C23 6.10.5p4).
  std::string digits(number.text);
  std::erase(digits, '\'');
  const auto value = bits::from_chars_exact<u32>(digits);
  // As in GCC, accept 0, although C23 6.10.5p4 forbids it.
  if (!value || *value > 2147483647) return std::unexpected(PPError(number, PPNullaryError::InvalidLineNumber));

  if (tokens.size() == 1) return LineDirective{*value, std::nullopt};
  // The file name must be a string literal without a prefix (C23 6.10.5p1).
  const Token &file = tokens[1];
  if (file.category == TokenCategory::StringLiteral && file.encoding() == LiteralEncoding::None)
    return LineDirective{*value, file.decoded_str};
  else return std::unexpected(PPError(file, PPUnaryError::InvalidFilename, file.text));
}

} // namespace

DirectiveProcessor::DirectiveProcessor(CompileContext &ctx, MacroTable &macros, SourceStack &sources, Expander expand)
    : _ctx(ctx), _macros(macros), _sources(sources), _expand(std::move(expand)) {}

void DirectiveProcessor::reset(support::SourceFileID main_file) {
  _conditionals = {};
  _dependencies.reset(main_file);
  _reported_unterminated = false;
}

void DirectiveProcessor::finish(support::SourceFileID main_file) {
  if (_conditionals.depth() == 0 || _reported_unterminated) return;
  const support::SourceLocation location{main_file, {}};
  report_error(_ctx, {location, PPNullaryError::UnterminatedConditional});
  _reported_unterminated = true;
}

std::optional<std::span<Token>> DirectiveProcessor::run_directive(const Token &hash) {
  const auto pragma = run_directive_line(hash, _sources.read_line());
  skip_untaken_groups();
  return pragma;
}

void DirectiveProcessor::skip_untaken_groups() {
  const std::size_t skip_depth = _conditionals.depth();
  while (_conditionals.skipping()) {
    Token *hash_tok = _sources.read_file_token();
    if (hash_tok->is_eof()) return;
    if (!hash_tok->is_hash_at_bol()) continue;
    const std::span<Token> line = _sources.read_line();
    const Directive kind = line.empty() ? Directive::Unknown : directive_of(line[0]);
    if (_conditionals.resumes_at(kind, skip_depth)) run_directive_line(*hash_tok, line);
  }
}

std::optional<std::span<Token>> DirectiveProcessor::run_directive_line(const Token &hash, std::span<Token> line) {
  SpanCursor cursor(line, hash.location);
  // Null directive (# alone on a line).
  if (cursor.at_end()) return std::nullopt;
  const Token &name = cursor.peek();
  const Directive kind = directive_of(name);
  // A line marker has its number where a directive has its name.
  if (kind != Directive::LineMarker) cursor.advance();
  // A replacement list may use __VA_ARGS__, so read_macro_definition() checks each #define.
  if (kind != Directive::Define) check_variadic_identifiers(_ctx, line);

  switch (kind) {
  case Directive::Include:
  case Directive::IncludeNext:
    run_include(hash, cursor, kind == Directive::IncludeNext);
    break;
  case Directive::Embed: return run_embed(hash, cursor);
  case Directive::Define:
    run_define(cursor);
    break;
  case Directive::Undef:
    run_undef(hash, cursor);
    break;
  case Directive::If:
    run_if(cursor);
    break;
  case Directive::Ifdef:
  case Directive::Ifndef:
    run_ifdef(hash, cursor, kind == Directive::Ifndef);
    break;
  case Directive::Elif:
  case Directive::Elifdef:
  case Directive::Elifndef:
    run_elif(hash, cursor, kind);
    break;
  case Directive::Else: run_else(hash, cursor); break;
  case Directive::Endif: run_endif(hash, cursor); break;
  case Directive::Line:
  case Directive::LineMarker: run_line(hash, cursor, kind); break;
  case Directive::Error:
  case Directive::Warning:
    report_user_diagnostic(_ctx, hash.location, kind == Directive::Error ? Severity::Error : Severity::Warning,
                           cursor.rest());
    break;
  case Directive::Pragma: return run_pragma(hash, cursor);
  case Directive::Unknown:
    report_error(_ctx, {hash, PPUnaryError::InvalidDirective, name.text});
    break;
  }
  return std::nullopt;
}

void DirectiveProcessor::run_if(SpanCursor &cursor) { _conditionals.on_if(evaluate_directive_expression(cursor)); }

void DirectiveProcessor::run_ifdef(const Token &hash, SpanCursor &cursor, bool negated) {
  const bool val = read_defined_operand(hash, cursor, PPNullaryError::ExpectedMacroNameAfterIfdef);
  _conditionals.on_if(negated ? !val : val);
}

void DirectiveProcessor::run_elif(const Token &hash, SpanCursor &cursor, Directive kind) {
  const bool has_expression = kind == Directive::Elif;
  const bool negated = kind == Directive::Elifndef;
  // Read the group's condition only if no earlier group was taken.
  const auto holds = [&]() -> bool {
    if (has_expression) return evaluate_directive_expression(cursor);
    const bool val = read_defined_operand(hash, cursor, PPNullaryError::ExpectedMacroNameAfterElifdef);
    return negated ? !val : val;
  };
  if (const auto ok = _conditionals.on_elseif(holds); !ok)
    report_error(_ctx, {hash, conditional_error(ok.error())});
}

void DirectiveProcessor::run_else(const Token &hash, const SpanCursor &cursor) {
  if (const auto ok = _conditionals.on_else(); !ok) report_error(_ctx, {hash, conditional_error(ok.error())});
  else check_end_of_line("else", cursor);
}

void DirectiveProcessor::run_endif(const Token &hash, const SpanCursor &cursor) {
  if (const auto ok = _conditionals.on_endif(); !ok) report_error(_ctx, {hash, conditional_error(ok.error())});
  else check_end_of_line("endif", cursor);
}

void DirectiveProcessor::run_line(const Token &hash, const SpanCursor &cursor, Directive kind) {
  const Token &first = cursor.at_end() ? hash : cursor.peek();
  const auto expanded = _expand(cursor.rest(), ExpansionMode::Ordinary);
  const auto directive = read_line_directive(expanded, first);
  if (!directive) return report_error(_ctx, directive.error());
  // A line marker has flags after its file name.
  else if (kind == Directive::Line && expanded.size() > 2)
    report_error(_ctx, {expanded[2], PPUnaryError::ExtraTokens, "line"});

  support::SourceFileID presumed_file;
  if (directive->presumed_name) presumed_file = _ctx.sources().find_or_add(std::string(*directive->presumed_name));
  // Use the original operand's physical line even when expansion supplies the line number.
  const u32 next_line = first.location.physical_line() + 1;
  _ctx.locations().add_line_directive(hash.location.file, next_line, static_cast<i64>(directive->number) - next_line,
                                      presumed_file);
}

bool DirectiveProcessor::read_defined_operand(const Token &hash, SpanCursor &cursor, PPNullaryError missing_name) {
  const std::string_view directive = cursor.line().front().text;
  const Token *name = match(cursor, TokenCategory::Identifier);
  if (!name) {
    report_error(_ctx, {hash, missing_name});
    return false;
  }
  check_end_of_line(directive, cursor);
  return _macros.contains(*name);
}

void DirectiveProcessor::check_end_of_line(std::string_view directive, const SpanCursor &cursor) {
  if (!cursor.at_end()) report_error(_ctx, {cursor.peek(), PPUnaryError::ExtraTokens, directive});
}

bool DirectiveProcessor::evaluate_directive_expression(const SpanCursor &cursor) {
  return evaluate_operands(cursor.rest(), cursor.line().back()).bits != 0;
}

PPValue DirectiveProcessor::evaluate_operands(std::span<Token> operands, const Token &last) {
  const support::SourceLocation line_end{last.location.file, support::LocationInterval(last.location.span.upper())};
  const auto tokens = _expand(operands, ExpansionMode::Conditional);
  return evaluate_if(_ctx, tokens, line_end);
}

void DirectiveProcessor::run_define(SpanCursor &cursor) {
  if (const auto defined = read_macro_definition(_ctx, _macros, cursor); !defined)
    report_error(_ctx, defined.error());
}

void DirectiveProcessor::run_undef(const Token &hash, SpanCursor &cursor) {
  if (const auto undefined = read_macro_undefinition(_ctx, _macros, cursor, hash); !undefined)
    report_error(_ctx, undefined.error());
  else check_end_of_line("undef", cursor);
}

std::optional<std::span<Token>> DirectiveProcessor::run_pragma(const Token &hash, SpanCursor &cursor) {
  if (match_ident(cursor, PPIdent::Once)) {
    if (hash.location.file)
      _pragma_once.insert(bts::VirtualFS::normalize_path(_ctx.sources().name(hash.location.file)));
    return std::nullopt;
  }
  // Keep any other pragma for later stages and -E output.
  std::vector<Token> kept{hash};
  for (const Token &t : cursor.line()) kept.push_back(t);
  for (Token &t : kept) t.set_flag(TokenFlag::Pragma);
  return _ctx.short_arena().copy_array(std::span<const Token>(kept));
}

} // namespace pepp::tc::c
