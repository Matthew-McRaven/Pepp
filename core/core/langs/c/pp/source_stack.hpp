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
#include <variant>
#include <vector>
#include "core/compile/source/source_table.hpp"
#include "core/langs/c/lex/lexer.hpp"
#include "core/langs/c/lex/token.hpp"

namespace pepp::tc::c {

class CompileContext;
struct IncludeState;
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
  struct Pulled {
    Token *tok;
    TokenOrigin origin;
  };

  SourceStack(CompileContext &ctx, MacroTable &macros, IncludeState &includes);
  SourceStack(const SourceStack &) = delete;
  SourceStack &operator=(const SourceStack &) = delete;

  void push_file(support::SourceFileID file, std::optional<std::size_t> saved_search_index);
  void push_ordinary(std::span<Token> list, Macro *macro = nullptr);
  void push_bounded(std::span<Token> list);
  void push_verbatim(std::span<Token> list);
  void pop();
  void clear();

  // Pops exhausted ordinary and verbatim lists. Files and bounded lists yield EOF.
  Pulled pull();
  Token *peek();
  // Give a token back to its source. Must immediately follow the pull that returned it.
  void unpull(const Pulled &pulled);
  // Read from the file at the top of the stack and leave its EOF pending.
  Token *read_file();
  // Returns the current file's tokens after a # up to the end of the line.
  std::span<Token> read_line();
  // Copy tokens into the short arena for replay ahead of the current input.
  void replay(std::span<const Token> tokens);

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

  FileSource &top_file();

  CompileContext &_ctx;
  MacroTable &_macros;
  IncludeState &_includes;
  std::vector<std::variant<FileSource, ListSource>> _sources;
  // Skip macro lookups while no expansion holds a lock.
  std::size_t _lock_count = 0;
};

} // namespace pepp::tc::c
