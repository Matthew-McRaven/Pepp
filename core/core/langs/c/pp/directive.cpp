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

#include "core/langs/c/pp/directive.hpp"
#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include "core/compile/conditional_stack.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/preprocessor.hpp"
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
  std::optional<std::string_view> display_name;
};

// Read the operands shared by #line and GNU line markers.
std::expected<LineDirective, PPError> read_line_directive(std::span<const Token> tokens, const Token &first) {
  const Token &number = token_at(tokens, 0);
  if (!number.is_category(CCategory::PPNum)) return std::unexpected(PPError(first, PPNullaryError::ExpectedLineNumber));
  // A leading zero still denotes a decimal line number.
  const auto value = bits::from_chars_exact<u32>(number.text);
  if (!value || *value > 2147483647) return std::unexpected(PPError(number, PPNullaryError::InvalidLineNumber));

  const Token &file = token_at(tokens, 1);
  if (file.category == TokenCategory::String && file.encoding() == LiteralEncoding::None)
    return LineDirective{*value, file.decoded_str};
  return LineDirective{*value, std::nullopt};
}

} // namespace

Directive directive_of(const Token &tok) {
  if (tok.is_category(CCategory::PPNum)) return Directive::LineMarker;
  if (tok.category != TokenCategory::Ident) return Directive::Unknown;
  const auto id = tok.ident_id();
  if (id >= id_of(ReservedIdent::Count)) return Directive::Unknown;
  switch (static_cast<ReservedIdent>(id.value)) {
  case ReservedIdent::Include: return Directive::Include;
  case ReservedIdent::IncludeNext: return Directive::IncludeNext;
  case ReservedIdent::Define: return Directive::Define;
  case ReservedIdent::Undef: return Directive::Undef;
  case ReservedIdent::If: return Directive::If;
  case ReservedIdent::Ifdef: return Directive::Ifdef;
  case ReservedIdent::Ifndef: return Directive::Ifndef;
  case ReservedIdent::Elif: return Directive::Elif;
  case ReservedIdent::Elifdef: return Directive::Elifdef;
  case ReservedIdent::Elifndef: return Directive::Elifndef;
  case ReservedIdent::Else: return Directive::Else;
  case ReservedIdent::Endif: return Directive::Endif;
  case ReservedIdent::Line: return Directive::Line;
  case ReservedIdent::Error: return Directive::Error;
  case ReservedIdent::Warning: return Directive::Warning;
  case ReservedIdent::Pragma: return Directive::Pragma;
  default: return Directive::Unknown;
  }
}

void Preprocessor::run_directive(Token *hash_tok) {
  run_directive_line(hash_tok, read_line());
  skip_untaken_groups();
}

void Preprocessor::skip_untaken_groups() {
  const std::size_t skip_depth = _conditionals.depth();
  while (_conditionals.skipping()) {
    Token *hash_tok = top_file().read();
    if (hash_tok->is_eof()) {
      top_file().pushback = hash_tok;
      return;
    }
    if (!hash_tok->starts_directive()) continue;
    const std::span<Token> line = read_line();
    const Directive kind = line.empty() ? Directive::Unknown : directive_of(line[0]);
    if (_conditionals.resumes_at(kind, skip_depth)) run_directive_line(hash_tok, line);
  }
}

void Preprocessor::run_directive_line(Token *hash_tok, std::span<Token> line) {
  SpanCursor cursor(line, hash_tok->location);
  // Null directive (# alone on a line).
  if (cursor.at_end()) return;
  const Token &name = cursor.peek();
  const Directive kind = directive_of(name);
  // A line marker has its number where a directive has its name.
  if (kind != Directive::LineMarker) cursor.advance();

  switch (kind) {
  case Directive::Include:
  case Directive::IncludeNext: return run_include(hash_tok, cursor, kind == Directive::IncludeNext);
  case Directive::Define:
    if (const auto defined = read_macro_definition(_ctx, _macros, cursor); !defined)
      report_error(_ctx, defined.error());
    return;
  case Directive::Undef: return run_undef(hash_tok, cursor);
  case Directive::If: return run_if(cursor);
  case Directive::Ifdef:
  case Directive::Ifndef: return run_ifdef(hash_tok, cursor, kind == Directive::Ifndef);
  case Directive::Elif:
  case Directive::Elifdef:
  case Directive::Elifndef: return run_elif(hash_tok, cursor, kind);
  case Directive::Else: return run_else(hash_tok);
  case Directive::Endif: return run_endif(hash_tok);
  case Directive::Line:
  case Directive::LineMarker: return run_line(hash_tok, cursor);
  case Directive::Error:
  case Directive::Warning:
    return run_diagnostic(hash_tok, cursor, kind == Directive::Error ? Severity::Error : Severity::Warning);
  case Directive::Pragma: return run_pragma(hash_tok, cursor);
  case Directive::Unknown: break;
  }
  report_error(_ctx, {*hash_tok, PPUnaryError::InvalidDirective, name.text});
}

void Preprocessor::run_include(Token *hash_tok, SpanCursor &cursor, bool is_next) {
  const auto header = read_include_header(cursor);
  if (!header) {
    report_error(_ctx, {*hash_tok, PPNullaryError::ExpectedIncludeFilename});
    return;
  }
  auto resolved = resolve_header(header->path, header->is_angled, hash_tok->location.file, is_next);
  if (!resolved) {
    report_error(_ctx, {*hash_tok, PPUnaryError::HeaderNotFound, header->path});
    return;
  }
  enter_include(hash_tok, *resolved);
}

void Preprocessor::run_undef(Token *hash_tok, SpanCursor &cursor) {
  if (const Token *name = match(cursor, TokenCategory::Ident)) _macros.remove(*name);
  else report_error(_ctx, {*hash_tok, PPNullaryError::ExpectedMacroNameAfterUndef});
}

void Preprocessor::run_if(SpanCursor &cursor) { _conditionals.on_if(eval_const_expr(cursor)); }

void Preprocessor::run_ifdef(Token *hash_tok, SpanCursor &cursor, bool negated) {
  bool val = false;
  if (const Token *name = match(cursor, TokenCategory::Ident)) val = _macros.contains(*name);
  else report_error(_ctx, {*hash_tok, PPNullaryError::ExpectedMacroNameAfterIfdef});
  _conditionals.on_if(negated ? !val : val);
}

void Preprocessor::run_elif(Token *hash_tok, SpanCursor &cursor, Directive kind) {
  const bool has_expression = kind == Directive::Elif;
  const bool negated = kind == Directive::Elifndef;
  // Read the group's condition only if no earlier group was taken.
  const auto holds = [&]() -> bool {
    if (has_expression) return eval_const_expr(cursor);
    bool val = false;
    if (const Token *name = match(cursor, TokenCategory::Ident)) val = _macros.contains(*name);
    else report_error(_ctx, {*hash_tok, PPNullaryError::ExpectedMacroNameAfterElifdef});
    return negated ? !val : val;
  };
  if (const auto ok = _conditionals.on_elseif(holds); !ok)
    report_error(_ctx, {*hash_tok, conditional_error(ok.error())});
}

void Preprocessor::run_else(Token *hash_tok) {
  if (const auto ok = _conditionals.on_else(); !ok)
    report_error(_ctx, {*hash_tok, conditional_error(ok.error())});
}

void Preprocessor::run_endif(Token *hash_tok) {
  if (const auto ok = _conditionals.on_endif(); !ok)
    report_error(_ctx, {*hash_tok, conditional_error(ok.error())});
}

void Preprocessor::run_line(Token *hash_tok, SpanCursor &cursor) {
  const Token &first = cursor.at_end() ? *hash_tok : cursor.peek();
  const u32 next_line = first.location.physical_line() + 1;
  const auto directive = read_line_directive(expand_tokens(cursor.rest()), first);
  if (!directive) return report_error(_ctx, directive.error());

  support::SourceFileID display_file;
  if (directive->display_name) display_file = _ctx.sources().find_or_add(std::string(*directive->display_name));
  _ctx.locations().add_line_directive(hash_tok->location.file, next_line,
                                      static_cast<i64>(directive->number) - next_line, display_file);
}

void Preprocessor::run_diagnostic(Token *hash_tok, SpanCursor &cursor, Severity severity) {
  _ctx.report(hash_tok->location, severity, join_tokens(cursor.rest()));
}

void Preprocessor::run_pragma(Token *hash_tok, SpanCursor &cursor) {
  if (match_ident(cursor, ReservedIdent::Once)) {
    if (hash_tok->location.file)
      _includes.pragma_once.insert(VirtualFS::normalize_path(_ctx.sources().name(hash_tok->location.file)));
    return;
  }
  // Keep any other pragma for later stages and -E output.
  std::vector<Token> kept{*hash_tok};
  for (const Token &t : cursor.line()) kept.push_back(t);
  push_verbatim(_ctx.short_arena().copy_array(std::span<const Token>(kept)));
}

} // namespace pepp::tc::c
