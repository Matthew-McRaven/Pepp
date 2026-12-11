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
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/conditional_stack.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/lexer.hpp"
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/pp/directive.hpp"
#include "core/langs/c/pp/include_state.hpp"
#include "core/langs/c/pp/line_map.hpp"
#include "core/langs/c/pp/macro.hpp"
#include "core/langs/c/pp/macro_subst.hpp"
#include "core/langs/c/pp/token_util.hpp"

namespace pepp::tc::c {

// The C89-C23 preprocessor transforming arena-allocated token lists in place.
class Preprocessor {
public:
  explicit Preprocessor(CompileContext &ctx);
  // The substitution holds a pointer to this object.
  Preprocessor(const Preprocessor &) = delete;
  Preprocessor &operator=(const Preprocessor &) = delete;

  // Define a macro from "NAME" (expands to 1) or "NAME=BODY" (matching CLI -D).
  void define_cli(std::string_view spec);
  // Define an object-like macro, lexing its replacement list from the given text.
  void define(std::string_view name, std::string_view body);
  void undef(std::string_view name);
  bool is_defined(std::string_view name) const noexcept;

  TokenList preprocess(support::SourceFileID file_id);
  TokenList preprocess_file(std::string_view path);
  TokenList preprocess_string(std::string name, std::string contents);

private:
  // A built-in macro's expansion, up to the token after its operands.
  struct BuiltinExpansion {
    Token *replacement;
    Token *next;
  };

  void init_predefined_macros();

  // Replace a _Pragma operator by the #pragma line its operand spells, which the scan then runs as a directive.
  // Returns the line's first token, or nullptr if the operand is malformed.
  Token *read_pragma_operator(Token *tok);
  // Expand macros and run directives in a source file's tokens.
  TokenList preprocess_tokens(Token *tok);
  // Expand macros in an Eof-terminated list.
  Token *expand_tokens(Token *tok);
  // Run a directive and return the token after its line. #include and #pragma append tokens to the caller's list.
  Token *run_directive(Token *hash_tok, TokenList &out);
  Token *run_include(Token *hash_tok, Token *tok, bool is_next, TokenList &out);
  Token *run_undef(Token *hash_tok, Token *tok);
  Token *run_if(Token *tok);
  Token *run_ifdef(Token *hash_tok, Token *tok, bool negated);
  Token *run_elif(Token *hash_tok, Token *tok, Directive kind);
  Token *run_else(Token *hash_tok, Token *tok);
  Token *run_endif(Token *hash_tok, Token *tok);
  Token *run_diagnostic(Token *hash_tok, Token *tok, Severity severity);
  Token *run_pragma(Token *hash_tok, Token *tok, TokenList &out);
  // Skip the lines of an untaken conditional group, stopping at the directive that may end it.
  Token *skip_cond_incl(Token *tok);
  bool eval_const_expr(Token *line);
  // Expand macros in an #if expression and replace each defined operator by its value.
  Token *read_const_expr(Token *tok);

  // Returns the first token to scan after expanding a macro call, or nullptr if the call stays (e.g., an unterminated
  // invocation).
  Token *expand_macro(Token *tok);
  Token *prepare_args(Token *lparen);
  std::vector<MacroArg> read_args(const Macro &macro, Token *call, const Token *stop);
  Token *insert_expansion(Token *body, Token *stop, Token *call);

  struct HeaderName {
    // Empty if the tokens do not form a header name.
    std::optional<std::string> path;
    bool is_angled = false;
    // The first token after the header name.
    Token *next = nullptr;
  };
  HeaderName read_include_header(Token *tok);
  // A header found by resolve_header.
  struct ResolvedHeader {
    std::string path;
    // Index into include_dirs of the header's directory, or empty if the header is absolute or beside its includer.
    std::optional<std::size_t> search_index;
  };
  // Search the includer's directory (quoted only), then include_dirs. #include_next starts after the current file's.
  std::optional<ResolvedHeader> resolve_header(std::string_view header, bool is_angled, support::SourceFileID includer,
                                               bool is_next);
  BuiltinExpansion expand_builtin(Builtin builtin, Token *tok);
  // Read the operand of __has_include or __has_include_next and replace the __has_include token with 1 if the header
  // exists, otherwise 0.
  BuiltinExpansion has_include(Token *tok, bool is_next);
  Token *include_file(Token *directive_tok, const ResolvedHeader &header);
  // Return the ID of a file at a normalized path, reading it on first use. Return the invalid ID if it cannot be read.
  support::SourceFileID load_file(const std::string &normalized);
  // Returns the first token of the next line.
  Token *run_line(Token *tok);

  CompileContext &_ctx;
  Lexer _lexer;
  MacroTable _macros;
  Substitution _subst;
  IncludeState _includes;
  LineMap _line_map;
  ConditionalStack _conditionals;
  std::string _base_file;
};

} // namespace pepp::tc::c
