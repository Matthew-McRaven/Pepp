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

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "core/compile/source/source_table.hpp"
#include "core/langs/c/lex/lexer.hpp"
#include "core/langs/c/lex/token.hpp"

namespace pepp::tc::c {

class CompileContext;
struct Macro;
class MacroTable;

// The main file and the sources read ahead of it.
class SourceStack {
public:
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
  struct InputToken {
    Token *tok;
    TokenOrigin origin;

    constexpr bool starts_directive() const noexcept { return origin == TokenOrigin::File && tok->is_hash_at_bol(); }
  };

  SourceStack(CompileContext &ctx, MacroTable &macros);
  SourceStack(const SourceStack &) = delete;
  SourceStack &operator=(const SourceStack &) = delete;

  void open(support::SourceFileID file);
  void enter_include(support::SourceFileID file, std::optional<std::size_t> search_index);
  void leave_include();
  support::SourceFileID main_file() const noexcept { return _main_file; }
  std::string_view base_file() const noexcept { return _base_file; }
  u32 include_depth() const noexcept { return _include_depth; }
  std::optional<std::size_t> search_index() const noexcept { return _search_index; }

  void push_tokens(std::span<Token> tokens);
  void push_expansion(std::span<Token> tokens, Macro &macro);
  void push_verbatim(std::span<Token> list);
  void begin_bounded(std::span<Token> list);
  // Finish the current bounded list after reading its EOF.
  void finish_bounded();

  // Pops exhausted ordinary and verbatim lists. Files and bounded lists yield EOF.
  InputToken read();
  // The result is valid until the next read or push.
  Token *peek();
  // Call immediately after the read. A file stores a copy, which misses any flag set on the token later.
  void put_back(const InputToken &input);
  // Read from the file at the top of the stack and leave its EOF pending.
  Token *read_file_token();
  // Returns the current file's tokens after a # up to the end of the line.
  std::span<Token> read_line();
  // Reset the short arena unless a source still holds one of its tokens. Callers must hold no pointer into the arena.
  void release_tokens();
  // Copy tokens into the short arena for replay ahead of the current input.
  void replay(std::span<const Token> tokens);

private:
  struct FileSource {
    std::unique_ptr<Lexer> lexer;
    // Stored by value, since release_tokens() can free the short arena while an included file is read.
    std::optional<Token> pushback;
    // The includer's search directory, restored when the file ends.
    std::optional<std::size_t> saved_search_index;

    Token *read(bts::ObjectArena &arena);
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
    // Re-enable this definition when the list leaves the stack, even after redefinition.
    Macro *macro = nullptr;

    Token *read() { return index < tokens.size() ? &tokens[index++] : nullptr; }
  };

  // Pop the exhausted lists at the top of the stack. A bounded list stays, to yield EOF.
  void pop_exhausted_lists();
  void push_file(support::SourceFileID file);
  void push_list(ListSource::Mode mode, std::span<Token> tokens, Macro *macro = nullptr);
  void pop();
  FileSource &top_file();

  CompileContext &_ctx;
  MacroTable &_macros;
  support::SourceFileID _main_file;
  std::string _base_file;
  u32 _include_depth = 0;
  // Index into include_dirs when the search path supplied the current file.
  std::optional<std::size_t> _search_index;
  std::vector<std::variant<FileSource, ListSource>> _sources;
  // Skip lookups for disabled macros when the count is zero.
  std::size_t _disabled_macro_count = 0;
};

} // namespace pepp::tc::c
