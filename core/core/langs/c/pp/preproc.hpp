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
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/pp/dependencies.hpp"
#include "core/langs/c/pp/directive_processor.hpp"
#include "core/langs/c/pp/embed_parameters.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/macro.hpp"
#include "core/langs/c/pp/macro_subst.hpp"
#include "core/langs/c/pp/source_stack.hpp"

namespace pepp::tc::c {

// The C89-C23 preprocessor. It pulls tokens from a stack of sources and yields fully expanded tokens.
class Preprocessor {
public:
  explicit Preprocessor(CompileContext &ctx);
  // Expansion callbacks capture this preprocessor.
  Preprocessor(const Preprocessor &) = delete;
  Preprocessor &operator=(const Preprocessor &) = delete;

  // Define a macro from a -D argument (e.g., N=2 or F(x)=x), or report an error. Without a '=', it expands to 1.
  void define(std::string_view spec);
  // Undefine a macro from a -U argument, or report an error.
  void undef(std::string_view text);
  bool is_defined(std::string_view name) const;

  // Preprocess each header (e.g., from -include), then the file. Every call must pass the same headers.
  void open(support::SourceFileID file_id, std::span<const std::string> includes = {});
  // Returns the files read since the last open.
  std::span<const Dependency> dependencies() const noexcept { return _directives.dependencies().files(); }
  // Returns the next expanded token of the open file in the short arena, or an Eof token once preprocessing ends.
  Token *next_token();
  // The returned tokens, and the text of any copy, may dangle afterward.
  void release_tokens() { _sources.release_tokens(); }

  // Start preprocessing a file by path, or a string with a name. On failure, return why the source cannot be read.
  std::expected<void, PPError> open_file(std::string_view path, std::span<const std::string> includes = {});
  std::expected<void, PPError> open_string(std::string name, std::string contents,
                                           std::span<const std::string> includes = {});

private:
  // Read one input token. Returns null if the preprocessor consumes it (e.g., to expand a macro).
  Token *try_read_token();
  // Expand the tokens in isolation from the rest of the input.
  std::vector<Token> expand_until_eof(std::span<const Token> tokens, ExpansionMode mode);
  // Returns the tokens with macros expanded.
  std::span<Token> expand_tokens(std::span<const Token> tokens);
  // Return true when a macro expansion replaces the token, even if the replacement is empty.
  bool try_expand(Token *tok);
  // Push pragma tokens held during argument collection, so that they leave ahead of the expansion.
  void push_pragmas(std::span<const std::span<Token>> pragmas);
  void queue_replacement(Macro &macro, SubstitutedList body, Token *call);
  // Run the #pragma directive written in the string of a _Pragma operator. Returns false if the operand is malformed.
  bool run_pragma_operator(Token *tok);

  // Returns the token replacing a built-in macro and its operand.
  Token *expand_builtin(BuiltinMacro builtin, Token *tok);
  // Returns the value of a __has_attribute, __has_c_attribute or __has_builtin expression, or 0 after an error.
  u32 evaluate_feature_test(BuiltinMacro builtin, const Token &macro);
  Token *has_include(Token *name, std::span<Token> call, bool is_next);
  Token *has_embed(Token *name, std::span<Token> call);
  // Returns the value of a has_embed expression from the tokens between its parentheses.
  EmbedResult evaluate_has_embed(const Token &name, std::span<Token> operands);
  // Returns the header found for a has_include or has_embed operand, or nothing if the search fails.
  std::optional<ResolvedHeader> resolve_operand(const Token &name, const HeaderName &header, bool is_next);

  // Return the ID of a file at a normalized path, reading it on first use. Return the invalid ID if it cannot be read.
  support::SourceFileID load_file(const std::string &normalized);

  CompileContext &_ctx;
  MacroTable _macros;
  SourceStack _sources;
  Substitution _subst;
  DirectiveProcessor _directives;
};

} // namespace pepp::tc::c
