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

#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/lexer.hpp"
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/pp/conditionals.hpp"
#include "core/langs/c/pp/directive.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/include_state.hpp"
#include "core/langs/c/pp/line_map.hpp"
#include "core/langs/c/pp/macro.hpp"
#include "core/langs/c/pp/macro_subst.hpp"
#include "core/langs/c/pp/span_cursor.hpp"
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
  // A file being lexed.
  struct FileSource {
    std::unique_ptr<Lexer> lexer;
    // A token given back to the file, which the next read returns again. Holds the first token after a directive.
    Token *pushback = nullptr;
    // The includer's state, restored when the file ends.
    LineMap saved_line_map;
    std::optional<std::size_t> saved_search_index;

    Token *read(bts::ObjectArena &arena);
  };
  // Tokens read in order from an array.
  struct ListSource {
    std::span<Token> tokens;
    // Advanced by read().
    std::size_t index = 0;
    // The Eof token a barrier reports, allocated on first use.
    Token *eof = nullptr;
    // The macro locked until the list holding its expansion ends.
    Macro *macro = nullptr;
    // Set if the list reports its Eof instead of popping, so that an argument expands apart from its context.
    bool barrier = false;
    // Set if the tokens leave the preprocessor as they are, neither expanded nor starting a directive.
    bool verbatim = false;

    // Returns the next token, or nullptr once the list is exhausted.
    Token *read() { return index < tokens.size() ? &tokens[index++] : nullptr; }
  };
  // A token read from the top source.
  struct Pulled {
    Token *tok;
    // Set for a token lexed from a file, the only kind that may start a directive.
    bool from_file;
    // Set for a token of a held #pragma.
    bool verbatim = false;
  };
  // The arguments of an invocation, and the pragmas read among them.
  struct CollectedArgs {
    // The argument tokens, or nothing when the invocation is unterminated.
    std::optional<std::span<Token>> run;
    // In the order read.
    std::vector<ListSource> pragmas;
  };

  void init_predefined_macros();
  Token *next();

  // Push the lexer of a file, or a list of tokens.
  void push_file(support::SourceFileID file, const LineMap &saved_line_map,
                 std::optional<std::size_t> saved_search_index);
  void push_list(std::span<Token> list, Macro *macro = nullptr, bool barrier = false);
  // Push a list of tokens that leave the preprocessor as they are.
  void push_verbatim(std::span<Token> list);
  void pop_source();
  // Returns the top source, which must be a file.
  FileSource &top_file();
  // Return to the includer once an included file ends.
  void pop_file();
  void clear_sources();
  // Returns the next token. Only a token from a file may start a directive. Pops exhausted sources, and returns an Eof
  // token at the end of a file or barrier.
  Pulled pull();
  // Returns the next token without consuming it.
  Token *peek();
  // Give a token back to its source, so that the next pull returns it again. Must directly follow the call that
  // returned the token.
  void unpull(const Pulled &pulled);
  // Returns the tokens after a #, up to the end of its line.
  std::span<Token> read_line();
  // Deliver tokens again, ahead of the sources below, after a reader consumed more than it could use.
  void refeed(const std::vector<Token> &tokens);

  // Returns the tokens with macros expanded.
  std::span<Token> expand_tokens(std::span<Token> tokens);
  // Returns true if the token invokes a macro, after pushing its expansion.
  bool try_expand(Token *tok);
  // Collect the tokens of an invocation's argument list after its parenthesis, or leave the run unset if it is
  // unterminated.
  CollectedArgs collect_args(Token *call, Token *lparen);
  // Remove and return the #pragma tokens that a directive pushed above the given source count, if any.
  std::optional<ListSource> take_pushed_pragma(std::size_t depth_before);
  // Push pragma tokens held during argument collection, so that they leave ahead of the expansion.
  void restore_pragmas(std::vector<ListSource> &pragmas);
  // Read the tokens of an unterminated invocation again as plain text.
  void refeed_unterminated(Token *lparen, const std::vector<Token> &run);
  std::vector<MacroArg> read_args(const Macro &macro, Token *call, std::span<Token> tokens);
  void push_expansion(Macro *macro, std::vector<Token> body, Token *call);
  // Run the #pragma directive spelled by the string of a _Pragma operator. Returns false if the operand is malformed.
  bool run_pragma_operator(Token *tok);
  // Returns the string of a _Pragma operand, collecting its tokens, or nullptr if the operand is malformed.
  Token *read_pragma_string(std::vector<Token> &taken);
  // Returns 1 if the macro tested by a defined operator exists, otherwise 0. Reads the operator's operand with pull().
  Token *read_defined(Token *defined_tok);
  // Returns a copy of a built-in macro's name followed by its parenthesized operand.
  std::vector<Token> collect_operand(Token *tok);

  // Run a directive after its #, then skip the untaken groups that follow.
  void run_directive(Token *hash_tok);
  // Run a directive from the tokens after its #. The first token spells the directive, and an empty line is a null
  // directive. Each run_ function after this one consumes the tokens after the directive's name.
  void run_directive_line(Token *hash_tok, std::span<Token> line);
  void run_include(Token *hash_tok, SpanCursor &cursor, bool is_next);
  void run_undef(Token *hash_tok, SpanCursor &cursor);
  void run_if(SpanCursor &cursor);
  void run_ifdef(Token *hash_tok, SpanCursor &cursor, bool negated);
  void run_elif(Token *hash_tok, SpanCursor &cursor, Directive kind);
  void run_else(Token *hash_tok);
  void run_endif(Token *hash_tok);
  void run_diagnostic(Token *hash_tok, SpanCursor &cursor, Severity severity);
  void run_pragma(Token *hash_tok, SpanCursor &cursor);
  // Apply a #line directive, expanding its operand tokens first.
  void run_line(Token *hash_tok, SpanCursor &cursor);
  // Skip the lines of untaken conditional groups, running the directive that ends each.
  void skip_untaken_groups();
  bool eval_const_expr(std::span<Token> tokens);
  // Expand macros in an #if expression and replace each defined operator by its value.
  std::vector<Token> read_const_expr(std::span<Token> tokens);

  // Returns the token replacing a built-in macro and its operand.
  Token *expand_builtin(Builtin builtin, Token *tok);
  // Returns a token holding 1 if the header that a collected __has_include call asks for exists, otherwise 0.
  Token *has_include(std::span<Token> call, bool is_next);

  struct HeaderName {
    std::string path;
    bool is_angled = false;
  };
  // Read a quoted or angled header name, or return nothing if the next tokens are not one.
  std::optional<HeaderName> read_header_name(SpanCursor &cursor);
  // Expand the tokens, then read a header name from the expansion.
  std::optional<HeaderName> read_expanded_header(std::span<Token> tokens);
  // Read a header name that is spelled directly or produced by macro expansion, and consume the rest of the line.
  std::optional<HeaderName> read_include_header(SpanCursor &cursor);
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
  Conditionals _conditionals;
  std::string _base_file;
  support::SourceFileID _main_file;
  // The main file lies at the bottom, and the innermost source lies at the back.
  std::vector<std::variant<FileSource, ListSource>> _sources;
  // The number of locked macros, so that tokens are checked against locks only while one is held.
  std::size_t _lock_count = 0;
  bool _reported_unterminated = false;
};

} // namespace pepp::tc::c
