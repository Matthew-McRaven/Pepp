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

#include <deque>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/conditional_stack.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/lexer.hpp"
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/pp/directive.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/include_state.hpp"
#include "core/langs/c/pp/line_map.hpp"
#include "core/langs/c/pp/macro.hpp"
#include "core/langs/c/pp/macro_subst.hpp"
#include "core/langs/c/pp/token_util.hpp"

namespace pepp::tc::c {

// The C89-C23 preprocessor. It pulls tokens from a stack of sources and yields fully expanded tokens.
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

  // Start preprocessing a file. Replaces any file being preprocessed.
  void open(support::SourceFileID file_id);
  // Returns the next token of the open file's output, or an Eof token once the output ends.
  Token next_token();

  // Start preprocessing a file by path, or a string with a name. On failure, return why the source cannot be read.
  std::expected<void, PPError> open_file(std::string_view path);
  std::expected<void, PPError> open_string(std::string name, std::string contents);

private:
  // The text of a file, or a list of tokens ending in Eof.
  struct Source {
    // Lexes the file. Null for a list.
    std::unique_ptr<Lexer> lexer;
    // A token given back to the file, which the next pull reads again. Includes the first token after a directive.
    Token *peeked = nullptr;
    // The includer's state, restored when an included file ends.
    LineMap saved_line_map;
    std::optional<std::size_t> saved_search_index;
    // The next token of a list.
    Token *cur = nullptr;
    // The macro locked until the list holding its expansion ends.
    std::shared_ptr<Macro> macro;
    // Set if the list reports its Eof instead of popping, so that an argument expands apart from its context.
    bool barrier = false;
  };

  void init_predefined_macros();
  Token *next();

  // Push the lexer of a file, or a list of tokens ending in Eof.
  void push_file(support::SourceFileID file, const LineMap &saved_line_map,
                 std::optional<std::size_t> saved_search_index);
  void push_list(Token *list, std::shared_ptr<Macro> macro = nullptr, bool barrier = false);
  void pop_source();
  // Return to the includer once an included file ends.
  void pop_file();
  void clear_sources();
  // Returns the next token and sets _from_file. Only a token from a file may start a directive. Pops exhausted
  // sources, and returns an Eof token at the end of a file or barrier.
  Token *pull();
  // Returns the next token without consuming it.
  Token *peek();
  Token *pull_file(Source &file);
  // Give the token pull() returned back to the source that supplied it, so that the next pull returns it again. Must
  // not be called while peek() holds a token.
  void unpull(Token *tok);
  // Give a token held by peek() back to its source, before a source is pushed above it.
  void settle_peeked();
  // Returns the tokens after a #, up to the end of its line, ending in Eof.
  Token *read_line(const Token *hash_tok);
  // Deliver tokens again, ahead of the sources below, after a reader consumed more than it could use.
  void refeed(TokenList &tokens);

  // Expand macros in an Eof-terminated list.
  Token *expand_tokens(Token *list);
  // Returns true if the token invokes a macro, after pushing its expansion.
  bool try_expand(Token *tok);
  // Collect the tokens of an invocation's argument list after its parenthesis, or return nullptr if it is unterminated.
  Token *collect_args(Token *call, Token *lparen);
  // Read the tokens of an unterminated invocation again as plain text.
  void refeed_unterminated(Token *lparen, TokenList &run);
  std::vector<MacroArg> read_args(const Macro &macro, Token *call, Token *tokens);
  void push_expansion(const std::shared_ptr<Macro> &macro, Token *body, Token *call);
  // Run the #pragma directive spelled by the string of a _Pragma operator. Returns false if the operand is malformed.
  bool run_pragma_operator(Token *tok);
  // Returns the string of a _Pragma operand, collecting its tokens, or nullptr if the operand is malformed.
  Token *read_pragma_string(TokenList &taken);
  // Returns 1 if the macro tested by a defined operator exists, otherwise 0. Reads the operator's operand with pull().
  Token *read_defined(Token *defined_tok);
  // Returns a copy of a built-in macro's name followed by its parenthesized operand, ending in Eof.
  Token *collect_operand(Token *tok);

  // Run a directive after its #, then skip the untaken groups that follow.
  void run_directive(Token *hash_tok);
  void run_directive_line(Token *hash_tok, Token *line);
  void run_include(Token *hash_tok, Token *tok, bool is_next);
  void run_undef(Token *hash_tok, Token *tok);
  void run_if(Token *tok);
  void run_ifdef(Token *hash_tok, Token *tok, bool negated);
  void run_elif(Token *hash_tok, Token *tok, Directive kind);
  void run_else(Token *hash_tok);
  void run_endif(Token *hash_tok);
  void run_diagnostic(Token *hash_tok, Token *tok, Severity severity);
  void run_pragma(Token *hash_tok, Token *tok);
  void run_line(Token *tok);
  // Skip the lines of untaken conditional groups, running the directive that ends each.
  void skip_untaken_groups();
  bool eval_const_expr(Token *line);
  // Expand macros in an #if expression and replace each defined operator by its value.
  Token *read_const_expr(Token *tok);

  // Returns the token replacing a built-in macro and its operand.
  Token *expand_builtin(Builtin builtin, Token *tok);
  // Returns a token holding 1 if the header that a collected __has_include call asks for exists, otherwise 0.
  Token *has_include(Token *tok, bool is_next);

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
  // Switch to scanning an included file. Reports why and does nothing if the file cannot be included.
  void enter_include(Token *directive_tok, const ResolvedHeader &header);
  // Return the ID of a file at a normalized path, reading it on first use. Return the invalid ID if it cannot be read.
  support::SourceFileID load_file(const std::string &normalized);

  CompileContext &_ctx;
  MacroTable _macros;
  Substitution _subst;
  IncludeState _includes;
  LineMap _line_map;
  ConditionalStack _conditionals;
  std::string _base_file;
  support::SourceFileID _main_file;
  // The main file lies at the bottom, and the innermost source lies at the back.
  std::vector<Source> _sources;
  // A token read by peek(), and whether it came from a file.
  Token *_peeked = nullptr;
  bool _peeked_from_file = false;
  // Whether the token returned by pull() came from a file.
  bool _from_file = false;
  // The number of locked macros, so that tokens are checked against locks only while one is held.
  std::size_t _lock_count = 0;
  bool _reported_unterminated = false;
  // Output tokens not yet returned by next().
  std::deque<Token *> _ready;
};

} // namespace pepp::tc::c
