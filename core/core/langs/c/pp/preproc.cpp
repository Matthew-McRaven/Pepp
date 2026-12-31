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

#include "core/langs/c/pp/preproc.hpp"
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "core/langs/c/lex/lexer.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

// The file reported for the text of -D and -include options, as in GCC.
constexpr const char *command_line_file = "<command-line>";

struct PragmaOperand {
  std::vector<Token> tokens;
  bool complete = false;
};

// Returns the tokens of a parenthesized string through the first mismatch. Leaves an Eof pending.
PragmaOperand read_pragma_operand(SourceStack &sources) {
  constexpr bool (*predicates[])(const Token &) = {
      [](const Token &tok) { return tok.is_punct(Punct::LParen); },
      [](const Token &tok) { return tok.category == lex::TokenCategory::StringLiteral; },
      [](const Token &tok) { return tok.is_punct(Punct::RParen); },
  };
  PragmaOperand operand;
  for (const auto matches : predicates) {
    const auto input = sources.read();
    const Token &tok = *input.tok;
    if (tok.is_eof()) {
      sources.put_back(input);
      return operand;
    }
    operand.tokens.push_back(tok);
    if (!matches(tok)) return operand;
  }
  operand.complete = true;
  return operand;
}

// Form a #pragma line from the string literal's token text, unescaping only quotes and backslashes.
std::string destringize(const Token &str) {
  std::string text = "#pragma ";
  std::string_view body = str.text.substr(str.text.find('"') + 1);
  body.remove_suffix(1);
  for (std::size_t i = 0; i < body.size(); ++i) {
    if (body[i] == '\\' && i + 1 < body.size() && (body[i + 1] == '\\' || body[i + 1] == '"')) ++i;
    text.push_back(body[i]);
  }
  return text;
}

support::SourceLocation command_line_location(CompileContext &ctx) {
  return {ctx.sources().find_or_add(command_line_file), {}};
}

} // namespace

Preprocessor::Preprocessor(CompileContext &ctx)
    : _ctx(ctx), _macros(ctx.long_arena(), ctx.idents()), _sources(ctx, _macros),
      _subst(ctx, [this](std::span<const Token> tokens) { return expand_tokens(tokens); }),
      _directives(ctx, _macros, _sources, [this](std::span<const Token> tokens, ExpansionMode mode) {
        return expand_until_eof(tokens, mode);
      }) {
  install_predefined_macros(ctx, _macros);
}

void Preprocessor::define(std::string_view spec) {
  // As in GCC, a newline ends the definition.
  spec = spec.substr(0, spec.find('\n'));
  const auto eq = spec.find('=');
  const auto body = eq == std::string_view::npos ? "1" : spec.substr(eq + 1);
  const auto ok =
      define_macro(_ctx, _macros, fmt::format("{} {}", spec.substr(0, eq), body), command_line_location(_ctx));
  if (!ok) report_error(_ctx, ok.error());
}

void Preprocessor::undef(std::string_view text) {
  if (const auto ok = undefine_macro(_ctx, _macros, text, command_line_location(_ctx)); !ok)
    report_error(_ctx, ok.error());
}

bool Preprocessor::is_defined(std::string_view name) const { return _macros.contains(name); }

void Preprocessor::open(support::SourceFileID file_id, std::span<const std::string> includes) {
  _sources.open(file_id);
  _directives.reset(file_id);
  if (includes.empty()) return;
  std::string text;
  for (const auto &path : includes) text += fmt::format("#include \"{}\"\n", path);
  // <command-line> has no directory, so its includes search the working directory first, as in GCC.
  const auto id = _ctx.sources().find_or_add(command_line_file);
  _ctx.sources().set_contents(id, text);
  _sources.enter_include(id, std::nullopt);
}

Token *Preprocessor::next_token() {
  Token *tok = nullptr;
  do tok = try_read_token();
  while (!tok);
  return tok;
}

Token *Preprocessor::try_read_token() {
  const auto input = _sources.read();
  Token *tok = input.tok;
  if (tok->is_eof()) {
    if (_sources.include_depth() > 0) {
      _sources.leave_include();
      return nullptr;
    }
    _directives.finish(_sources.main_file());
    return tok;
  } else if (input.disable_macro_expansion) return tok;
  else if (input.starts_directive()) {
    if (const auto pragma = _directives.run_directive(*tok))
      _sources.push_tokens(*pragma, {.disable_macro_expansion = true});
    return nullptr;
  } else if (tok->is_ident(PPIdent::PragmaOperator) && run_pragma_operator(tok)) return nullptr;
  else return try_expand(tok) ? nullptr : tok;
}

std::expected<void, PPError> Preprocessor::open_file(std::string_view path, std::span<const std::string> includes) {
  const auto id = load_file(bts::InMemoryFilesystemProvider::normalize_path(path));
  if (!id) return std::unexpected(PPError({}, PPUnaryError::CannotOpenSource, path));
  open(id, includes);
  return {};
}

std::expected<void, PPError> Preprocessor::open_string(std::string name, std::string contents,
                                                       std::span<const std::string> includes) {
  const auto id = _ctx.sources().find_or_add(std::move(name));
  if (!_ctx.sources().set_contents(id, contents))
    return std::unexpected(PPError({}, PPUnaryError::SourceAlreadyRead, _ctx.sources().name(id)));
  open(id, includes);
  return {};
}

bool Preprocessor::run_pragma_operator(Token *tok) {
  const auto operand = read_pragma_operand(_sources);
  if (!operand.complete) {
    report_error(_ctx, {*tok, PPNullaryError::PragmaOperand});
    tok->set_flag(TokenFlag::Diagnosed);
    _sources.reinject(operand.tokens);
    return false;
  }
  const std::string text = destringize(operand.tokens[1]);

  auto lexed = lex_text(_ctx, text, _ctx.short_arena());
  for (Token &t : lexed) {
    t.location = tok->location;
    t.expansion = tok->expansion;
  }
  const std::span<Token> line = _ctx.short_arena().copy_array(std::span<const Token>(lexed));
  line[0].set_flag(lex::TokenFlag::AtBol);
  // The pragma ends its line. A # after it did not start a line, so it must not start a directive.
  if (Token *after = _sources.peek(); !after->is_punct(Punct::Hash)) after->set_flag(lex::TokenFlag::AtBol);
  if (const auto pragma = _directives.run_directive_line(line[0], line.subspan(1)))
    _sources.push_tokens(*pragma, {.disable_macro_expansion = true});
  return true;
}

} // namespace pepp::tc::c
