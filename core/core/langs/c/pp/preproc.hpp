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
  bool is_defined(std::string_view name) const;

  // Start preprocessing a file. Replaces any file being preprocessed.
  void open(support::SourceFileID file_id);
  // Returns the next expanded token of the open file in the short arena, or an Eof token once preprocessing ends.
  Token *next_token();
  bts::ObjectArena &token_arena() noexcept { return _ctx.short_arena(); }
  // Keeps the short arena, since the source stack may still reference expansion lists stored in it.
  void release_tokens() noexcept {}

  // Start preprocessing a file by path, or a string with a name. On failure, return why the source cannot be read.
  std::expected<void, PPError> open_file(std::string_view path);
  std::expected<void, PPError> open_string(std::string name, std::string contents);

private:
  struct FileSource {
    std::unique_ptr<Lexer> lexer;
    // One-token pushback, also used to save the first token after a directive line.
    Token *pushback = nullptr;
    // The includer's search directory, restored when the file ends.
    std::optional<std::size_t> saved_search_index;

    Token *read();
  };
  struct ListSource {
    enum class Mode {
      // Rescan the tokens, then resume the source below.
      Ordinary,
      // Rescan the tokens, then yield EOF until the caller pops the list.
      Bounded,
      // Return the tokens directly to the caller, then resume the source below.
      Verbatim,
    };
    Mode mode;
    std::span<Token> tokens;
    std::size_t index = 0;
    // Cache EOF on the first read past the end of a bounded list.
    Token *eof = nullptr;
    // The macro locked by an ordinary list until its expansion ends.
    Macro *macro = nullptr;

    Token *read() { return index < tokens.size() ? &tokens[index++] : nullptr; }
  };
  enum class TokenOrigin {
    // A file token or EOF. Only file tokens may start directives.
    File,
    // A stored token from an ordinary or bounded list.
    List,
    // A list token that bypasses directive handling and expansion.
    Verbatim,
    // A synthetic EOF with no list position to rewind.
    BoundedEof,
  };
  struct Pulled {
    Token *tok;
    TokenOrigin origin;
  };
  // The arguments of an invocation, and the pragmas read among them.
  struct CollectedArgs {
    // The argument tokens, or nothing when the invocation is unterminated.
    std::optional<std::span<const Token>> run;
    // In the order read.
    std::vector<std::span<Token>> pragmas;
  };

  void init_predefined_macros();

  void push_file(support::SourceFileID file, std::optional<std::size_t> saved_search_index);
  void push_ordinary(std::span<Token> list, Macro *macro = nullptr);
  void push_bounded(std::span<Token> list);
  void push_verbatim(std::span<Token> list);
  void pop_source();
  // Returns the top source, which must be a file.
  FileSource &top_file();
  // Pops exhausted ordinary and verbatim lists. Files and bounded lists yield EOF.
  Pulled pull();
  Token *peek();
  // Give a token back to its source. Must immediately follow the pull that returned it.
  void unpull(const Pulled &pulled);
  // Returns the tokens after a #, up to the end of its line.
  std::span<Token> read_line();
  // Deliver tokens again, ahead of the sources below, after a reader consumed more than it could use.
  void refeed(const std::vector<Token> &tokens);

  enum class ExpansionMode { Ordinary, Conditional };
  // Expand the span without reading from the sources below it.
  std::vector<Token> expand_bounded(std::span<Token> tokens, ExpansionMode mode);
  // Returns the tokens with macros expanded.
  std::span<Token> expand_tokens(std::span<Token> tokens);
  // Returns true if the token invokes a macro, after pushing its expansion.
  bool try_expand(Token *tok);
  // Collect the tokens of an invocation's argument list after its parenthesis, or leave the run unset if it is
  // unterminated.
  CollectedArgs collect_args(Token *call, Token *lparen);
  // Push pragma tokens held during argument collection, so that they leave ahead of the expansion.
  void push_pragmas(std::span<const std::span<Token>> pragmas);
  // Read the tokens of an unterminated invocation again as plain text.
  void refeed_unterminated(Token *lparen, const std::vector<Token> &run);
  std::vector<MacroArg> read_args(const Macro &macro, Token *call, std::span<const Token> remaining);
  void push_expansion(Macro *macro, std::vector<Token> body, Token *call);
  // Run the #pragma directive written in the string of a _Pragma operator. Returns false if the operand is malformed.
  bool run_pragma_operator(Token *tok);
  struct PragmaOperand {
    std::vector<Token> tokens;
    bool complete = false;
  };
  // Collects tokens through the first mismatch. EOF stays on its source.
  PragmaOperand read_pragma_operand();
  // Returns 1 if the macro tested by a defined operator exists, otherwise 0. Reads the operator's operand with pull().
  Token *read_defined(Token *defined_tok);
  // Returns a copy of a built-in macro's name followed by its parenthesized operand.
  std::vector<Token> collect_operand(Token *tok);

  // Run a directive, skip untaken groups, and return any retained pragma tokens in the short arena.
  std::optional<std::span<Token>> run_directive(Token *hash_tok);
  // Run a directive from the tokens after its #. Returns pragma tokens for verbatim output, if any.
  std::optional<std::span<Token>> run_directive_line(Token *hash_tok, std::span<Token> line);
  void run_include(Token *hash_tok, SpanCursor &cursor, bool is_next);
  void run_undef(Token *hash_tok, SpanCursor &cursor);
  void run_if(SpanCursor &cursor);
  void run_ifdef(Token *hash_tok, SpanCursor &cursor, bool negated);
  void run_elif(Token *hash_tok, SpanCursor &cursor, Directive kind);
  void run_else(Token *hash_tok);
  void run_endif(Token *hash_tok);
  void run_diagnostic(Token *hash_tok, SpanCursor &cursor, Severity severity);
  std::optional<std::span<Token>> run_pragma(Token *hash_tok, SpanCursor &cursor);
  // Apply a #line directive, expanding its operand tokens first.
  void run_line(Token *hash_tok, SpanCursor &cursor);
  // Skip the lines of untaken conditional groups, running the directive that ends each.
  void skip_untaken_groups();
  bool eval_const_expr(const SpanCursor &cursor);
  // Expand macros in an #if expression and replace each defined operator by its value.
  std::vector<Token> read_const_expr(std::span<Token> tokens);

  // Returns the token replacing a built-in macro and its operand.
  Token *expand_builtin(Builtin builtin, Token *tok);
  Token *has_include(Token *name, std::span<Token> call, bool is_next);

  struct ResolvedHeader {
    std::string path;
    // Index into include_dirs of the header's directory, or empty if the header is absolute or beside its includer.
    std::optional<std::size_t> search_index;
    std::shared_ptr<const std::string> contents;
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
